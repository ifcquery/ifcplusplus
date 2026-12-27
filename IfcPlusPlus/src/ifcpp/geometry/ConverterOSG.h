/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2017 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <osg/Depth>
#include <osg/Geometry>
#include <osg/LineWidth>
#include <osg/Material>
#include <osg/MatrixTransform>
#include <osg/Point>
#include <osg/PolygonOffset>
#include <osg/Switch>
#include <osgText/Text>

#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/ParallelLoop.h>
#include <ifcpp/model/ParallelProgress.h>
#include <ifcpp/model/StatusCallback.h>
#include "GeometryInputData.h"
#include "GeometrySettings.h"
#include "MeshOps.h"

/*\brief Class ConverterOSG: Creates an OpenSceneGraph scene from the geometry of a GeometryConverter.
  Each product has an osg::Switch, and its name is the GlobalId of the product:
    product switch
      |--> osg::MatrixTransform with the placement of the product, if it has geometry. All meshes, points and texts are below
      |      |--> osg::Switch with the name "CurveRepresentation", if the product has lines. They can be hidden with it
      |--> product switch of each child object
  Geometry and materials that are used several times are stored only once, so they must not be modified for a single product.
*/
class ConverterOSG : public StatusCallback
{
public:
	explicit ConverterOSG( const shared_ptr<GeometrySettings>& geom_settings ) : m_geom_settings( geom_settings ) {}

	//\brief Draw lines at all sharp edges
	bool getRenderCreaseEdges() const { return m_render_crease_edges; }
	void setRenderCreaseEdges( bool render_crease_edges ) { m_render_crease_edges = render_crease_edges; }

	//\brief Map: GlobalId of an IfcObjectDefinition -> its node in the scene graph
	const std::unordered_map<std::string, osg::ref_ptr<osg::Switch> >& getMapEntityGUIDToSwitch() const { return m_map_entity_guid_to_switch; }

	void clearInputCache() { m_map_entity_guid_to_switch.clear(); }

	/*\brief Adds the geometry of all products to a group. If it is canceled, nothing is added
	  \param[in] map_shape_data see GeometryConverter::getShapeInputData
	*/
	void convertToOSG( const std::unordered_map<std::string, shared_ptr<ProductShapeData> >& map_shape_data, const osg::ref_ptr<osg::Switch>& parent_group )
	{
		progressTextCallback( "Converting geometry to OpenGL format ..." );
		clearInputCache();
		if( !convertMeshSets( map_shape_data ) )
		{
			m_mesh_arrays.clear();
			return;
		}

		osg::ref_ptr<osg::Switch> objects_outside_spatial_structure = new osg::Switch();
		objects_outside_spatial_structure->setName( "IfcProduct objects outside spatial structure" );
		for( const auto& [guid, product_shape] : map_shape_data )
		{
			const shared_ptr<IFC4X3::IfcObjectDefinition> object = product_shape ? product_shape->m_ifc_object_definition.lock() : shared_ptr<IFC4X3::IfcObjectDefinition>();
			if( !object || !product_shape->m_parent.expired() )
			{
				continue;	// children are added to their parent objects
			}
			if( fastDynamicCast<IFC4X3::IfcProject>( object.get() ) )
			{
				parent_group->addChild( convertProduct( *product_shape ) );
			}
			else if( fastDynamicCast<IFC4X3::IfcProduct>( object.get() ) )
			{
				const osg::ref_ptr<osg::Switch> product_switch = convertProduct( *product_shape );
				if( product_switch->getNumChildren() > 0 )
				{
					objects_outside_spatial_structure->addChild( product_switch );
				}
			}
		}
		if( objects_outside_spatial_structure->getNumChildren() > 0 )
		{
			parent_group->addChild( objects_outside_spatial_structure );
		}

		for( const auto& [key, geometry] : m_geometries )
		{
			if( geometry->getNumParents() > 1 )
			{
				// osgUtil::Optimizer would merge other geometry into this one, also for the products that don't have the other geometry. It ignores objects with user data
				geometry->setUserData( new osg::Referenced() );
			}
		}
		m_geometries.clear();
		m_mesh_arrays.clear();
		m_surface_statesets.clear();
		progressValueCallback( 0.9, "scenegraph" );
	}

private:
	using MeshSet3 = carve::mesh::MeshSet<3>;

	//\brief Vertices and triangles of a mesh set
	struct MeshArrays
	{
		osg::ref_ptr<osg::Vec3Array> m_points;
		osg::ref_ptr<osg::Vec3Array> m_normals;
		osg::ref_ptr<osg::PrimitiveSet> m_triangles;
		osg::ref_ptr<osg::PrimitiveSet> m_edges;
		vec3 m_origin;
	};

	//\brief The styles for an item. Child items have the same styles as their parent items, unless they have own ones
	struct ItemStyles
	{
		const StyleData* m_surface = nullptr;
		const StyleData* m_curve = nullptr;
		const StyleData* m_text = nullptr;
		float m_max_opacity = 1.f;

		void update( const std::vector<shared_ptr<StyleData> >& styles )
		{
			for( const shared_ptr<StyleData>& style : styles )
			{
				const StyleData::GeometryTypeEnum type = style->m_apply_to_geometry_type;
				const bool is_any = type == StyleData::GEOM_TYPE_ANY;
				if( is_any || type == StyleData::GEOM_TYPE_SURFACE )	m_surface = style.get();
				if( is_any || type == StyleData::GEOM_TYPE_CURVE )		m_curve = style.get();
				if( is_any || type == StyleData::GEOM_TYPE_TEXT )		m_text = style.get();
			}
		}
	};

	static osg::Vec4f convertColor( const vec4& color, float opacity ) { return osg::Vec4f( color.r, color.g, color.b, opacity ); }

	static bool isWindow( const IFC4X3::IfcObjectDefinition* object )
	{
		return fastDynamicCast<const IFC4X3::IfcWindow>( object ) || fastDynamicCast<const IFC4X3::IfcCurtainWall>( object );
	}

	//\brief Spaces, windows and curtain walls are always transparent, so that the objects behind them are visible
	static float getMaxOpacity( const IFC4X3::IfcObjectDefinition& object )
	{
		if( fastDynamicCast<const IFC4X3::IfcSpace>( &object ) )
		{
			return 0.1f;
		}
		if( isWindow( &object ) )
		{
			return 0.2f;
		}
		for( const weak_ptr<IFC4X3::IfcRelAggregates>& relation_weak : object.m_Decomposes_inverse )
		{
			const shared_ptr<IFC4X3::IfcRelAggregates> relation = relation_weak.lock();
			if( relation && isWindow( relation->m_RelatingObject.get() ) )
			{
				return 0.4f;
			}
		}
		return 1.f;
	}

	static osg::ref_ptr<osg::Vec3Array> createVec3Array( const std::vector<float>& values )
	{
		osg::ref_ptr<osg::Vec3Array> result = new osg::Vec3Array( static_cast<unsigned int>( values.size()/3 ) );
		for( size_t ii = 0; ii < result->size(); ++ii )
		{
			( *result )[ii].set( values[3*ii], values[3*ii + 1], values[3*ii + 2] );
		}
		return result;
	}

	static osg::ref_ptr<osg::PrimitiveSet> createPrimitiveSet( GLenum mode, const std::vector<uint32_t>& indices, size_t num_vertices )
	{
		if( num_vertices <= ( std::numeric_limits<GLushort>::max )() )
		{
			osg::ref_ptr<osg::DrawElementsUShort> result = new osg::DrawElementsUShort( mode, static_cast<unsigned int>( indices.size() ) );
			std::transform( indices.begin(), indices.end(), result->begin(), []( uint32_t index ) { return static_cast<GLushort>( index ); } );
			return result;
		}
		return new osg::DrawElementsUInt( mode, indices.begin(), indices.end() );
	}

	void collectMeshSets( const ItemShapeData& item )
	{
		for( const std::vector<shared_ptr<MeshSet3> >* meshsets : { &item.m_meshsets, &item.m_meshsets_open } )
		{
			for( const shared_ptr<MeshSet3>& meshset : *meshsets )
			{
				m_mesh_arrays.try_emplace( meshset.get() );
			}
		}
		for( const shared_ptr<ItemShapeData>& child : item.m_child_items )
		{
			collectMeshSets( *child );
		}
	}

	//\brief Openings are not visible, they are subtracted from the elements
	static bool isOpening( const ProductShapeData& product_shape )
	{
		return fastDynamicCast<IFC4X3::IfcFeatureElementSubtraction>( product_shape.m_ifc_object_definition.lock().get() ) != nullptr;
	}

	//\brief Converts each mesh set once, in several threads. Returns false if it is canceled
	bool convertMeshSets( const std::unordered_map<std::string, shared_ptr<ProductShapeData> >& map_shape_data )
	{
		for( const auto& [guid, product_shape] : map_shape_data )
		{
			if( product_shape && !isOpening( *product_shape ) )
			{
				for( const shared_ptr<ItemShapeData>& item : product_shape->getGeometricItems() )
				{
					collectMeshSets( *item );
				}
			}
		}
		std::vector<std::pair<const MeshSet3* const, MeshArrays>*> mesh_arrays;
		for( auto& entry : m_mesh_arrays )
		{
			mesh_arrays.push_back( &entry );
		}

		ParallelProgress progress( *this, "scenegraph", 0.0, 0.8, mesh_arrays.size() );
		std::atomic<bool> is_canceled{ false };
		parallelFor( mesh_arrays.size(), 16, [&]( size_t ii )
		{
			if( is_canceled || isCanceled() )
			{
				is_canceled = true;
				return;
			}
			try
			{
				RenderMesh mesh;
				MeshOps::createRenderMesh( *mesh_arrays[ii]->first, mesh, MAX_SMOOTH_ANGLE );
				mesh_arrays[ii]->second = convertRenderMesh( mesh );
			}
			catch( std::exception& e )
			{
				messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, "ConverterOSG::convertMeshSets" );
			}
			progress.add( 1 );
		} );
		return !is_canceled;
	}

	MeshArrays convertRenderMesh( const RenderMesh& mesh ) const
	{
		MeshArrays arrays;
		if( !mesh.triangles.empty() )
		{
			const size_t num_vertices = mesh.points.size()/3;
			arrays.m_points = createVec3Array( mesh.points );
			arrays.m_normals = createVec3Array( mesh.normals );
			arrays.m_triangles = createPrimitiveSet( GL_TRIANGLES, mesh.triangles, num_vertices );
			if( m_render_crease_edges && !mesh.edges.empty() )
			{
				arrays.m_edges = createPrimitiveSet( GL_LINES, mesh.edges, num_vertices );
			}
			arrays.m_origin = mesh.origin;
		}
		return arrays;
	}

	osg::ref_ptr<osg::Switch> convertProduct( const ProductShapeData& product_shape )
	{
		osg::ref_ptr<osg::Switch> product_switch = new osg::Switch();
		product_switch->setName( product_shape.m_entity_guid );
		m_map_entity_guid_to_switch.emplace( product_shape.m_entity_guid, product_switch );

		const shared_ptr<IFC4X3::IfcObjectDefinition> object = product_shape.m_ifc_object_definition.lock();
		if( object && !product_shape.getGeometricItems().empty() && !isOpening( product_shape ) )
		{
			osg::ref_ptr<osg::MatrixTransform> product_transform = createTransform( osg::Matrixd( product_shape.getTransform().v ) );
			osg::ref_ptr<osg::Switch> curves = new osg::Switch();
			curves->setName( "CurveRepresentation" );
			ItemStyles styles;
			styles.m_max_opacity = getMaxOpacity( *object );
			styles.update( product_shape.getStyles() );
			for( const shared_ptr<ItemShapeData>& item : product_shape.getGeometricItems() )
			{
				convertItem( *item, styles, *product_transform, *curves );
			}
			if( curves->getNumChildren() > 0 )
			{
				product_transform->addChild( curves );
			}
			if( product_transform->getNumChildren() > 0 )
			{
				product_switch->addChild( product_transform );
			}
		}
		for( const shared_ptr<ProductShapeData>& child : product_shape.getChildElements() )
		{
			product_switch->addChild( convertProduct( *child ) );
		}
		return product_switch;
	}

	void convertItem( const ItemShapeData& item, const ItemStyles& styles, osg::Group& parent, osg::Group& curves )
	{
		if( !item.m_transform )
		{
			convertItemGeometry( item, styles, parent, curves );
			return;
		}
		// see GeometrySettings::setKeepMappedItemTransforms
		const osg::ref_ptr<osg::MatrixTransform> item_transform = createTransform( osg::Matrixd( item.m_transform->v ) );
		const osg::ref_ptr<osg::MatrixTransform> curves_transform = createTransform( osg::Matrixd( item.m_transform->v ) );
		convertItemGeometry( item, styles, *item_transform, *curves_transform );
		if( item_transform->getNumChildren() > 0 )
		{
			parent.addChild( item_transform );
		}
		if( curves_transform->getNumChildren() > 0 )
		{
			curves.addChild( curves_transform );
		}
	}

	void convertItemGeometry( const ItemShapeData& item, ItemStyles styles, osg::Group& parent, osg::Group& curves )
	{
		styles.update( item.m_styles );
		addMeshSets( item.m_meshsets, false, styles, parent );
		addMeshSets( item.m_meshsets_open, true, styles, parent );
		addPoints( item, styles, parent );
		addPolylines( item, styles, curves );
		if( m_geom_settings->isShowTextLiterals() )
		{
			addTexts( item, styles, parent );
		}
		for( const shared_ptr<ItemShapeData>& child : item.m_child_items )
		{
			convertItem( *child, styles, parent, curves );
		}
	}

	void addMeshSets( const std::vector<shared_ptr<MeshSet3> >& meshsets, bool is_open, const ItemStyles& styles, osg::Group& parent )
	{
		for( const shared_ptr<MeshSet3>& meshset : meshsets )
		{
			const MeshArrays& arrays = m_mesh_arrays[meshset.get()];
			if( !arrays.m_triangles )
			{
				continue;
			}
			osg::Group& target = getGroup( arrays.m_origin, parent );
			target.addChild( getGeometry( arrays, arrays.m_triangles, getSurfaceStateSet( styles, is_open ) ) );
			if( arrays.m_edges )
			{
				target.addChild( getGeometry( arrays, arrays.m_edges, getEdgeStateSet() ) );
			}
		}
	}

	//\brief Returns the same object if the same part of a mesh set is needed with the same state again
	osg::ref_ptr<osg::Geometry> getGeometry( const MeshArrays& arrays, const osg::ref_ptr<osg::PrimitiveSet>& primitives, const osg::ref_ptr<osg::StateSet>& stateset )
	{
		osg::ref_ptr<osg::Geometry>& geometry = m_geometries[{ primitives.get(), stateset.get() }];
		if( !geometry )
		{
			geometry = new osg::Geometry();
			geometry->setVertexArray( arrays.m_points );
			if( primitives == arrays.m_triangles )
			{
				geometry->setNormalArray( arrays.m_normals, osg::Array::BIND_PER_VERTEX );
			}
			geometry->addPrimitiveSet( primitives );
			geometry->setStateSet( stateset );
		}
		return geometry;
	}

	static osg::ref_ptr<osg::MatrixTransform> createTransform( const osg::Matrixd& matrix )
	{
		osg::ref_ptr<osg::MatrixTransform> transform = new osg::MatrixTransform( matrix );
		if( matrix.getTrans().length() > 1000.0 )
		{
			// osgUtil::Optimizer must not apply it to the vertices, their coordinates would not be exact with single precision
			transform->setDataVariance( osg::Object::DYNAMIC );
		}
		return transform;
	}

	//\brief Returns the parent, or a new child of it that moves the geometry to the right position, see MeshOps::getRenderOrigin
	static osg::Group& getGroup( const vec3& origin, osg::Group& parent )
	{
		if( origin.x == 0 && origin.y == 0 && origin.z == 0 )
		{
			return parent;
		}
		const osg::ref_ptr<osg::MatrixTransform> transform = createTransform( osg::Matrixd::translate( origin.x, origin.y, origin.z ) );
		parent.addChild( transform );
		return *transform;
	}

	//\brief Surfaces without style have the material of the parent nodes
	const osg::ref_ptr<osg::StateSet>& getSurfaceStateSet( const ItemStyles& styles, bool is_open )
	{
		const StyleData* style = styles.m_surface;
		const float opacity = ( std::min )( styles.m_max_opacity, style ? static_cast<float>( 1.0 - style->m_transparency ) : 1.f );
		const bool is_transparent = opacity < 0.99f;
		const bool has_material = style || is_transparent;
		const vec4 default_color( 0.8f, 0.83f, 0.84f, 1.f );
		const vec4& ambient = style ? style->m_color_ambient : default_color;
		const vec4& diffuse = style ? style->m_color_diffuse : default_color;
		const vec4 specular = style ? style->m_color_specular : vec4( 0, 0, 0, 1.f );
		const float shininess = style ? static_cast<float>( style->m_shininess ) : 0.f;
		osg::ref_ptr<osg::StateSet>& stateset = m_surface_statesets[{ is_open ? 1.f : 0.f, has_material ? 1.f : 0.f, opacity, shininess,
			ambient.r, ambient.g, ambient.b, diffuse.r, diffuse.g, diffuse.b, specular.r, specular.g, specular.b }];
		if( stateset )
		{
			return stateset;
		}

		stateset = new osg::StateSet();
		if( m_render_crease_edges )
		{
			stateset->setAttributeAndModes( new osg::PolygonOffset( 1.f, 1.f ), osg::StateAttribute::ON );	// otherwise edges are partly covered by the surfaces
		}
		if( is_open )
		{
			stateset->setMode( GL_CULL_FACE, osg::StateAttribute::OFF );	// both sides are visible
		}
		if( has_material )
		{
			osg::ref_ptr<osg::Material> material = new osg::Material();
			material->setAmbient( osg::Material::FRONT_AND_BACK, convertColor( ambient, opacity ) );
			material->setDiffuse( osg::Material::FRONT_AND_BACK, convertColor( diffuse, opacity ) );
			material->setSpecular( osg::Material::FRONT_AND_BACK, convertColor( specular, opacity ) );
			material->setShininess( osg::Material::FRONT_AND_BACK, shininess );
			stateset->setAttribute( material, osg::StateAttribute::ON );
		}
		if( is_transparent )
		{
			stateset->setMode( GL_BLEND, osg::StateAttribute::ON );
			stateset->setRenderingHint( osg::StateSet::TRANSPARENT_BIN );
			stateset->setAttributeAndModes( new osg::Depth( osg::Depth::LESS, 0.0, 1.0, false ), osg::StateAttribute::ON );	// everything behind remains visible
		}
		return stateset;
	}

	//\brief For points and lines, their color is not changed by lights
	const osg::ref_ptr<osg::StateSet>& getUnlitStateSet()
	{
		if( !m_stateset_unlit )
		{
			m_stateset_unlit = new osg::StateSet();
			m_stateset_unlit->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
			m_stateset_unlit->setAttribute( new osg::Point( 3.f ), osg::StateAttribute::ON );
		}
		return m_stateset_unlit;
	}

	const osg::ref_ptr<osg::StateSet>& getEdgeStateSet()
	{
		if( !m_stateset_edges )
		{
			m_stateset_edges = new osg::StateSet();
			m_stateset_edges->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
			m_stateset_edges->setMode( GL_BLEND, osg::StateAttribute::ON );
			m_stateset_edges->setMode( GL_LINE_SMOOTH, osg::StateAttribute::ON );
			m_stateset_edges->setAttributeAndModes( new osg::LineWidth( 1.5f ), osg::StateAttribute::ON );
			osg::ref_ptr<osg::Material> material = new osg::Material();
			material->setDiffuse( osg::Material::FRONT_AND_BACK, osg::Vec4f( 0.3f, 0.3f, 0.35f, 0.8f ) );	// the color of geometry without lighting
			m_stateset_edges->setAttribute( material, osg::StateAttribute::ON );
			m_stateset_edges->setRenderBinDetails( 5, "RenderBin" );	// after opaque, before transparent surfaces
		}
		return m_stateset_edges;
	}

	void addPoints( const ItemShapeData& item, const ItemStyles& styles, osg::Group& parent )
	{
		std::vector<vec3> points;
		for( const shared_ptr<carve::input::VertexData>& vertex_data : item.m_vertex_points )
		{
			points.insert( points.end(), vertex_data->points.begin(), vertex_data->points.end() );
		}
		addUnlitGeometry( points, new osg::DrawArrays( GL_POINTS, 0, static_cast<GLsizei>( points.size() ) ), styles, parent );
	}

	void addPolylines( const ItemShapeData& item, const ItemStyles& styles, osg::Group& parent )
	{
		std::vector<vec3> points;
		std::vector<uint32_t> lines;	// two points for each line
		for( const shared_ptr<carve::input::PolylineSetData>& polyline_data : item.m_polylines )
		{
			const uint32_t first_point = static_cast<uint32_t>( points.size() );
			points.insert( points.end(), polyline_data->points.begin(), polyline_data->points.end() );
			for( const auto& [is_closed, indices] : polyline_data->polylines )
			{
				for( size_t ii = is_closed ? 0 : 1; ii < indices.size(); ++ii )
				{
					lines.push_back( first_point + indices[ii > 0 ? ii - 1 : indices.size() - 1] );
					lines.push_back( first_point + indices[ii] );
				}
			}
		}
		addUnlitGeometry( points, createPrimitiveSet( GL_LINES, lines, points.size() ), styles, parent );
	}

	void addUnlitGeometry( const std::vector<vec3>& points, const osg::ref_ptr<osg::PrimitiveSet>& primitives, const ItemStyles& styles, osg::Group& parent )
	{
		if( points.empty() || primitives->getNumIndices() == 0 )
		{
			return;
		}
		AxisAlignedBox box;
		for( const vec3& point : points )
		{
			box.extend( point );
		}
		const vec3 origin = MeshOps::getRenderOrigin( box );
		osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array();
		vertices->reserve( points.size() );
		for( const vec3& point : points )
		{
			vertices->push_back( osg::Vec3f( point.x - origin.x, point.y - origin.y, point.z - origin.z ) );
		}
		osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array( 1 );
		colors->front() = styles.m_curve ? convertColor( styles.m_curve->m_color_diffuse, 1.f ) : osg::Vec4f( 0.f, 0.f, 0.f, 1.f );

		osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry();
		geometry->setVertexArray( vertices );
		geometry->setColorArray( colors, osg::Array::BIND_OVERALL );
		geometry->addPrimitiveSet( primitives );
		geometry->setStateSet( getUnlitStateSet() );
		getGroup( origin, parent ).addChild( geometry );
	}

	void addTexts( const ItemShapeData& item, const ItemStyles& styles, osg::Group& parent )
	{
		for( const shared_ptr<TextItemData>& text_data : item.m_text_literals )
		{
			if( !m_font )
			{
				m_font = osgText::readRefFontFile( "fonts/arial.ttf" );
			}

			// TODO: handle rotation
			const carve::math::Matrix& matrix = text_data->m_text_position;
			AxisAlignedBox box;
			box.extend( carve::geom::VECTOR( matrix._41, matrix._42, matrix._43 ) );
			const vec3 origin = MeshOps::getRenderOrigin( box );
			osg::ref_ptr<osgText::Text> text = new osgText::Text();
			text->setFont( m_font );
			text->setColor( styles.m_text ? convertColor( styles.m_text->m_color_diffuse, 1.f ) : osg::Vec4f( 0.f, 0.f, 0.f, 1.f ) );
			text->setCharacterSize( 0.1f );
			text->setAutoRotateToScreen( true );
			text->setPosition( osg::Vec3f( matrix._41 - origin.x, matrix._42 - origin.y, matrix._43 - origin.z ) );
			text->setText( text_data->m_text, osgText::String::ENCODING_UTF8 );
			text->getOrCreateStateSet()->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
			getGroup( origin, parent ).addChild( text );
		}
	}

	static constexpr double MAX_SMOOTH_ANGLE = 30.0/180.0*3.14159265358979323846;	// circles with more than 12 points look round

	shared_ptr<GeometrySettings> m_geom_settings;
	bool m_render_crease_edges = false;
	std::unordered_map<std::string, osg::ref_ptr<osg::Switch> > m_map_entity_guid_to_switch;
	osg::ref_ptr<osg::StateSet> m_stateset_unlit;
	osg::ref_ptr<osg::StateSet> m_stateset_edges;
	osg::ref_ptr<osgText::Font> m_font;

	// only used during the conversion
	std::unordered_map<const MeshSet3*, MeshArrays> m_mesh_arrays;
	std::map<std::pair<const osg::PrimitiveSet*, const osg::StateSet*>, osg::ref_ptr<osg::Geometry> > m_geometries;
	std::map<std::array<float, 13>, osg::ref_ptr<osg::StateSet> > m_surface_statesets;
};
