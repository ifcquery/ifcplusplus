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
#include <numeric>

#include "GeomUtils.h"
#include "PolygonTriangulator.h"
#include "Sweeper.h"

namespace
{
	using carve::input::PolyhedronData;

	const double MIN_PROFILE_AREA = 1e-10;		// [m2]
	const double MIN_POINT_DISTANCE = 1e-6;		// points with a lower distance are considered as the same point [m]
	const double MAX_PLANE_DISTANCE = 1e-6;		// faces with four points are divided if a point has a larger distance to the plane of the others [m]
	const double MIN_COS_BEND = -0.9;			// at sharper bends the profile is not stretched to the bisecting plane, because it would get too long
	const double MIN_DISK_RADIUS = 0.001;		// thinner disks are represented as line [m]

	struct LoopReference
	{
		size_t index;
		bool isReversed;
	};

	/// Outer boundary (counter clockwise), followed by the holes (clockwise)
	using ProfileArea = std::vector<LoopReference>;

	struct LoopInfo
	{
		size_t index;
		double area;
		vec2 min;
		vec2 max;
		bool isHole = false;
		size_t areaIndex = 0;

		LoopInfo(const std::vector<vec2>& loop, size_t loopIndex) : index(loopIndex), area(GeomUtils::signedArea(loop)), min(loop[0]), max(loop[0])
		{
			for (const vec2& point : loop)
			{
				min = carve::geom::VECTOR(std::min(min.x, point.x), std::min(min.y, point.y));
				max = carve::geom::VECTOR(std::max(max.x, point.x), std::max(max.y, point.y));
			}
		}

		bool overlaps(const LoopInfo& other) const
		{
			return min.x <= other.max.x && max.x >= other.min.x && min.y <= other.max.y && max.y >= other.min.y;
		}
	};

	/// \brief findProfileAreas: finds the loops that are outer boundaries, and the holes inside of them
	std::vector<ProfileArea> findProfileAreas(const Sweeper::ProfileLoops& loops)
	{
		std::vector<LoopInfo> infos;
		for (size_t ii = 0; ii < loops.size(); ++ii)
		{
			if (loops[ii].size() > 2)
			{
				infos.emplace_back(loops[ii], ii);
				if (!(std::abs(infos.back().area) > MIN_PROFILE_AREA))
				{
					infos.pop_back();
				}
			}
		}
		std::stable_sort(infos.begin(), infos.end(), [](const LoopInfo& a, const LoopInfo& b) { return std::abs(a.area) > std::abs(b.area); });

		std::vector<ProfileArea> areas;
		std::vector<double> areaSizes;
		for (size_t ii = 0; ii < infos.size(); ++ii)
		{
			// the smallest loop around this loop decides: it is a hole if it is inside of an area, and another area if it is inside of a hole
			LoopInfo& info = infos[ii];
			bool isRepeatedHole = false;
			for (size_t jj = ii; jj-- > 0 && !isRepeatedHole;)
			{
				const LoopInfo& other = infos[jj];
				if (info.overlaps(other) && GeomUtils::isPolygonInside(loops[info.index], loops[other.index], MIN_POINT_DISTANCE))
				{
					isRepeatedHole = other.isHole && std::abs(info.area) > (1.0 - 1e-6) * std::abs(other.area);
					info.isHole = !other.isHole || isRepeatedHole;
					info.areaIndex = other.areaIndex;
					break;
				}
			}
			if (isRepeatedHole)
			{
				continue;
			}
			if (!info.isHole)
			{
				info.areaIndex = areas.size();
				areas.emplace_back();
				areaSizes.push_back(0);
			}
			areas[info.areaIndex].push_back({ info.index, (info.area < 0) != info.isHole });
			areaSizes[info.areaIndex] += info.isHole ? -std::abs(info.area) : std::abs(info.area);
		}

		// an area is empty if it has a hole with the same shape
		size_t numAreas = 0;
		for (size_t ii = 0; ii < areas.size(); ++ii)
		{
			if (areaSizes[ii] > MIN_PROFILE_AREA)
			{
				std::swap(areas[numAreas++], areas[ii]);
			}
		}
		areas.resize(numAreas);
		return areas;
	}

	std::vector<vec2> collectPoints(const Sweeper::ProfileLoops& loops, const ProfileArea& area)
	{
		std::vector<vec2> points;
		for (const LoopReference& reference : area)
		{
			const std::vector<vec2>& loop = loops[reference.index];
			if (reference.isReversed)
			{
				points.insert(points.end(), loop.rbegin(), loop.rend());
			}
			else
			{
				points.insert(points.end(), loop.begin(), loop.end());
			}
		}
		return points;
	}

	/// \brief triangulateArea: triangulation of an area with holes. The result contains indices of the given points. Repeated points are skipped
	/// \param loopSizes: number of points in each loop
	std::vector<int> triangulateArea(const std::vector<vec2>& points, const std::vector<int>& loopSizes)
	{
		std::vector<vec2> uniquePoints;
		std::vector<int> indices;
		std::vector<int> uniqueLoopSizes;
		int index = 0;
		for (const int loopSize : loopSizes)
		{
			const size_t numPointsBefore = uniquePoints.size();
			for (int ii = 0; ii < loopSize; ++ii, ++index)
			{
				if (ii == 0 || !(points[index] == points[index - 1]))
				{
					uniquePoints.push_back(points[index]);
					indices.push_back(index);
				}
			}
			uniqueLoopSizes.push_back(static_cast<int>(uniquePoints.size() - numPointsBefore));
		}
		std::vector<int> triangles;
		PolygonTriangulator().triangulate(uniquePoints, uniqueLoopSizes, triangles);
		for (int& triangleIndex : triangles)
		{
			triangleIndex = indices[triangleIndex];
		}
		return triangles;
	}

	/// \brief normalize: moves and scales a polygon, so that its bounding box goes from 0 to 1
	std::vector<vec2> normalize(const std::vector<vec2>& polygon)
	{
		vec2 min = polygon.front();
		vec2 max = polygon.front();
		for (const vec2& point : polygon)
		{
			min = carve::geom::VECTOR(std::min(min.x, point.x), std::min(min.y, point.y));
			max = carve::geom::VECTOR(std::max(max.x, point.x), std::max(max.y, point.y));
		}
		std::vector<vec2> result;
		for (const vec2& point : polygon)
		{
			result.push_back(carve::geom::VECTOR((point.x - min.x) / std::max(max.x - min.x, MIN_POINT_DISTANCE), (point.y - min.y) / std::max(max.y - min.y, MIN_POINT_DISTANCE)));
		}
		return result;
	}

	/// \brief alignDirection: if two closed polygons have opposite directions, the second one is reversed, and begins at the corner that belongs to the first point of the other polygon.
	/// Otherwise the faces between them would cross each other
	void alignDirection(const std::vector<vec2>& first, std::vector<vec2>& second)
	{
		if (!(GeomUtils::signedArea(first) * GeomUtils::signedArea(second) < 0))
		{
			return;
		}
		std::reverse(second.begin(), second.end());
		constexpr size_t MAX_POINTS = 5000;		// the time is proportional to the square of the number of points
		const std::vector<vec2> firstPoints = normalize(first);
		const std::vector<vec2> secondPoints = normalize(second);
		const size_t numPoints = second.size();
		const size_t numCompared = first.size() == numPoints && numPoints <= MAX_POINTS ? numPoints : 1;		// with different numbers of points, only the first point is compared
		size_t begin = 0;
		double minDistance = std::numeric_limits<double>::max();
		for (size_t ii = 0; ii < numPoints; ++ii)
		{
			double distance = 0;
			for (size_t jj = 0; jj < numCompared && distance < minDistance; ++jj)
			{
				distance += (firstPoints[jj] - secondPoints[(ii + jj) % numPoints]).length2();
			}
			if (distance < minDistance - 1e-9)
			{
				minDistance = distance;
				begin = ii;
			}
		}
		std::rotate(second.begin(), second.begin() + begin, second.end());
	}

	/// \brief matchPoints: finds the corresponding points of two closed polygons with different numbers of points. The result contains pairs of indices. In each pair, one or both indices are
	/// increased by 1, compared to the previous pair. The first points of both polygons belong together, and the sum of all distances is as small as possible. To compute the distances, both
	/// polygons are moved and scaled to the same bounding box
	std::vector<std::pair<int, int> > matchPoints(const std::vector<vec2>& first, const std::vector<vec2>& second)
	{
		const std::vector<vec2> firstPoints = normalize(first);
		const std::vector<vec2> secondPoints = normalize(second);

		// dynamic programming: each combination of two points has the costs of the cheapest way from the first pair to this pair
		enum Step : char { BOTH, FIRST, SECOND };
		const size_t numFirst = first.size();
		const size_t numSecond = second.size();
		std::vector<Step> steps(numFirst * numSecond, BOTH);
		std::vector<double> costs(numSecond);
		std::vector<double> previousCosts(numSecond);
		for (size_t ii = 0; ii < numFirst; ++ii)
		{
			costs.swap(previousCosts);
			for (size_t jj = 0; jj < numSecond; ++jj)
			{
				Step& step = steps[ii * numSecond + jj];
				double cost = ii > 0 && jj > 0 ? previousCosts[jj - 1] : (ii + jj == 0 ? 0.0 : std::numeric_limits<double>::max());
				if (ii > 0 && previousCosts[jj] < cost)
				{
					cost = previousCosts[jj];
					step = FIRST;
				}
				if (jj > 0 && costs[jj - 1] < cost)
				{
					cost = costs[jj - 1];
					step = SECOND;
				}
				costs[jj] = cost + (firstPoints[ii] - secondPoints[jj]).length2();
			}
		}

		std::vector<std::pair<int, int> > result;
		size_t ii = numFirst - 1;
		size_t jj = numSecond - 1;
		result.emplace_back(static_cast<int>(ii), static_cast<int>(jj));
		while (ii > 0 || jj > 0)
		{
			const Step step = steps[ii * numSecond + jj];
			ii -= step == SECOND ? 0 : 1;
			jj -= step == FIRST ? 0 : 1;
			result.emplace_back(static_cast<int>(ii), static_cast<int>(jj));
		}
		std::reverse(result.begin(), result.end());
		return result;
	}

	bool isSamePoint(const vec2& a, const vec2& b)
	{
		return (a - b).length2() <= MIN_POINT_DISTANCE * MIN_POINT_DISTANCE;
	}

	/// \brief isConvex: all corners turn to the same side, and the polygon goes around only once
	bool isConvex(const std::vector<vec2>& polygon)
	{
		double turn = 0;
		int numReversals = 0;
		vec2 previous = polygon[0] - polygon[polygon.size() - 1];
		const auto isForward = [](const vec2& direction) { return direction.x > 0 || (direction.x == 0 && direction.y > 0); };
		for (size_t ii = 0; ii < polygon.size(); ++ii)
		{
			const vec2 direction = polygon[ii + 1 < polygon.size() ? ii + 1 : 0] - polygon[ii];
			const double newTurn = previous.x * direction.y - previous.y * direction.x;
			if (newTurn * turn < 0)
			{
				return false;
			}
			turn = newTurn != 0 ? newTurn : turn;
			numReversals += isForward(previous) != isForward(direction) ? 1 : 0;
			previous = direction;
		}
		return numReversals <= 2;
	}

	/// Point in the middle of an edge, where another edge of the same loop crosses or touches it
	struct CommonPoint
	{
		size_t edge;
		double position;	// 0 at the start point of the edge, 1 at its end
		vec2 point;
	};

	/// \brief findCommonPoints: finds the positions where a loop touches or crosses itself
	/// \return false if there are none, so that the loop doesn't need to be divided
	bool findCommonPoints(const std::vector<vec2>& loop, std::vector<CommonPoint>& commonPoints)
	{
		struct Edge
		{
			size_t index;
			vec2 start;
			vec2 end;
			double minX;
			double maxX;
		};
		std::vector<Edge> edges;
		for (size_t ii = 0; ii < loop.size(); ++ii)
		{
			const vec2& end = loop[ii + 1 < loop.size() ? ii + 1 : 0];
			edges.push_back({ ii, loop[ii], end, std::min(loop[ii].x, end.x) - MIN_POINT_DISTANCE, std::max(loop[ii].x, end.x) });
		}
		std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.minX < b.minX; });

		bool isTouching = false;
		const auto signedDistance = [](const Edge& edge, const vec2& point)
		{
			const vec2 direction = edge.end - edge.start;
			return (direction.x * (point.y - edge.start.y) - direction.y * (point.x - edge.start.x)) / direction.length();
		};
		const auto addPoint = [&](const Edge& edge, const vec2& point)
		{
			const vec2 direction = edge.end - edge.start;
			commonPoints.push_back({ edge.index, dot(point - edge.start, direction) / direction.length2(), point });
			isTouching = true;
		};
		const auto addPointIfTouching = [&](const Edge& edge, const vec2& point, double distance)
		{
			const vec2 direction = edge.end - edge.start;
			const double position = dot(point - edge.start, direction);
			if (std::abs(distance) <= MIN_POINT_DISTANCE && position > 0 && position < direction.length2() && !isSamePoint(point, edge.start) && !isSamePoint(point, edge.end))
			{
				addPoint(edge, point);
			}
		};
		for (size_t ii = 0; ii < edges.size(); ++ii)
		{
			const Edge& a = edges[ii];
			for (size_t jj = ii + 1; jj < edges.size() && edges[jj].minX <= a.maxX; ++jj)
			{
				const Edge& b = edges[jj];
				if (std::min(a.start.y, a.end.y) > std::max(b.start.y, b.end.y) + MIN_POINT_DISTANCE || std::min(b.start.y, b.end.y) > std::max(a.start.y, a.end.y) + MIN_POINT_DISTANCE)
				{
					continue;
				}
				isTouching |= isSamePoint(a.start, b.start);
				const double startB = signedDistance(a, b.start);
				const double endB = signedDistance(a, b.end);
				const double startA = signedDistance(b, a.start);
				const double endA = signedDistance(b, a.end);
				addPointIfTouching(a, b.start, startB);
				addPointIfTouching(b, a.start, startA);
				const auto isCrossing = [](double start, double end) { return start * end < 0 && std::min(std::abs(start), std::abs(end)) > MIN_POINT_DISTANCE; };
				if (isCrossing(startA, endA) && isCrossing(startB, endB))
				{
					const vec2 point = a.start + (a.end - a.start) * (startA / (startA - endA));
					addPoint(a, point);
					addPoint(b, point);
				}
			}
		}
		return isTouching;
	}

	/// \brief addSimpleLoops: a loop that touches or crosses itself is divided at the common points, for example the shape of an 8 into two loops. Depending on their position, the loops are separate
	/// areas of the profile, or holes
	void addSimpleLoops(std::vector<vec2>& loop, double eps, Sweeper::ProfileLoops& result)
	{
		std::vector<CommonPoint> commonPoints;
		if (loop.size() < 4 || isConvex(loop) || !std::isfinite(GeomUtils::signedArea(loop)) || !findCommonPoints(loop, commonPoints))
		{
			result.push_back(std::move(loop));
			return;
		}

		for (size_t ii = 0; ii < loop.size(); ++ii)
		{
			commonPoints.push_back({ ii, 0.0, loop[ii] });
		}
		std::sort(commonPoints.begin(), commonPoints.end(), [](const CommonPoint& a, const CommonPoint& b) { return a.edge != b.edge ? a.edge < b.edge : a.position < b.position; });
		std::vector<vec2> path;
		const auto addLoop = [&](std::vector<vec2>&& points)
		{
			GeomUtils::simplifyClosedPolygon(points, eps);
			if (points.size() > 2)
			{
				result.push_back(std::move(points));
			}
		};
		for (const CommonPoint& next : commonPoints)
		{
			const auto samePoint = std::find_if(path.begin(), path.end(), [&next](const vec2& point) { return isSamePoint(point, next.point); });
			if (samePoint == path.end())
			{
				path.push_back(next.point);
				continue;
			}
			addLoop(std::vector<vec2>(samePoint, path.end()));
			path.erase(samePoint + 1, path.end());
		}
		addLoop(std::move(path));
	}

	Sweeper::ProfileLoops simplifyLoops(const Sweeper::ProfileLoops& loops, double eps)
	{
		Sweeper::ProfileLoops result;
		result.reserve(loops.size());
		for (std::vector<vec2> loop : loops)
		{
			GeomUtils::simplifyClosedPolygon(loop, eps);
			addSimpleLoops(loop, eps, result);
		}
		return result;
	}

	bool isPlane(const vec3& a, const vec3& b, const vec3& c, const vec3& d)
	{
		// distance between the diagonals
		const vec3 normal = cross(c - a, d - b);
		const double distance = dot(normal, b - a);
		return distance * distance <= MAX_PLANE_DISTANCE * MAX_PLANE_DISTANCE * normal.length2();
	}

	/// \brief SectionMesh: connects sections that have the same number of points
	class SectionMesh
	{
	public:
		/// \param loopSizes: number of points in each loop of a section
		SectionMesh(const std::vector<int>& loopSizes, size_t numSections) : m_loopSizes(loopSizes), m_sectionSize(std::accumulate(loopSizes.begin(), loopSizes.end(), 0))
		{
			m_polyhedron->points.reserve(numSections * m_sectionSize);
			m_polyhedron->reserveFaces(static_cast<int>(numSections * m_sectionSize) + 2, 4);
			m_indices.reserve(numSections * m_sectionSize);
		}

		void addPoint(const vec3& point)
		{
			// repeated points of a profile, see matchProfiles
			const size_t numIndices = m_indices.size();
			if (numIndices % m_sectionSize > 0 && point == m_previousPoint)
			{
				m_indices.push_back(int(m_indices.back()));
				return;
			}
			m_previousPoint = point;

			// a point that stays at the same position is used again, for example if it lies on the axis of a revolution
			if (numIndices >= m_sectionSize)
			{
				const int previous = m_indices[numIndices - m_sectionSize];
				if ((m_polyhedron->points[previous] - point).length2() <= MIN_POINT_DISTANCE * MIN_POINT_DISTANCE)
				{
					m_indices.push_back(previous);
					return;
				}
			}
			m_indices.push_back(static_cast<int>(m_polyhedron->addVertex(point)));
		}

		/// \param isRing: true if the last section is connected to the first one
		/// \param isReversed: true if the sections don't move to the side from which their outer boundary is counter clockwise
		void connectSections(bool areLoopsClosed, bool isRing, bool isReversed)
		{
			const size_t numSections = m_indices.size() / m_sectionSize;
			for (size_t ii = 0; ii < (isRing ? numSections : numSections - 1); ++ii)
			{
				const int* current = &m_indices[ii * m_sectionSize];
				const int* next = &m_indices[ii + 1 < numSections ? (ii + 1) * m_sectionSize : 0];
				for (const int loopSize : m_loopSizes)
				{
					for (int jj = 0; jj < (areLoopsClosed ? loopSize : loopSize - 1); ++jj)
					{
						const int kk = jj + 1 < loopSize ? jj + 1 : 0;
						addSideFace({ current[jj], current[kk], next[kk], next[jj] }, isReversed);
					}
					current += loopSize;
					next += loopSize;
				}
			}
		}

		/// \param triangles: triangulation of the section, only used if it has holes
		void addCap(bool isBegin, const std::vector<int>& triangles, bool isReversed)
		{
			const int* section = isBegin ? &m_indices[0] : &m_indices[m_indices.size() - m_sectionSize];
			const bool reverseFaces = isBegin != isReversed;
			if (m_loopSizes.size() == 1)
			{
				m_polygon.assign(section, section + m_sectionSize);
				addFace(m_polygon, reverseFaces);
				return;
			}
			for (size_t ii = 0; ii + 2 < triangles.size(); ii += 3)
			{
				m_polygon = { section[triangles[ii]], section[triangles[ii + 1]], section[triangles[ii + 2]] };
				addFace(m_polygon, reverseFaces);
			}
		}

		const shared_ptr<PolyhedronData>& getPolyhedron() const { return m_polyhedron; }

	private:
		/// \param polygon: repeated indices are removed
		void addFace(std::vector<int>& polygon, bool isReversed)
		{
			polygon.erase(std::unique(polygon.begin(), polygon.end()), polygon.end());
			if (polygon.size() > 1 && polygon.front() == polygon.back())
			{
				polygon.pop_back();
			}
			if (polygon.size() < 3)
			{
				return;
			}
			if (isReversed)
			{
				std::reverse(polygon.begin(), polygon.end());
			}
			m_polyhedron->addFace(polygon.begin(), polygon.end());
		}

		void addSideFace(std::initializer_list<int> indices, bool isReversed)
		{
			m_polygon = indices;
			m_polygon.erase(std::unique(m_polygon.begin(), m_polygon.end()), m_polygon.end());
			if (m_polygon.size() > 1 && m_polygon.front() == m_polygon.back())
			{
				m_polygon.pop_back();
			}
			if (m_polygon.size() < 3)
			{
				return;
			}
			const std::vector<vec3>& points = m_polyhedron->points;
			if (m_polygon.size() == 4 && !isPlane(points[m_polygon[0]], points[m_polygon[1]], points[m_polygon[2]], points[m_polygon[3]]))
			{
				// two triangles along the shorter diagonal
				const bool useFirstDiagonal = (points[m_polygon[0]] - points[m_polygon[2]]).length2() <= (points[m_polygon[1]] - points[m_polygon[3]]).length2();
				const std::vector<int> quad = m_polygon;
				const int offset = useFirstDiagonal ? 0 : 1;
				m_polygon = { quad[offset], quad[offset + 1], quad[offset + 2] };
				addFace(m_polygon, isReversed);
				m_polygon = { quad[offset], quad[offset + 2], quad[(offset + 3) % 4] };
			}
			addFace(m_polygon, isReversed);
		}

		const std::vector<int> m_loopSizes;
		const size_t m_sectionSize;
		shared_ptr<PolyhedronData> m_polyhedron = std::make_shared<PolyhedronData>();
		std::vector<int> m_indices;		// point indices of all sections, one section after the other
		vec3 m_previousPoint;
		std::vector<int> m_polygon;
	};

	/// \brief SectionDirection: direction of a curve, and the x-axis of the section at this position
	class SectionDirection
	{
	public:
		SectionDirection(const vec3& direction, const vec3& xAxis, const vec3* referenceDirection) : m_direction(direction), m_xAxis(xAxis), m_referenceDirection(referenceDirection)
		{
			turnTo(direction);
		}

		void turnTo(const vec3& newDirection)
		{
			// smallest rotation from the old to the new direction, so the section follows the curve without torsion
			const double cosAngle = dot(m_direction, newDirection);
			if (cosAngle > MIN_COS_BEND)
			{
				m_xAxis -= (m_direction + newDirection) * (dot(m_xAxis, newDirection) / (1.0 + cosAngle));
			}
			m_direction = newDirection;

			if (m_referenceDirection)
			{
				const vec3 projection = *m_referenceDirection - newDirection * dot(*m_referenceDirection, newDirection);
				if (projection.length2() > 1e-12 * m_referenceDirection->length2())
				{
					m_xAxis = projection;
				}
			}
			m_xAxis -= newDirection * dot(m_xAxis, newDirection);
			m_xAxis.normalize();
		}

		const vec3& getXAxis() const { return m_xAxis; }
		vec3 getYAxis() const { return cross(m_direction, m_xAxis); }

	private:
		vec3 m_direction;
		vec3 m_xAxis;
		const vec3* m_referenceDirection;
	};

	/// \brief simplifyCurve: removes points that are equal to the previous point or on a straight line, because they would create unnecessary faces
	std::vector<vec3> simplifyCurve(const std::vector<vec3>& curvePoints)
	{
		std::vector<vec3> points(curvePoints);
		GeomUtils::removeDuplicates(points, MIN_POINT_DISTANCE);
		if (points.size() > 1)
		{
			points.back() = curvePoints.back();
		}
		size_t numPoints = std::min<size_t>(points.size(), 1);
		for (size_t ii = 1; ii < points.size(); ++ii)
		{
			if (ii + 1 < points.size())
			{
				const vec3 direction = (points[ii + 1] - points[numPoints - 1]).normalized();
				const bool isBetween = dot(points[ii] - points[numPoints - 1], direction) > 0 && dot(points[ii + 1] - points[ii], direction) > 0;
				if (isBetween && GeomUtils::distancePoint2LineUnitDirection(points[ii], points[numPoints - 1], direction) < 0.1 * MIN_POINT_DISTANCE)
				{
					continue;
				}
			}
			points[numPoints++] = points[ii];
		}
		points.resize(numPoints);
		return points;
	}
}

Sweeper::Sweeper(const shared_ptr<GeometrySettings>& settings, const shared_ptr<UnitConverter>& uc) : m_geom_settings(settings), m_unit_converter(uc)
{
}

Sweeper::~Sweeper() = default;

void Sweeper::extrude(const ProfileLoops& profile, const vec3 extrusionVector, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	if (!(std::abs(extrusionVector.z) > MIN_POINT_DISTANCE))
	{
		messageCallback("Extrusion has no height", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	const vec3 xAxis = carve::geom::VECTOR(1, 0, 0);
	const vec3 yAxis = carve::geom::VECTOR(0, 1, 0);
	const ProfileLoops loops = simplifyLoops(profile, params.epsMergePoints);
	addSolids({ &loops, &loops }, { { vec3(), xAxis, yAxis }, { extrusionVector, xAxis, yAxis } }, false, itemData, params);
}

void Sweeper::sweepDisk(const std::vector<vec3>& curvePoints, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, size_t numVerticesPerCircle, double radius, double radiusInner)
{
	if (curvePoints.size() < 2)
	{
		messageCallback("Swept disk: curve has less than 2 points", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	if (radius < MIN_DISK_RADIUS)
	{
		shared_ptr<carve::input::PolylineSetData> polyline = std::make_shared<carve::input::PolylineSetData>();
		polyline->beginPolyline();
		for (const vec3& point : curvePoints)
		{
			polyline->addPolylineIndex(static_cast<int>(polyline->addVertex(point)));
		}
		itemData->m_polylines.push_back(polyline);
		return;
	}
	if (radiusInner >= radius)
	{
		messageCallback("Swept disk: inner radius is not smaller than the outer radius", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		radiusInner = -1;
	}

	ProfileLoops profile;
	for (const double loopRadius : { radius, radiusInner })
	{
		if (loopRadius > MIN_POINT_DISTANCE)
		{
			profile.emplace_back();
			for (size_t ii = 0; ii < std::max<size_t>(numVerticesPerCircle, 3); ++ii)
			{
				const double angle = 2.0 * M_PI * ii / std::max<size_t>(numVerticesPerCircle, 3);
				profile.back().push_back(carve::geom::VECTOR(loopRadius * cos(angle), loopRadius * sin(angle)));
			}
		}
	}
	sweepArea(curvePoints, profile, itemData, params);
}

void Sweeper::sweepArea(const std::vector<vec3>& curvePoints, const ProfileLoops& profile, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, const vec3* referenceDirection)
{
	bool isRing = false;
	const std::vector<Section> sections = computeSections(curvePoints, referenceDirection, isRing);
	if (sections.size() < 2)
	{
		messageCallback("Swept area: curve has no length", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	const ProfileLoops loops = simplifyLoops(profile, params.epsMergePoints);
	addSolids(std::vector<const ProfileLoops*>(sections.size(), &loops), sections, isRing, itemData, params);
}

void Sweeper::revolve(const ProfileLoops& profile, const vec3& axisLocation, const vec3& axisDirection, double angle, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, int numVerticesPerCircle,
	const ProfileLoops* endProfile)
{
	bool isRing = false;
	std::vector<Section> sections = computeSections(axisLocation, axisDirection, angle, numVerticesPerCircle > 0 ? numVerticesPerCircle : getNumVerticesPerCircle(profile, axisLocation, axisDirection), isRing);
	if (sections.empty())
	{
		messageCallback("Revolved area: axis or angle is not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	std::vector<ProfileLoops> profiles = { simplifyLoops(profile, params.epsMergePoints) };
	if (endProfile)
	{
		profiles.push_back(simplifyLoops(*endProfile, params.epsMergePoints));
		if (matchProfiles(profiles))
		{
			if (isRing)
			{
				// the profile is not the same at the begin and at the end
				sections.push_back(Section(sections.front()));
				isRing = false;
			}
			const ProfileLoops first = profiles[0];
			const ProfileLoops last = profiles[1];
			profiles.clear();
			std::vector<const ProfileLoops*> sectionLoops;
			profiles.reserve(sections.size());
			for (size_t ii = 0; ii < sections.size(); ++ii)
			{
				profiles.push_back(interpolate(first, last, static_cast<double>(ii) / (sections.size() - 1)));
				sectionLoops.push_back(&profiles.back());
			}
			addSolids(sectionLoops, sections, isRing, itemData, params);
			return;
		}
		messageCallback("Revolved area: the profiles at the begin and at the end don't match, the second one is ignored", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
	}
	addSolids(std::vector<const ProfileLoops*>(sections.size(), &profiles.front()), sections, isRing, itemData, params);
}

bool Sweeper::matchProfiles(std::vector<ProfileLoops>& profiles)
{
	constexpr size_t MAX_COMBINATIONS = 100000000;
	const size_t numLoops = profiles.empty() ? 0 : profiles.front().size();
	if (std::any_of(profiles.begin(), profiles.end(), [numLoops](const ProfileLoops& loops) { return loops.size() != numLoops; }))
	{
		return false;
	}
	const auto selectPoints = [](const std::vector<vec2>& points, const std::vector<int>& indices)
	{
		std::vector<vec2> result;
		for (const int index : indices)
		{
			result.push_back(points[index]);
		}
		return result;
	};
	for (size_t loopIndex = 0; loopIndex < numLoops; ++loopIndex)
	{
		std::vector<int> indices;		// points of the previous profile, if points have been repeated
		size_t numPreviousPoints = profiles.front()[loopIndex].size();
		for (size_t ii = 1; ii < profiles.size(); ++ii)
		{
			std::vector<vec2>& points = profiles[ii][loopIndex];
			const std::vector<vec2>& previousPoints = profiles[ii - 1][loopIndex];
			alignDirection(previousPoints, points);
			const bool hasSameNumber = points.size() == numPreviousPoints;
			numPreviousPoints = points.size();
			if (!hasSameNumber)
			{
				if (points.empty() || previousPoints.empty() || points.size() > MAX_COMBINATIONS / previousPoints.size())
				{
					return false;
				}
				std::vector<int> previousIndices;
				indices.clear();
				for (const std::pair<int, int>& pair : matchPoints(previousPoints, points))
				{
					previousIndices.push_back(pair.first);
					indices.push_back(pair.second);
				}
				for (size_t jj = 0; jj < ii; ++jj)
				{
					profiles[jj][loopIndex] = selectPoints(profiles[jj][loopIndex], previousIndices);
				}
			}
			if (!indices.empty())
			{
				points = selectPoints(points, indices);
			}
		}
	}
	return true;
}

Sweeper::ProfileLoops Sweeper::interpolate(const ProfileLoops& first, const ProfileLoops& second, double ratio)
{
	ProfileLoops result(first);
	for (size_t ii = 0; ii < std::min(first.size(), second.size()); ++ii)
	{
		for (size_t jj = 0; jj < std::min(first[ii].size(), second[ii].size()); ++jj)
		{
			result[ii][jj] += (second[ii][jj] - first[ii][jj]) * ratio;
		}
	}
	return result;
}

/// \brief getNumVerticesPerCircle: number of sections for a full rotation
int Sweeper::getNumVerticesPerCircle(const ProfileLoops& loops, const vec3& axisLocation, const vec3& axisDirection) const
{
	const vec3 axis = axisDirection.normalized();
	double radius = 0;
	for (const std::vector<vec2>& loop : loops)
	{
		for (const vec2& point : loop)
		{
			radius = std::max(radius, GeomUtils::distancePoint2LineUnitDirection(carve::geom::VECTOR(point.x, point.y, 0), axisLocation, axis));
		}
	}
	return m_geom_settings->getNumVerticesPerCircleWithRadius(radius);
}

bool Sweeper::connectProfiles(const std::vector<ProfileLoops>& profiles, const std::vector<carve::math::Matrix>& placements, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	if (profiles.size() < 2 || profiles.size() != placements.size())
	{
		return false;
	}

	std::vector<ProfileLoops> openLoops(profiles);	// without the closing point
	for (ProfileLoops& loops : openLoops)
	{
		for (std::vector<vec2>& loop : loops)
		{
			GeomUtils::unClosePolygon(loop, params.epsMergePoints);
		}
	}
	if (!matchProfiles(openLoops))
	{
		return false;
	}

	std::vector<const ProfileLoops*> sectionLoops;
	for (const ProfileLoops& loops : openLoops)
	{
		sectionLoops.push_back(&loops);
	}
	addSolids(sectionLoops, getSections(placements), false, itemData, params);
	return true;
}

bool Sweeper::connectPlacements(const ProfileLoops& profile, const std::vector<carve::math::Matrix>& placements, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	if (placements.size() < 2)
	{
		return false;
	}
	const ProfileLoops loops = simplifyLoops(profile, params.epsMergePoints);
	addSolids(std::vector<const ProfileLoops*>(placements.size(), &loops), getSections(placements), false, itemData, params);
	return true;
}

std::vector<Sweeper::Section> Sweeper::getSections(const std::vector<carve::math::Matrix>& placements)
{
	std::vector<Section> sections;
	sections.reserve(placements.size());
	for (const carve::math::Matrix& matrix : placements)
	{
		sections.push_back({ carve::geom::VECTOR(matrix._41, matrix._42, matrix._43), carve::geom::VECTOR(matrix._11, matrix._12, matrix._13), carve::geom::VECTOR(matrix._21, matrix._22, matrix._23) });
	}
	return sections;
}

void Sweeper::extrudeSurface(const ProfileLoops& lines, bool areLinesClosed, const vec3& extrusionVector, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	const vec3 xAxis = carve::geom::VECTOR(1, 0, 0);
	const vec3 yAxis = carve::geom::VECTOR(0, 1, 0);
	addSurface(lines, areLinesClosed, { { vec3(), xAxis, yAxis }, { extrusionVector, xAxis, yAxis } }, false, itemData, params);
}

void Sweeper::revolveSurface(const ProfileLoops& lines, bool areLinesClosed, const vec3& axisLocation, const vec3& axisDirection, double angle, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	bool isRing = false;
	const std::vector<Section> sections = computeSections(axisLocation, axisDirection, angle, getNumVerticesPerCircle(lines, axisLocation, axisDirection), isRing);
	if (sections.empty())
	{
		messageCallback("Surface of revolution: axis is not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	addSurface(lines, areLinesClosed, sections, isRing, itemData, params);
}

std::vector<Sweeper::Section> Sweeper::computeSections(const std::vector<vec3>& curvePoints, const vec3* referenceDirection, bool& isRing)
{
	std::vector<Section> sections;
	std::vector<vec3> points = simplifyCurve(curvePoints);
	const bool isClosed = points.size() > 3 && (points.front() - points.back()).length2() <= MIN_POINT_DISTANCE * MIN_POINT_DISTANCE;
	if (isClosed)
	{
		points.pop_back();
	}
	const size_t numPoints = points.size();
	isRing = false;
	if (numPoints < 2)
	{
		return sections;
	}

	std::vector<vec3> directions;
	for (size_t ii = 0; ii < (isClosed ? numPoints : numPoints - 1); ++ii)
	{
		directions.push_back((points[(ii + 1) % numPoints] - points[ii]).normalized());
	}
	const auto getDirectionBefore = [&](size_t index) -> const vec3& { return index > 0 ? directions[index - 1] : (isClosed ? directions.back() : directions.front()); };
	const auto getDirectionAfter = [&](size_t index) -> const vec3& { return isClosed ? directions[index % numPoints] : directions[std::min(index, directions.size() - 1)]; };

	// the first x-axis is opposite to the first bend
	const vec3& firstDirection = getDirectionBefore(0);
	vec3 xAxis;
	for (size_t ii = 0; ii < numPoints && xAxis.length2() < 1e-8; ++ii)
	{
		xAxis = firstDirection * dot(firstDirection, getDirectionAfter(ii)) - getDirectionAfter(ii);
	}
	if (xAxis.length2() < 1e-8)
	{
		xAxis = cross(firstDirection, carve::geom::VECTOR(0, 0, 1));
		if (xAxis.length2() < 1e-8)
		{
			xAxis = cross(firstDirection, carve::geom::VECTOR(0, 1, 0));
		}
	}

	SectionDirection sectionDirection(firstDirection, xAxis.normalized(), referenceDirection);
	size_t numSectionsFirstPoint = 0;
	for (size_t ii = 0; ii < (isClosed ? numPoints + 1 : numPoints); ++ii)
	{
		const vec3& point = points[ii % numPoints];
		const vec3& before = getDirectionBefore(ii);
		const vec3& after = getDirectionAfter(ii);
		if (dot(before, after) < MIN_COS_BEND)
		{
			sections.push_back({ point, sectionDirection.getXAxis(), sectionDirection.getYAxis() });
			sectionDirection.turnTo(after);
			sections.push_back({ point, sectionDirection.getXAxis(), sectionDirection.getYAxis() });
		}
		else
		{
			// the section lies in the bisecting plane, and is stretched in the direction of the bend
			const vec3 normal = (before + after).normalized();
			sectionDirection.turnTo(normal);
			Section section{ point, sectionDirection.getXAxis(), sectionDirection.getYAxis() };
			const vec3 bend = after - before;
			if (bend.length2() > 1e-16)
			{
				const double stretch = (1.0 / dot(normal, before) - 1.0) / bend.length2();
				section.xAxis += bend * (dot(section.xAxis, bend) * stretch);
				section.yAxis += bend * (dot(section.yAxis, bend) * stretch);
			}
			sections.push_back(section);
			sectionDirection.turnTo(after);
		}
		if (ii == 0)
		{
			numSectionsFirstPoint = sections.size();
		}
	}

	// if a closed curve is not in one plane, the last section can be rotated compared to the first one. Then both sections get a cap
	if (isClosed && (sections.back().xAxis - sections[numSectionsFirstPoint - 1].xAxis).length2() < 1e-12)
	{
		sections.resize(sections.size() - numSectionsFirstPoint);
		isRing = true;
	}
	return sections;
}

std::vector<Sweeper::Section> Sweeper::computeSections(const vec3& axisLocation, const vec3& axisDirection, double angle, int numVerticesPerCircle, bool& isRing)
{
	std::vector<Section> sections;
	if (!(axisDirection.length2() > 1e-12) || !(std::abs(angle) > 1e-9))
	{
		return sections;
	}
	angle = std::min(2.0 * M_PI, std::max(-2.0 * M_PI, angle));
	isRing = std::abs(angle) > 2.0 * M_PI - 1e-6;

	const vec3 axis = axisDirection.normalized();
	const int numSegments = std::max(6, static_cast<int>(std::ceil(numVerticesPerCircle * std::abs(angle) / (2.0 * M_PI) - 0.01)));
	for (int ii = 0; ii < (isRing ? numSegments : numSegments + 1); ++ii)
	{
		const double cosAngle = cos(angle * ii / numSegments);
		const double sinAngle = sin(angle * ii / numSegments);
		const auto rotate = [&](const vec3& direction) { return direction * cosAngle + cross(axis, direction) * sinAngle + axis * (dot(axis, direction) * (1.0 - cosAngle)); };
		sections.push_back({ axisLocation - rotate(axisLocation), rotate(carve::geom::VECTOR(1, 0, 0)), rotate(carve::geom::VECTOR(0, 1, 0)) });
	}
	return sections;
}

void Sweeper::addSolids(const std::vector<const ProfileLoops*>& profiles, const std::vector<Section>& sections, bool isRing, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	const std::vector<ProfileArea> areas = findProfileAreas(*profiles.front());
	if (areas.empty())
	{
		messageCallback("Profile has no area", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}

	for (const ProfileArea& area : areas)
	{
		std::vector<int> loopSizes;
		for (const LoopReference& loop : area)
		{
			loopSizes.push_back(static_cast<int>((*profiles.front())[loop.index].size()));
		}

		SectionMesh mesh(loopSizes, sections.size());
		std::vector<vec2> points;
		vec3 centers[2];
		for (size_t ii = 0; ii < sections.size(); ++ii)
		{
			if (ii == 0 || profiles[ii] != profiles[ii - 1])
			{
				points = collectPoints(*profiles[ii], area);
			}
			const Section& section = sections[ii];
			for (const vec2& point : points)
			{
				mesh.addPoint(section.origin + section.xAxis * point.x + section.yAxis * point.y);
			}
			if (ii < 2)
			{
				const vec2 center = std::accumulate(points.begin(), points.begin() + loopSizes[0], vec2()) / loopSizes[0];
				centers[ii] = section.origin + section.xAxis * center.x + section.yAxis * center.y;
			}
		}

		const bool isReversed = dot(centers[1] - centers[0], cross(sections[0].xAxis, sections[0].yAxis)) < 0;
		mesh.connectSections(true, isRing, isReversed);
		if (!isRing)
		{
			std::vector<int> triangles;
			for (const bool isBegin : { true, false })
			{
				const ProfileLoops* profile = isBegin ? profiles.front() : profiles.back();
				if (loopSizes.size() > 1 && (isBegin || profile != profiles.front()))
				{
					triangles = triangulateArea(collectPoints(*profile, area), loopSizes);
				}
				mesh.addCap(isBegin, triangles, isReversed);
			}
		}
		if (!itemData->addClosedPolyhedron(mesh.getPolyhedron(), params))
		{
			messageCallback("Solid is not closed", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		}
	}
}

void Sweeper::addSurface(const ProfileLoops& lines, bool areLinesClosed, const std::vector<Section>& sections, bool isRing, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params)
{
	for (std::vector<vec2> line : lines)
	{
		GeomUtils::removeDuplicates(line, params.epsMergePoints);
		if (areLinesClosed)
		{
			GeomUtils::unClosePolygon(line, params.epsMergePoints);
		}
		if (line.size() < 2)
		{
			continue;
		}
		SectionMesh mesh({ static_cast<int>(line.size()) }, sections.size());
		for (const Section& section : sections)
		{
			for (const vec2& point : line)
			{
				mesh.addPoint(section.origin + section.xAxis * point.x + section.yAxis * point.y);
			}
		}
		mesh.connectSections(areLinesClosed && line.size() > 2, isRing, false);
		itemData->addOpenPolyhedron(mesh.getPolyhedron(), params);
	}
}
