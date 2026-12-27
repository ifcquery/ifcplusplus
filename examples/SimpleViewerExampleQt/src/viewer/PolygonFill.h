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

#pragma once

#include <vector>
#include <ifcpp/geometry/IncludeCarveHeaders.h>

//\brief One side of a polygon
struct FillEdge
{
	vec2	m_start;
	vec2	m_end;
};

enum class FillRule { NON_ZERO, EVEN_ODD };		// NON_ZERO: the direction of the edges is important, so overlapping polygons are filled once

/*\brief Divides the area inside of polygons into triangles. The polygons can have holes, and their edges can have any order
  \param[out] triangles Three points for each triangle, counterclockwise. They are added to the existing ones
*/
void fillPolygons( const std::vector<FillEdge>& edges, FillRule rule, std::vector<vec2>& triangles );
