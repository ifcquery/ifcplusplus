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

#include "BoxTree.h"
#include "FaceBuilder.h"
#include "GeomUtils.h"
#include "SurfaceMapping.h"
#include "SurfaceTriangulator.h"
#include "TriangleOptimizer.h"

namespace
{
	// A face is plane if the distance of its points to the plane is lower than these values
	const double MAX_PLANE_DISTANCE = 1e-5;				// [m]
	const double MAX_RELATIVE_PLANE_DISTANCE = 1e-4;	// relative to the size of the face

	const double MIN_AREA_REDUCTION = 0.9999;			// another triangulation is only used if its area is lower than the current one, multiplied with this value
	const double MAX_RELATIVE_ROUNDING = 0.01;			// a face with a lower distance (relative to the square root of its area) is not curved, but its coordinates can be rounded

	double signedArea2(const vec2* points, size_t numPoints)
	{
		double area = 0;
		for (size_t ii = 2; ii < numPoints; ++ii)
		{
			area += cross(points[ii - 1] - points[0], points[ii] - points[0]);
		}
		return area;
	}

	/// Projection of a polygon to the coordinate plane with the lowest distortion
	struct Projection
	{
		int axisX;
		int axisY;

		explicit Projection(const vec3& areaVector)
		{
			const int axis = carve::geom::largestAxis(areaVector);
			axisX = areaVector[axis] < 0 ? (axis + 2) % 3 : (axis + 1) % 3;
			axisY = areaVector[axis] < 0 ? (axis + 1) % 3 : (axis + 2) % 3;
		}

		vec2 getPoint(const vec3& point) const { return carve::geom::VECTOR(point[axisX], point[axisY]); }
	};

	/// Center of the area of a polygon, or the average of its points if it has no area
	vec2 getCenter(const std::vector<vec2>& polygon)
	{
		vec2 center;
		vec2 average;
		double area = 0;
		for (size_t ii = 0; ii < polygon.size(); ++ii)
		{
			const vec2 a = polygon[ii] - polygon[0];
			const vec2 b = polygon[ii + 1 < polygon.size() ? ii + 1 : 0] - polygon[0];
			const double part = cross(a, b);
			area += part;
			center += (a + b) * (part / 3.0);
			average += a / static_cast<double>(polygon.size());
		}
		return polygon[0] + (area != 0 ? center / area : average);
	}

	/// A point inside of a polygon: its center, or the middle between two opposite edges if the center is outside
	vec2 getInnerPoint(const std::vector<vec2>& polygon)
	{
		const vec2 center = getCenter(polygon);
		if (GeomUtils::getPointPosition(center, polygon, 0) != GeomUtils::OUTSIDE)
		{
			return center;
		}

		// intersect the polygon with a horizontal line which is as far away from all points as possible
		std::vector<double> values;
		for (const vec2& point : polygon)
		{
			values.push_back(point.y);
		}
		std::sort(values.begin(), values.end());
		double y = center.y;
		double maxDistance = 0;
		for (size_t ii = 1; ii < values.size(); ++ii)
		{
			if (values[ii] - values[ii - 1] > maxDistance)
			{
				maxDistance = values[ii] - values[ii - 1];
				y = 0.5 * (values[ii] + values[ii - 1]);
			}
		}
		values.clear();
		for (size_t ii = 0; ii < polygon.size(); ++ii)
		{
			const vec2& begin = polygon[ii];
			const vec2& end = polygon[ii + 1 < polygon.size() ? ii + 1 : 0];
			if ((begin.y > y) != (end.y > y))
			{
				values.push_back(begin.x + (end.x - begin.x) * (y - begin.y) / (end.y - begin.y));
			}
		}
		std::sort(values.begin(), values.end());
		vec2 innerPoint = center;
		double maxWidth = 0;
		for (size_t ii = 1; ii < values.size(); ii += 2)
		{
			if (values[ii] - values[ii - 1] > maxWidth)
			{
				maxWidth = values[ii] - values[ii - 1];
				innerPoint = carve::geom::VECTOR(0.5 * (values[ii] + values[ii - 1]), y);
			}
		}
		return innerPoint;
	}

	double computeArea(const std::vector<vec3>& points, const std::vector<int>& triangles)
	{
		double area = 0;
		for (size_t ii = 0; ii < triangles.size(); ii += 3)
		{
			const vec3& origin = points[triangles[ii]];
			area += cross(points[triangles[ii + 1]] - origin, points[triangles[ii + 2]] - origin).length();
		}
		return 0.5 * area;
	}

	/// Returns true if the polygon has four points, and the other diagonal does not give a smaller area. This is the case for most of the faces that are only not plane because of rounded coordinates
	bool isSmallestQuad(const std::vector<vec3>& points, const std::vector<int>& triangles)
	{
		if (points.size() != 4)
		{
			return false;
		}
		const vec3 diagonal = points[2] - points[0];
		const vec3 otherDiagonal = points[3] - points[1];
		const double area = cross(points[1] - points[0], diagonal).length() + cross(diagonal, points[3] - points[0]).length();
		const double otherArea = cross(points[2] - points[1], otherDiagonal).length() + cross(otherDiagonal, points[0] - points[1]).length();
		return 0.5 * std::min(area, otherArea) >= MIN_AREA_REDUCTION * computeArea(points, triangles);
	}
}

FaceBuilder::FaceBuilder(PolyInputCache3D& mesh) : m_mesh(mesh)
{
}

void FaceBuilder::addIndex(size_t loopBegin, uint32_t index)
{
	if (m_indices.size() == loopBegin || m_indices.back() != index)
	{
		m_indices.push_back(index);
	}
}

void FaceBuilder::finishLoop(size_t loopBegin)
{
	while (m_indices.size() > loopBegin + 1 && m_indices.back() == m_indices[loopBegin])
	{
		m_indices.pop_back();
	}
	const size_t numPoints = m_indices.size() - loopBegin;
	if (numPoints < 3)
	{
		m_indices.resize(loopBegin);
		return;
	}
	m_loops.push_back({ loopBegin, numPoints });
}

void FaceBuilder::addLoop(const std::vector<vec3>& points)
{
	const size_t loopBegin = m_indices.size();
	for (const vec3& point : points)
	{
		addIndex(loopBegin, m_mesh.addPoint(point));
	}
	finishLoop(loopBegin);
}

void FaceBuilder::addLoop(const uint32_t* pointIndices, size_t numPoints)
{
	const size_t loopBegin = m_indices.size();
	for (size_t ii = 0; ii < numPoints; ++ii)
	{
		addIndex(loopBegin, pointIndices[ii]);
	}
	finishLoop(loopBegin);
}

/// \brief moveOuterLoopToFront: the outer boundary has the largest bounding box. The area is only used if two loops have the same bounding box, because the boundary of a curved face can enclose no area at all
void FaceBuilder::moveOuterLoopToFront()
{
	if (m_loops.size() < 2)
	{
		return;
	}
	const std::vector<vec3>& points = m_mesh.m_poly_data->points;
	size_t outerLoop = 0;
	double maxSize = 0;
	double maxArea = 0;
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		AxisAlignedBox box;
		vec3 areaVector;
		const uint32_t* indices = &m_indices[m_loops[ii].begin];
		for (size_t jj = 0; jj < m_loops[ii].size; ++jj)
		{
			box.extend(points[indices[jj]]);
			if (jj > 1)
			{
				areaVector += cross(points[indices[jj - 1]] - points[indices[0]], points[indices[jj]] - points[indices[0]]);
			}
		}
		const double size = box.diagonal();
		const double area = areaVector.length();
		if (size > maxSize * (1.0 + 1e-9) || (size > maxSize * (1.0 - 1e-9) && area > maxArea))
		{
			outerLoop = ii;
			maxSize = size;
			maxArea = area;
		}
	}
	std::rotate(m_loops.begin(), m_loops.begin() + outerLoop, m_loops.begin() + outerLoop + 1);
}

void FaceBuilder::clear()
{
	m_indices.clear();
	m_loops.clear();
}

bool FaceBuilder::createFace(bool isReversed, const SurfaceMapping* surface, bool isSameSense, bool isRounded)
{
	m_isOnSurface = true;
	if (m_loops.empty())
	{
		m_indices.clear();
		return false;
	}
	moveOuterLoopToFront();

	const std::vector<vec3>& points = m_mesh.m_poly_data->points;
	const Loop outer = m_loops[0];
	if (isReversed)
	{
		for (const Loop& loop : m_loops)
		{
			std::reverse(m_indices.begin() + loop.begin, m_indices.begin() + loop.begin + loop.size);
		}
	}
	const uint32_t* indices = &m_indices[outer.begin];
	if (m_loops.size() == 1 && outer.size == 3)
	{
		m_mesh.addFaceCheckIndexes(indices[0], indices[1], indices[2]);
	}
	else if (std::any_of(m_indices.begin(), m_indices.end(), [&points](uint32_t index) { return GeomUtils::isOutOfRange(points[index]); }))
	{
		m_mesh.m_poly_data->addFace(indices, indices + outer.size);	// the face will be removed, see GeometryInputData.cpp
	}
	else
	{
		AxisAlignedBox box;
		vec3 areaVector;
		const vec3& origin = points[indices[0]];
		box.extend(origin);
		for (size_t ii = 1; ii < outer.size; ++ii)
		{
			box.extend(points[indices[ii]]);
			areaVector += cross(points[indices[ii - 1]] - origin, points[indices[ii]] - origin);
		}

		// a face without area is not plane, because it has no normal vector
		const double size = box.diagonal();
		const double area = areaVector.length();
		const double maxDistance = std::min(MAX_PLANE_DISTANCE, MAX_RELATIVE_PLANE_DISTANCE * size);
		bool isPlane = area > 1e-9 * size * size;
		double minOffset = 0;
		double maxOffset = 0;
		for (size_t ii = 0; ii < m_loops.size() && isPlane; ++ii)
		{
			for (size_t jj = 0; jj < m_loops[ii].size; ++jj)
			{
				const double offset = dot(points[m_indices[m_loops[ii].begin + jj]] - origin, areaVector);
				minOffset = std::min(minOffset, offset);
				maxOffset = std::max(maxOffset, offset);
			}
			isPlane = maxOffset - minOffset <= 2.0 * maxDistance * area;
		}

		// the boundary can contain an edge twice, for example between the outer boundary and a hole. Such a face is triangulated
		bool isPolygon = isPlane && m_loops.size() == 1;
		if (isPolygon)
		{
			m_sortedIndices.assign(indices, indices + outer.size);
			std::sort(m_sortedIndices.begin(), m_sortedIndices.end());
			isPolygon = std::adjacent_find(m_sortedIndices.begin(), m_sortedIndices.end()) == m_sortedIndices.end();
		}
		// Straight lines with a plane boundary form a plane face, except if they meet at the top of a cone
		const bool isCurved = surface && !(isPlane && surface->isStraight() && surface->getPoles(1).empty());
		if (!isCurved || !createFaceOnSurface(*surface, isSameSense != isReversed, areaVector, isPlane ? 2.0 * maxDistance * area : 0.0))
		{
			if (isPolygon)
			{
				m_mesh.m_poly_data->addFace(indices, indices + outer.size);
			}
			// If a face is curved, or if it is a thin strip, the projection does not show which loops are separate parts
			bool isNearlyPlane = isPlane;
			if (isRounded && !isPlane && m_loops.size() > 1 && area > 1e-9 * size * size)
			{
				for (const uint32_t index : m_indices)
				{
					const double offset = dot(points[index] - origin, areaVector);
					minOffset = std::min(minOffset, offset);
					maxOffset = std::max(maxOffset, offset);
				}
				isNearlyPlane = maxOffset - minOffset <= MAX_RELATIVE_ROUNDING * std::sqrt(area) * area;
			}
			while (!isPolygon && !m_loops.empty())
			{
				const std::vector<Loop> separateLoops = isNearlyPlane ? removeSeparateLoops(areaVector) : std::vector<Loop>();
				triangulate(areaVector, isPlane);
				m_loops = separateLoops;
				moveOuterLoopToFront();
			}
		}
	}
	clear();
	return true;
}

bool FaceBuilder::createCompleteFace(const SurfaceMapping& surface, bool isSameSense)
{
	SurfaceTriangulator surfaceTriangulator(surface, isSameSense);
	if (!surfaceTriangulator.triangulate(m_triangulator))
	{
		return false;
	}
	surfaceTriangulator.addTriangles(m_mesh);
	return true;
}

/// \brief createFaceOnSurface: returns false if the boundary does not fit to the surface, or if the face is plane
/// \param planeTolerance: maximum distance between the points of a plane face, multiplied with the length of areaVector. 0 if the boundary is not plane
bool FaceBuilder::createFaceOnSurface(const SurfaceMapping& surface, bool isCounterClockwise, const vec3& areaVector, double planeTolerance)
{
	SurfaceTriangulator surfaceTriangulator(surface, isCounterClockwise);
	m_isOnSurface = true;
	for (const Loop& loop : m_loops)
	{
		m_isOnSurface = m_isOnSurface && surfaceTriangulator.addLoop(m_mesh.m_poly_data->points, &m_indices[loop.begin], loop.size);
	}
	m_isOnSurface = m_isOnSurface && surfaceTriangulator.triangulate(m_triangulator);
	if (!m_isOnSurface)
	{
		// if the axis of a ball goes through the middle of the face, both poles are far away from the boundary
		const std::unique_ptr<SurfaceMapping> turned = surface.createTurned(areaVector);
		return turned && createFaceOnSurface(*turned, isCounterClockwise, areaVector, planeTolerance);
	}

	const vec3 origin = m_mesh.m_poly_data->points[m_indices[m_loops[0].begin]];
	const std::vector<vec3>& newPoints = surfaceTriangulator.getNewPoints();
	if (planeTolerance > 0 && std::all_of(newPoints.begin(), newPoints.end(), [&](const vec3& point) { return std::abs(dot(point - origin, areaVector)) <= planeTolerance; }))
	{
		return false;
	}
	surfaceTriangulator.addTriangles(m_mesh);
	return true;
}

/// \brief removeSeparateLoops: a hole is inside of the outer loop. Loops outside of it are not holes, but separate parts of the face, as well as loops inside of a hole. They are removed from the list
std::vector<FaceBuilder::Loop> FaceBuilder::removeSeparateLoops(const vec3& areaVector)
{
	std::vector<Loop> separateLoops;
	if (m_loops.size() < 2)
	{
		return separateLoops;
	}
	const Projection projection(areaVector);
	const double tolerance = MAX_RELATIVE_PLANE_DISTANCE * std::sqrt(areaVector.length());
	// The boxes are in the projection too: a hole can be a little above or below the outer loop if the face is not exactly plane
	std::vector<AxisAlignedBox> boxes(m_loops.size());
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		for (size_t jj = 0; jj < m_loops[ii].size; ++jj)
		{
			const vec2 point = projection.getPoint(m_mesh.m_poly_data->points[m_indices[m_loops[ii].begin + jj]]);
			boxes[ii].extend(carve::geom::VECTOR(point.x, point.y, 0));
		}
	}
	AxisAlignedBox outerBox = boxes[0];
	outerBox.addMargin(tolerance);
	if (std::none_of(boxes.begin() + 1, boxes.end(), [&outerBox](const AxisAlignedBox& box) { return box.overlaps(outerBox); }))
	{
		// This function is called again for the other loops. Without this test, a face with thousands of loops next to each other would take minutes
		separateLoops.assign(m_loops.begin() + 1, m_loops.end());
		m_loops.resize(1);
		return separateLoops;
	}
	std::vector<std::vector<vec2> > polygons(m_loops.size());
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		for (size_t jj = 0; jj < m_loops[ii].size; ++jj)
		{
			polygons[ii].push_back(projection.getPoint(m_mesh.m_poly_data->points[m_indices[m_loops[ii].begin + jj]]));
		}
	}
	BoxTree tree;
	if (m_loops.size() > 2)
	{
		tree.build(boxes);
	}

	std::vector<Loop> loops(1, m_loops[0]);
	for (size_t ii = 1; ii < m_loops.size(); ++ii)
	{
		const std::vector<vec2>& polygon = polygons[ii];
		const vec2 innerPoint = getInnerPoint(polygon);
		const auto isAtPosition = [&](const vec2& point, size_t otherLoop, GeomUtils::PointPosition position) { return GeomUtils::getPointPosition(point, polygons[otherLoop], tolerance) == position; };

		// The polygons of two concentric circles can cross each other if the distance between the circles is very low. So a point inside of the loop is compared too
		bool isSeparate = std::none_of(polygon.begin(), polygon.end(), [&](const vec2& point) { return isAtPosition(point, 0, GeomUtils::INSIDE); }) && isAtPosition(innerPoint, 0, GeomUtils::OUTSIDE);
		const double area = signedArea2(polygon.data(), polygon.size());
		tree.query(boxes[ii], [&](int otherLoop)
		{
			// the direction of a part inside of a hole is opposite to the direction of the hole
			if (!isSeparate && otherLoop > 0 && boxes[otherLoop].contains(boxes[ii], tolerance) && signedArea2(polygons[otherLoop].data(), polygons[otherLoop].size()) * area < 0)
			{
				isSeparate = std::none_of(polygon.begin(), polygon.end(), [&](const vec2& point) { return isAtPosition(point, otherLoop, GeomUtils::OUTSIDE); }) && isAtPosition(innerPoint, otherLoop, GeomUtils::INSIDE);
			}
		});
		(isSeparate ? separateLoops : loops).push_back(m_loops[ii]);
	}
	m_loops = std::move(loops);
	return separateLoops;
}

void FaceBuilder::triangulate(const vec3& areaVector, bool isPlane)
{
	const Projection projection(areaVector);
	const vec3 origin = m_mesh.m_poly_data->points[m_indices[m_loops[0].begin]];
	m_points3D.clear();
	m_points2D.clear();
	m_loopSizes.clear();
	m_sortedIndices.clear();	// point indices in the order of the points
	for (const Loop& loop : m_loops)
	{
		const size_t begin = m_points2D.size();
		for (size_t ii = 0; ii < loop.size; ++ii)
		{
			const uint32_t index = m_indices[loop.begin + ii];
			const vec3 point = m_mesh.m_poly_data->points[index] - origin;
			m_sortedIndices.push_back(index);
			m_points3D.push_back(point);
			m_points2D.push_back(projection.getPoint(point));
		}
		const double area = signedArea2(&m_points2D[begin], loop.size);
		if (begin == 0 ? area < 0 : area > 0)
		{
			// the outer loop is counter clockwise, holes are clockwise
			std::reverse(m_sortedIndices.begin() + begin, m_sortedIndices.end());
			std::reverse(m_points3D.begin() + begin, m_points3D.end());
			std::reverse(m_points2D.begin() + begin, m_points2D.end());
		}
		m_loopSizes.push_back(static_cast<int>(loop.size));
	}

	m_triangles.clear();
	m_triangulator.triangulate(m_points2D, m_loopSizes, m_triangles);
	if (!isPlane)
	{
		TriangleOptimizer(m_points3D, m_triangles).flipEdges();
		if (m_loops.size() == 1 && !isSmallestQuad(m_points3D, m_triangles))
		{
			// The projection is not suitable for strongly curved faces like a half cylinder. The surface with the smaller area is the right one
			std::vector<int> triangles;
			PolygonTriangulator::triangulateCurvedLoop(m_points3D, triangles);
			TriangleOptimizer(m_points3D, triangles).flipEdges();
			if (computeArea(m_points3D, triangles) < MIN_AREA_REDUCTION * computeArea(m_points3D, m_triangles))
			{
				m_triangles.swap(triangles);
			}
		}
	}
	for (size_t ii = 0; ii < m_triangles.size(); ii += 3)
	{
		m_mesh.addFaceCheckIndexes(m_sortedIndices[m_triangles[ii]], m_sortedIndices[m_triangles[ii + 1]], m_sortedIndices[m_triangles[ii + 2]]);
	}
}
