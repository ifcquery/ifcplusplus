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

#include <vector>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

/// \brief TriangleOptimizer: flips the common edges of adjacent triangles, so that the points of each triangle are close to each other (Delaunay condition).
/// The triangles can be in a plane, or on a curved surface. Edges that belong to only one triangle are not changed.
class IFCQUERY_EXPORT TriangleOptimizer
{
public:
	/// \param triangles: three indices into points for each triangle. All lists are referenced by this object
	TriangleOptimizer(const std::vector<vec3>& points, std::vector<int>& triangles);

	/// \param scaledPoints: the same points in another scale, that defines which points are close to each other
	TriangleOptimizer(const std::vector<vec3>& points, std::vector<int>& triangles, const std::vector<vec3>& scaledPoints);

	/// Flips edges until no triangle can be improved
	void flipEdges();

	/// Connects a point with the corners of the triangle around it, and flips the edges next to it. All points need to be in the xy plane.
	/// Returns false if the point is not inside of a triangle
	bool insertPoint(int point);

private:
	static int getNext(int edge) { return edge % 3 == 2 ? edge - 2 : edge + 1; }
	static int getPrevious(int edge) { return edge % 3 == 0 ? edge + 2 : edge - 1; }
	void connect(int edge, int other);
	bool isFlipNecessary(int edge) const;
	void flip(int edge);
	double getMinArea(int triangle, const vec3& point, int& edge) const;
	int findTriangle(const vec3& point) const;

	// Edge n goes from point m_triangles[n] to the next point of the same triangle
	const std::vector<vec3>& m_points;
	const std::vector<vec3>& m_scaledPoints;
	std::vector<int>& m_triangles;
	std::vector<int> m_opposite;	// the same edge in the adjacent triangle, or -1
	std::vector<int> m_stack;		// edges that need to be checked
	int m_lastTriangle = 0;			// the next point is usually close to the last one
};
