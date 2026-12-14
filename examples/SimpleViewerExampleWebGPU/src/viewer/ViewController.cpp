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
#include <cmath>
#include "ViewController.h"

using carve::geom::VECTOR;

namespace
{
	constexpr double PI = 3.14159265358979323846;

	enum Marker : uint32_t { COORDINATE_AXES, ROTATE_CENTER, SNAP_POINT, NUM_MARKERS };

	struct Color
	{
		float m_red;
		float m_green;
		float m_blue;
		float m_alpha;
	};

	//\brief Adds simple shapes to a scene. Each marker has its own cell, so it can be moved and scaled
	class MarkerBuilder
	{
	public:
		explicit MarkerBuilder( SceneData& scene ) : m_scene( scene )
		{
			m_scene.m_num_objects = NUM_MARKERS;
			m_scene.m_cells.resize( NUM_MARKERS );
			for( uint32_t marker = 0; marker < NUM_MARKERS; ++marker )
			{
				m_scene.m_instances.push_back( { { 1, 0, 0, 0,	0, 1, 0, 0,	0, 0, 1, 0 }, 0, marker } );
			}
		}

		//\brief The following shapes belong to this marker and have this color. It is not changed by lights
		void setColor( Marker marker, const Color& color, float point_size = 0.f )
		{
			m_marker = marker;
			m_scene.m_parts.push_back( { marker, static_cast<uint32_t>( m_scene.m_materials.size() ) } );
			m_scene.m_materials.push_back( { {}, -1.f, { color.m_red, color.m_green, color.m_blue, color.m_alpha }, {}, point_size } );
		}

		//\brief Same as setColor, for surfaces with lights
		void setMaterial( Marker marker, const Color& color, const Color& specular, float shininess )
		{
			setColor( marker, color );
			SceneMaterial& material = m_scene.m_materials.back();
			std::copy_n( material.m_diffuse, 3, material.m_ambient );
			material.m_shininess = shininess;
			material.m_specular[0] = specular.m_red;
			material.m_specular[1] = specular.m_green;
			material.m_specular[2] = specular.m_blue;
		}

		void addLine( const vec3& start, const vec3& end, bool is_dashed )
		{
			const vec3 dashed = VECTOR( is_dashed ? 1 : 0, 0, 0 );
			const uint32_t first_vertex = addVertex( start, dashed );
			addVertex( end, dashed );
			addBatch( SceneItemType::LINES, { first_vertex, first_vertex + 1 } );
		}

		void addPoint()
		{
			const uint32_t first_vertex = addVertex( vec3(), VECTOR( -1, -1, 0 ) );
			addVertex( vec3(), VECTOR( 1, -1, 0 ) );
			addVertex( vec3(), VECTOR( 1, 1, 0 ) );
			addVertex( vec3(), VECTOR( -1, 1, 0 ) );
			addBatch( SceneItemType::POINTS, { first_vertex, first_vertex + 1, first_vertex + 2, first_vertex, first_vertex + 2, first_vertex + 3 } );
		}

		//\brief Cylinder or cone. Its center line is one of the coordinate axes
		void addCylinder( int axis, double start, double start_radius, double end, double end_radius )
		{
			const double normal_axial = ( start_radius - end_radius )/std::hypot( start_radius - end_radius, end - start );
			const double normal_radial = std::sqrt( 1.0 - normal_axial*normal_axial );
			const uint32_t num_segments = 24;
			const uint32_t start_center = addVertex( getPoint( axis, start, 0.0, 0.0 ), getPoint( axis, -1.0, 0.0, 0.0 ) );
			const uint32_t end_center = addVertex( getPoint( axis, end, 0.0, 0.0 ), getPoint( axis, 1.0, 0.0, 0.0 ) );
			const uint32_t first_vertex = end_center + 1;
			std::vector<uint32_t> indices;
			for( uint32_t segment = 0; segment < num_segments; ++segment )
			{
				const double angle = 2.0*PI*segment/num_segments;
				const vec3 start_point = getPoint( axis, start, start_radius, angle );
				const vec3 end_point = getPoint( axis, end, end_radius, angle );
				const vec3 normal = getPoint( axis, normal_axial, normal_radial, angle );
				addVertex( start_point, normal );
				addVertex( end_point, normal );
				addVertex( start_point, getPoint( axis, -1.0, 0.0, 0.0 ) );
				addVertex( end_point, getPoint( axis, 1.0, 0.0, 0.0 ) );

				const uint32_t current = first_vertex + 4*segment;
				const uint32_t next = first_vertex + 4*( ( segment + 1 )%num_segments );
				indices.insert( indices.end(), { current, next, next + 1, current, next + 1, current + 1, start_center, next + 2, current + 2, end_center, current + 3, next + 3 } );
			}
			addBatch( SceneItemType::CLOSED_SURFACE, indices );
		}

		//\brief Ring around the z axis
		void addRing( double ring_radius, double tube_radius )
		{
			const uint32_t num_segments = 40;
			const uint32_t num_tube_segments = 8;
			const uint32_t first_vertex = static_cast<uint32_t>( m_scene.m_vertices.size() );
			std::vector<uint32_t> indices;
			for( uint32_t segment = 0; segment < num_segments; ++segment )
			{
				for( uint32_t tube_segment = 0; tube_segment < num_tube_segments; ++tube_segment )
				{
					const double tube_angle = 2.0*PI*tube_segment/num_tube_segments;
					addVertex( getPoint( 2, tube_radius*std::sin( tube_angle ), ring_radius + tube_radius*std::cos( tube_angle ), 2.0*PI*segment/num_segments ), vec3() );

					const uint32_t current = first_vertex + num_tube_segments*segment;
					const uint32_t next = first_vertex + num_tube_segments*( ( segment + 1 )%num_segments );
					const uint32_t next_tube = ( tube_segment + 1 )%num_tube_segments;
					indices.insert( indices.end(), { current + tube_segment, next + tube_segment, next + next_tube, current + tube_segment, next + next_tube, current + next_tube } );
				}
			}
			addBatch( SceneItemType::OPEN_SURFACE, indices );
		}

	private:
		//\brief Point with cylindrical coordinates
		static vec3 getPoint( int axis, double height, double radius, double angle )
		{
			vec3 point;
			point.v[axis] = height;
			point.v[( axis + 1 )%3] = radius*std::cos( angle );
			point.v[( axis + 2 )%3] = radius*std::sin( angle );
			return point;
		}

		uint32_t addVertex( const vec3& point, const vec3& normal )
		{
			SceneVertex vertex = {};
			for( int ii = 0; ii < 3; ++ii )
			{
				vertex.m_position[ii] = static_cast<float>( point.v[ii] );
				vertex.m_normal[ii] = static_cast<int8_t>( std::lround( 127.0*normal.v[ii] ) );
			}
			vertex.m_part = static_cast<uint32_t>( m_scene.m_parts.size() - 1 );
			m_scene.m_vertices.push_back( vertex );
			return static_cast<uint32_t>( m_scene.m_vertices.size() - 1 );
		}

		void addBatch( SceneItemType type, const std::vector<uint32_t>& indices )
		{
			SceneBatch batch;
			batch.m_type = type;
			batch.m_first_index = static_cast<uint32_t>( m_scene.m_indices.size() );
			batch.m_num_indices = static_cast<uint32_t>( indices.size() );
			batch.m_first_instance = m_marker;
			m_scene.m_batches.push_back( batch );
			m_scene.m_indices.insert( m_scene.m_indices.end(), indices.begin(), indices.end() );
		}

		SceneData&	m_scene;
		uint32_t	m_marker = 0;
	};

	SceneData createMarkers()
	{
		SceneData markers;
		MarkerBuilder builder( markers );

		// The axes are 500 m long, the negative side is dashed. The arrows are 1 m long, the number of cones is 1 for the x axis, 2 for y and 3 for z
		const Color line_colors[3] = { { 1.f, 0.f, 0.f, 0.5f }, { 0.f, 0.8f, 0.f, 0.5f }, { 0.f, 0.f, 1.f, 0.5f } };
		const Color arrow_colors[3] = { { 0.7f, 0.f, 0.f, 0.7f }, { 0.f, 0.7f, 0.f, 0.7f }, { 0.f, 0.f, 0.8f, 0.7f } };
		const Color specular_colors[3] = { { 1.f, 0.4f, 0.4f, 1.f }, { 0.4f, 1.f, 0.4f, 1.f }, { 0.4f, 0.4f, 1.f, 1.f } };
		for( int axis = 0; axis < 3; ++axis )
		{
			vec3 end;
			end.v[axis] = 500.0;
			builder.setColor( COORDINATE_AXES, line_colors[axis] );
			builder.addLine( vec3(), end, false );
			builder.addLine( vec3(), -end, true );

			builder.setMaterial( COORDINATE_AXES, arrow_colors[axis], specular_colors[axis], 30.f );
			builder.addCylinder( axis, 0.0, 0.012, 1.0, 0.012 );
			for( int cone = 0; cone <= axis; ++cone )
			{
				builder.addCylinder( axis, 0.95 + 0.2*cone, 0.06, 1.15 + 0.2*cone, 0.0 );
			}
		}

		builder.setColor( ROTATE_CENTER, { 249.f/255.f, 129.f/255.f, 12.f/255.f, 1.f } );
		builder.addRing( 0.2, 0.01 );
		builder.addLine( VECTOR( 0, 0, -1 ), VECTOR( 0, 0, 1 ), true );

		builder.setColor( SNAP_POINT, { 0.99f, 0.75f, 0.1f, 1.f }, -8.f );		// in front of everything else
		builder.addPoint();
		return markers;
	}
}

ViewController::ViewController() : m_markers( createMarkers() ), m_marker_states( NUM_MARKERS, 0 )
{
	hideRotateCenter();
	hideSnapPoint();
}

void ViewController::setScene( const SceneData* scene )
{
	m_scene = scene;
	const size_t num_objects = scene ? scene->m_num_objects : 0;
	m_object_states.assign( num_objects, 0 );
	m_num_hidden.assign( num_objects, 0 );
	m_num_highlighted.assign( num_objects, 0 );
	hideRotateCenter();
	hideSnapPoint();

	// the axes would only be confusing if the model is far away from the origin
	const AxisAlignedBox box = getVisibleBox();
	const vec3 center = VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	setMarkerVisible( COORDINATE_AXES, box.isEmpty() || center.length() < std::max( 1000.0, box.diagonal() ) );
	emit signalSceneReplaced();
	emit signalSceneChanged();
}

void ViewController::setCullFrontFaces( bool cull )
{
	m_settings.m_cull_front_faces = cull;
	emit signalSceneChanged();
}

void ViewController::setCullBackFaces( bool cull )
{
	m_settings.m_cull_back_faces = cull;
	emit signalSceneChanged();
}

void ViewController::setSunLightOn( bool light_on )
{
	m_settings.m_sun_light_on = light_on;
	emit signalSceneChanged();
}

void ViewController::setShowCurveRepresentation( bool show )
{
	m_settings.m_show_curves = show;
	emit signalSceneChanged();
}

void ViewController::setHighlighted( const ObjectRange& objects, bool highlighted )
{
	for( uint32_t object = objects.m_begin; object < objects.m_end; ++object )
	{
		m_num_highlighted[object] += highlighted ? 1 : -1;
	}
	updateObjectStates( objects );
}

void ViewController::setVisible( const ObjectRange& objects, bool visible )
{
	for( uint32_t object = objects.m_begin; object < objects.m_end; ++object )
	{
		m_num_hidden[object] += visible ? -1 : 1;
	}
	updateObjectStates( objects );
}

void ViewController::updateObjectStates( const ObjectRange& objects )
{
	for( uint32_t object = objects.m_begin; object < objects.m_end; ++object )
	{
		m_object_states[object] = ( m_num_hidden[object] > 0 ? Renderer::OBJECT_HIDDEN : 0u ) | ( m_num_highlighted[object] > 0 ? Renderer::OBJECT_SELECTED : 0u );
	}
	emit signalSceneChanged();
}

AxisAlignedBox ViewController::getVisibleBox( const ObjectRange& objects ) const
{
	AxisAlignedBox box;
	if( m_scene )
	{
		for( const SceneItem& item : m_scene->m_items )
		{
			if( item.m_object >= objects.m_begin && item.m_object < objects.m_end && isVisible( item.m_object ) && ( m_settings.m_show_curves || item.m_type != SceneItemType::LINES ) )
			{
				box.extend( item.m_box );
			}
		}
	}
	return box;
}

AxisAlignedBox ViewController::getVisibleBox() const
{
	return getVisibleBox( { 0, static_cast<uint32_t>( m_num_hidden.size() ) } );
}

void ViewController::setMarkerVisible( uint32_t marker, bool visible )
{
	const uint32_t state = visible ? 0u : Renderer::OBJECT_HIDDEN;
	if( m_marker_states[marker] != state )
	{
		m_marker_states[marker] = state;
		emit signalSceneChanged();
	}
}

void ViewController::showRotateCenter( const vec3& point, double size )
{
	m_markers.m_cells[ROTATE_CENTER] = { point, size };
	setMarkerVisible( ROTATE_CENTER, true );
}

void ViewController::hideRotateCenter()
{
	setMarkerVisible( ROTATE_CENTER, false );
}

void ViewController::showSnapPoint( const vec3& point )
{
	m_markers.m_cells[SNAP_POINT].m_origin = point;
	setMarkerVisible( SNAP_POINT, true );
	emit signalSceneChanged();
}

void ViewController::hideSnapPoint()
{
	setMarkerVisible( SNAP_POINT, false );
}
