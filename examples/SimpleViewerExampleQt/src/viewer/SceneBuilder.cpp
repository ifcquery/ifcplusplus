/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <tuple>
#include <unordered_map>
#include <ifcpp/geometry/CurveConverter.h>
#include <ifcpp/geometry/MeshOps.h>
#include <ifcpp/geometry/RepresentationConverter.h>
#include <ifcpp/model/ParallelLoop.h>
#include <ifcpp/model/ParallelProgress.h>
#include <ifcpp/model/UnitConverter.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "SceneBuilder.h"

using namespace IFC4X3;
using carve::geom::VECTOR;

namespace
{
	constexpr double MAX_SMOOTH_ANGLE = 30.0/180.0*3.14159265358979323846;	// circles with more than 12 points look round
	constexpr double CELL_SIZE = 2000.0;				// [m]. Distance of float values at the boundary of a cell: 6e-5 m
	constexpr size_t MIN_INDICES_INSTANCED = 600;		// smaller meshes are copied if they are used several times, this is faster than drawing each one separately
	constexpr uint32_t MAX_INDICES_PER_BATCH = 300000;	// parts of the model outside of the picture are not drawn

	using MeshSet3 = carve::mesh::MeshSet<3>;

	//\brief Surface, lines or points. They can be used by several objects
	struct Mesh
	{
		const MeshSet3*	m_meshset = nullptr;			// null for lines and points
		RenderMesh		m_data;							// the list of triangles contains two points for each line if it is not a surface
		vec3			m_center;
		uint32_t		m_num_uses = 0;
		uint32_t		m_first_index = 0;

		size_t getNumVertices() const { return m_data.points.size()/3; }
		bool isInstanced() const { return m_num_uses > 1 && m_data.triangles.size() >= MIN_INDICES_INSTANCED; }
	};

	//\brief A mesh that belongs to an object
	struct MeshUse
	{
		uint32_t		m_mesh = 0;
		uint32_t		m_transform = 0;
		uint32_t		m_object = 0;
		uint32_t		m_part = 0;
		uint32_t		m_cell = 0;
		SceneItemType	m_type = SceneItemType::CLOSED_SURFACE;
		bool			m_is_transparent = false;
	};

	//\brief The styles for an item. Child items have the same styles as their parent items, unless they have own ones
	struct ItemStyles
	{
		const StyleData*	m_surface = nullptr;
		const StyleData*	m_curve = nullptr;
		const StyleData*	m_text = nullptr;
		float				m_max_opacity = 1.f;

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

	bool isWindow( const IfcObjectDefinition* object )
	{
		return fastDynamicCast<const IfcWindow>( object ) || fastDynamicCast<const IfcCurtainWall>( object );
	}

	//\brief Spaces, windows and curtain walls are always transparent, so that the objects behind them are visible
	float getMaxOpacity( const IfcObjectDefinition& object )
	{
		if( fastDynamicCast<const IfcSpace>( &object ) )
		{
			return 0.1f;
		}
		if( isWindow( &object ) )
		{
			return 0.2f;
		}
		for( const weak_ptr<IfcRelAggregates>& relation_weak : object.m_Decomposes_inverse )
		{
			const shared_ptr<IfcRelAggregates> relation = relation_weak.lock();
			if( relation && isWindow( relation->m_RelatingObject.get() ) )
			{
				return 0.4f;
			}
		}
		return 1.f;
	}

	SceneMaterial createMaterial( const vec4& ambient, const vec4& diffuse, const vec4& specular, float shininess, float opacity )
	{
		return { { ambient.r, ambient.g, ambient.b }, shininess, { diffuse.r, diffuse.g, diffuse.b, opacity }, { specular.r, specular.g, specular.b }, 0.f };
	}

	//\brief Collects all meshes with their objects and materials
	class SceneCollector
	{
	public:
		SceneCollector( SceneData& scene, const SceneBuilder::TextFunction& text_function, const shared_ptr<RepresentationConverter>& converter )
			: m_scene( scene ), m_text_function( text_function ), m_converter( converter )
		{
			m_scene.m_materials.push_back( createMaterial( vec4( 0.2f, 0.2f, 0.2f, 1.f ), vec4( 0.98f, 0.98f, 0.22f, 1.f ), vec4( 0.3f, 0.35f, 0.3f, 1.f ), 35.f, 0.8f ) );	// SELECTED_MATERIAL
		}

		void addProduct( uint32_t object, const ProductShapeData& product_shape )
		{
			const shared_ptr<IfcObjectDefinition> ifc_object = product_shape.m_ifc_object_definition.lock();
			if( !ifc_object || fastDynamicCast<IfcFeatureElementSubtraction>( ifc_object.get() ) )
			{
				return;		// openings are not visible, they are subtracted from the elements
			}
			const bool is_empty = product_shape.getGeometricItems().empty();
			const IfcGrid* const grid = m_converter && m_text_function ? fastDynamicCast<IfcGrid>( ifc_object.get() ) : nullptr;
			if( is_empty && !grid )
			{
				return;
			}
			m_object = object;
			m_first_part = m_scene.m_parts.size();
			m_transforms.push_back( product_shape.getTransform() );
			ItemStyles styles;
			styles.m_max_opacity = getMaxOpacity( *ifc_object );
			styles.update( product_shape.getStyles() );
			for( const shared_ptr<ItemShapeData>& item : product_shape.getGeometricItems() )
			{
				addItem( *item, styles );
			}
			if( grid )
			{
				addGridAxes( *grid, is_empty, styles );
			}
		}

		std::vector<Mesh>					m_meshes;
		std::vector<MeshUse>				m_uses;
		std::vector<carve::math::Matrix>	m_transforms;

	private:
		void addItem( const ItemShapeData& item, ItemStyles styles )
		{
			styles.update( item.m_styles );
			for( const shared_ptr<MeshSet3>& meshset : item.m_meshsets )
			{
				addSurface( *meshset, SceneItemType::CLOSED_SURFACE, styles );
			}
			for( const shared_ptr<MeshSet3>& meshset : item.m_meshsets_open )
			{
				addSurface( *meshset, SceneItemType::OPEN_SURFACE, styles );
			}
			addPoints( item, styles );
			addPolylines( item, styles );
			addTexts( item, styles );
			for( const shared_ptr<ItemShapeData>& child : item.m_child_items )
			{
				addItem( *child, styles );
			}
		}

		void addSurface( const MeshSet3& meshset, SceneItemType type, const ItemStyles& styles )
		{
			const auto [it_mesh, is_new] = m_mesh_numbers.try_emplace( &meshset, static_cast<uint32_t>( m_meshes.size() ) );
			if( is_new )
			{
				m_meshes.emplace_back().m_meshset = &meshset;
			}

			const StyleData* style = styles.m_surface;
			const float opacity = std::min( styles.m_max_opacity, style ? static_cast<float>( 1.0 - style->m_transparency ) : 1.f );
			const bool is_transparent = opacity < 0.99f;
			const vec4 default_color( 0.518f, 0.521f, 0.481f, 1.f );
			const vec4 default_color_transparent( 0.8f, 0.83f, 0.84f, 1.f );
			const SceneMaterial material = style ? createMaterial( style->m_color_ambient, style->m_color_diffuse, style->m_color_specular, static_cast<float>( std::max( style->m_shininess, 0.0 ) ), opacity )
				: is_transparent ? createMaterial( default_color_transparent, default_color_transparent, vec4( 0.f, 0.f, 0.f, 1.f ), 0.f, opacity )
				: createMaterial( default_color, default_color, default_color, 35.f, opacity );
			addUse( it_mesh->second, type, material, is_transparent );
		}

		void addPoints( const ItemShapeData& item, const ItemStyles& styles )
		{
			// each point is a square with the same position for all corners. They are moved when the picture is drawn
			std::vector<vec3> points;
			Mesh mesh;
			for( const shared_ptr<carve::input::VertexData>& vertex_data : item.m_vertex_points )
			{
				for( const vec3& point : vertex_data->points )
				{
					const uint32_t first_vertex = static_cast<uint32_t>( points.size() );
					points.insert( points.end(), 4, point );
					mesh.m_data.normals.insert( mesh.m_data.normals.end(), { -1, -1, 0,	1, -1, 0,	1, 1, 0,	-1, 1, 0 } );
					mesh.m_data.triangles.insert( mesh.m_data.triangles.end(), { first_vertex, first_vertex + 1, first_vertex + 2, first_vertex, first_vertex + 2, first_vertex + 3 } );
				}
			}
			addUnlitMesh( points, std::move( mesh ), SceneItemType::POINTS, styles.m_curve );
		}

		void addPolylines( const ItemShapeData& item, const ItemStyles& styles )
		{
			std::vector<vec3> points;
			Mesh mesh;
			for( const shared_ptr<carve::input::PolylineSetData>& polyline_data : item.m_polylines )
			{
				const uint32_t first_point = static_cast<uint32_t>( points.size() );
				points.insert( points.end(), polyline_data->points.begin(), polyline_data->points.end() );
				for( const auto& [is_closed, indices] : polyline_data->polylines )
				{
					for( size_t ii = is_closed ? 0 : 1; ii < indices.size(); ++ii )
					{
						mesh.m_data.triangles.push_back( first_point + static_cast<uint32_t>( indices[ii > 0 ? ii - 1 : indices.size() - 1] ) );
						mesh.m_data.triangles.push_back( first_point + static_cast<uint32_t>( indices[ii] ) );
					}
				}
			}
			mesh.m_data.normals.resize( 3*points.size(), 0.f );
			addUnlitMesh( points, std::move( mesh ), SceneItemType::LINES, styles.m_curve );
		}

		//\brief Adds the triangles of a text. The matrix has the position, the directions, and the font size
		static void addTextTriangles( const TextTriangles& text, const carve::math::Matrix& matrix, std::vector<vec3>& points, Mesh& mesh )
		{
			const vec3 normal = ( matrix*VECTOR( 0, 0, 1 ) - matrix*VECTOR( 0, 0, 0 ) ).normalized();
			for( const vec2& point : text.m_points )
			{
				constexpr double DISTANCE = 0.002;		// [m]. The text is usually in the same plane as the surface of a slab
				mesh.m_data.triangles.push_back( static_cast<uint32_t>( points.size() ) );
				mesh.m_data.normals.insert( mesh.m_data.normals.end(), { static_cast<float>( normal.x ), static_cast<float>( normal.y ), static_cast<float>( normal.z ) } );
				points.push_back( matrix*VECTOR( point.x, point.y, 0 ) + normal*DISTANCE );
			}
		}

		double getFontSize( const StyleData* style ) const
		{
			constexpr double DEFAULT_SIZE = 0.2;		// [m]
			constexpr double MAX_SIZE = 3.0;			// bigger values are probably not in the length unit of the model
			const shared_ptr<IfcTextStyleFontModel> font = style && style->m_text_style ? dynamic_pointer_cast<IfcTextStyleFontModel>( style->m_text_style->m_TextFontStyle ) : nullptr;
			const shared_ptr<IfcLengthMeasure> length = font ? dynamic_pointer_cast<IfcLengthMeasure>( font->m_FontSize ) : nullptr;
			const double size = length && m_converter ? length->m_value*m_converter->getUnitConverter()->getLengthInMeterFactor() : 0.0;
			return size > 0.0 && size < MAX_SIZE ? size : DEFAULT_SIZE;
		}

		void addTexts( const ItemShapeData& item, const ItemStyles& styles )
		{
			std::vector<vec3> points;
			Mesh mesh;
			const double size = getFontSize( styles.m_text );
			for( const shared_ptr<TextItemData>& text : item.m_text_literals )
			{
				if( m_text_function )
				{
					addTextTriangles( m_text_function( text->m_text ), text->m_text_position*carve::math::Matrix::SCALE( size, size, size ), points, mesh );
				}
			}
			addUnlitMesh( points, std::move( mesh ), SceneItemType::OPEN_SURFACE, styles.m_text );
		}

		//\brief Each axis has a circle with its name at both ends
		//\param[in] add_lines Also add the axes itself, because the grid has no representation
		void addGridAxes( const IfcGrid& grid, bool add_lines, const ItemStyles& styles )
		{
			struct Axis
			{
				std::string			m_name;
				std::vector<vec3>	m_points;
			};
			std::vector<Axis> axes;
			double max_length = 0.0;
			for( const std::vector<shared_ptr<IfcGridAxis> >* grid_axes : { &grid.m_UAxes, &grid.m_VAxes, &grid.m_WAxes } )
			{
				for( const shared_ptr<IfcGridAxis>& grid_axis : *grid_axes )
				{
					if( !grid_axis || !grid_axis->m_AxisCurve )
					{
						continue;
					}
					Axis axis;
					axis.m_name = grid_axis->m_AxisTag ? grid_axis->m_AxisTag->m_value : std::string();
					axis.m_points = m_converter->getCurveConverter()->getCurvePoints( grid_axis->m_AxisCurve );
					if( axis.m_points.size() > 1 )
					{
						max_length = std::max( max_length, ( axis.m_points.back() - axis.m_points.front() ).length() );
						axes.push_back( axis );
					}
				}
			}

			const double radius = std::clamp( 0.02*max_length, 0.2, 1.0 );
			std::vector<vec3> line_points;
			std::vector<vec3> text_points;
			Mesh lines;
			Mesh texts;
			const auto add_line = [&]( const vec3& start, const vec3& end )
			{
				lines.m_data.triangles.insert( lines.m_data.triangles.end(), { static_cast<uint32_t>( line_points.size() ), static_cast<uint32_t>( line_points.size() + 1 ) } );
				line_points.insert( line_points.end(), { start, end } );
			};
			for( Axis& axis : axes )
			{
				for( size_t ii = 1; add_lines && ii < axis.m_points.size(); ++ii )
				{
					add_line( axis.m_points[ii - 1], axis.m_points[ii] );
				}
				if( axis.m_name.empty() )
				{
					continue;
				}
				const TextTriangles text = m_text_function( axis.m_name );
				const double text_size = text.m_width > 0.0 ? std::min( 1.1*radius, 1.5*radius/text.m_width ) : radius;
				for( int end = 0; end < 2; ++end )
				{
					const vec3 center = axis.m_points[0] + ( axis.m_points[0] - axis.m_points[1] ).normalized()*radius;
					constexpr int NUM_SEGMENTS = 24;
					for( int segment = 0; segment < NUM_SEGMENTS; ++segment )
					{
						const auto get_point = [&]( int index ) { const double angle = index*2.0*3.14159265358979323846/NUM_SEGMENTS; return center + VECTOR( std::cos( angle ), std::sin( angle ), 0 )*radius; };
						add_line( get_point( segment ), get_point( ( segment + 1 )%NUM_SEGMENTS ) );
					}
					const carve::math::Matrix position = carve::math::Matrix::TRANS( center - VECTOR( 0.5*text.m_width, 0.36, 0 )*text_size );
					addTextTriangles( text, position*carve::math::Matrix::SCALE( text_size, text_size, text_size ), text_points, texts );
					std::reverse( axis.m_points.begin(), axis.m_points.end() );
				}
			}
			lines.m_data.normals.resize( 3*line_points.size(), 0.f );
			addUnlitMesh( line_points, std::move( lines ), SceneItemType::LINES, styles.m_curve );
			addUnlitMesh( text_points, std::move( texts ), SceneItemType::OPEN_SURFACE, styles.m_curve );
		}

		//\param[in] style Can be null
		void addUnlitMesh( const std::vector<vec3>& points, Mesh mesh, SceneItemType type, const StyleData* style )
		{
			if( mesh.m_data.triangles.empty() )
			{
				return;
			}
			AxisAlignedBox box;
			for( const vec3& point : points )
			{
				box.extend( point );
			}
			mesh.m_data.origin = MeshOps::getRenderOrigin( box );
			for( const vec3& point : points )
			{
				for( int axis = 0; axis < 3; ++axis )
				{
					mesh.m_data.points.push_back( static_cast<float>( point.v[axis] - mesh.m_data.origin.v[axis] ) );
				}
			}
			m_meshes.push_back( std::move( mesh ) );

			const vec4 color = style ? style->m_color_diffuse : vec4( 0.f, 0.f, 0.f, 1.f );
			SceneMaterial material = createMaterial( color, color, color, -1.f, 1.f );
			material.m_point_size = 3.f;
			addUse( static_cast<uint32_t>( m_meshes.size() - 1 ), type, material, false );
		}

		void addUse( uint32_t mesh, SceneItemType type, const SceneMaterial& material, bool is_transparent )
		{
			const std::array<float, 12> key = { material.m_ambient[0], material.m_ambient[1], material.m_ambient[2], material.m_shininess, material.m_diffuse[0], material.m_diffuse[1], material.m_diffuse[2],
				material.m_diffuse[3], material.m_specular[0], material.m_specular[1], material.m_specular[2], material.m_point_size };
			const auto [it_material, is_new_material] = m_material_numbers.try_emplace( key, static_cast<uint32_t>( m_scene.m_materials.size() ) );
			if( is_new_material )
			{
				m_scene.m_materials.push_back( material );
			}

			// most objects have only a few materials
			const uint32_t material_number = it_material->second;
			size_t part = m_first_part;
			while( part < m_scene.m_parts.size() && m_scene.m_parts[part].m_material != material_number )
			{
				++part;
			}
			if( part == m_scene.m_parts.size() )
			{
				m_scene.m_parts.push_back( { m_object, material_number } );
			}

			MeshUse use;
			use.m_mesh = mesh;
			use.m_transform = static_cast<uint32_t>( m_transforms.size() - 1 );
			use.m_object = m_object;
			use.m_part = static_cast<uint32_t>( part );
			use.m_type = type;
			use.m_is_transparent = is_transparent;
			m_uses.push_back( use );
			++m_meshes[mesh].m_num_uses;
		}

		SceneData&										m_scene;
		const SceneBuilder::TextFunction&				m_text_function;
		const shared_ptr<RepresentationConverter>&		m_converter;
		uint32_t										m_object = 0;
		size_t											m_first_part = 0;		// of the current object
		std::unordered_map<const MeshSet3*, uint32_t>	m_mesh_numbers;
		std::map<std::array<float, 12>, uint32_t>		m_material_numbers;
	};

	vec3 getPoint( const Mesh& mesh, size_t vertex )
	{
		const float* const point = mesh.m_data.points.data() + 3*vertex;
		return mesh.m_data.origin + VECTOR( point[0], point[1], point[2] );
	}

	AxisAlignedBox getBox( const Mesh& mesh, const carve::math::Matrix& transform )
	{
		AxisAlignedBox box;
		for( size_t vertex = 0; vertex < mesh.getNumVertices(); ++vertex )
		{
			box.extend( transform*getPoint( mesh, vertex ) );
		}
		return box;
	}

	vec3 getCenter( const AxisAlignedBox& box )
	{
		return VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	}

	void setNormal( SceneVertex& vertex, const vec3& normal )
	{
		for( int axis = 0; axis < 3; ++axis )
		{
			vertex.m_normal[axis] = static_cast<int8_t>( std::lround( 127.0*std::clamp( normal.v[axis], -1.0, 1.0 ) ) );
		}
	}

	vec3 rotate( const carve::math::Matrix& transform, const vec3& direction )
	{
		return transform*direction - transform*VECTOR( 0, 0, 0 );
	}

	//\brief Moves the geometry to its final position
	void writeVertices( const Mesh& mesh, const MeshUse& use, const carve::math::Matrix& transform, const vec3& cell_origin, SceneVertex* vertices, AxisAlignedBox& box )
	{
		for( size_t ii = 0; ii < mesh.getNumVertices(); ++ii )
		{
			const vec3 point = transform*getPoint( mesh, ii );
			box.extend( point );
			const float* const normal = mesh.m_data.normals.data() + 3*ii;
			const vec3 normal_vector = VECTOR( normal[0], normal[1], normal[2] );
			SceneVertex& vertex = vertices[ii];
			for( int axis = 0; axis < 3; ++axis )
			{
				vertex.m_position[axis] = static_cast<float>( point.v[axis] - cell_origin.v[axis] );
			}
			setNormal( vertex, use.m_type == SceneItemType::POINTS ? normal_vector : rotate( transform, normal_vector ) );	// see SceneVertex::m_normal
			vertex.m_part = use.m_part;
		}
	}

	//\brief The geometry is moved by a SceneInstance
	void writeVertices( const Mesh& mesh, SceneVertex* vertices )
	{
		for( size_t ii = 0; ii < mesh.getNumVertices(); ++ii )
		{
			std::copy_n( mesh.m_data.points.data() + 3*ii, 3, vertices[ii].m_position );
			const float* const normal = mesh.m_data.normals.data() + 3*ii;
			setNormal( vertices[ii], VECTOR( normal[0], normal[1], normal[2] ) );
		}
	}

	SceneInstance createInstance( const Mesh& mesh, const MeshUse& use, const carve::math::Matrix& transform, const vec3& cell_origin )
	{
		const vec3 translation = transform*mesh.m_data.origin - cell_origin;
		SceneInstance instance = {};
		for( int row = 0; row < 3; ++row )
		{
			for( int column = 0; column < 3; ++column )
			{
				instance.m_matrix[4*row + column] = static_cast<float>( transform.m[column][row] );
			}
			instance.m_matrix[4*row + 3] = static_cast<float>( translation.v[row] );
		}
		instance.m_part = use.m_part;
		instance.m_cell = use.m_cell;
		return instance;
	}
}

bool SceneBuilder::createScene( const std::vector<shared_ptr<ProductShapeData> >& product_shapes, SceneData& scene )
{
	progressTextCallback( "Creating 3D scene ..." );
	scene = SceneData();
	scene.m_num_objects = static_cast<uint32_t>( product_shapes.size() );
	SceneCollector collector( scene, m_text_function, m_converter );
	for( uint32_t object = 0; object < scene.m_num_objects; ++object )
	{
		if( product_shapes[object] )
		{
			collector.addProduct( object, *product_shapes[object] );
		}
	}

	// triangulate each mesh set once
	std::vector<Mesh>& meshes = collector.m_meshes;
	std::vector<MeshUse>& uses = collector.m_uses;
	const std::vector<carve::math::Matrix>& transforms = collector.m_transforms;
	ParallelProgress progress( *this, "scenegraph", 0.0, 0.8, meshes.size() );
	std::atomic<bool> is_canceled{ false };
	parallelFor( meshes.size(), 16, [&]( size_t ii )
	{
		if( is_canceled || isCanceled() )
		{
			is_canceled = true;
			return;
		}
		Mesh& mesh = meshes[ii];
		if( mesh.m_meshset )
		{
			try
			{
				MeshOps::createRenderMesh( *mesh.m_meshset, mesh.m_data, MAX_SMOOTH_ANGLE );
			}
			catch( std::exception& e )
			{
				mesh.m_data = RenderMesh();
				messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, "SceneBuilder::createScene" );
			}
		}
		mesh.m_center = getCenter( getBox( mesh, carve::math::Matrix() ) );
		progress.add( 1 );
	} );
	if( is_canceled )
	{
		return false;
	}
	uses.erase( std::remove_if( uses.begin(), uses.end(), [&]( const MeshUse& use ) { return meshes[use.m_mesh].m_data.triangles.empty(); } ), uses.end() );

	// each cell has an instance that does not change the geometry, for meshes with their final position
	std::map<std::array<double, 3>, uint32_t> cell_numbers;
	for( MeshUse& use : uses )
	{
		const vec3 center = transforms[use.m_transform]*meshes[use.m_mesh].m_center;
		const std::array<double, 3> origin = { CELL_SIZE*std::round( center.x/CELL_SIZE ), CELL_SIZE*std::round( center.y/CELL_SIZE ), CELL_SIZE*std::round( center.z/CELL_SIZE ) };
		const auto [it_cell, is_new] = cell_numbers.try_emplace( origin, static_cast<uint32_t>( scene.m_cells.size() ) );
		use.m_cell = it_cell->second;
		if( is_new )
		{
			scene.m_cells.push_back( { VECTOR( origin[0], origin[1], origin[2] ) } );
			scene.m_instances.push_back( { { 1, 0, 0, 0,	0, 1, 0, 0,	0, 0, 1, 0 }, 0, use.m_cell } );
		}
	}

	// the items of a batch must be consecutive. The order of the objects remains the same, because objects with similar numbers are often close to each other
	const auto getSortKey = [&]( const MeshUse& use )
	{
		const bool is_instanced = meshes[use.m_mesh].isInstanced();
		return std::make_tuple( use.m_is_transparent, is_instanced, is_instanced ? use.m_mesh : use.m_cell, use.m_type );
	};
	std::stable_sort( uses.begin(), uses.end(), [&]( const MeshUse& a, const MeshUse& b ) { return getSortKey( a ) < getSortKey( b ); } );

	// position of everything in the arrays
	scene.m_items.resize( uses.size() );
	std::vector<uint32_t> first_vertices( uses.size(), UINT32_MAX );		// not set if the vertices are written already by another use of the mesh
	size_t num_vertices = 0;
	size_t num_indices = 0;
	std::vector<bool> has_vertices( meshes.size(), false );
	for( size_t ii = 0; ii < uses.size(); ++ii )
	{
		const MeshUse& use = uses[ii];
		Mesh& mesh = meshes[use.m_mesh];
		SceneItem& item = scene.m_items[ii];
		item.m_type = use.m_type;
		item.m_object = use.m_object;
		item.m_num_indices = static_cast<uint32_t>( mesh.m_data.triangles.size() );
		item.m_instance = use.m_cell;
		if( mesh.isInstanced() )
		{
			item.m_instance = static_cast<uint32_t>( scene.m_instances.size() );
			scene.m_instances.push_back( createInstance( mesh, use, transforms[use.m_transform], scene.m_cells[use.m_cell].m_origin ) );
		}
		if( !mesh.isInstanced() || !has_vertices[use.m_mesh] )
		{
			has_vertices[use.m_mesh] = true;
			first_vertices[ii] = static_cast<uint32_t>( num_vertices );
			mesh.m_first_index = static_cast<uint32_t>( num_indices );
			num_vertices += mesh.getNumVertices();
			num_indices += mesh.m_data.triangles.size();
		}
		item.m_first_index = mesh.m_first_index;
	}
	if( std::max( num_vertices, num_indices ) > UINT32_MAX )
	{
		throw std::runtime_error( "The model is too big for the 3D view" );
	}

	scene.m_vertices.resize( num_vertices );
	scene.m_indices.resize( num_indices );
	parallelFor( uses.size(), 16, [&]( size_t ii )
	{
		const MeshUse& use = uses[ii];
		const Mesh& mesh = meshes[use.m_mesh];
		const carve::math::Matrix& transform = transforms[use.m_transform];
		SceneItem& item = scene.m_items[ii];
		if( first_vertices[ii] != UINT32_MAX )
		{
			const uint32_t first_vertex = first_vertices[ii];
			std::transform( mesh.m_data.triangles.begin(), mesh.m_data.triangles.end(), scene.m_indices.begin() + item.m_first_index, [first_vertex]( uint32_t index ) { return first_vertex + index; } );
			if( mesh.isInstanced() )
			{
				writeVertices( mesh, scene.m_vertices.data() + first_vertex );
			}
			else
			{
				writeVertices( mesh, use, transform, scene.m_cells[use.m_cell].m_origin, scene.m_vertices.data() + first_vertex, item.m_box );
			}
		}
		if( mesh.isInstanced() )
		{
			item.m_box = getBox( mesh, transform );
		}
	} );

	// combine consecutive items with the same type and cell, or with the same mesh
	for( uint32_t ii = 0; ii < uses.size(); ++ii )
	{
		const SceneItem& item = scene.m_items[ii];
		if( uses[ii].m_is_transparent )
		{
			scene.m_transparent_items.push_back( ii );
			continue;
		}
		std::vector<SceneBatch>& batches = scene.m_batches;
		const bool is_same_group = ii > 0 && !uses[ii - 1].m_is_transparent && getSortKey( uses[ii - 1] ) == getSortKey( uses[ii] );
		if( is_same_group && meshes[uses[ii].m_mesh].isInstanced() )
		{
			++batches.back().m_num_instances;
		}
		else if( is_same_group && batches.back().m_num_indices < MAX_INDICES_PER_BATCH )
		{
			batches.back().m_num_indices += item.m_num_indices;
		}
		else
		{
			SceneBatch batch;
			batch.m_type = item.m_type;
			batch.m_first_index = item.m_first_index;
			batch.m_num_indices = item.m_num_indices;
			batch.m_first_instance = item.m_instance;
			batches.push_back( batch );
		}
		batches.back().m_box.extend( item.m_box );
	}
	// different types of batches need different settings of the graphics card
	std::stable_sort( scene.m_batches.begin(), scene.m_batches.end(), []( const SceneBatch& a, const SceneBatch& b ) { return a.m_type < b.m_type; } );
	progressValueCallback( 1.0, "scenegraph" );
	return true;
}
