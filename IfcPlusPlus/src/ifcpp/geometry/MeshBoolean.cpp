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
#include <limits>
#include <numeric>

#include "MeshBoolean.h"

namespace
{
	using HalfEdge = PolygonMesh::HalfEdge;
	using Face = PolygonMesh::Face;

	// Distance in multiples of the tolerance, by which faces of the second mesh are moved if they are in the same plane as a face of the first mesh. It has to be lower than the tolerance for the
	// simplification of the result: other parts of the first mesh can be between the original and the moved plane. They become thin parts of the result, which are removed then
	const double FLUSH_FACE_OFFSET = 1.5;

	// A_MINUS_B: faces of the second mesh are also moved if they are inside of the first mesh and closer to its surface than this distance [m]. Otherwise a very thin layer would be left in front of an
	// opening, because of coordinates with a low precision. The distance is limited by the average thickness of the first mesh
	const double MAX_LAYER_THICKNESS = 5.0e-5;
	const double MAX_RELATIVE_LAYER_THICKNESS = 0.01;

	// Points where moved faces meet other faces at a small angle can move by a multiple of the distance of the faces
	const double MAX_POINT_MOVEMENT = 10.0;

	const double RESULT_TOLERANCE = 2.0;

	// An edge of B is only extended to the surface of A if the distance is bigger than this multiple of the tolerance. Otherwise points that are exactly in the surface would be moved by rounding errors
	const double MIN_EXTENSION = 0.1;

	// cosine of the biggest angle between faces that are treated as faces in the same plane
	const double COS_MAX_ANGLE_FLUSH = 0.999;

	// number of faces, from which on a tree is faster than checking all bounding boxes
	const size_t MIN_FACES_FOR_TREE = 16;

	/// Interpolates y and z on an edge at a given x, which is between start and end. The result is never outside of the range of the edge
	/// \return position on the edge, between 0 and 1
	inline double interpolateAtX(const vec3& start, const vec3& end, double x, double& y, double& z)
	{
		const double lengthX = end.x - start.x;
		const double fromStart = x - start.x;
		const double fromEnd = x - end.x;
		if (std::abs(fromStart) < std::abs(fromEnd))
		{
			const double factor = fromStart / lengthX;
			y = start.y + factor * (end.y - start.y);
			z = start.z + factor * (end.z - start.z);
			return factor;
		}
		const double factor = fromEnd / lengthX;
		y = end.y + factor * (end.y - start.y);
		z = end.z + factor * (end.z - start.z);
		return 1.0 + factor;
	}

	/// Interpolates between two values. The distances are the absolute distances from the result to both values
	inline double interpolate(double value1, double value2, double distance1, double distance2)
	{
		const double sum = distance1 + distance2;
		return distance1 < distance2 ? value1 + distance1 / sum * (value2 - value1) : value2 + distance2 / sum * (value1 - value2);
	}

	inline vec3 pointOnEdge(const vec3& start, const vec3& end, double position)
	{
		return position < 0.5 ? start + (end - start) * position : end + (start - end) * (1.0 - position);
	}

	inline double limit(double value, double minValue, double maxValue)
	{
		return std::min(std::max(value, minValue), maxValue);
	}

	/// Each pair of half edges is represented by the one with the lower index, so that computations with an edge have exactly the same result for both adjacent faces
	inline bool isMainHalfEdge(const std::vector<HalfEdge>& edges, int edge)
	{
		return edges[edge].pair < 0 || edge < edges[edge].pair;
	}

	inline AxisAlignedBox computeBox(const std::vector<AxisAlignedBox>& boxes)
	{
		AxisAlignedBox result;
		for (const AxisAlignedBox& box : boxes)
		{
			result.extend(box);
		}
		return result;
	}

	/// Computes a boolean operation of the meshes A and B.
	///
	/// Everything is based on one relation between points of A and B: A point is "below" another one if its coordinate is lower. If the coordinates are equal, the point of A is not below the
	/// point of B, as if mesh A would be moved by an infinitely small distance. It is applied for x, then for y at the same x, then for z at the same x and y.
	class BooleanKernel
	{
	public:
		BooleanKernel(const PolygonMesh& a, const PolygonMesh& b, MeshBoolean::Operation operation, double tolerance)
			: m_a(a), m_b(b), m_operation(operation), m_tolerance(tolerance), m_isClosedA(a.isClosed()), m_pointsB(b.m_points)
		{
		}

		void compute(PolygonMesh& result)
		{
			m_a.computeFaceBoxes(m_faceBoxesA);
			m_b.computeFaceBoxes(m_faceBoxesB);
			moveFlushFaces();

			intersectEdges<true>(m_intersectionsA);
			intersectEdges<false>(m_intersectionsB);
			computeInclusion<true>(m_intersectionsA, m_inclusionA);
			if (m_isClosedA)
			{
				computeInclusion<false>(m_intersectionsB, m_inclusionB);
			}
			assemble(result);
		}

	private:
		struct EdgeCrossing
		{
			int sign = 0;			// 0 if the edges do not cross in the projection along the z axis
			bool isBelow = false;	// edge of A is below the edge of B
			double positionA = 0;	// between 0 and 1
			double positionB = 0;
		};

		/// Intersection of an edge with a face of the other mesh
		struct Intersection
		{
			int edge;
			int face;
			int sign;			// positive if the edge goes from the inside to the outside of the other mesh
			double position;	// on the edge, between 0 and 1
			vec3 point;
		};

		/// Position along an edge, where the edge starts or ends, or crosses the boundary of a face in the projection
		struct EdgeEvent
		{
			double position;
			bool isBelow;
			int change;		// of the winding number
			bool operator<(const EdgeEvent& other) const { return position < other.position; }
		};

		/// Faces of B that are in the same plane as a face of A are moved along their normal vector
		struct FaceMovement
		{
			double offset = 0;
			double weight = WEIGHT_NONE;	// importance, if the movements of adjacent faces contradict each other
		};

		static constexpr double WEIGHT_REQUIRED = 1.0;	// the direction of the movement is important
		static constexpr double WEIGHT_OPTIONAL = 0.1;	// both directions are possible
		static constexpr double WEIGHT_NONE = 0.01;

		/// Start or end point of a piece of an edge in the result
		struct PiecePoint
		{
			int key1;	// edge, or face of A
			int key2;	// face of B
			bool isEnd;
			double position;
			int point;
			bool operator<(const PiecePoint& other) const
			{
				if (key1 != other.key1) { return key1 < other.key1; }
				if (key2 != other.key2) { return key2 < other.key2; }
				if (isEnd != other.isEnd) { return !isEnd; }
				if (position != other.position) { return position < other.position; }
				return point < other.point;
			}
		};

		template<bool POINT_OF_A>
		int computeWinding(const vec3& point, int faceIndex, bool& isBelow) const;
		static EdgeCrossing crossEdges(const vec3& a0, const vec3& a1, const vec3& b0, const vec3& b1);
		template<bool EDGE_OF_A>
		int intersectEdgeWithFace(const vec3& edgeStart, const vec3& edgeEnd, int faceIndex) const;
		template<bool EDGE_OF_A>
		void locateIntersection(Intersection& intersection);
		template<bool EDGE_OF_A>
		void intersectEdges(std::vector<Intersection>& intersections);
		template<bool POINTS_OF_A>
		void computeInclusion(const std::vector<Intersection>& intersections, std::vector<int>& inclusion) const;
		void moveFlushFaces();
		double computeMaxLayerThickness() const;
		void alignMovements(std::vector<FaceMovement>& movements) const;
		void movePoints(const std::vector<FaceMovement>& movements);
		void assemble(PolygonMesh& result) const;

		const PolygonMesh& m_a;
		const PolygonMesh& m_b;
		const MeshBoolean::Operation m_operation;
		const double m_tolerance;
		const bool m_isClosedA;
		std::vector<vec3> m_pointsB;		// points of B, with moved faces
		std::vector<double> m_offsetsB;		// distance by which faces of B are moved along their normal vector. Empty if there are none
		double m_maxPointMovement = 0;		// maximum distance by which points of B are moved
		bool m_hasLayers = false;			// true if faces of B are moved because of a thin layer of A in front of them
		std::vector<AxisAlignedBox> m_faceBoxesA;
		std::vector<AxisAlignedBox> m_faceBoxesB;
		std::vector<Intersection> m_intersectionsA;	// edges of A with faces of B
		std::vector<Intersection> m_intersectionsB;	// edges of B with faces of A
		std::vector<int> m_inclusionA;		// how often each point of A is in the result. Negative if its faces are reversed
		std::vector<int> m_inclusionB;
		std::vector<EdgeEvent> m_events;
	};

	/// \brief computeWinding: winding number of a face around a point in the projection along the z axis, 0 if the point is outside
	/// \param isBelow: set if the winding number is not 0. The point of A is below the face of B, or the face of A is below the point of B
	template<bool POINT_OF_A>
	int BooleanKernel::computeWinding(const vec3& point, int faceIndex, bool& isBelow) const
	{
		const PolygonMesh& mesh = POINT_OF_A ? m_b : m_a;
		const std::vector<vec3>& points = POINT_OF_A ? m_pointsB : m_a.m_points;
		const Face& face = mesh.m_faces[faceIndex];
		int winding = 0;

		// distances to the closest points of the boundary in y direction
		double distanceUp = std::numeric_limits<double>::max();
		double distanceDown = std::numeric_limits<double>::max();
		double zUp = 0;
		double zDown = 0;
		for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
		{
			const HalfEdge& edge = mesh.m_edges[ii];
			const vec3* start = &points[edge.start];
			const vec3* end = &points[edge.end];
			const int change = POINT_OF_A ? int(point.x < start->x) - int(point.x < end->x) : int(start->x < point.x) - int(end->x < point.x);
			if (change == 0)
			{
				continue;
			}
			if (!isMainHalfEdge(mesh.m_edges, ii))
			{
				std::swap(start, end);
			}

			double y, z;
			interpolateAtX(*start, *end, point.x, y, z);
			const bool isPointOfABelow = POINT_OF_A ? point.y < y : y < point.y;
			if (isPointOfABelow)
			{
				winding += change;
			}
			if (isPointOfABelow == POINT_OF_A)
			{
				if (y - point.y < distanceUp)
				{
					distanceUp = y - point.y;
					zUp = z;
				}
			}
			else if (point.y - y < distanceDown)
			{
				distanceDown = point.y - y;
				zDown = z;
			}
		}

		if (winding != 0)
		{
			const double z = interpolate(zDown, zUp, distanceDown, distanceUp);
			isBelow = POINT_OF_A ? point.z < z : z < point.z;
		}
		return winding;
	}

	BooleanKernel::EdgeCrossing BooleanKernel::crossEdges(const vec3& a0, const vec3& a1, const vec3& b0, const vec3& b1)
	{
		const bool a0BelowB0 = a0.x < b0.x;
		const bool a0BelowB1 = a0.x < b1.x;
		const bool a1BelowB0 = a1.x < b0.x;
		const bool a1BelowB1 = a1.x < b1.x;

		// Both ends of the common range in x direction are end points of the edges. So there are either two or no ends
		struct RangeEnd
		{
			double yA, zA, yB, zB, positionA, positionB;
		};
		RangeEnd ends[4];
		int numEnds = 0;
		EdgeCrossing crossing;
		if (a0BelowB0 != a0BelowB1)
		{
			RangeEnd& end = ends[numEnds++];
			end = { a0.y, a0.z, 0, 0, 0, 0 };
			end.positionB = interpolateAtX(b0, b1, a0.x, end.yB, end.zB);
			crossing.sign -= end.yA < end.yB ? int(a0BelowB1) - int(a0BelowB0) : 0;
		}
		if (a1BelowB0 != a1BelowB1)
		{
			RangeEnd& end = ends[numEnds++];
			end = { a1.y, a1.z, 0, 0, 1, 0 };
			end.positionB = interpolateAtX(b0, b1, a1.x, end.yB, end.zB);
			crossing.sign += end.yA < end.yB ? int(a1BelowB1) - int(a1BelowB0) : 0;
		}
		if (a0BelowB0 != a1BelowB0)
		{
			RangeEnd& end = ends[numEnds++];
			end = { 0, 0, b0.y, b0.z, 0, 0 };
			end.positionA = interpolateAtX(a0, a1, b0.x, end.yA, end.zA);
			crossing.sign -= end.yA < end.yB ? int(a0BelowB0) - int(a1BelowB0) : 0;
		}
		if (a0BelowB1 != a1BelowB1)
		{
			RangeEnd& end = ends[numEnds++];
			end = { 0, 0, b1.y, b1.z, 0, 1 };
			end.positionA = interpolateAtX(a0, a1, b1.x, end.yA, end.zA);
			crossing.sign += end.yA < end.yB ? int(a0BelowB1) - int(a1BelowB1) : 0;
		}

		if (crossing.sign != 0)
		{
			const double distance0 = std::abs(ends[0].yB - ends[0].yA);
			const double distance1 = std::abs(ends[1].yB - ends[1].yA);
			const double zA = interpolate(ends[0].zA, ends[1].zA, distance0, distance1);
			const double zB = interpolate(ends[0].zB, ends[1].zB, distance0, distance1);
			crossing.isBelow = zA < zB;
			crossing.positionA = interpolate(ends[0].positionA, ends[1].positionA, distance0, distance1);
			crossing.positionB = interpolate(ends[0].positionB, ends[1].positionB, distance0, distance1);
		}
		return crossing;
	}

	/// \brief intersectEdgeWithFace: moving a point along the edge, the winding number of the faces above the point changes 1. where the edge crosses the boundary of a face in the projection, and
	/// 2. where the edge intersects a face.
	/// \return number of times that the edge leaves the other mesh at this face, negative if it enters the mesh
	template<bool EDGE_OF_A>
	int BooleanKernel::intersectEdgeWithFace(const vec3& edgeStart, const vec3& edgeEnd, int faceIndex) const
	{
		const PolygonMesh& mesh = EDGE_OF_A ? m_b : m_a;
		const std::vector<vec3>& points = EDGE_OF_A ? m_pointsB : m_a.m_points;
		const Face& face = mesh.m_faces[faceIndex];
		bool isBelow = false;
		const int windingStart = computeWinding<EDGE_OF_A>(edgeStart, faceIndex, isBelow);
		int sum = windingStart != 0 && isBelow ? windingStart : 0;
		const int windingEnd = computeWinding<EDGE_OF_A>(edgeEnd, faceIndex, isBelow);
		sum -= windingEnd != 0 && isBelow ? windingEnd : 0;
		if (!EDGE_OF_A)
		{
			sum = -sum;
		}

		const double minX = std::min(edgeStart.x, edgeEnd.x);
		const double maxX = std::max(edgeStart.x, edgeEnd.x);
		const double minY = std::min(edgeStart.y, edgeEnd.y);
		const double maxY = std::max(edgeStart.y, edgeEnd.y);
		for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
		{
			const HalfEdge& edge = mesh.m_edges[ii];
			const vec3& start = points[edge.start];
			const vec3& end = points[edge.end];
			if ((start.x < minX && end.x < minX) || (start.x > maxX && end.x > maxX) || (start.y < minY && end.y < minY) || (start.y > maxY && end.y > maxY))
			{
				continue;
			}

			const bool isMain = isMainHalfEdge(mesh.m_edges, ii);
			const vec3& mainStart = isMain ? start : end;
			const vec3& mainEnd = isMain ? end : start;
			const EdgeCrossing crossing = EDGE_OF_A ? crossEdges(edgeStart, edgeEnd, mainStart, mainEnd) : crossEdges(mainStart, mainEnd, edgeStart, edgeEnd);
			if (crossing.sign != 0 && crossing.isBelow)
			{
				sum -= isMain ? crossing.sign : -crossing.sign;
			}
		}
		return sum;
	}

	/// \brief locateIntersection: computes the position of an intersection.
	/// The edge is below the face at one end of a range and above at the other end. The ranges are limited by the end points of the edge and by crossings with the boundary of the face.
	template<bool EDGE_OF_A>
	void BooleanKernel::locateIntersection(Intersection& intersection)
	{
		const PolygonMesh& edgeMesh = EDGE_OF_A ? m_a : m_b;
		const PolygonMesh& faceMesh = EDGE_OF_A ? m_b : m_a;
		const std::vector<vec3>& edgePoints = EDGE_OF_A ? m_a.m_points : m_pointsB;
		const std::vector<vec3>& facePoints = EDGE_OF_A ? m_pointsB : m_a.m_points;
		const HalfEdge& intersectedEdge = edgeMesh.m_edges[intersection.edge];
		const vec3& edgeStart = edgePoints[intersectedEdge.start];
		const vec3& edgeEnd = edgePoints[intersectedEdge.end];
		const Face& face = faceMesh.m_faces[intersection.face];

		bool isBelow = false;
		m_events.clear();
		const int windingStart = computeWinding<EDGE_OF_A>(edgeStart, intersection.face, isBelow);
		m_events.push_back({ -1.0, isBelow, windingStart });	// first in the sorted list
		for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
		{
			const HalfEdge& edge = faceMesh.m_edges[ii];
			const bool isMain = isMainHalfEdge(faceMesh.m_edges, ii);
			const vec3& mainStart = facePoints[isMain ? edge.start : edge.end];
			const vec3& mainEnd = facePoints[isMain ? edge.end : edge.start];
			const EdgeCrossing crossing = EDGE_OF_A ? crossEdges(edgeStart, edgeEnd, mainStart, mainEnd) : crossEdges(mainStart, mainEnd, edgeStart, edgeEnd);
			if (crossing.sign != 0)
			{
				const int change = isMain == EDGE_OF_A ? -crossing.sign : crossing.sign;
				m_events.push_back({ EDGE_OF_A ? crossing.positionA : crossing.positionB, crossing.isBelow, change });
			}
		}
		isBelow = false;
		computeWinding<EDGE_OF_A>(edgeEnd, intersection.face, isBelow);
		m_events.push_back({ 2.0, isBelow, 0 });	// last in the sorted list
		std::sort(m_events.begin(), m_events.end());

		// intersection with the plane of the face
		const double faceOffset = EDGE_OF_A && m_offsetsB.size() > 0 ? m_offsetsB[intersection.face] : 0.0;
		const double heightStart = dot(face.normal, edgeStart - face.center) - faceOffset;
		const double heightEnd = dot(face.normal, edgeEnd - face.center) - faceOffset;
		const double planePosition = heightStart != heightEnd ? limit(heightStart / (heightStart - heightEnd), 0.0, 1.0) : 0.5;

		intersection.position = planePosition;
		double minDistance = std::numeric_limits<double>::max();
		int winding = 0;
		for (size_t ii = 0; ii + 1 < m_events.size(); ++ii)
		{
			winding += m_events[ii].change;
			if (winding != 0 && m_events[ii].isBelow != m_events[ii + 1].isBelow)
			{
				const double position = limit(planePosition, m_events[ii].position, m_events[ii + 1].position);
				if (std::abs(position - planePosition) < minDistance)
				{
					minDistance = std::abs(position - planePosition);
					intersection.position = position;
				}
			}
		}

		const vec3& originalStart = edgeMesh.m_points[intersectedEdge.start];
		const vec3& originalEnd = edgeMesh.m_points[intersectedEdge.end];
		intersection.point = pointOnEdge(originalStart, originalEnd, intersection.position);
		if (m_offsetsB.size() > 0)
		{
			// The position was computed with moved faces. Use the intersection of the original edge with the original plane, if it is close to that position. If a layer is removed, an edge of B ends in front of the
			// surface of A, then it has to be extended. An edge of A is not extended, the result would be bigger than A
			const double originalHeightStart = dot(face.normal, originalStart - face.center);
			const double originalHeightEnd = dot(face.normal, originalEnd - face.center);
			if (originalHeightStart != originalHeightEnd)
			{
				const double originalPosition = originalHeightStart / (originalHeightStart - originalHeightEnd);
				const double limitedPosition = limit(originalPosition, 0.0, 1.0);
				const bool isExtended = !EDGE_OF_A && m_hasLayers && std::abs(originalPosition - limitedPosition) * (originalEnd - originalStart).length() > MIN_EXTENSION * m_tolerance;
				const vec3 point = pointOnEdge(originalStart, originalEnd, isExtended ? originalPosition : limitedPosition);
				if ((point - intersection.point).length2() < m_maxPointMovement * m_maxPointMovement)
				{
					intersection.point = point;
				}
			}
		}
	}

	/// \brief intersectEdges: finds all intersections of edges of one mesh with faces of the other mesh
	template<bool EDGE_OF_A>
	void BooleanKernel::intersectEdges(std::vector<Intersection>& intersections)
	{
		const PolygonMesh& edgeMesh = EDGE_OF_A ? m_a : m_b;
		const std::vector<vec3>& edgePoints = EDGE_OF_A ? m_a.m_points : m_pointsB;
		const std::vector<AxisAlignedBox>& faceBoxes = EDGE_OF_A ? m_faceBoxesB : m_faceBoxesA;

		const AxisAlignedBox boxEdges = computeBox(EDGE_OF_A ? m_faceBoxesA : m_faceBoxesB);
		std::vector<int> faces;
		std::vector<AxisAlignedBox> candidateBoxes;
		for (size_t ii = 0; ii < faceBoxes.size(); ++ii)
		{
			if (faceBoxes[ii].overlaps(boxEdges))
			{
				faces.push_back(int(ii));
				candidateBoxes.push_back(faceBoxes[ii]);
			}
		}
		const AxisAlignedBox boxFaces = computeBox(candidateBoxes);
		const bool useTree = faces.size() >= MIN_FACES_FOR_TREE;
		BoxTree tree;
		if (useTree)
		{
			tree.build(candidateBoxes);
		}

		for (int ii = 0; ii < int(edgeMesh.m_edges.size()); ++ii)
		{
			if (!isMainHalfEdge(edgeMesh.m_edges, ii))
			{
				continue;
			}
			const vec3& start = edgePoints[edgeMesh.m_edges[ii].start];
			const vec3& end = edgePoints[edgeMesh.m_edges[ii].end];
			AxisAlignedBox box;
			box.extend(start);
			box.extend(end);
			if (!box.overlaps(boxFaces))
			{
				continue;
			}

			const auto intersectCandidate = [&](int candidate)
			{
				if (!candidateBoxes[candidate].overlaps(box))
				{
					return;
				}
				const int sign = intersectEdgeWithFace<EDGE_OF_A>(start, end, faces[candidate]);
				if (sign != 0)
				{
					Intersection intersection;
					intersection.edge = ii;
					intersection.face = faces[candidate];
					intersection.sign = sign;
					locateIntersection<EDGE_OF_A>(intersection);
					intersections.push_back(intersection);
				}
			};
			if (useTree)
			{
				tree.query(box, intersectCandidate);
				continue;
			}
			for (int jj = 0; jj < int(faces.size()); ++jj)
			{
				intersectCandidate(jj);
			}
		}
	}

	/// \brief computeInclusion: computes the winding number of one mesh around each point of the other mesh, and from that how often the point is used in the result
	template<bool POINTS_OF_A>
	void BooleanKernel::computeInclusion(const std::vector<Intersection>& intersections, std::vector<int>& inclusion) const
	{
		const PolygonMesh& mesh = POINTS_OF_A ? m_a : m_b;
		const std::vector<vec3>& points = POINTS_OF_A ? m_a.m_points : m_pointsB;
		const std::vector<AxisAlignedBox>& faceBoxes = POINTS_OF_A ? m_faceBoxesB : m_faceBoxesA;

		std::vector<int> edgeSigns(mesh.m_edges.size(), 0);
		for (const Intersection& intersection : intersections)
		{
			edgeSigns[intersection.edge] += intersection.sign;
		}

		// Along an edge, the winding number changes only at its intersections. So it has to be computed for only one point of each connected part:  winding( point ) = winding( parent ) + offset
		std::vector<int> parents(points.size());
		std::vector<int> offsets(points.size(), 0);
		std::iota(parents.begin(), parents.end(), 0);
		const auto findRoot = [&parents, &offsets](int point)
		{
			int root = point;
			int offset = 0;
			while (parents[root] != root)
			{
				offset += offsets[root];
				root = parents[root];
			}
			while (parents[point] != point)
			{
				const int parent = parents[point];
				const int remainingOffset = offset - offsets[point];
				parents[point] = root;
				offsets[point] = offset;
				offset = remainingOffset;
				point = parent;
			}
			return root;
		};
		for (int ii = 0; ii < int(mesh.m_edges.size()); ++ii)
		{
			if (isMainHalfEdge(mesh.m_edges, ii))
			{
				const int start = mesh.m_edges[ii].start;
				const int end = mesh.m_edges[ii].end;
				const int rootStart = findRoot(start);
				const int rootEnd = findRoot(end);
				if (rootStart != rootEnd)
				{
					// winding( end ) = winding( start ) - sign
					parents[rootEnd] = rootStart;
					offsets[rootEnd] = offsets[start] - edgeSigns[ii] - offsets[end];
				}
			}
		}

		// points outside of the other mesh don't need a computation
		const AxisAlignedBox box = computeBox(faceBoxes);
		std::vector<char> isKnown(points.size(), 0);
		std::vector<int> rootWindings(points.size(), 0);
		for (int ii = 0; ii < int(points.size()); ++ii)
		{
			const int root = findRoot(ii);
			const vec3& point = points[ii];
			if (!isKnown[root] && (point.x < box.min[0] || point.x > box.max[0] || point.y < box.min[1] || point.y > box.max[1] || point.z < box.min[2] || point.z > box.max[2]))
			{
				rootWindings[root] = -offsets[ii];
				isKnown[root] = 1;
			}
		}

		int constant = 0;
		const int factor = m_operation == MeshBoolean::Operation::INTERSECTION ? 1 : -1;
		if (m_operation == MeshBoolean::Operation::UNION || (m_operation == MeshBoolean::Operation::A_MINUS_B && POINTS_OF_A))
		{
			constant = 1;
		}

		inclusion.resize(points.size());
		for (int ii = 0; ii < int(points.size()); ++ii)
		{
			const int root = parents[ii];
			if (!isKnown[root])
			{
				const vec3& point = points[root];
				for (int jj = 0; jj < int(faceBoxes.size()); ++jj)
				{
					const AxisAlignedBox& faceBox = faceBoxes[jj];
					if (point.x < faceBox.min[0] || point.x > faceBox.max[0] || point.y < faceBox.min[1] || point.y > faceBox.max[1])
					{
						continue;
					}
					bool isBelow = false;
					const int winding = computeWinding<POINTS_OF_A>(point, jj, isBelow);
					if (winding != 0 && isBelow)
					{
						rootWindings[root] += POINTS_OF_A ? winding : -winding;
					}
				}
				isKnown[root] = 1;
			}
			inclusion[ii] = constant + factor * (rootWindings[root] + offsets[ii]);
		}
	}

	/// \brief moveFlushFaces: if faces of both meshes are in the same plane, the result depends only on rounding errors. So move the face of B by a small distance to a side where the result is well
	/// defined. The points of the result are computed with the original position of the faces, so the small distance doesn't appear in the result.
	/// There are cases where one side would be wrong:
	/// A_MINUS_B, both faces in the same direction: to the outside, otherwise a thin layer of A is left.
	/// UNION, faces in opposite direction (A and B touch each other): to the outside, otherwise there is a thin gap between A and B.
	/// INTERSECTION, faces in opposite direction: to the inside, otherwise the result is a thin layer between A and B.
	void BooleanKernel::moveFlushFaces()
	{
		const bool isDifference = m_operation == MeshBoolean::Operation::A_MINUS_B;
		const double minDistance = RESULT_TOLERANCE * m_tolerance;
		const double maxLayerThickness = isDifference ? std::max(MAX_LAYER_THICKNESS, minDistance) : 0.0;
		const double maxDistance = std::max(minDistance, maxLayerThickness);
		std::vector<AxisAlignedBox> boxesB = m_faceBoxesB;
		for (AxisAlignedBox& box : boxesB)
		{
			box.addMargin(maxDistance);
		}
		const AxisAlignedBox boxB = computeBox(boxesB);
		const bool useTree = boxesB.size() >= MIN_FACES_FOR_TREE;
		BoxTree tree;
		if (useTree)
		{
			tree.build(boxesB);
		}

		// Range of the distances of a face to a plane, positive on the side of the normal vector
		struct Range
		{
			double min = 0;
			double max = 0;
			double getDistance() const { return std::max(-min, max); }
		};
		const auto computeRange = [maxDistance](const PolygonMesh& mesh, const Face& face, const Face& plane)
		{
			Range range;
			for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges && range.getDistance() <= maxDistance; ++ii)
			{
				const double distance = dot(plane.normal, mesh.m_points[mesh.m_edges[ii].start] - plane.center);
				range.min = std::min(range.min, distance);
				range.max = std::max(range.max, distance);
			}
			return range;
		};

		// Faces are moved if the distance is lower than the tolerance. The moved face can then intersect other faces of A with a slightly higher distance, so the direction has to be right for them, too
		std::vector<char> isFlush(m_b.m_faces.size(), 0);
		std::vector<char> isRequired(m_b.m_faces.size(), 0);
		std::vector<double> layerThickness;		// for each face of B: thickness of the layer of A in front of it. Empty if there are no layers
		for (size_t ii = 0; ii < m_faceBoxesA.size(); ++ii)
		{
			const AxisAlignedBox& box = m_faceBoxesA[ii];
			if (!box.overlaps(boxB))
			{
				continue;
			}

			const Face& faceA = m_a.m_faces[ii];
			const auto checkFaceB = [&](int indexB)
			{
				const Face& faceB = m_b.m_faces[indexB];
				const double cosAngle = dot(faceA.normal, faceB.normal);
				if (std::abs(cosAngle) < COS_MAX_ANGLE_FLUSH || !boxesB[indexB].overlaps(box))
				{
					return;
				}
				const bool isImportantDirection = isDifference == (cosAngle > 0);
				const bool canBeLayer = isDifference && isImportantDirection;
				if (isFlush[indexB] && (isRequired[indexB] || !isImportantDirection) && !canBeLayer)
				{
					return;
				}
				Range range = computeRange(m_b, faceB, faceA);
				const Range rangeA = computeRange(m_a, faceA, faceB);
				if (rangeA.getDistance() < range.getDistance())
				{
					range.min = -rangeA.max;	// position of B relative to A, only used if the normal vectors have the same direction
					range.max = -rangeA.min;
				}
				const double distance = range.getDistance();
				if (distance <= minDistance)
				{
					isFlush[indexB] |= distance <= m_tolerance ? 1 : 0;
					isRequired[indexB] |= isImportantDirection ? 1 : 0;
				}
				if (canBeLayer && distance <= maxLayerThickness && range.min < -m_tolerance)
				{
					if (layerThickness.empty())
					{
						layerThickness.resize(m_b.m_faces.size(), 0.0);
					}
					layerThickness[indexB] = std::max(layerThickness[indexB], -range.min);
				}
			};
			if (useTree)
			{
				tree.query(box, checkFaceB);
				continue;
			}
			for (int jj = 0; jj < int(boxesB.size()); ++jj)
			{
				checkFaceB(jj);
			}
		}

		const double offset = FLUSH_FACE_OFFSET * m_tolerance;
		const double requiredOffset = m_operation == MeshBoolean::Operation::INTERSECTION ? -offset : offset;
		const double optionalOffset = isDifference ? -offset : requiredOffset;	// B doesn't intersect A if it is moved to the inside
		double maxOffset = 0;
		std::vector<FaceMovement> movements(m_b.m_faces.size());
		for (size_t ii = 0; ii < movements.size(); ++ii)
		{
			if (isFlush[ii])
			{
				movements[ii].offset = isRequired[ii] ? requiredOffset : optionalOffset;
				movements[ii].weight = isRequired[ii] ? WEIGHT_REQUIRED : WEIGHT_OPTIONAL;
				maxOffset = std::max(maxOffset, offset);
			}
		}
		if (layerThickness.size() > 0)
		{
			const double maxThickness = computeMaxLayerThickness();
			for (size_t ii = 0; ii < movements.size(); ++ii)
			{
				// If B touches A from the outside, there is no opening, and the layer is the complete thickness of A
				const bool isTouching = isFlush[ii] && !isRequired[ii];
				if (layerThickness[ii] > 0 && layerThickness[ii] <= maxThickness && !isTouching)
				{
					movements[ii].offset = layerThickness[ii] + (FLUSH_FACE_OFFSET - 1.0) * m_tolerance;
					movements[ii].weight = WEIGHT_REQUIRED;
					maxOffset = std::max(maxOffset, movements[ii].offset);
					m_hasLayers = true;
				}
			}
		}
		if (maxOffset > 0)
		{
			m_maxPointMovement = MAX_POINT_MOVEMENT * maxOffset;
			alignMovements(movements);
			movePoints(movements);
			m_offsetsB.resize(movements.size());
			for (size_t ii = 0; ii < movements.size(); ++ii)
			{
				m_offsetsB[ii] = movements[ii].offset;
			}
			m_faceBoxesB.assign(m_b.m_faces.size(), AxisAlignedBox());
			for (const HalfEdge& edge : m_b.m_edges)
			{
				m_faceBoxesB[edge.face].extend(m_pointsB[edge.start]);
			}
		}
	}

	/// \brief computeMaxLayerThickness: layers of A up to this thickness are removed in front of an opening
	double BooleanKernel::computeMaxLayerThickness() const
	{
		double area = 0;
		for (const Face& face : m_a.m_faces)
		{
			vec3 areaVector = carve::geom::VECTOR(0, 0, 0);
			for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
			{
				areaVector += cross(m_a.m_points[m_a.m_edges[ii].start] - face.center, m_a.m_points[m_a.m_edges[ii].end] - face.center);
			}
			area += 0.5 * areaVector.length();
		}
		const double averageThickness = m_isClosedA && area > 0 ? 2.0 * std::abs(m_a.computeVolume()) / area : 0.0;
		return std::min(MAX_LAYER_THICKNESS, MAX_RELATIVE_LAYER_THICKNESS * averageThickness);
	}

	/// \brief alignMovements: if faces of B in the same plane have a common point, they need to be moved to the same side, otherwise they would not be plane any more. Required movements have priority.
	void BooleanKernel::alignMovements(std::vector<FaceMovement>& movements) const
	{
		// half edges that start at each point
		std::vector<int> firstEdges(m_b.m_points.size() + 1, 0);
		for (const HalfEdge& edge : m_b.m_edges)
		{
			++firstEdges[edge.start + 1];
		}
		std::partial_sum(firstEdges.begin(), firstEdges.end(), firstEdges.begin());
		std::vector<int> nextIndices(firstEdges.begin(), firstEdges.end() - 1);
		std::vector<int> pointFaces(m_b.m_edges.size());
		for (const HalfEdge& edge : m_b.m_edges)
		{
			pointFaces[nextIndices[edge.start]++] = edge.face;
		}

		std::vector<char> isFinal(movements.size(), 0);
		std::vector<int> stack;
		for (const double weight : { WEIGHT_REQUIRED, WEIGHT_OPTIONAL })
		{
			for (int seed = 0; seed < int(movements.size()); ++seed)
			{
				if (isFinal[seed] || movements[seed].weight != weight)
				{
					continue;
				}
				isFinal[seed] = 1;
				stack.assign(1, seed);
				while (stack.size() > 0)
				{
					const Face& face = m_b.m_faces[stack.back()];
					stack.pop_back();
					for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
					{
						const int point = m_b.m_edges[ii].start;
						for (int jj = firstEdges[point]; jj < firstEdges[point + 1]; ++jj)
						{
							const int neighbor = pointFaces[jj];
							if (isFinal[neighbor] || movements[neighbor].weight == WEIGHT_REQUIRED)
							{
								continue;
							}
							const double cosAngle = dot(m_b.m_faces[seed].normal, m_b.m_faces[neighbor].normal);
							if (std::abs(cosAngle) >= COS_MAX_ANGLE_FLUSH)
							{
								movements[neighbor].offset = cosAngle > 0 ? movements[seed].offset : -movements[seed].offset;
								movements[neighbor].weight = weight;
								isFinal[neighbor] = 1;
								stack.push_back(neighbor);
							}
						}
					}
				}
			}
		}
	}

	/// \brief movePoints: moves the points of B such that their distance to each adjacent face changes by the offset of the face. Weighted least squares solution if that is not possible for all faces.
	void BooleanKernel::movePoints(const std::vector<FaceMovement>& movements)
	{
		std::vector<PointMovement> pointMovements(m_b.m_points.size());
		std::vector<char> isMoved(m_b.m_points.size(), 0);
		for (const HalfEdge& edge : m_b.m_edges)
		{
			const FaceMovement& movement = movements[edge.face];
			pointMovements[edge.start].addPlane(m_b.m_faces[edge.face].normal, movement.offset, movement.weight);
			if (movement.offset != 0)
			{
				isMoved[edge.start] = 1;
			}
		}
		for (size_t ii = 0; ii < pointMovements.size(); ++ii)
		{
			if (isMoved[ii])
			{
				m_pointsB[ii] += pointMovements[ii].compute(m_maxPointMovement);
			}
		}
	}

	/// \brief assemble: creates the faces of the result. Each face of A and B is divided along its intersections with faces of the other mesh, and consists of
	/// 1. its own edges or pieces of them, and 2. new edges at the intersections with faces of the other mesh.
	void BooleanKernel::assemble(PolygonMesh& result) const
	{
		result.clear();
		const int numEdgesA = int(m_a.m_edges.size());
		const int numFacesA = int(m_a.m_faces.size());
		const int factor = m_operation == MeshBoolean::Operation::INTERSECTION ? 1 : -1;

		// If A is open, only its own faces are in the result
		result.copyFaces(m_a);
		if (m_isClosedA)
		{
			result.m_faces.insert(result.m_faces.end(), m_b.m_faces.begin(), m_b.m_faces.end());
			if (m_operation == MeshBoolean::Operation::A_MINUS_B)
			{
				for (size_t ii = numFacesA; ii < result.m_faces.size(); ++ii)
				{
					result.m_faces[ii].normal = -result.m_faces[ii].normal;
				}
			}
			for (int ii = numFacesA; ii < int(result.m_faces.size()); ++ii)
			{
				result.markAsChanged(ii);
			}
		}

		std::vector<int> firstCopyA(m_a.m_points.size(), 0);
		std::vector<int> firstCopyB(m_b.m_points.size(), 0);
		for (size_t ii = 0; ii < m_a.m_points.size(); ++ii)
		{
			firstCopyA[ii] = int(result.m_points.size());
			result.m_points.insert(result.m_points.end(), std::abs(m_inclusionA[ii]), m_a.m_points[ii]);
		}
		if (m_isClosedA)
		{
			for (size_t ii = 0; ii < m_b.m_points.size(); ++ii)
			{
				firstCopyB[ii] = int(result.m_points.size());
				result.m_points.insert(result.m_points.end(), std::abs(m_inclusionB[ii]), m_b.m_points[ii]);
			}
		}

		// Each intersection of an edge with a face is the end of a piece of the edge, and the end of new edges in both faces that are adjacent to the edge
		std::vector<PiecePoint> cutEdges;
		std::vector<PiecePoint> newEdges;
		std::vector<char> isCutA(m_a.m_edges.size(), 0);
		std::vector<char> isCutB(m_b.m_edges.size(), 0);
		const auto markFacesAsChanged = [&result](const PolygonMesh& mesh, const HalfEdge& edge, int firstFace)
		{
			result.markAsChanged(firstFace + edge.face);
			if (edge.pair >= 0)
			{
				result.markAsChanged(firstFace + mesh.m_edges[edge.pair].face);
			}
		};
		for (const Intersection& intersection : m_intersectionsA)
		{
			const int inclusion = factor * intersection.sign;
			const HalfEdge& edge = m_a.m_edges[intersection.edge];
			isCutA[intersection.edge] = 1;
			markFacesAsChanged(m_a, edge, 0);
			for (int ii = 0; ii < std::abs(inclusion); ++ii)
			{
				const int point = int(result.m_points.size());
				result.m_points.push_back(intersection.point);
				cutEdges.push_back({ intersection.edge, 0, inclusion > 0, intersection.position, point });
				newEdges.push_back({ edge.face, intersection.face, inclusion < 0, 0.0, point });
				if (edge.pair >= 0)
				{
					newEdges.push_back({ m_a.m_edges[edge.pair].face, intersection.face, inclusion > 0, 0.0, point });
				}
			}
		}
		for (const Intersection& intersection : m_intersectionsB)
		{
			const int inclusion = factor * intersection.sign;
			const HalfEdge& edge = m_b.m_edges[intersection.edge];
			isCutB[intersection.edge] = 1;
			result.markAsChanged(intersection.face);
			for (int ii = 0; ii < std::abs(inclusion); ++ii)
			{
				const int point = int(result.m_points.size());
				result.m_points.push_back(intersection.point);
				if (m_isClosedA)
				{
					cutEdges.push_back({ numEdgesA + intersection.edge, 0, inclusion > 0, intersection.position, point });
				}
				newEdges.push_back({ intersection.face, edge.face, inclusion > 0, 0.0, point });
				newEdges.push_back({ intersection.face, m_b.m_edges[edge.pair].face, inclusion < 0, 0.0, point });
			}
		}

		const auto addEdge = [&result](int start, int end, int face, int oppositeFace)
		{
			const int index = int(result.m_edges.size());
			result.m_edges.push_back({ start, end, oppositeFace >= 0 ? index + 1 : -1, face });
			if (oppositeFace >= 0)
			{
				result.m_edges.push_back({ end, start, index, oppositeFace });
			}
		};

		const auto addEdgesOfMesh = [&](const PolygonMesh& mesh, const std::vector<int>& inclusions, const std::vector<int>& firstCopy, const std::vector<char>& isCut, int firstEdge, int firstFace)
		{
			for (int ii = 0; ii < int(mesh.m_edges.size()); ++ii)
			{
				if (!isMainHalfEdge(mesh.m_edges, ii))
				{
					continue;
				}
				const HalfEdge& edge = mesh.m_edges[ii];
				const int inclusionStart = inclusions[edge.start];
				const int inclusionEnd = inclusions[edge.end];
				if (isCut[ii])
				{
					for (int jj = 0; jj < std::abs(inclusionStart); ++jj)
					{
						cutEdges.push_back({ firstEdge + ii, 0, inclusionStart < 0, -1.0, firstCopy[edge.start] + jj });
					}
					for (int jj = 0; jj < std::abs(inclusionEnd); ++jj)
					{
						cutEdges.push_back({ firstEdge + ii, 0, inclusionEnd > 0, 2.0, firstCopy[edge.end] + jj });
					}
					continue;
				}

				if (inclusionStart != 1)
				{
					markFacesAsChanged(mesh, edge, firstFace);
				}
				const int oppositeFace = edge.pair >= 0 ? firstFace + mesh.m_edges[edge.pair].face : -1;
				for (int jj = 0; jj < std::abs(inclusionStart); ++jj)
				{
					const int start = firstCopy[edge.start] + jj;
					const int end = firstCopy[edge.end] + jj;
					addEdge(inclusionStart > 0 ? start : end, inclusionStart > 0 ? end : start, firstFace + edge.face, oppositeFace);
				}
			}
		};
		addEdgesOfMesh(m_a, m_inclusionA, firstCopyA, isCutA, 0, 0);
		if (m_isClosedA)
		{
			addEdgesOfMesh(m_b, m_inclusionB, firstCopyB, isCutB, numEdgesA, numFacesA);
		}

		// Connects start points with end points, in their order along the line. Both have the same number
		const auto addPieces = [&addEdge](const std::vector<PiecePoint>& points, size_t begin, size_t end, int face, int oppositeFace)
		{
			const size_t numPieces = (end - begin) / 2;
			for (size_t ii = 0; ii < numPieces; ++ii)
			{
				addEdge(points[begin + ii].point, points[begin + numPieces + ii].point, face, oppositeFace);
			}
		};

		std::sort(cutEdges.begin(), cutEdges.end());
		for (size_t begin = 0, end = 0; begin < cutEdges.size(); begin = end)
		{
			const int edgeIndex = cutEdges[begin].key1;
			while (end < cutEdges.size() && cutEdges[end].key1 == edgeIndex)
			{
				++end;
			}
			const bool isEdgeOfA = edgeIndex < numEdgesA;
			const PolygonMesh& mesh = isEdgeOfA ? m_a : m_b;
			const int firstFace = isEdgeOfA ? 0 : numFacesA;
			const HalfEdge& edge = mesh.m_edges[isEdgeOfA ? edgeIndex : edgeIndex - numEdgesA];
			addPieces(cutEdges, begin, end, firstFace + edge.face, edge.pair >= 0 ? firstFace + mesh.m_edges[edge.pair].face : -1);
		}

		std::sort(newEdges.begin(), newEdges.end());
		for (size_t begin = 0, end = 0; begin < newEdges.size(); begin = end)
		{
			const int faceA = newEdges[begin].key1;
			const int faceB = newEdges[begin].key2;
			AxisAlignedBox box;
			while (end < newEdges.size() && newEdges[end].key1 == faceA && newEdges[end].key2 == faceB)
			{
				box.extend(result.m_points[newEdges[end].point]);
				++end;
			}
			if (end - begin > 2)
			{
				// sort the points along the line
				const int axis = box.longestAxis();
				for (size_t ii = begin; ii < end; ++ii)
				{
					newEdges[ii].position = result.m_points[newEdges[ii].point].v[axis];
				}
				std::sort(newEdges.begin() + begin, newEdges.begin() + end);
			}
			addPieces(newEdges, begin, end, faceA, m_isClosedA ? numFacesA + faceB : -1);
		}
	}
}

double MeshBoolean::getMinDistanceOfParts(Operation operation, double tolerance)
{
	// both parts can be moved
	const double maxLayerThickness = operation == Operation::A_MINUS_B ? std::max(MAX_LAYER_THICKNESS, tolerance) : tolerance;
	return 2.0 * MAX_POINT_MOVEMENT * (maxLayerThickness + (FLUSH_FACE_OFFSET - 1.0) * tolerance);
}

void MeshBoolean::compute(const PolygonMesh& a, const PolygonMesh& b, Operation operation, double tolerance, PolygonMesh& result)
{
	BooleanKernel kernel(a, b, operation, tolerance);
	kernel.compute(result);
	result.simplify(RESULT_TOLERANCE * tolerance);
}
