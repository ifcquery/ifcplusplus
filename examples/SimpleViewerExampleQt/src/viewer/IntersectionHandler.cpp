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
#include <atomic>
#include <ifcpp/model/ParallelLoop.h>
#include "IntersectionHandler.h"

using carve::geom::cross;
using carve::geom::dot;

namespace
{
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

bool IntersectionHandler::intersect( const std::vector<const SceneData*>& scenes, const vec3& ray_start, const vec3& ray_direction, Intersection& result )
{
	// the ray ends behind the models
	AxisAlignedBox box;
	for( const SceneData* scene : scenes )
	{
		box.extend( scene->getBox() );
	}
	if( box.isEmpty() )
	{
		return false;
	}
	box.extend( ray_start );
	const double max_distance = 1.1*box.diagonal();
	double distance = max_distance;

	for( const SceneData* scene : scenes )
	{
		for( const SceneItem& item : scene->m_items )
		{
			const bool is_surface = item.m_type == SceneItemType::CLOSED_SURFACE || item.m_type == SceneItemType::OPEN_SURFACE;
			if( !is_surface || ( scene->getObjectState( item.m_object ) & OBJECT_HIDDEN ) || !item.m_box.overlapsLine( ray_start, ray_start + ray_direction*distance, 0.0 ) )
			{
				continue;
			}
			const SceneInstance& instance = scene->m_instances[item.m_instance];
			for( uint32_t ii = item.m_first_index; ii < item.m_first_index + item.m_num_indices; ii += 3 )
			{
				vec3 corners[3];
				for( int corner = 0; corner < 3; ++corner )
				{
					corners[corner] = scene->getPosition( instance, scene->m_indices[ii + corner] );
				}
				const double triangle_distance = intersectTriangle( ray_start, ray_direction, corners );
				if( triangle_distance >= 0.0 && triangle_distance < distance )
				{
					distance = triangle_distance;
					result.m_scene = scene;
					result.m_object = item.m_object;
					result.m_point = ray_start + ray_direction*triangle_distance;
					result.m_vertex = *std::min_element( std::begin( corners ), std::end( corners ), [&]( const vec3& a, const vec3& b )
					{
						return ( a - result.m_point ).length2() < ( b - result.m_point ).length2();
					} );
				}
			}
		}
	}
	return distance < max_distance;
}

namespace
{
	//\brief Cuts a triangle with all half spaces. Returns true if a part of it is left. All corners can have the same position
	bool isTriangleInside( const vec3( &corners )[3], const std::vector<IntersectionHandler::HalfSpace>& half_spaces )
	{
		std::vector<vec3> polygon( std::begin( corners ), std::end( corners ) );
		std::vector<vec3> result;
		for( const IntersectionHandler::HalfSpace& half_space : half_spaces )
		{
			result.clear();
			for( size_t ii = 0; ii < polygon.size(); ++ii )
			{
				const vec3& point = polygon[ii];
				const vec3& next_point = polygon[( ii + 1 )%polygon.size()];
				const double distance = dot( half_space.m_normal, point ) - half_space.m_distance;
				const double next_distance = dot( half_space.m_normal, next_point ) - half_space.m_distance;
				if( distance >= 0.0 )
				{
					result.push_back( point );
				}
				if( ( distance >= 0.0 ) != ( next_distance >= 0.0 ) )
				{
					result.push_back( point + ( next_point - point )*( distance/( distance - next_distance ) ) );
				}
			}
			polygon.swap( result );
			if( polygon.empty() )
			{
				return false;
			}
		}
		return true;
	}
}

std::vector<uint32_t> IntersectionHandler::findObjects( const SceneData& scene, const std::vector<HalfSpace>& half_spaces, bool show_lines )
{
	std::vector<std::atomic<bool> > is_found( scene.m_num_objects );
	parallelFor( scene.m_items.size(), 64, [&]( size_t index )
	{
		const SceneItem& item = scene.m_items[index];
		const bool is_switched_off = item.m_type == SceneItemType::LINES && !show_lines;
		if( item.m_object >= scene.m_num_objects || is_switched_off || is_found[item.m_object] || ( scene.getObjectState( item.m_object ) & OBJECT_HIDDEN ) )
		{
			return;
		}

		// most boxes are completely inside or outside
		bool is_box_inside = true;
		for( const HalfSpace& half_space : half_spaces )
		{
			double min_value = 0.0;
			double max_value = 0.0;
			for( int axis = 0; axis < 3; ++axis )
			{
				const double value1 = half_space.m_normal.v[axis]*item.m_box.min[axis];
				const double value2 = half_space.m_normal.v[axis]*item.m_box.max[axis];
				min_value += std::min( value1, value2 );
				max_value += std::max( value1, value2 );
			}
			if( max_value < half_space.m_distance )
			{
				return;
			}
			is_box_inside = is_box_inside && min_value >= half_space.m_distance;
		}

		const SceneInstance& instance = scene.m_instances[item.m_instance];
		const uint32_t num_corners = item.m_type == SceneItemType::POINTS ? 1 : item.m_type == SceneItemType::LINES ? 2 : 3;
		for( uint32_t ii = item.m_first_index; !is_box_inside && ii + num_corners <= item.m_first_index + item.m_num_indices; ii += num_corners )
		{
			vec3 corners[3];
			for( uint32_t corner = 0; corner < 3; ++corner )
			{
				corners[corner] = scene.getPosition( instance, scene.m_indices[ii + std::min( corner, num_corners - 1 )] );
			}
			is_box_inside = isTriangleInside( corners, half_spaces );
		}
		if( is_box_inside )
		{
			is_found[item.m_object] = true;
		}
	} );

	std::vector<uint32_t> result;
	for( uint32_t object = 0; object < scene.m_num_objects; ++object )
	{
		if( is_found[object] )
		{
			result.push_back( object );
		}
	}
	return result;
}
