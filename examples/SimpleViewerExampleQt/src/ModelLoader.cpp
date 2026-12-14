/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include <algorithm>
#include <osgUtil/Optimizer>

#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/geometry/ConverterOSG.h>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/reader/ReaderSTEP.h>
#include <IfcFeatureElementSubtraction.h>
#include <IfcProject.h>
#include <IfcTypeObject.h>
#include "ModelLoader.h"

using namespace IFC4X3;

namespace
{
	using ProductShapes = std::vector<shared_ptr<ProductShapeData> >;
	using NodeMap = std::unordered_map<std::string, osg::ref_ptr<osg::Switch> >;

	void addChildren( ViewerObject& parent, const ProductShapes& product_shapes, const NodeMap& nodes );

	void setProduct( ViewerObject& object, const ProductShapeData& product_shape, const NodeMap& nodes )
	{
		object.m_ifc_object = product_shape.m_ifc_object_definition.lock();
		const auto it_node = nodes.find( product_shape.m_entity_guid );
		if( it_node != nodes.end() )
		{
			object.m_node = it_node->second;
		}
		addChildren( object, product_shape.getChildElements(), nodes );
	}

	bool isOpening( const ProductShapeData& product_shape )
	{
		return fastDynamicPointerCast<IfcFeatureElementSubtraction>( product_shape.m_ifc_object_definition.lock() ) != nullptr;
	}

	void addChildren( ViewerObject& parent, const ProductShapes& product_shapes, const NodeMap& nodes )
	{
		// openings are not visible, they are subtracted from the elements
		ProductShapes children;
		std::copy_if( product_shapes.begin(), product_shapes.end(), std::back_inserter( children ), []( const shared_ptr<ProductShapeData>& child ) { return !isOpening( *child ); } );
		parent.m_children = std::vector<ViewerObject>( children.size() );
		for( size_t ii = 0; ii < children.size(); ++ii )
		{
			parent.m_children[ii].m_parent = &parent;
			setProduct( parent.m_children[ii], *children[ii], nodes );
		}
	}

	//\brief Creates the tree of objects: the project with its spatial structure, and a group for all other objects
	void createObjects( ViewerModel& model, GeometryConverter& geometry_converter, const NodeMap& nodes )
	{
		std::vector<std::pair<int, shared_ptr<ProductShapeData> > > objects_without_parent;
		for( const auto& [guid, product_shape] : geometry_converter.getShapeInputData() )
		{
			const shared_ptr<IfcObjectDefinition> object = product_shape->m_ifc_object_definition.lock();
			if( object && product_shape->m_parent.expired() && !fastDynamicCast<IfcTypeObject>( object.get() ) )
			{
				objects_without_parent.push_back( { object->m_tag, product_shape } );
			}
		}
		std::sort( objects_without_parent.begin(), objects_without_parent.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );

		ProductShapes projects;
		ProductShapes other_objects;
		for( const auto& [tag, product_shape] : objects_without_parent )
		{
			const bool is_project = fastDynamicPointerCast<IfcProject>( product_shape->m_ifc_object_definition.lock() ) != nullptr;
			( is_project ? projects : other_objects ).push_back( product_shape );
		}

		std::vector<ViewerObject>& root_objects = model.m_root.m_children;
		root_objects = std::vector<ViewerObject>( projects.size() + 1 );
		for( size_t ii = 0; ii < projects.size(); ++ii )
		{
			root_objects[ii].m_parent = &model.m_root;
			setProduct( root_objects[ii], *projects[ii], nodes );
		}
		ViewerObject& group = root_objects.back();
		group.m_parent = &model.m_root;
		addChildren( group, other_objects, nodes );
		if( model.m_node->getNumChildren() > projects.size() )
		{
			group.m_node = model.m_node->getChild( model.m_node->getNumChildren() - 1 )->asSwitch();	// see ConverterOSG::convertToOSG
		}
	}
}

ModelLoader::ModelLoader( const QString& path, const GeometrySettings& settings, std::unique_ptr<ViewerModel> previous_model, QObject* parent )
	: QThread( parent ), m_path( path ), m_settings( std::make_shared<GeometrySettings>( settings ) ), m_model( std::move( previous_model ) )
{
}

ModelLoader::~ModelLoader()
{
	cancel();
	wait();
}

void ModelLoader::run()
{
	m_model.reset();		// the previous model
	try
	{
		m_model = loadModel();
	}
	catch( std::exception& e )
	{
		emit signalMessage( StatusCallback::MESSAGE_TYPE_ERROR, QString::fromLocal8Bit( e.what() ) );
	}
}

std::unique_ptr<ViewerModel> ModelLoader::loadModel()
{
	std::unique_ptr<ViewerModel> model = std::make_unique<ViewerModel>();
	model->m_ifc_model = std::make_shared<BuildingModel>();

	ReaderSTEP reader;
	setCallbacks( reader );
	reader.loadModelFromFile( m_path.toStdString(), model->m_ifc_model );
	model->m_num_entities = model->m_ifc_model->getMapIfcEntities().size();
	if( isCanceled() || model->m_num_entities == 0 )
	{
		return nullptr;
	}

	GeometryConverter geometry_converter( model->m_ifc_model, m_settings );
	setCallbacks( geometry_converter );
	geometry_converter.convertGeometry();
	if( isCanceled() )
	{
		return nullptr;
	}

	ConverterOSG converter_osg( m_settings );
	setCallbacks( converter_osg );
	model->m_node = new osg::Switch();
	converter_osg.convertToOSG( geometry_converter.getShapeInputData(), model->m_node );
	if( isCanceled() )
	{
		return nullptr;
	}
	osgUtil::Optimizer().optimize( model->m_node );
	createObjects( *model, geometry_converter, converter_osg.getMapEntityGUIDToSwitch() );
	if( isCanceled() )
	{
		return nullptr;
	}

	// The geometric representations are the largest part of most models, and the viewer does not need them any more
	geometry_converter.clearIfcRepresentationsInModel( true, true, false );
	return isCanceled() ? nullptr : std::move( model );
}

void ModelLoader::setCallbacks( StatusCallback& target )
{
	target.setMessageCallBack( [this]( const shared_ptr<StatusCallback::Message>& message ) { handleMessage( *message ); } );
	target.setCancelCheck( [this]() { return isCanceled(); } );
}

//\brief Called from several threads. Qt passes the signals to the main thread
void ModelLoader::handleMessage( const StatusCallback::Message& message )
{
	switch( message.m_message_type )
	{
	case StatusCallback::MESSAGE_TYPE_PROGRESS_VALUE:
		if( message.m_progress_type == "parse" )
		{
			emit signalProgressValue( message.m_progress_value*0.3 );
		}
		else if( message.m_progress_type == "geometry" )
		{
			emit signalProgressValue( 0.3 + message.m_progress_value*0.6 );
		}
		else if( message.m_progress_type == "scenegraph" )
		{
			emit signalProgressValue( 0.9 + message.m_progress_value*0.1 );
		}
		break;

	case StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE:
	case StatusCallback::MESSAGE_TYPE_MINOR_WARNING:
	case StatusCallback::MESSAGE_TYPE_WARNING:
	case StatusCallback::MESSAGE_TYPE_ERROR:
	case StatusCallback::MESSAGE_TYPE_UNKNOWN_ENTITY:
		{
			QString text = QString::fromStdString( message.m_message_text );
			if( message.m_reporting_function && message.m_reporting_function[0] != '\0' )
			{
				text.prepend( QString( message.m_reporting_function ) + ", " );
			}
			if( const BuildingEntity* entity = dynamic_cast<const BuildingEntity*>( message.m_entity ) )
			{
				text += ", IFC entity: #" + QString::number( entity->m_tag ) + "=" + EntityFactory::getStringForClassID( entity->classID() );
			}
			emit signalMessage( message.m_message_type, text );
		}
		break;

	default:
		break;
	}
}
