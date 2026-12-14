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
#include <cstring>
#include <limits>
#include <queue>
#include <tuple>

#include "PolygonTriangulator.h"

namespace
{
	// number of points, from which on the points close to a triangle are found by their order on a z-order curve
	const size_t MIN_POINTS_FOR_Z_ORDER = 60;

	// The effort to add a node to the tree is about the same as for checking a node without the tree so many times
	const size_t EFFORT_FOR_TREE = 50;

	// height of a triangle relative to its length, below which its points are treated as collinear
	const double EPS_COLLINEAR = 1.0e-7;

	// distance between a point and the edge of another loop, relative to the length of the edge, if the point has been on the wrong side of it
	const double MOVED_POINT_DISTANCE = 1.0e-5;

	// relative difference between the area of the triangles and the area of the polygon. If it is greater, the triangles overlap each other
	const double MAX_AREA_ERROR = 1.0e-6;

	// twice the area of the triangle a-b-c, positive if it is counter clockwise
	inline double cross(double ax, double ay, double bx, double by, double cx, double cy)
	{
		return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
	}

	inline double length2(double x, double y)
	{
		return x * x + y * y;
	}

	/// sum of the positive areas of all triangles, beginning with the given index
	double computeArea(const std::vector<vec2>& points, const std::vector<int>& triangles, size_t begin)
	{
		double area = 0;
		for (size_t ii = begin; ii < triangles.size(); ii += 3)
		{
			const vec2& a = points[triangles[ii]];
			const vec2& b = points[triangles[ii + 1]];
			const vec2& c = points[triangles[ii + 2]];
			area += 0.5 * std::abs(cross(a.x, a.y, b.x, b.y, c.x, c.y));
		}
		return area;
	}

	/// \brief LoopAdjuster: the outer boundary and the holes can only be connected to one polygon if they don't intersect each other, and touch each other only at common points.
	/// This is not always the case, for example if two concentric circles are close together, and the corners of the inner polygon are outside of the edges of the outer one
	class LoopAdjuster
	{
	public:
		LoopAdjuster(const std::vector<vec2>& points, const std::vector<int>& loopSizes)
		{
			int point = 0;
			for (const int loopSize : loopSizes)
			{
				std::vector<Corner> loop;
				for (int ii = 0; ii < loopSize; ++ii, ++point)
				{
					loop.push_back({ points[point], point });
				}
				addLoop(loop);
			}
		}

		/// Divides edges at the points of other loops, and moves points that are on the wrong side of another loop
		void adjust(bool canDivideEdges)
		{
			indexEdges();
			std::vector<NewCorner> newCorners;
			for (size_t ii = 0; ii < m_loops.size(); ++ii)
			{
				for (Corner& corner : m_loops[ii])
				{
					if (!findTouchingEdges(ii, corner, canDivideEdges, newCorners))
					{
						moveToRightSide(ii, corner);
					}
				}
			}
			insertCorners(newCorners);
		}

		/// \param indices: index of the point that has been given to the constructor, for each point
		void getLoops(std::vector<vec2>& points, std::vector<int>& loopSizes, std::vector<int>& indices) const
		{
			points.clear();
			loopSizes.clear();
			indices.clear();
			for (const std::vector<Corner>& loop : m_loops)
			{
				for (const Corner& corner : loop)
				{
					points.push_back(corner.position);
					indices.push_back(corner.point);
				}
				loopSizes.push_back(static_cast<int>(loop.size()));
			}
		}

		/// Area of the outer loop without the area of the holes
		double getArea() const
		{
			double area = 0;
			for (const std::vector<Corner>& loop : m_loops)
			{
				for (size_t ii = 1; ii + 1 < loop.size(); ++ii)
				{
					area += 0.5 * cross(loop[0].position.x, loop[0].position.y, loop[ii].position.x, loop[ii].position.y, loop[ii + 1].position.x, loop[ii + 1].position.y);
				}
			}
			return area;
		}

	private:
		struct Corner
		{
			vec2 position;
			int point;
		};

		struct Edge
		{
			size_t loop;
			size_t corner;		// at the start of the edge
		};

		struct NewCorner
		{
			Edge edge;
			double distance;	// from the start of the edge
			Corner corner;
		};

		/// Loops that exist twice are skipped
		void addLoop(std::vector<Corner>& loop)
		{
			const auto isLess = [](const Corner& a, const Corner& b) { return a.position.x != b.position.x ? a.position.x < b.position.x : a.position.y < b.position.y; };
			std::rotate(loop.begin(), std::min_element(loop.begin(), loop.end(), isLess), loop.end());
			const auto isEqual = [](const Corner& a, const Corner& b) { return a.position == b.position; };
			for (size_t ii = 1; ii < m_loops.size(); ++ii)
			{
				if (std::equal(m_loops[ii].begin(), m_loops[ii].end(), loop.begin(), loop.end(), isEqual))
				{
					return;
				}
			}
			m_loops.push_back(loop);
		}

		const vec2& getStart(const Edge& edge) const { return m_loops[edge.loop][edge.corner].position; }
		const vec2& getEnd(const Edge& edge) const { return m_loops[edge.loop][edge.corner + 1 < m_loops[edge.loop].size() ? edge.corner + 1 : 0].position; }

		void indexEdges()
		{
			m_edges.clear();
			std::vector<AxisAlignedBox> boxes;
			for (size_t ii = 0; ii < m_loops.size(); ++ii)
			{
				for (size_t jj = 0; jj < m_loops[ii].size(); ++jj)
				{
					const Edge edge = { ii, jj };
					const vec2& start = getStart(edge);
					const vec2& end = getEnd(edge);
					AxisAlignedBox box;
					box.extend(carve::geom::VECTOR(start.x, start.y, 0.0));
					box.extend(carve::geom::VECTOR(end.x, end.y, 0.0));
					box.addMargin(2.0 * EPS_COLLINEAR * (end - start).length());
					m_edges.push_back(edge);
					boxes.push_back(box);
				}
			}
			m_tree.build(boxes);
		}

		/// Finds all edges of other loops that go through the point. If the point is close to the end of such an edge, it is moved to the end
		/// \return true if the point touches another loop
		bool findTouchingEdges(size_t loop, Corner& corner, bool canDivideEdges, std::vector<NewCorner>& newCorners)
		{
			AxisAlignedBox box;
			box.extend(carve::geom::VECTOR(corner.position.x, corner.position.y, 0.0));
			bool isTouching = false;
			m_tree.query(box, [&](int index)
			{
				const Edge& edge = m_edges[index];
				const vec2& start = getStart(edge);
				const vec2& end = getEnd(edge);
				const vec2 direction = end - start;
				const double length = direction.length();
				if (edge.loop == loop || length == 0)
				{
					return;
				}
				const double tolerance = EPS_COLLINEAR * length;
				const double position = dot(corner.position - start, direction) / length;
				const double area = std::abs(cross(start.x, start.y, end.x, end.y, corner.position.x, corner.position.y));
				const bool isOnEdge = area <= tolerance * length && position >= -tolerance && position <= length + tolerance;	// false for numbers that are not finite
				if (!isOnEdge)
				{
					return;
				}
				if (position <= tolerance || position >= length - tolerance)
				{
					corner.position = position <= tolerance ? start : end;
					isTouching = true;
				}
				else if (canDivideEdges)
				{
					newCorners.push_back({ edge, position, corner });
					isTouching = true;
				}
				else
				{
					corner.position = start + direction * (position / length) + getNormal(edge) * (MOVED_POINT_DISTANCE * length);
				}
			});
			return isTouching;
		}

		/// All points of the other loops have to be inside of the outer loop and outside of the holes. If not, the point is moved to the closest position on the other side
		void moveToRightSide(size_t loop, Corner& corner)
		{
			// The winding number of each loop is the number of its edges that cross a horizontal line from the point to the right
			const vec2 point = corner.position;
			AxisAlignedBox box;
			box.extend(carve::geom::VECTOR(point.x, point.y, 0.0));
			box.max[0] = std::numeric_limits<double>::max();
			std::vector<std::pair<size_t, int> > crossings;		// loop and direction
			m_tree.query(box, [&](int index)
			{
				const Edge& edge = m_edges[index];
				const vec2& start = getStart(edge);
				const vec2& end = getEnd(edge);
				if (edge.loop != loop && (start.y > point.y) != (end.y > point.y) && (cross(start.x, start.y, end.x, end.y, point.x, point.y) > 0) == (end.y > start.y))
				{
					crossings.push_back({ edge.loop, end.y > start.y ? 1 : -1 });
				}
			});
			std::sort(crossings.begin(), crossings.end());

			std::vector<size_t> wrongLoops;
			if (loop != 0 && (crossings.empty() || crossings[0].first != 0))
			{
				wrongLoops.push_back(0);
			}
			for (size_t ii = 0; ii < crossings.size();)
			{
				const size_t otherLoop = crossings[ii].first;
				int windingNumber = 0;
				for (; ii < crossings.size() && crossings[ii].first == otherLoop; ++ii)
				{
					windingNumber += crossings[ii].second;
				}
				if (windingNumber != (otherLoop == 0 ? 1 : 0))
				{
					wrongLoops.push_back(otherLoop);
				}
			}
			if (!wrongLoops.empty())
			{
				corner.position = findClosestPosition(wrongLoops[0], point);
			}
		}

		/// Returns the closest point of a loop, moved a little to the side where the area of the polygon is
		vec2 findClosestPosition(size_t loop, const vec2& point) const
		{
			const size_t numCorners = m_loops[loop].size();
			double minDistance2 = std::numeric_limits<double>::max();
			vec2 result = point;
			for (size_t ii = 0; ii < numCorners; ++ii)
			{
				const Edge edge = { loop, ii };
				const vec2& start = getStart(edge);
				const vec2 direction = getEnd(edge) - start;
				const double length = direction.length();
				if (length == 0)
				{
					continue;
				}
				const double position = std::min(std::max(dot(point - start, direction) / length, 0.0), length);
				const vec2 closest = start + direction * (position / length);
				const double distance2 = (point - closest).length2();
				if (distance2 < minDistance2)
				{
					minDistance2 = distance2;
					vec2 normal = getNormal(edge);
					if (position == 0 || position == length)
					{
						// at a corner
						const size_t otherEdge = position == 0 ? (ii > 0 ? ii - 1 : numCorners - 1) : (ii + 1 < numCorners ? ii + 1 : 0);
						normal = normal + getNormal({ loop, otherEdge });
					}
					result = closest + normal * (MOVED_POINT_DISTANCE * length);
				}
			}
			return result;
		}

		/// Direction to the area of the polygon, which is on the left side of all edges
		vec2 getNormal(const Edge& edge) const
		{
			const vec2 direction = getEnd(edge) - getStart(edge);
			const double length = direction.length();
			return length > 0 ? carve::geom::VECTOR(-direction.y / length, direction.x / length) : carve::geom::VECTOR(0.0, 0.0);
		}

		void insertCorners(std::vector<NewCorner>& newCorners)
		{
			std::sort(newCorners.begin(), newCorners.end(), [](const NewCorner& a, const NewCorner& b)
			{
				return std::tie(a.edge.loop, a.edge.corner, a.distance, a.corner.point) < std::tie(b.edge.loop, b.edge.corner, b.distance, b.corner.point);
			});
			for (size_t begin = 0, end = 0; begin < newCorners.size(); begin = end)
			{
				const size_t loop = newCorners[begin].edge.loop;
				std::vector<Corner> corners;
				for (size_t ii = 0; ii < m_loops[loop].size(); ++ii)
				{
					corners.push_back(m_loops[loop][ii]);
					for (; end < newCorners.size() && newCorners[end].edge.loop == loop && newCorners[end].edge.corner == ii; ++end)
					{
						corners.push_back(newCorners[end].corner);
					}
				}
				m_loops[loop].swap(corners);
			}
		}

		std::vector<std::vector<Corner> > m_loops;		// the first one is the outer boundary
		std::vector<Edge> m_edges;
		BoxTree m_tree;
	};
}

void PolygonTriangulator::triangulate(const std::vector<vec2>& points, const std::vector<int>& loopSizes, std::vector<int>& triangles, bool canDivideEdges)
{
	const size_t begin = triangles.size();
	triangulateLoops(points, loopSizes, triangles);
	if (loopSizes.size() < 2 || triangles.size() == begin)
	{
		return;
	}

	double polygonArea = 0;
	size_t loopBegin = 0;
	for (const int loopSize : loopSizes)
	{
		for (size_t ii = loopBegin + 1; ii + 1 < loopBegin + loopSize; ++ii)
		{
			polygonArea += 0.5 * cross(points[loopBegin].x, points[loopBegin].y, points[ii].x, points[ii].y, points[ii + 1].x, points[ii + 1].y);
		}
		loopBegin += loopSize;
	}
	double area = computeArea(points, triangles, begin);
	if (area - polygonArea <= MAX_AREA_ERROR * area)
	{
		return;
	}

	// The loops touch or intersect each other
	LoopAdjuster adjuster(points, loopSizes);
	for (int attempt = 0; attempt < 2 && area - adjuster.getArea() > MAX_AREA_ERROR * area; ++attempt)
	{
		adjuster.adjust(canDivideEdges);
		std::vector<vec2> adjustedPoints;
		std::vector<int> adjustedSizes;
		std::vector<int> indices;
		adjuster.getLoops(adjustedPoints, adjustedSizes, indices);
		std::vector<int> adjustedTriangles;
		triangulateLoops(adjustedPoints, adjustedSizes, adjustedTriangles);
		for (int& index : adjustedTriangles)
		{
			index = indices[index];
		}
		const double adjustedArea = computeArea(points, adjustedTriangles, 0);
		if (adjustedArea < area && adjustedTriangles.size() > 0)
		{
			area = adjustedArea;
			triangles.resize(begin);
			for (size_t ii = 0; ii < adjustedTriangles.size(); ii += 3)
			{
				const int* corners = &adjustedTriangles[ii];
				if (corners[0] != corners[1] && corners[1] != corners[2] && corners[2] != corners[0])
				{
					triangles.insert(triangles.end(), corners, corners + 3);
				}
			}
		}
	}
}

void PolygonTriangulator::triangulateLoops(const std::vector<vec2>& points, const std::vector<int>& loopSizes, std::vector<int>& triangles)
{
	if (loopSizes.empty() || loopSizes[0] < 3)
	{
		return;
	}

	if (loopSizes.size() == 1 && loopSizes[0] == 3)
	{
		triangles.insert(triangles.end(), { 0, 1, 2 });
		return;
	}

	m_nodes.clear();
	m_numIndexed = 0;
	int loopBegin = loopSizes[0];
	const int outer = addLoop(points, 0, loopBegin, true);
	std::vector<int> holes;
	for (size_t ii = 1; ii < loopSizes.size(); ++ii)
	{
		if (loopSizes[ii] > 0)
		{
			holes.push_back(addLoop(points, loopBegin, loopBegin + loopSizes[ii], false));
		}
		loopBegin += loopSizes[ii];
	}

	if (holes.size() > 0)
	{
		sortNodes(connectHoles(outer, holes));
	}
	cutOffEars(triangles);
}

/// \brief cutOffEars: divides the polygon without holes into triangles
void PolygonTriangulator::cutOffEars(std::vector<int>& triangles)
{
	m_blockedCorners.clear();
	m_cornerStates.assign(m_nodes.size(), NOT_CHECKED);
	m_useZOrder = m_nodes.size() > MIN_POINTS_FOR_Z_ORDER;
	if (m_useZOrder)
	{
		sortByZOrder();
	}

	triangles.reserve(triangles.size() + (m_nodes.size() - 2) * 3);
	int start = 0;
	for (size_t numRemaining = m_nodes.size(); numRemaining > 3; --numRemaining)
	{
		int ear = findEar(start, false);
		if (ear < 0)
		{
			ear = findEar(start, true);	// allow also very thin triangles
		}
		if (ear < 0)
		{
			// The polygon has no area, or it intersects itself. Continue with the smallest triangle, to use all edges of the boundary anyway
			ear = findSmallestTriangle(start);
		}

		addTriangle(ear, triangles);
		start = m_nodes[m_nodes[ear].next].next;	// skipping the next corner leads to less thin triangles
		removeNode(ear);
	}
	addTriangle(start, triangles);
}

/// \brief addTriangle: adds the triangle of a corner, if it has three different points. Connections between the outer boundary and holes contain the same point twice
void PolygonTriangulator::addTriangle(int corner, std::vector<int>& triangles) const
{
	const Node& b = m_nodes[corner];
	const Node& a = m_nodes[b.prev];
	const Node& c = m_nodes[b.next];
	if (a.point != b.point && b.point != c.point && c.point != a.point)
	{
		triangles.insert(triangles.end(), { a.point, b.point, c.point });
	}
}

int PolygonTriangulator::addLoop(const std::vector<vec2>& points, int begin, int end, bool isConnected)
{
	const int first = int(m_nodes.size());
	const int last = first + end - begin - 1;
	for (int ii = begin; ii < end; ++ii)
	{
		const int node = int(m_nodes.size());
		m_nodes.push_back({ points[ii].x, points[ii].y, ii, node == first ? last : node - 1, node == last ? first : node + 1, isConnected });
	}
	return first;
}

/// \brief connectHoles: connects each hole to the outer polygon with a pair of edges, or at a common point, so that there is only one loop
/// \return the start of the loop
int PolygonTriangulator::connectHoles(int start, std::vector<int>& holes)
{
	for (int& hole : holes)
	{
		// find the leftmost point of the hole
		int leftmost = hole;
		for (int node = m_nodes[hole].next; node != hole; node = m_nodes[node].next)
		{
			if (m_nodes[node].x < m_nodes[leftmost].x || (m_nodes[node].x == m_nodes[leftmost].x && m_nodes[node].y < m_nodes[leftmost].y))
			{
				leftmost = node;
			}
		}
		hole = leftmost;
	}

	// from left to right, so that holes are connected to the outer polygon or to a hole that is already connected
	std::sort(holes.begin(), holes.end(), [this](int a, int b)
	{
		const Node& nodeA = m_nodes[a];
		const Node& nodeB = m_nodes[b];
		return nodeA.x != nodeB.x ? nodeA.x < nodeB.x : (nodeA.y != nodeB.y ? nodeA.y < nodeB.y : a < b);
	});

	const std::vector<std::pair<double, double> > commonPoints = findCommonPoints();
	size_t numChecked = 0;
	for (int hole : holes)
	{
		// new nodes are not in the tree. It is created again as soon as that is less effort than to check these nodes for each hole
		numChecked += m_nodes.size() - m_numIndexed;
		if (numChecked > EFFORT_FOR_TREE * m_nodes.size())
		{
			indexEdges();
			numChecked = 0;
		}

		int holeNode = hole;
		int node = -1;
		if (commonPoints.size() > 0)
		{
			do
			{
				if (std::binary_search(commonPoints.begin(), commonPoints.end(), std::make_pair(m_nodes[holeNode].x, m_nodes[holeNode].y)))
				{
					node = findCommonPoint(m_nodes[holeNode]);
				}
				holeNode = node < 0 ? m_nodes[holeNode].next : holeNode;
			} while (node < 0 && holeNode != hole);
		}
		if (node < 0)
		{
			node = findBridge(hole);
		}

		const int copy = connectNodes(node, holeNode);
		for (int ii = copy; ii != node; ii = m_nodes[ii].next)
		{
			m_nodes[ii].isConnected = true;
		}
		if (node == start)
		{
			start = copy;
		}
	}
	return start;
}

/// \brief findCommonPoints: positions that are used by several nodes, in ascending order. Loops can touch each other at a corner
std::vector<std::pair<double, double> > PolygonTriangulator::findCommonPoints() const
{
	std::vector<std::pair<double, double> > sorted;
	sorted.reserve(m_nodes.size());
	for (const Node& node : m_nodes)
	{
		sorted.push_back({ node.x, node.y });
	}
	std::sort(sorted.begin(), sorted.end());

	std::vector<std::pair<double, double> > common;
	for (size_t ii = 1; ii < sorted.size(); ++ii)
	{
		if (sorted[ii] == sorted[ii - 1] && (common.empty() || common.back() != sorted[ii]))
		{
			common.push_back(sorted[ii]);
		}
	}
	return common;
}

/// \brief visitConnectedEdges: calls the function for at least all edges of the polygon and of the connected holes that overlap the box. An edge is given by the node at its start
template<typename Function>
void PolygonTriangulator::visitConnectedEdges(const AxisAlignedBox& box, Function function) const
{
	const auto visit = [this, &function](int node)
	{
		if (m_nodes[node].isConnected)
		{
			function(node);
		}
	};
	if (m_numIndexed > 0)
	{
		m_tree.query(box, visit);
	}
	for (size_t ii = m_numIndexed; ii < m_nodes.size(); ++ii)
	{
		visit(int(ii));
	}
}

/// \brief findCommonPoint: finds a corner of the polygon that touches the hole at the given node
int PolygonTriangulator::findCommonPoint(const Node& holeNode) const
{
	const Node& next = m_nodes[holeNode.next];
	int result = -1;
	visitConnectedEdges(createBox(holeNode.x, holeNode.y, holeNode.x, holeNode.y), [&](int index)
	{
		if (isSamePosition(m_nodes[index], holeNode) && isInsideCorner(index, next.x, next.y) && (result < 0 || isCloserCorner(index, result, next.x, next.y)))
		{
			result = index;
		}
	});
	return result;
}

/// \brief findBridge: finds a point of the polygon that is visible from the leftmost point of the hole
int PolygonTriangulator::findBridge(int hole) const
{
	const double holeX = m_nodes[hole].x;
	const double holeY = m_nodes[hole].y;

	// Find the closest edge to the left. If there is a tree, the search begins close to the hole
	double edgeX = -std::numeric_limits<double>::max();
	int bridge = -1;
	const double size = std::max(m_indexBox.max[0] - m_indexBox.min[0], m_indexBox.max[1] - m_indexBox.min[1]);
	for (double distance = m_numIndexed > 0 ? size / std::sqrt(double(m_numIndexed)) : std::numeric_limits<double>::infinity(); ; distance *= 4.0)
	{
		const double minX = holeX - distance;
		visitConnectedEdges(createBox(minX, holeY, holeX, holeY), [&](int index)
		{
			const Node& node = m_nodes[index];
			const Node& next = m_nodes[node.next];
			if (holeY <= node.y && holeY >= next.y && node.y != next.y)
			{
				const double x = holeY == next.y ? next.x : node.x + (holeY - node.y) * (next.x - node.x) / (next.y - node.y);
				if (x <= holeX && x > edgeX)
				{
					edgeX = x;
					bridge = node.x < next.x ? index : node.next;
				}
			}
		});
		if (edgeX >= minX || !(minX > m_indexBox.min[0]))
		{
			break;
		}
	}

	if (bridge < 0)
	{
		// the hole is outside of the polygon. Connect the closest point
		bridge = 0;
		double minDistance2 = std::numeric_limits<double>::max();
		for (size_t ii = 0; ii < m_nodes.size(); ++ii)
		{
			const double distance2 = length2(m_nodes[ii].x - holeX, m_nodes[ii].y - holeY);
			if (m_nodes[ii].isConnected && distance2 < minDistance2)
			{
				minDistance2 = distance2;
				bridge = int(ii);
			}
		}
		return bridge;
	}
	if (edgeX == holeX)
	{
		// the hole touches the edge
		return bridge;
	}

	// The end point of the edge is visible if there are no points in the triangle hole - intersection - end point. Otherwise, the point with the smallest angle to the ray is visible.
	// If there are several points on the line to the hole, only the closest one is visible
	const double bridgeX = m_nodes[bridge].x;
	const double bridgeY = m_nodes[bridge].y;
	const bool isAbove = bridgeY > holeY;
	const double tolerance = EPS_COLLINEAR * length2(bridgeX - holeX, bridgeY - holeY);
	double minSlope = std::numeric_limits<double>::max();
	AxisAlignedBox triangleBox = createBox(bridgeX, bridgeY, holeX, holeY);
	triangleBox.addMargin(EPS_COLLINEAR * triangleBox.diagonal());
	visitConnectedEdges(triangleBox, [&](int nodeIndex)
	{
		const Node& node = m_nodes[nodeIndex];
		if (node.x >= bridgeX && node.x < holeX)
		{
			const double cross1 = cross(holeX, holeY, edgeX, holeY, node.x, node.y);
			const double cross2 = cross(edgeX, holeY, bridgeX, bridgeY, node.x, node.y);
			const double cross3 = cross(bridgeX, bridgeY, holeX, holeY, node.x, node.y);
			const bool isInside = isAbove ? (cross1 <= 0 && cross2 <= 0 && cross3 <= tolerance) : (cross1 >= 0 && cross2 >= 0 && cross3 >= -tolerance);
			if (isInside && isInsideCorner(nodeIndex, holeX, holeY))
			{
				const double slope = std::abs(holeY - node.y) / (holeX - node.x);
				const double toleranceSlope = EPS_COLLINEAR * (1.0 + slope);
				const bool isCloser = node.x > m_nodes[bridge].x || (isSamePosition(node, m_nodes[bridge]) && isCloserCorner(nodeIndex, bridge, holeX, holeY));
				if (slope < minSlope - toleranceSlope || (slope <= minSlope + toleranceSlope && isCloser))
				{
					minSlope = slope;
					bridge = nodeIndex;
				}
			}
		}
	});
	return bridge;
}

/// \brief getPrevPoint: returns the previous node that has another position. Adjacent nodes have the same position where loops touch each other
const PolygonTriangulator::Node& PolygonTriangulator::getPrevPoint(int nodeIndex) const
{
	int prev = m_nodes[nodeIndex].prev;
	while (prev != nodeIndex && isSamePosition(m_nodes[prev], m_nodes[nodeIndex]))
	{
		prev = m_nodes[prev].prev;
	}
	return m_nodes[prev];
}

/// \brief getNextPoint: returns the next node that has another position
const PolygonTriangulator::Node& PolygonTriangulator::getNextPoint(int nodeIndex) const
{
	int next = m_nodes[nodeIndex].next;
	while (next != nodeIndex && isSamePosition(m_nodes[next], m_nodes[nodeIndex]))
	{
		next = m_nodes[next].next;
	}
	return m_nodes[next];
}

/// \brief isCloserCorner: compares two corners at the same position. A line from there to the given point can only be connected to the corner with the edge that comes next to the right of this line
bool PolygonTriangulator::isCloserCorner(int corner, int otherCorner, double x, double y) const
{
	const Node& node = m_nodes[corner];
	const Node& next = getNextPoint(corner);
	const Node& otherNext = getNextPoint(otherCorner);
	const auto isRightOfLine = [&](const Node& point)
	{
		const double side = cross(node.x, node.y, x, y, point.x, point.y);
		return side < 0 || (side == 0 && (point.x - node.x) * (x - node.x) + (point.y - node.y) * (y - node.y) > 0);
	};
	const bool isRight = isRightOfLine(next);
	return isRight != isRightOfLine(otherNext) ? isRight : cross(node.x, node.y, next.x, next.y, otherNext.x, otherNext.y) < 0;
}

/// \brief isInsideCorner: checks if the line from the node to the given point starts inside of the polygon
bool PolygonTriangulator::isInsideCorner(int nodeIndex, double x, double y) const
{
	const Node& node = m_nodes[nodeIndex];
	const Node& prev = getPrevPoint(nodeIndex);
	const Node& next = getNextPoint(nodeIndex);
	const bool leftOfPrev = cross(prev.x, prev.y, node.x, node.y, x, y) >= 0;
	const bool leftOfNext = cross(node.x, node.y, next.x, next.y, x, y) >= 0;
	const bool isConvex = cross(prev.x, prev.y, node.x, node.y, next.x, next.y) > 0;
	return isConvex ? leftOfPrev && leftOfNext : leftOfPrev || leftOfNext;
}

/// \brief connectNodes: inserts the loop of b into the loop of a, so that it goes from a copy of a to b, around its loop, and from a copy of b to a. The edges that start at a and b stay the same
/// \return the copy of a
int PolygonTriangulator::connectNodes(int a, int b)
{
	const int copyA = int(m_nodes.size());
	const int copyB = copyA + 1;
	const int prevA = m_nodes[a].prev;
	const int prevB = m_nodes[b].prev;
	m_nodes.push_back(m_nodes[a]);
	m_nodes.push_back(m_nodes[b]);

	m_nodes[prevA].next = copyA;
	m_nodes[copyA].next = b;
	m_nodes[b].prev = copyA;
	m_nodes[prevB].next = copyB;
	m_nodes[copyB].prev = prevB;
	m_nodes[copyB].next = a;
	m_nodes[a].prev = copyB;
	return copyA;
}

/// \brief sortNodes: changes the indices of the nodes to their order along the loop
void PolygonTriangulator::sortNodes(int start)
{
	const int numNodes = int(m_nodes.size());
	m_sortedNodes.clear();
	m_sortedNodes.reserve(numNodes);
	for (int ii = 0, node = start; ii < numNodes; ++ii, node = m_nodes[node].next)
	{
		m_sortedNodes.push_back(m_nodes[node]);
		m_sortedNodes.back().prev = ii > 0 ? ii - 1 : numNodes - 1;
		m_sortedNodes.back().next = ii + 1 < numNodes ? ii + 1 : 0;
	}
	std::swap(m_nodes, m_sortedNodes);
}

/// \brief indexEdges: creates the tree with all edges
void PolygonTriangulator::indexEdges()
{
	m_boxes.clear();
	m_indexBox = AxisAlignedBox();
	for (const Node& node : m_nodes)
	{
		const Node& end = m_nodes[node.next];
		m_boxes.push_back(createBox(node.x, node.y, end.x, end.y));
		m_indexBox.extend(m_boxes.back());
	}
	m_tree.build(m_boxes);
	m_numIndexed = m_nodes.size();
}

void PolygonTriangulator::sortByZOrder()
{
	double maxX = m_nodes[0].x;
	double maxY = m_nodes[0].y;
	m_minX = maxX;
	m_minY = maxY;
	for (const Node& node : m_nodes)
	{
		m_minX = std::min(m_minX, node.x);
		m_minY = std::min(m_minY, node.y);
		maxX = std::max(maxX, node.x);
		maxY = std::max(maxY, node.y);
	}
	const double size = std::max(maxX - m_minX, maxY - m_minY);
	m_scaleZOrder = size > 0 ? 32767.0 / size : 0;

	std::vector<std::pair<unsigned int, int> > sorted(m_nodes.size());
	for (size_t ii = 0; ii < m_nodes.size(); ++ii)
	{
		m_nodes[ii].zOrder = computeZOrder(m_nodes[ii].x, m_nodes[ii].y);
		sorted[ii] = { m_nodes[ii].zOrder, int(ii) };
	}
	std::sort(sorted.begin(), sorted.end());
	for (size_t ii = 0; ii < sorted.size(); ++ii)
	{
		m_nodes[sorted[ii].second].prevZ = ii > 0 ? sorted[ii - 1].second : -1;
		m_nodes[sorted[ii].second].nextZ = ii + 1 < sorted.size() ? sorted[ii + 1].second : -1;
	}
}

unsigned int PolygonTriangulator::computeZOrder(double x, double y) const
{
	const auto spreadBits = [](unsigned int value)
	{
		value = (value | (value << 8)) & 0x00FF00FF;
		value = (value | (value << 4)) & 0x0F0F0F0F;
		value = (value | (value << 2)) & 0x33333333;
		value = (value | (value << 1)) & 0x55555555;
		return value;
	};
	const unsigned int gridX = static_cast<unsigned int>((x - m_minX) * m_scaleZOrder);
	const unsigned int gridY = static_cast<unsigned int>((y - m_minY) * m_scaleZOrder);
	return spreadBits(gridX) | (spreadBits(gridY) << 1);
}

AxisAlignedBox PolygonTriangulator::createBox(double x1, double y1, double x2, double y2)
{
	AxisAlignedBox box;
	box.extend(carve::geom::VECTOR(x1, y1, 0.0));
	box.extend(carve::geom::VECTOR(x2, y2, 0.0));
	return box;
}

/// \brief findEar: finds the first corner that can be cut off, in the order of the loop
/// \param exact: if false, the corner needs to have a noticeable angle, and points that are very close to the new edge are treated as points on that edge
/// \return -1 if there is none
int PolygonTriangulator::findEar(int start, bool exact)
{
	const CornerState state = exact ? NOT_CHECKED_EXACTLY : NOT_CHECKED;
	for (int corner = findCorner(start, state); corner >= 0; corner = findCorner(corner, state))
	{
		const int obstacleIndex = findObstacle(corner, exact);
		if (obstacleIndex < 0)
		{
			return corner;
		}

		// it is not necessary to check it again before its neighbors change, or the obstacle is removed
		m_cornerStates[corner] = exact ? BLOCKED : NOT_CHECKED_EXACTLY;
		if (obstacleIndex != corner)
		{
			Node& obstacle = m_nodes[obstacleIndex];
			int& first = isSamePosition(obstacle, m_nodes[corner]) ? obstacle.touchingCorners : obstacle.blockedCorners;
			m_blockedCorners.push_back({ corner, first });
			first = int(m_blockedCorners.size()) - 1;
		}
	}
	return -1;
}

int PolygonTriangulator::findSmallestTriangle(int start) const
{
	double minArea = std::numeric_limits<double>::max();
	int result = start;
	int node = start;
	do
	{
		const Node& b = m_nodes[node];
		const Node& a = m_nodes[b.prev];
		const Node& c = m_nodes[b.next];
		const double area = std::abs(cross(a.x, a.y, b.x, b.y, c.x, c.y));
		if (area < minArea)
		{
			minArea = area;
			result = node;
		}
		node = b.next;
	} while (node != start);
	return result;
}

/// \brief findCorner: finds the first corner with the given state, in the order of the loop
int PolygonTriangulator::findCorner(int start, CornerState state) const
{
	const CornerState* begin = m_cornerStates.data();
	const int numNodes = int(m_cornerStates.size());
	for (int ii = start; ii < numNodes && ii < start + 4; ++ii)
	{
		if (begin[ii] == state)
		{
			return ii;
		}
	}
	const void* corner = std::memchr(begin + start, state, numNodes - start);
	if (!corner)
	{
		corner = std::memchr(begin, state, start);
	}
	return corner ? int(static_cast<const CornerState*>(corner) - begin) : -1;
}

/// \brief findObstacle: finds the reason why a corner can't be cut off
/// \return a node in the triangle of the corner, the corner itself if its angle is not convex, or -1 if it can be cut off
int PolygonTriangulator::findObstacle(int corner, bool exact) const
{
	const Node& b = m_nodes[corner];
	const Node& a = m_nodes[b.prev];
	const Node& c = m_nodes[b.next];
	if (isSamePosition(a, c) || isSamePosition(a, b) || isSamePosition(b, c))
	{
		// The remaining polygon goes from a to b and back, or it has the same point twice. This happens where a hole is connected to another part of the boundary
		return -1;
	}

	const double area = cross(a.x, a.y, b.x, b.y, c.x, c.y);
	const double minArea = exact ? 0.0 : EPS_COLLINEAR * std::max(length2(b.x - a.x, b.y - a.y), length2(c.x - b.x, c.y - b.y));
	if (area <= minArea)
	{
		return corner;
	}

	if (!m_useZOrder)
	{
		for (int node = c.next; node != b.prev; node = m_nodes[node].next)
		{
			if (isBlocked(m_nodes[node], a, b, c, exact))
			{
				return node;
			}
		}
		return -1;
	}

	const double tolerance = exact ? 0.0 : EPS_COLLINEAR * std::sqrt(length2(c.x - a.x, c.y - a.y));
	const double minX = std::min(a.x, std::min(b.x, c.x)) - tolerance;
	const double minY = std::min(a.y, std::min(b.y, c.y)) - tolerance;
	const double maxX = std::max(a.x, std::max(b.x, c.x)) + tolerance;
	const double maxY = std::max(a.y, std::max(b.y, c.y)) + tolerance;
	const unsigned int minZ = computeZOrder(std::max(minX, m_minX), std::max(minY, m_minY));
	const unsigned int maxZ = computeZOrder(maxX, maxY);
	for (int node = b.prevZ; node >= 0 && m_nodes[node].zOrder >= minZ; node = m_nodes[node].prevZ)
	{
		const Node& other = m_nodes[node];
		if (other.x >= minX && other.x <= maxX && other.y >= minY && other.y <= maxY && isBlocked(other, a, b, c, exact))
		{
			return node;
		}
	}
	for (int node = b.nextZ; node >= 0 && m_nodes[node].zOrder <= maxZ; node = m_nodes[node].nextZ)
	{
		const Node& other = m_nodes[node];
		if (other.x >= minX && other.x <= maxX && other.y >= minY && other.y <= maxY && isBlocked(other, a, b, c, exact))
		{
			return node;
		}
	}
	return -1;
}

/// \brief isBlocked: checks if the node is inside or on the edges of the triangle a-b-c
bool PolygonTriangulator::isBlocked(const Node& node, const Node& a, const Node& b, const Node& c, bool exact) const
{
	if (cross(a.x, a.y, b.x, b.y, node.x, node.y) < 0 || cross(b.x, b.y, c.x, c.y, node.x, node.y) < 0)
	{
		return false;
	}
	const double tolerance = exact ? 0.0 : EPS_COLLINEAR * length2(c.x - a.x, c.y - a.y);
	if (cross(c.x, c.y, a.x, a.y, node.x, node.y) < -tolerance)
	{
		return false;
	}

	if (isSamePosition(node, b))
	{
		// Another part of the polygon touches the corner. It is in the way if it goes through the triangle, or back along both edges of the corner
		const Node& prev = m_nodes[node.prev];
		const Node& next = m_nodes[node.next];
		const double prevLeftOfAB = cross(a.x, a.y, b.x, b.y, prev.x, prev.y);
		const double prevLeftOfBC = cross(b.x, b.y, c.x, c.y, prev.x, prev.y);
		const double nextLeftOfAB = cross(a.x, a.y, b.x, b.y, next.x, next.y);
		const double nextLeftOfBC = cross(b.x, b.y, c.x, c.y, next.x, next.y);
		return (prevLeftOfAB > 0 && prevLeftOfBC > 0) || (nextLeftOfAB > 0 && nextLeftOfBC > 0) || (prevLeftOfAB >= 0 && prevLeftOfBC >= 0 && nextLeftOfAB >= 0 && nextLeftOfBC >= 0);
	}

	// Parts of the polygon that touch one of the other corners can't cross the triangle without crossing one of the edges a-b or b-c
	return !isSamePosition(node, a) && !isSamePosition(node, c);
}

/// \brief releaseCorners: all corners in a list of m_blockedCorners have to be checked again
void PolygonTriangulator::releaseCorners(int firstCorner)
{
	for (int ii = firstCorner; ii >= 0; ii = m_blockedCorners[ii].next)
	{
		const int corner = m_blockedCorners[ii].node;
		if (m_nodes[corner].next >= 0)
		{
			m_cornerStates[corner] = NOT_CHECKED;
		}
	}
}

void PolygonTriangulator::removeNode(int nodeIndex)
{
	Node& node = m_nodes[nodeIndex];
	const int neighbors[2] = { node.prev, node.next };
	m_nodes[node.prev].next = node.next;
	m_nodes[node.next].prev = node.prev;
	node.next = -1;
	if (node.prevZ >= 0)
	{
		m_nodes[node.prevZ].nextZ = node.nextZ;
	}
	if (node.nextZ >= 0)
	{
		m_nodes[node.nextZ].prevZ = node.prevZ;
	}
	m_cornerStates[nodeIndex] = BLOCKED;
	releaseCorners(node.blockedCorners);
	releaseCorners(node.touchingCorners);
	for (const int neighbor : neighbors)
	{
		m_cornerStates[neighbor] = NOT_CHECKED;
		releaseCorners(m_nodes[neighbor].touchingCorners);
		m_nodes[neighbor].touchingCorners = -1;
	}
}

void PolygonTriangulator::triangulateCurvedLoop(const std::vector<vec3>& points, std::vector<int>& triangles)
{
	struct Corner
	{
		double cosAngle;
		int point;
		bool operator<(const Corner& other) const { return cosAngle != other.cosAngle ? cosAngle < other.cosAngle : point > other.point; }
	};

	const int numPoints = int(points.size());
	std::vector<int> prev(numPoints);
	std::vector<int> next(numPoints);
	std::vector<double> cosAngles(numPoints);
	std::priority_queue<Corner> corners;
	const auto updateCorner = [&](int point)
	{
		const vec3 a = points[prev[point]] - points[point];
		const vec3 b = points[next[point]] - points[point];
		const double lengths = a.length() * b.length();
		cosAngles[point] = lengths > 0 ? dot(a, b) / lengths : 1.0;
		corners.push({ cosAngles[point], point });
	};
	for (int ii = 0; ii < numPoints; ++ii)
	{
		prev[ii] = ii > 0 ? ii - 1 : numPoints - 1;
		next[ii] = ii + 1 < numPoints ? ii + 1 : 0;
	}
	for (int ii = 0; ii < numPoints; ++ii)
	{
		updateCorner(ii);
	}

	for (int numRemaining = numPoints; numRemaining > 2 && !corners.empty();)
	{
		const Corner corner = corners.top();
		corners.pop();
		if (next[corner.point] < 0 || corner.cosAngle != cosAngles[corner.point])
		{
			// the point has been removed, or has got another neighbor
			continue;
		}
		const int before = prev[corner.point];
		const int after = next[corner.point];
		triangles.insert(triangles.end(), { before, corner.point, after });
		next[before] = after;
		prev[after] = before;
		next[corner.point] = -1;
		--numRemaining;
		updateCorner(before);
		updateCorner(after);
	}
}
