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

#include "GeomUtils.h"

namespace
{
	// points are removed if they have a lower distance to the line between the adjacent points [m]
	const double MAX_DISTANCE_TO_LINE = 1e-6;

	/// positive if the point is on the left side of the line
	double getSide(const vec2& lineBegin, const vec2& lineEnd, const vec2& point)
	{
		return cross(lineEnd - lineBegin, point - lineBegin);
	}

	double getDistance2ToSegment(const vec2& point, const vec2& begin, const vec2& end)
	{
		const vec2 direction = end - begin;
		const double length2 = direction.length2();
		const double t = length2 > 0 ? std::min(1.0, std::max(0.0, dot(point - begin, direction) / length2)) : 0.0;
		return (begin + direction * t - point).length2();
	}

	/// \brief isPointRedundant: returns true if the polygon has the same shape without the point. This is also the case for a line that goes to the point and back again
	bool isPointRedundant(const vec2& previous, const vec2& point, const vec2& next, double eps)
	{
		const vec2 direction = next - previous;
		const double length2 = direction.length2();
		if (length2 <= eps * eps)
		{
			return true;
		}
		const double side = getSide(previous, next, point);
		return side * side <= MAX_DISTANCE_TO_LINE * MAX_DISTANCE_TO_LINE * length2;
	}

	template<typename T>
	void removeDuplicatePoints(std::vector<T>& points, double eps)
	{
		points.erase(std::unique(points.begin(), points.end(), [eps](const T& a, const T& b) { return (a - b).length2() <= eps * eps; }), points.end());
	}

	template<typename T>
	void removeClosingPoints(std::vector<T>& polygon, double eps)
	{
		while (polygon.size() > 1 && (polygon.back() - polygon.front()).length2() <= eps * eps)
		{
			polygon.pop_back();
		}
	}
}

double GeomUtils::signedArea(const std::vector<vec2>& polygon)
{
	double area = 0;
	for (size_t ii = 2; ii < polygon.size(); ++ii)
	{
		area += getSide(polygon[0], polygon[ii - 1], polygon[ii]);
	}
	return 0.5 * area;
}

GeomUtils::PointPosition GeomUtils::getPointPosition(const vec2& point, const std::vector<vec2>& polygon, double eps)
{
	bool isInside = false;
	for (size_t ii = 0; ii < polygon.size(); ++ii)
	{
		const vec2& begin = polygon[ii];
		const vec2& end = polygon[ii + 1 < polygon.size() ? ii + 1 : 0];
		if (std::min(begin.y, end.y) - eps > point.y || std::max(begin.y, end.y) + eps < point.y)
		{
			continue;
		}
		if (getDistance2ToSegment(point, begin, end) <= eps * eps)
		{
			return ON_EDGE;
		}
		if ((begin.y > point.y) != (end.y > point.y) && (getSide(begin, end, point) > 0) == (end.y > begin.y))
		{
			isInside = !isInside;
		}
	}
	return isInside ? INSIDE : OUTSIDE;
}

bool GeomUtils::isPolygonInside(const std::vector<vec2>& polygon, const std::vector<vec2>& outerPolygon, double eps)
{
	int balance = 0;
	for (size_t ii = 0; ii < polygon.size() && std::abs(balance) < 3; ++ii)
	{
		const vec2& next = polygon[ii + 1 < polygon.size() ? ii + 1 : 0];
		for (const vec2& point : { polygon[ii], (polygon[ii] + next) * 0.5 })
		{
			const PointPosition position = getPointPosition(point, outerPolygon, eps);
			balance += position == INSIDE ? 1 : (position == OUTSIDE ? -1 : 0);
		}
	}
	return balance >= 0;
}

bool GeomUtils::isOutOfRange(const vec3& point)
{
	const double maxCoordinate = 1.0e15;
	return !(std::abs(point.x) < maxCoordinate && std::abs(point.y) < maxCoordinate && std::abs(point.z) < maxCoordinate);	// in this way, NaN is found too
}

void GeomUtils::removeDuplicates(std::vector<vec2>& points, double eps)
{
	removeDuplicatePoints(points, eps);
}

void GeomUtils::removeDuplicates(std::vector<vec3>& points, double eps)
{
	removeDuplicatePoints(points, eps);
}

void GeomUtils::unClosePolygon(std::vector<vec2>& polygon, double eps)
{
	removeClosingPoints(polygon, eps);
}

void GeomUtils::unClosePolygon(std::vector<vec3>& polygon, double eps)
{
	removeClosingPoints(polygon, eps);
}

void GeomUtils::simplifyClosedPolygon(std::vector<vec2>& polygon, double eps)
{
	removeDuplicatePoints(polygon, eps);
	removeClosingPoints(polygon, eps);

	// move all points that are still needed to the begin of the vector
	size_t numPoints = 0;
	for (size_t ii = 0; ii < polygon.size(); ++ii)
	{
		const vec2 point = polygon[ii];
		while (numPoints > 1 && isPointRedundant(polygon[numPoints - 2], polygon[numPoints - 1], point, eps))
		{
			--numPoints;
		}
		if (numPoints == 0 || (point - polygon[numPoints - 1]).length2() > eps * eps)
		{
			polygon[numPoints++] = point;
		}
	}
	polygon.resize(numPoints);

	// points at the begin and at the end
	size_t begin = 0;
	while (numPoints - begin > 2)
	{
		if (isPointRedundant(polygon[numPoints - 2], polygon[numPoints - 1], polygon[begin], eps))
		{
			--numPoints;
		}
		else if (isPointRedundant(polygon[numPoints - 1], polygon[begin], polygon[begin + 1], eps))
		{
			++begin;
		}
		else
		{
			break;
		}
	}
	polygon.resize(numPoints);
	polygon.erase(polygon.begin(), polygon.begin() + begin);
}

std::vector<vec3> GeomUtils::getOffsetPolyline(const std::vector<vec3>& points, const vec3& axis, double distance)
{
	std::vector<vec3> normals;
	for (size_t ii = 1; ii < points.size(); ++ii)
	{
		normals.push_back(cross(axis, points[ii] - points[ii - 1]).normalized());
	}
	const size_t numLines = normals.size();
	constexpr double MAX_CLOSING_DISTANCE = 1e-6;
	const bool isClosed = (points.front() - points.back()).length2() <= MAX_CLOSING_DISTANCE * MAX_CLOSING_DISTANCE;
	std::vector<vec3> result;
	for (size_t ii = 0; ii <= numLines; ++ii)
	{
		const vec3& normalBefore = ii > 0 ? normals[ii - 1] : (isClosed ? normals.back() : normals.front());
		const vec3& normalAfter = ii < numLines ? normals[ii] : (isClosed ? normals.front() : normals.back());

		// the distance to both lines is the same. It is limited at very sharp corners
		result.push_back(points[ii] + (normalBefore + normalAfter) * (distance / std::max(0.1, 1.0 + dot(normalBefore, normalAfter))));
	}
	return result;
}

std::vector<vec3> GeomUtils::roundCorners(const std::vector<vec3>& points, const std::vector<double>& radii, bool isClosed, const std::function<int(double, double)>& getNumArcPoints)
{
	struct Corner
	{
		vec3 toPrevious = carve::geom::VECTOR(0, 0, 0);		// direction to the previous point
		vec3 toNext = carve::geom::VECTOR(0, 0, 0);
		double halfAngle = 0;			// half of the angle between both lines
		double tangentLength = 0;		// distance from the corner to the ends of the arc
	};
	const size_t numPoints = points.size();
	const size_t numLines = isClosed || numPoints == 0 ? numPoints : numPoints - 1;
	std::vector<Corner> corners(numPoints);
	std::vector<double> lineLengths(numPoints);		// from each point to the next one
	for (size_t ii = 0; ii < numLines; ++ii)
	{
		const size_t next = (ii + 1) % numPoints;
		const vec3 line = points[next] - points[ii];
		lineLengths[ii] = line.length();
		if (lineLengths[ii] > 0)
		{
			corners[ii].toNext = line / lineLengths[ii];
			corners[next].toPrevious = line / -lineLengths[ii];
		}
	}
	for (size_t ii = isClosed ? 0 : 1; ii < numLines; ++ii)
	{
		Corner& corner = corners[ii];
		corner.halfAngle = 0.5 * std::acos(std::max(-1.0, std::min(1.0, dot(corner.toPrevious, corner.toNext))));
		if (radii[ii] > 0 && corner.halfAngle > 1e-3 && corner.halfAngle < 0.5 * M_PI - 1e-3)
		{
			corner.tangentLength = radii[ii] / std::tan(corner.halfAngle);
		}
	}

	std::vector<vec3> result;
	for (size_t ii = 0; ii < numPoints; ++ii)
	{
		const Corner& corner = corners[ii];
		const size_t previous = (ii + numPoints - 1) % numPoints;
		const size_t next = (ii + 1) % numPoints;
		const double ratio = std::min({ 1.0, lineLengths[previous] / (corners[previous].tangentLength + corner.tangentLength), lineLengths[ii] / (corner.tangentLength + corners[next].tangentLength) });
		if (!(corner.tangentLength > 0) || !(ratio > 0))
		{
			result.push_back(points[ii]);
			continue;
		}

		const double radius = radii[ii] * ratio;
		const double openingAngle = M_PI - 2.0 * corner.halfAngle;
		const vec3 center = points[ii] + (corner.toPrevious + corner.toNext).normalized() * (radius / std::sin(corner.halfAngle));
		const vec3 begin = points[ii] + corner.toPrevious * (corner.tangentLength * ratio);
		const int numArcPoints = getNumArcPoints(radius, openingAngle);
		result.push_back(begin);
		for (int jj = 1; jj + 1 < numArcPoints; ++jj)
		{
			const double angle = openingAngle * jj / (numArcPoints - 1);
			result.push_back(center + (begin - center) * cos(angle) - corner.toPrevious * (radius * sin(angle)));
		}
		result.push_back(points[ii] + corner.toNext * (corner.tangentLength * ratio));
	}
	return result;
}

double GeomUtils::distancePoint2LineUnitDirection(const vec3& point, const vec3& linePoint, const vec3& lineDirection)
{
	return cross(point - linePoint, lineDirection).length();
}

bool GeomUtils::isMatrixIdentity(const carve::math::Matrix& matrix, double eps)
{
	for (int ii = 0; ii < 16; ++ii)
	{
		if (std::abs(matrix.v[ii] - (ii % 5 == 0 ? 1.0 : 0.0)) > eps)
		{
			return false;
		}
	}
	return true;
}

bool GeomUtils::computeInverse(const carve::math::Matrix& matrix, carve::math::Matrix& inverse, double eps)
{
	// all matrices are a combination of rotation, scale and translation, so the last row is always 0, 0, 0, 1
	const vec3 x = carve::geom::VECTOR(matrix._11, matrix._12, matrix._13);
	const vec3 y = carve::geom::VECTOR(matrix._21, matrix._22, matrix._23);
	const vec3 z = carve::geom::VECTOR(matrix._31, matrix._32, matrix._33);
	const vec3 translation = carve::geom::VECTOR(matrix._41, matrix._42, matrix._43);
	const vec3 yz = cross(y, z);
	const double determinant = dot(x, yz);
	if (!(std::abs(determinant) > eps))
	{
		return false;
	}
	const vec3 rowX = yz / determinant;
	const vec3 rowY = cross(z, x) / determinant;
	const vec3 rowZ = cross(x, y) / determinant;
	inverse = carve::math::Matrix(
		rowX.x, rowX.y, rowX.z, -dot(rowX, translation),
		rowY.x, rowY.y, rowY.z, -dot(rowY, translation),
		rowZ.x, rowZ.y, rowZ.z, -dot(rowZ, translation),
		0, 0, 0, 1);
	return true;
}
