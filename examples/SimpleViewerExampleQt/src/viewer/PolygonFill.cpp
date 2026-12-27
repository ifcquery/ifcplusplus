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
#include <cstdint>
#include <map>
#include "PolygonFill.h"

namespace
{
	struct Edge
	{
		vec2	m_lower;
		vec2	m_upper;
		int		m_winding;		// direction of the edge in the polygon

		double getX( double y ) const { return m_lower.x + ( m_upper.x - m_lower.x )*( y - m_lower.y )/( m_upper.y - m_lower.y ); }
	};
}

//\brief The area is divided into trapezoids with horizontal lines through all points
void fillPolygons( const std::vector<FillEdge>& polygon_edges, FillRule rule, std::vector<vec2>& triangles )
{
	std::vector<Edge> edges;
	std::vector<double> heights;
	for( const FillEdge& edge : polygon_edges )
	{
		if( edge.m_start.y != edge.m_end.y )
		{
			edges.push_back( edge.m_start.y < edge.m_end.y ? Edge{ edge.m_start, edge.m_end, 1 } : Edge{ edge.m_end, edge.m_start, -1 } );
			heights.insert( heights.end(), { edge.m_start.y, edge.m_end.y } );
		}
	}
	std::sort( edges.begin(), edges.end(), []( const Edge& a, const Edge& b ) { return a.m_lower.y < b.m_lower.y; } );
	std::sort( heights.begin(), heights.end() );
	heights.erase( std::unique( heights.begin(), heights.end() ), heights.end() );

	const auto add_trapezoid = [&]( const std::pair<uint32_t, uint32_t>& sides, double bottom, double top )
	{
		const Edge& left = edges[sides.first];
		const Edge& right = edges[sides.second];
		const auto get_point = []( const Edge& edge, double y ) { return carve::geom::VECTOR( edge.getX( y ), y ); };
		triangles.insert( triangles.end(), { get_point( left, bottom ), get_point( right, bottom ), get_point( right, top ), get_point( left, bottom ), get_point( right, top ), get_point( left, top ) } );
	};

	// the same trapezoid continues as long as it has the same edges
	std::map<std::pair<uint32_t, uint32_t>, double> open_trapezoids;		// left and right edge, lower end
	std::vector<std::pair<double, uint32_t> > active_edges;					// x coordinate in the middle between the two heights, index
	size_t next_edge = 0;
	for( size_t ii = 1; ii < heights.size(); ++ii )
	{
		const double bottom = heights[ii - 1];
		const double middle = 0.5*( bottom + heights[ii] );
		active_edges.erase( std::remove_if( active_edges.begin(), active_edges.end(), [&]( const auto& active ) { return edges[active.second].m_upper.y <= bottom; } ), active_edges.end() );
		for( ; next_edge < edges.size() && edges[next_edge].m_lower.y <= bottom; ++next_edge )
		{
			active_edges.push_back( { 0.0, static_cast<uint32_t>( next_edge ) } );
		}
		for( auto& [x, edge] : active_edges )
		{
			x = edges[edge].getX( middle );
		}
		std::sort( active_edges.begin(), active_edges.end() );

		std::map<std::pair<uint32_t, uint32_t>, double> trapezoids;
		int winding = 0;
		uint32_t left = 0;
		for( const auto& [x, edge] : active_edges )
		{
			const bool was_inside = winding != 0;
			winding = rule == FillRule::NON_ZERO ? winding + edges[edge].m_winding : 1 - winding;
			if( !was_inside )
			{
				left = edge;
			}
			else if( winding == 0 )
			{
				const auto it_open = open_trapezoids.find( { left, edge } );
				trapezoids[{ left, edge }] = it_open != open_trapezoids.end() ? it_open->second : bottom;
			}
		}
		for( const auto& [sides, start] : open_trapezoids )
		{
			if( trapezoids.find( sides ) == trapezoids.end() )
			{
				add_trapezoid( sides, start, bottom );
			}
		}
		open_trapezoids.swap( trapezoids );
	}
	for( const auto& [sides, start] : open_trapezoids )
	{
		add_trapezoid( sides, start, heights.back() );
	}
}
