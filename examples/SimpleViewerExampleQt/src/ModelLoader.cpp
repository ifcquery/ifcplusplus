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
#include <QFileInfo>

#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/reader/ReaderSTEP.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "viewer/SceneBuilder.h"
#include "viewer/TextGeometry.h"
#include "ModelLoader.h"

using namespace IFC4X3;

namespace
{
	using ProductShapes = std::vector<shared_ptr<ProductShapeData> >;

	//\brief Creates the tree of objects: the project with its spatial structure, and a group for all other objects. All objects get consecutive numbers
	class ObjectTreeBuilder
	{
	public:
		explicit ObjectTreeBuilder( ViewerModel& model ) : m_model( model ) {}

		void createObjects( GeometryConverter& geometry_converter )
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

			std::vector<ViewerObject>& root_objects = m_model.m_root.m_children;
			root_objects = std::vector<ViewerObject>( projects.size() + 1 );
			for( size_t ii = 0; ii < projects.size(); ++ii )
			{
				setProduct( root_objects[ii], m_model.m_root, projects[ii] );
			}
			ViewerObject& group = root_objects.back();
			group.m_parent = &m_model.m_root;
			group.m_range.m_scene = &m_model.m_scene;
			group.m_range.m_begin = addNumber( nullptr );
			addChildren( group, other_objects );
			group.m_range.m_end = getNextNumber();
			m_model.m_root.m_range = { &m_model.m_scene, 0, getNextNumber() };
		}

		//\brief Geometry of the objects, with the number of the object as index
		const ProductShapes& getProductShapes() const { return m_product_shapes; }

	private:
		static bool isOpening( const ProductShapeData& product_shape )
		{
			return fastDynamicPointerCast<IfcFeatureElementSubtraction>( product_shape.m_ifc_object_definition.lock() ) != nullptr;
		}

		uint32_t getNextNumber() const { return static_cast<uint32_t>( m_product_shapes.size() ); }

		//\param[in] product_shape Can be null
		uint32_t addNumber( const shared_ptr<ProductShapeData>& product_shape )
		{
			m_product_shapes.push_back( product_shape );
			return getNextNumber() - 1;
		}

		void setProduct( ViewerObject& object, ViewerObject& parent, const shared_ptr<ProductShapeData>& product_shape )
		{
			object.m_parent = &parent;
			object.m_ifc_object = product_shape->m_ifc_object_definition.lock();
			object.m_range.m_scene = &m_model.m_scene;
			object.m_range.m_begin = addNumber( product_shape );
			addChildren( object, product_shape->getChildElements() );
			object.m_range.m_end = getNextNumber();
		}

		void addChildren( ViewerObject& parent, const ProductShapes& product_shapes )
		{
			// openings are not visible, they are subtracted from the elements
			const auto num_openings = std::count_if( product_shapes.begin(), product_shapes.end(), []( const shared_ptr<ProductShapeData>& child ) { return isOpening( *child ); } );
			parent.m_children = std::vector<ViewerObject>( product_shapes.size() - num_openings );
			size_t num_children = 0;
			for( const shared_ptr<ProductShapeData>& product_shape : product_shapes )
			{
				if( isOpening( *product_shape ) )
				{
					addOpening( product_shape );
				}
				else
				{
					setProduct( parent.m_children[num_children++], parent, product_shape );
				}
			}
		}

		//\brief Openings and their parts have numbers, but they are not in the tree
		void addOpening( const shared_ptr<ProductShapeData>& product_shape )
		{
			addNumber( product_shape );
			for( const shared_ptr<ProductShapeData>& child : product_shape->getChildElements() )
			{
				addOpening( child );
			}
		}

		ViewerModel&	m_model;
		ProductShapes	m_product_shapes;
	};
}

ModelLoader::ModelLoader( const QString& path, const GeometrySettings& settings, std::vector<std::unique_ptr<ViewerModel> > previous_models, QObject* parent )
	: QThread( parent ), m_path( path ), m_settings( std::make_shared<GeometrySettings>( settings ) ), m_previous_models( std::move( previous_models ) )
{
}

ModelLoader::~ModelLoader()
{
	cancel();
	wait();
}

void ModelLoader::run()
{
	m_previous_models.clear();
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
	model->m_file_name = QFileInfo( m_path ).fileName().toStdString();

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

	ObjectTreeBuilder tree_builder( *model );
	tree_builder.createObjects( geometry_converter );
	SceneBuilder scene_builder;
	setCallbacks( scene_builder );
	scene_builder.setTextFunction( createTextTriangles );
	scene_builder.setRepresentationConverter( geometry_converter.getRepresentationConverter() );
	if( !scene_builder.createScene( tree_builder.getProductShapes(), model->m_scene ) || isCanceled() )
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
