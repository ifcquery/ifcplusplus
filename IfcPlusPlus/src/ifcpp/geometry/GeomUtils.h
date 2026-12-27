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

#include <functional>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/BuildingException.h>
#include <ifcpp/model/GlobalDefines.h>
#include "GeometrySettings.h"
#include "IncludeCarveHeaders.h"

namespace GeomUtils
{
	enum PointPosition { INSIDE, OUTSIDE, ON_EDGE };

	/// \brief ConversionCounter: counts all conversions between the begin and the end of the outermost one. If an entity uses another one twice, and this one a third one twice, and so on, a small file can
	/// have a huge number of conversions, although no entity contains itself. In this case a BuildingException is thrown
	class ConversionCounter
	{
	public:
		struct State
		{
			int depth = 0;
			size_t count = 0;
		};

		/// \param state: a thread_local variable
		ConversionCounter(State& state, size_t maxCount, const char* message) : m_state(state)
		{
			if (state.depth == 0)
			{
				state.count = 0;
			}
			if (++state.count > maxCount)
			{
				throw BuildingException(message, __FUNC__);
			}
			++state.depth;
		}
		~ConversionCounter() { --m_state.depth; }
		ConversionCounter(const ConversionCounter&) = delete;
		ConversionCounter& operator=(const ConversionCounter&) = delete;

	private:
		State& m_state;
	};

	/// Area of a polygon, positive if it is counter clockwise
	IFCQUERY_EXPORT double signedArea(const std::vector<vec2>& polygon);

	IFCQUERY_EXPORT PointPosition getPointPosition(const vec2& point, const std::vector<vec2>& polygon, double eps);

	/// Checks if a polygon is inside of another one. If both are the same, the result is true. If they cross each other, the position of most points counts
	IFCQUERY_EXPORT bool isPolygonInside(const std::vector<vec2>& polygon, const std::vector<vec2>& outerPolygon, double eps);

	/// Points of damaged files can be so far away that distances and areas can't be computed. Also true if a coordinate is not a number
	IFCQUERY_EXPORT bool isOutOfRange(const vec3& point);

	/// Removes points that are the same as the previous point
	IFCQUERY_EXPORT void removeDuplicates(std::vector<vec2>& points, double eps);
	IFCQUERY_EXPORT void removeDuplicates(std::vector<vec3>& points, double eps);

	/// Removes points at the end that are the same as the first point
	IFCQUERY_EXPORT void unClosePolygon(std::vector<vec2>& polygon, double eps);
	IFCQUERY_EXPORT void unClosePolygon(std::vector<vec3>& polygon, double eps);

	/// Removes points of a closed polygon that don't change its shape: duplicates, the last point if it is the same as the first one, and points on a straight line
	IFCQUERY_EXPORT void simplifyClosedPolygon(std::vector<vec2>& polygon, double eps);

	/// Moves a polyline with at least two points to its left side, if the axis points upwards. It stays closed if its first and last points are the same
	IFCQUERY_EXPORT std::vector<vec3> getOffsetPolyline(const std::vector<vec3>& points, const vec3& axis, double distance);

	/// Replaces the corners of a polyline by arcs. The result is not closed, also if isClosed is true, which means that the first and the last point are corners, too
	/// \param radii: one radius for each point. It is reduced if two arcs don't fit on the line between them
	/// \param getNumArcPoints: number of points for a radius and an opening angle, including both ends of the arc
	IFCQUERY_EXPORT std::vector<vec3> roundCorners(const std::vector<vec3>& points, const std::vector<double>& radii, bool isClosed, const std::function<int(double, double)>& getNumArcPoints);

	/// The line direction needs to have the length 1
	IFCQUERY_EXPORT double distancePoint2LineUnitDirection(const vec3& point, const vec3& linePoint, const vec3& lineDirection);

	/// The default tolerance is very low, because a small rotation can be a big movement if the geometry is far away from the origin
	IFCQUERY_EXPORT bool isMatrixIdentity(const carve::math::Matrix& matrix, double eps = 1e-12);

	/// Returns false if the matrix is not invertible, then the result is not changed
	IFCQUERY_EXPORT bool computeInverse(const carve::math::Matrix& matrix, carve::math::Matrix& inverse, double eps = EPS_M16);
}
