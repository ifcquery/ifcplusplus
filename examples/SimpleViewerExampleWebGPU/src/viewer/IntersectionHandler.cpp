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
#include "IntersectionHandler.h"

using carve::geom::cross;
using carve::geom::dot;

namespace
{
	//\brief Position of a vertex in the model
	vec3 getPosition( const SceneData& scene, const SceneInstance& instance, uint32_t index )
	{
		const float( &position )[3] = scene.m_vertices[index].m_position;
		const SceneCell& cell = scene.m_cells[instance.m_cell];
		vec3 result = cell.m_origin;
		for( int row = 0; row < 3; ++row )
		{
			const float* const matrix = instance.m_matrix + 4*row;
			result.v[row] += matrix[0]*static_cast<double>( position[0] ) + matrix[1]*static_cast<double>( position[1] ) + matrix[2]*static_cast<double>( position[2] ) + matrix[3];
		}
		return result;
	}

	//\brief Intersects a ray with both sides of a triangle. Returns the distance to the start of the ray, or a negative value
	double intersectTriangle( const vec3& start, const vec3& direction, const vec3( &corners )[3] )
	{
		// algorithm of Moeller and Trumbore
		const vec3 edge1 = corners[1] - corners[0];
		const vec3 edge2 = corners[2] - corners[0];
		const vec3 normal = cross( direction, edge2 );
		const double determinant = dot( edge1, normal );
		if( determinant == 0.0 )
		{
			return -1.0;
		}
		const vec3 to_start = start - corners[0];
		const double u = dot( to_start, normal )/determinant;
		const vec3 q = cross( to_start, edge1 );
		const double v = dot( direction, q )/determinant;
		return u >= 0.0 && v >= 0.0 && u + v <= 1.0 ? dot( edge2, q )/determinant : -1.0;
	}
}

bool IntersectionHandler::intersect( const SceneData& scene, const std::function<bool( uint32_t )>& is_visible, const vec3& ray_start, const vec3& ray_direction, Intersection& result )
{
	// the ray ends behind the model
	AxisAlignedBox box;
	for( const SceneItem& item : scene.m_items )
	{
		box.extend( item.m_box );
	}
	if( box.isEmpty() )
	{
		return false;
	}
	box.extend( ray_start );
	const double max_distance = 1.1*box.diagonal();
	double distance = max_distance;

	for( const SceneItem& item : scene.m_items )
	{
		const bool is_surface = item.m_type == SceneItemType::CLOSED_SURFACE || item.m_type == SceneItemType::OPEN_SURFACE;
		if( !is_surface || !item.m_box.overlapsLine( ray_start, ray_start + ray_direction*distance, 0.0 ) || !is_visible( item.m_object ) )
		{
			continue;
		}
		const SceneInstance& instance = scene.m_instances[item.m_instance];
		for( uint32_t ii = item.m_first_index; ii < item.m_first_index + item.m_num_indices; ii += 3 )
		{
			vec3 corners[3];
			for( int corner = 0; corner < 3; ++corner )
			{
				corners[corner] = getPosition( scene, instance, scene.m_indices[ii + corner] );
			}
			const double triangle_distance = intersectTriangle( ray_start, ray_direction, corners );
			if( triangle_distance >= 0.0 && triangle_distance < distance )
			{
				distance = triangle_distance;
				result.m_point = ray_start + ray_direction*distance;
				result.m_object = item.m_object;
				result.m_vertex = *std::min_element( std::begin( corners ), std::end( corners ), [&]( const vec3& a, const vec3& b )
				{
					return ( a - result.m_point ).length2() < ( b - result.m_point ).length2();
				} );
			}
		}
	}
	return distance < max_distance;
}
