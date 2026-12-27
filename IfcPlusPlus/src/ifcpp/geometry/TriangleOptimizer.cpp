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

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "TriangleOptimizer.h"

namespace
{
	constexpr double MAX_ROUNDING_ERROR = 1e-14;	// of the area between a point and an edge, relative to the square of the length of the edge
}

TriangleOptimizer::TriangleOptimizer(const std::vector<vec3>& points, std::vector<int>& triangles) : TriangleOptimizer(points, triangles, points)
{
}

TriangleOptimizer::TriangleOptimizer(const std::vector<vec3>& points, std::vector<int>& triangles, const std::vector<vec3>& scaledPoints) : m_points(points), m_scaledPoints(scaledPoints), m_triangles(triangles)
{
	// find the edges that are used by two triangles
	const int numEdges = int(m_triangles.size());
	std::vector<std::pair<uint64_t, int> > edgeKeys;
	edgeKeys.reserve(numEdges);
	for (int edge = 0; edge < numEdges; ++edge)
	{
		const uint64_t begin = m_triangles[edge];
		const uint64_t end = m_triangles[getNext(edge)];
		edgeKeys.emplace_back(begin < end ? (begin << 32) + end : (end << 32) + begin, edge);
	}
	std::sort(edgeKeys.begin(), edgeKeys.end());
	m_opposite.assign(numEdges, -1);
	for (int ii = 0; ii + 1 < numEdges; ++ii)
	{
		const int edge = edgeKeys[ii].second;
		const int other = edgeKeys[ii + 1].second;
		if (edgeKeys[ii].first == edgeKeys[ii + 1].first && m_triangles[edge] != m_triangles[other])
		{
			connect(edge, other);
			m_stack.push_back(edge);
			++ii;
		}
	}
}

void TriangleOptimizer::connect(int edge, int other)
{
	m_opposite[edge] = other;
	if (other >= 0)
	{
		m_opposite[other] = edge;
	}
}

/// \brief isFlipNecessary: checks if the sum of the angles opposite to the edge is greater than 180 degrees, and if the direction of the triangles is still right after the flip
bool TriangleOptimizer::isFlipNecessary(int edge) const
{
	const int other = m_opposite[edge];
	if (other < 0)
	{
		return false;
	}
	const int indexA = m_triangles[edge];
	const int indexB = m_triangles[other];
	const int indexC = m_triangles[getPrevious(edge)];
	const int indexD = m_triangles[getPrevious(other)];
	const vec3 scaledCA = m_scaledPoints[indexA] - m_scaledPoints[indexC];
	const vec3 scaledCB = m_scaledPoints[indexB] - m_scaledPoints[indexC];
	const vec3 scaledDA = m_scaledPoints[indexA] - m_scaledPoints[indexD];
	const vec3 scaledDB = m_scaledPoints[indexB] - m_scaledPoints[indexD];
	const double cosC = dot(scaledCA, scaledCB);
	const double cosD = dot(scaledDA, scaledDB);
	const double sinC = cross(scaledCA, scaledCB).length();
	const double sinD = cross(scaledDA, scaledDB).length();
	const bool isAngleTooLarge = sinC * cosD + cosC * sinD < -1.0e-9 * (std::abs(cosC) + sinC) * (std::abs(cosD) + sinD);	// false for numbers that are not finite
	if (!isAngleTooLarge)
	{
		return false;
	}
	const vec3 da = m_points[indexA] - m_points[indexD];
	const vec3 db = m_points[indexB] - m_points[indexD];
	const vec3 dc = m_points[indexC] - m_points[indexD];
	const vec3 normalA = cross(da, dc) * -1.0;
	const vec3 normalB = cross(dc, db) * -1.0;
	const vec3 oldNormal = cross(m_points[indexA] - m_points[indexC], m_points[indexB] - m_points[indexC]) + cross(db, da);
	return dot(normalA, normalB) > 0 && dot(normalA, oldNormal) > 0 && dot(normalB, oldNormal) > 0;
}

/// \brief flip: replaces the triangles a-b-c and b-a-d on both sides of the edge a-b by c-a-d and d-b-c
void TriangleOptimizer::flip(int edge)
{
	const int other = m_opposite[edge];
	const int indexA = m_triangles[edge];
	const int indexB = m_triangles[other];
	const int indexC = m_triangles[getPrevious(edge)];
	const int indexD = m_triangles[getPrevious(other)];
	const int outerBC = m_opposite[getNext(edge)];
	const int outerCA = m_opposite[getPrevious(edge)];
	const int outerAD = m_opposite[getNext(other)];
	const int outerDB = m_opposite[getPrevious(other)];
	const int first = edge - edge % 3;
	const int second = other - other % 3;
	m_triangles[first] = indexC;
	m_triangles[first + 1] = indexA;
	m_triangles[first + 2] = indexD;
	m_triangles[second] = indexD;
	m_triangles[second + 1] = indexB;
	m_triangles[second + 2] = indexC;
	connect(first, outerCA);
	connect(first + 1, outerAD);
	connect(first + 2, second + 2);
	connect(second, outerDB);
	connect(second + 1, outerBC);
	m_stack.insert(m_stack.end(), { first, first + 1, second, second + 1 });
}

void TriangleOptimizer::flipEdges()
{
	const size_t numTriangles = m_triangles.size() / 3;
	for (size_t numFlips = numTriangles * numTriangles; numFlips > 0 && !m_stack.empty();)
	{
		const int edge = m_stack.back();
		m_stack.pop_back();
		if (isFlipNecessary(edge))
		{
			flip(edge);
			--numFlips;
		}
	}
	m_stack.clear();
}

/// \brief getMinArea: computes the areas between the point and the three edges. An area is negative if the point is on the outer side of the edge
double TriangleOptimizer::getMinArea(int triangle, const vec3& point, int& minEdge) const
{
	double minArea = std::numeric_limits<double>::max();
	for (int edge = 3 * triangle; edge < 3 * triangle + 3; ++edge)
	{
		const vec3& begin = m_points[m_triangles[edge]];
		const vec3& end = m_points[m_triangles[getNext(edge)]];
		const double area = (end.x - begin.x) * (point.y - begin.y) - (end.y - begin.y) * (point.x - begin.x);
		if (area < minArea)
		{
			minArea = area;
			minEdge = edge;
		}
	}
	return minArea;
}

int TriangleOptimizer::findTriangle(const vec3& point) const
{
	// walk from the last triangle towards the point
	const int numTriangles = int(m_triangles.size()) / 3;
	int edge = -1;
	for (int triangle = m_lastTriangle, numSteps = 0; numSteps < numTriangles; ++numSteps)
	{
		if (getMinArea(triangle, point, edge) >= 0)
		{
			return triangle;
		}
		if (m_opposite[edge] < 0)
		{
			break;
		}
		triangle = m_opposite[edge] / 3;
	}

	// the boundary is concave or has holes
	int closest = -1;
	int closestEdge = -1;
	double maxArea = -std::numeric_limits<double>::max();
	for (int triangle = 0; triangle < numTriangles; ++triangle)
	{
		const double area = getMinArea(triangle, point, edge);
		if (area >= 0)
		{
			return triangle;
		}
		if (area > maxArea)
		{
			maxArea = area;
			closest = triangle;
			closestEdge = edge;
		}
	}

	// If the point is exactly on an edge, rounding errors can move it to the outer side of the edge for both adjacent triangles.
	// The narrow triangle that is created then is removed by flipEdges
	if (closest >= 0)
	{
		const vec3 line = m_points[m_triangles[getNext(closestEdge)]] - m_points[m_triangles[closestEdge]];
		if (maxArea >= -MAX_ROUNDING_ERROR * line.length2())
		{
			return closest;
		}
	}
	return -1;
}

bool TriangleOptimizer::insertPoint(int point)
{
	const int triangle = findTriangle(m_points[point]);
	if (triangle < 0)
	{
		return false;
	}
	const int first = 3 * triangle;
	const int second = int(m_triangles.size());
	const int third = second + 3;
	const int indexA = m_triangles[first];
	const int indexB = m_triangles[first + 1];
	const int indexC = m_triangles[first + 2];
	const int outerBC = m_opposite[first + 1];
	const int outerCA = m_opposite[first + 2];
	m_triangles[first + 2] = point;
	m_triangles.insert(m_triangles.end(), { indexB, indexC, point, indexC, indexA, point });
	m_opposite.resize(m_triangles.size());
	connect(second, outerBC);
	connect(third, outerCA);
	connect(first + 1, second + 2);
	connect(second + 1, third + 2);
	connect(third + 1, first + 2);
	m_stack.insert(m_stack.end(), { first, second, third });
	m_lastTriangle = triangle;
	flipEdges();
	return true;
}
