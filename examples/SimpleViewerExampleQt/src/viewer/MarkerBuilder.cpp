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
#include "MarkerBuilder.h"

using carve::geom::VECTOR;

namespace
{
	constexpr double PI = 3.14159265358979323846;

	//\brief Point with cylindrical coordinates
	vec3 getPoint( int axis, double height, double radius, double angle )
	{
		vec3 point;
		point.v[axis] = height;
		point.v[( axis + 1 )%3] = radius*std::cos( angle );
		point.v[( axis + 2 )%3] = radius*std::sin( angle );
		return point;
	}
}

MarkerBuilder::MarkerBuilder( SceneData& scene, uint32_t num_markers ) : m_scene( scene )
{
	setAxes( VECTOR( 1, 0, 0 ), VECTOR( 0, 1, 0 ), VECTOR( 0, 0, 1 ) );
	m_scene.m_num_objects = num_markers;
	m_scene.m_cells.resize( num_markers );
	for( uint32_t marker = 0; marker < num_markers; ++marker )
	{
		m_scene.m_instances.push_back( { { 1, 0, 0, 0,	0, 1, 0, 0,	0, 0, 1, 0 }, 0, marker } );
	}
}

void MarkerBuilder::setColor( uint32_t marker, const Color& color, float point_size )
{
	m_marker = marker;
	m_scene.m_parts.push_back( { marker, static_cast<uint32_t>( m_scene.m_materials.size() ) } );
	m_scene.m_materials.push_back( { {}, -1.f, { color.m_red, color.m_green, color.m_blue, color.m_alpha }, {}, point_size } );
}

void MarkerBuilder::setMaterial( uint32_t marker, const Color& color, const Color& specular, float shininess )
{
	setColor( marker, color );
	SceneMaterial& material = m_scene.m_materials.back();
	std::copy_n( material.m_diffuse, 3, material.m_ambient );
	material.m_shininess = shininess;
	material.m_specular[0] = specular.m_red;
	material.m_specular[1] = specular.m_green;
	material.m_specular[2] = specular.m_blue;
}

void MarkerBuilder::setAxes( const vec3& x_axis, const vec3& y_axis, const vec3& z_axis )
{
	m_axes[0] = x_axis;
	m_axes[1] = y_axis;
	m_axes[2] = z_axis;
}

void MarkerBuilder::addLines( const std::vector<vec3>& points, bool is_dashed )
{
	std::vector<uint32_t> indices;
	for( const vec3& point : points )
	{
		indices.push_back( addPlainVertex( m_axes[0]*point.x + m_axes[1]*point.y + m_axes[2]*point.z, is_dashed ? VECTOR( 1, 1, 1 ) : vec3() ) );
	}
	addBatch( SceneItemType::LINES, indices );
}

void MarkerBuilder::addPoint( const vec3& point )
{
	const uint32_t first_vertex = addPlainVertex( point, VECTOR( -1, -1, 0 ) );
	addPlainVertex( point, VECTOR( 1, -1, 0 ) );
	addPlainVertex( point, VECTOR( 1, 1, 0 ) );
	addPlainVertex( point, VECTOR( -1, 1, 0 ) );
	addBatch( SceneItemType::POINTS, { first_vertex, first_vertex + 1, first_vertex + 2, first_vertex, first_vertex + 2, first_vertex + 3 } );
}

void MarkerBuilder::addCylinder( int axis, double start, double start_radius, double end, double end_radius )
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

void MarkerBuilder::addRing( double ring_radius, double tube_radius )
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

uint32_t MarkerBuilder::addVertex( const vec3& point, const vec3& normal )
{
	return addPlainVertex( m_axes[0]*point.x + m_axes[1]*point.y + m_axes[2]*point.z, m_axes[0]*normal.x + m_axes[1]*normal.y + m_axes[2]*normal.z );
}

uint32_t MarkerBuilder::addPlainVertex( const vec3& point, const vec3& values )
{
	SceneVertex vertex = {};
	for( int ii = 0; ii < 3; ++ii )
	{
		vertex.m_position[ii] = static_cast<float>( point.v[ii] );
		vertex.m_normal[ii] = static_cast<int8_t>( std::lround( 127.0*values.v[ii] ) );
	}
	vertex.m_part = static_cast<uint32_t>( m_scene.m_parts.size() - 1 );
	m_scene.m_vertices.push_back( vertex );
	return static_cast<uint32_t>( m_scene.m_vertices.size() - 1 );
}

void MarkerBuilder::addBatch( SceneItemType type, const std::vector<uint32_t>& indices )
{
	SceneBatch batch;
	batch.m_type = type;
	batch.m_first_index = static_cast<uint32_t>( m_scene.m_indices.size() );
	batch.m_num_indices = static_cast<uint32_t>( indices.size() );
	batch.m_first_instance = m_marker;
	m_scene.m_batches.push_back( batch );
	m_scene.m_indices.insert( m_scene.m_indices.end(), indices.begin(), indices.end() );
}
