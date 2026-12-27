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
#include <numeric>

#include "PolygonMesh.h"
#include "PolygonTriangulator.h"

namespace
{
	// cosine of the biggest angle between faces that can be merged to one plane face
	const double COS_MAX_ANGLE_COPLANAR = 0.999;

	// height relative to the length, below which a face has no reliable normal vector
	const double EPS_RELATIVE_HEIGHT = 1.0e-10;

	/// Projects points along the main direction of a normal vector, so that faces are counter clockwise in the projection
	class Projection
	{
	public:
		explicit Projection(const vec3& normal)
		{
			const int axis = carve::geom::largestAxis(normal);
			m_axisX = (axis + 1) % 3;
			m_axisY = (axis + 2) % 3;
			if (normal.v[axis] < 0)
			{
				std::swap(m_axisX, m_axisY);
			}
		}
		vec2 operator()(const vec3& point) const { return carve::geom::VECTOR(point.v[m_axisX], point.v[m_axisY]); }

	private:
		int m_axisX;
		int m_axisY;
	};

	/// Distances within the plane of a face. Points of merged faces can have a small distance to the plane, which is not relevant for the question if a part of the face is thin
	class PlaneDistance
	{
	public:
		PlaneDistance(const vec3& normal, double tolerance) : m_normal(normal), m_tolerance2(tolerance * tolerance) {}

		bool isClose(const vec3& a, const vec3& b) const { return isWithinTolerance(a - b); }

		bool isOnLine(const vec3& point, const vec3& linePoint, const vec3& direction) const
		{
			const vec3 offset = point - linePoint;
			return isWithinTolerance(offset - direction * (dot(offset, direction) / direction.length2()));
		}

	private:
		bool isWithinTolerance(const vec3& offset) const
		{
			const double height = dot(offset, m_normal);
			const double height2 = height * height;
			return height2 <= MAX_HEIGHT2 * m_tolerance2 && offset.length2() - height2 < m_tolerance2;
		}

		static constexpr double MAX_HEIGHT2 = 2.5 * 2.5;	// all points of a face are within the tolerance on both sides of its plane
		vec3 m_normal;	// zero if the face has no area, then all directions are relevant
		double m_tolerance2;
	};

	double signedArea(const std::vector<vec2>& points, size_t begin, size_t end)
	{
		double area = 0;
		for (size_t ii = begin + 2; ii < end; ++ii)
		{
			const vec2 a = points[ii - 1] - points[begin];
			const vec2 b = points[ii] - points[begin];
			area += a.x * b.y - a.y * b.x;
		}
		return area * 0.5;
	}

	bool isPointInPolygon(const vec2& point, const std::vector<vec2>& points, size_t begin, size_t end)
	{
		bool isInside = false;
		for (size_t ii = begin, previous = end - 1; ii < end; previous = ii++)
		{
			const vec2& a = points[previous];
			const vec2& b = points[ii];
			if ((a.y > point.y) != (b.y > point.y) && point.x < a.x + (b.x - a.x) * (point.y - a.y) / (b.y - a.y))
			{
				isInside = !isInside;
			}
		}
		return isInside;
	}
}

void PointMovement::addPlane(const vec3& normal, double distance, double weight)
{
	const vec3 weighted = normal * weight;
	m_xx += normal.x * weighted.x;
	m_xy += normal.x * weighted.y;
	m_xz += normal.x * weighted.z;
	m_yy += normal.y * weighted.y;
	m_yz += normal.y * weighted.z;
	m_zz += normal.z * weighted.z;
	m_rightSide += weighted * distance;
}

vec3 PointMovement::compute(double maxLength) const
{
	// The regularization limits the distance if the angles between the planes are small
	const double regularization = 1.0e-4;
	const double xx = m_xx + regularization;
	const double yy = m_yy + regularization;
	const double zz = m_zz + regularization;
	const vec3 row0 = carve::geom::VECTOR(yy * zz - m_yz * m_yz, m_xz * m_yz - m_xy * zz, m_xy * m_yz - m_xz * yy);
	const vec3 row1 = carve::geom::VECTOR(row0.y, xx * zz - m_xz * m_xz, m_xy * m_xz - xx * m_yz);
	const vec3 row2 = carve::geom::VECTOR(row0.z, row1.z, xx * yy - m_xy * m_xy);
	const double determinant = xx * row0.x + m_xy * row0.y + m_xz * row0.z;
	const vec3 movement = carve::geom::VECTOR(dot(row0, m_rightSide), dot(row1, m_rightSide), dot(row2, m_rightSide)) / determinant;
	const double length = movement.length();
	return length > maxLength ? movement * (maxLength / length) : movement;
}

void PolygonMesh::clear()
{
	m_points.clear();
	m_edges.clear();
	m_faces.clear();
	resetSteps();
}

void PolygonMesh::copyFaces(const PolygonMesh& source)
{
	m_faces = source.m_faces;
	m_time = source.m_time;
	std::copy(std::begin(source.m_lastRuns), std::end(source.m_lastRuns), m_lastRuns);
	m_lastTolerance = source.m_lastTolerance;
}

/// \brief startStep: begins a step of simplify
/// \return time of the last run. The step only has to check faces that have been changed since then, including changes by the last run itself
int PolygonMesh::startStep(Step step)
{
	const int lastRun = m_lastRuns[step];
	m_lastRuns[step] = ++m_time;
	return lastRun;
}

void PolygonMesh::resetSteps()
{
	m_time = 0;
	std::fill(std::begin(m_lastRuns), std::end(m_lastRuns), 0);
	for (Face& face : m_faces)
	{
		face.lastChange = 0;
	}
}

/// \return false if there are no changed faces
bool PolygonMesh::findPointsOfChangedFaces(int lastRun, std::vector<char>& isPointOfChangedFace) const
{
	for (const Face& face : m_faces)
	{
		if (face.lastChange < lastRun)
		{
			continue;
		}
		if (isPointOfChangedFace.empty())
		{
			isPointOfChangedFace.resize(m_points.size(), 0);
		}
		for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
		{
			isPointOfChangedFace[m_edges[ii].start] = 1;
		}
	}
	return isPointOfChangedFace.size() > 0;
}

void PolygonMesh::computePlane(Face& face) const
{
	face.normal = carve::geom::VECTOR(0, 0, 0);
	face.center = carve::geom::VECTOR(0, 0, 0);
	if (face.numEdges == 0)
	{
		return;
	}

	const vec3& origin = m_points[m_edges[face.firstEdge].start];
	vec3 areaVector = carve::geom::VECTOR(0, 0, 0);
	vec3 center = carve::geom::VECTOR(0, 0, 0);
	double maxLength2 = 0;
	for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
	{
		const vec3 start = m_points[m_edges[ii].start] - origin;
		const vec3 end = m_points[m_edges[ii].end] - origin;
		areaVector += cross(start, end);
		center += start;
		maxLength2 = std::max(maxLength2, (end - start).length2());
	}

	face.center = origin + center / double(face.numEdges);
	const double length = areaVector.length();
	if (length > EPS_RELATIVE_HEIGHT * maxLength2)
	{
		face.normal = areaVector / length;
	}
}

void PolygonMesh::addMeshes(const std::vector<carve::mesh::Mesh<3>*>& meshes, const carve::mesh::MeshSet<3>& meshset, double tolerance)
{
	std::vector<int> pointMap(meshset.vertex_storage.size(), -1);
	const auto getPoint = [&](const carve::mesh::Vertex<3>* vertex)
	{
		int& index = pointMap[meshset.vertexIndex(vertex)];
		if (index < 0)
		{
			index = int(m_points.size());
			m_points.push_back(vertex->v);
		}
		return index;
	};

	std::vector<int> edgeMap(meshset.edgeIndexEnd(), -1);
	std::vector<const carve::mesh::Edge<3>*> carveEdges;	// carve edge for each new half edge, or null for edges inside of a triangulated face
	const int firstEdge = int(m_edges.size());
	PolygonTriangulator triangulator;
	std::vector<vec2> projected;
	std::vector<int> triangles;

	for (const carve::mesh::Mesh<3>* mesh : meshes)
	{
		for (const carve::mesh::Face<3>* carveFace : mesh->faces)
		{
			Face face;
			face.firstEdge = int(m_edges.size());
			face.numEdges = int(carveFace->n_edges);
			const carve::mesh::Edge<3>* edge = carveFace->edge;
			for (int ii = 0; ii < face.numEdges; ++ii)
			{
				const int start = getPoint(edge->vert);
				const int end = getPoint(edge->next->vert);
				edgeMap[meshset.edgeIndex(edge)] = int(m_edges.size());
				m_edges.push_back({ start, end, -1, int(m_faces.size()) });
				carveEdges.push_back(edge);
				edge = edge->next;
			}
			computePlane(face);

			bool isPlane = true;
			if (face.numEdges > 3 && face.normal.length2() > 0)
			{
				for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
				{
					if (std::abs(dot(face.normal, m_points[m_edges[ii].start] - face.center)) > tolerance)
					{
						isPlane = false;
						break;
					}
				}
			}

			if (isPlane)
			{
				m_faces.push_back(face);
				continue;
			}

			// replace the face by triangles
			const std::vector<HalfEdge> boundary(m_edges.begin() + face.firstEdge, m_edges.end());
			const std::vector<const carve::mesh::Edge<3>*> boundaryCarveEdges(carveEdges.end() - face.numEdges, carveEdges.end());
			m_edges.resize(face.firstEdge);
			carveEdges.resize(carveEdges.size() - face.numEdges);
			const Projection project(face.normal);
			projected.clear();
			for (const HalfEdge& halfEdge : boundary)
			{
				projected.push_back(project(m_points[halfEdge.start]));
			}
			triangles.clear();
			triangulator.triangulate(projected, { face.numEdges }, triangles);

			const int numPoints = face.numEdges;
			std::vector<std::pair<std::pair<int, int>, int> > innerEdges;
			for (size_t ii = 0; ii < triangles.size(); ii += 3)
			{
				Face triangle;
				triangle.firstEdge = int(m_edges.size());
				triangle.numEdges = 3;
				for (int jj = 0; jj < 3; ++jj)
				{
					const int a = triangles[ii + jj];
					const int b = triangles[ii + (jj + 1) % 3];
					const int edgeIndex = int(m_edges.size());
					m_edges.push_back({ boundary[a].start, boundary[b].start, -1, int(m_faces.size()) });
					if (b == (a + 1) % numPoints)
					{
						edgeMap[meshset.edgeIndex(boundaryCarveEdges[a])] = edgeIndex;
						carveEdges.push_back(boundaryCarveEdges[a]);
						continue;
					}

					carveEdges.push_back(nullptr);
					const auto opposite = std::find_if(innerEdges.begin(), innerEdges.end(), [a, b](const std::pair<std::pair<int, int>, int>& inner) { return inner.first == std::make_pair(b, a); });
					if (opposite != innerEdges.end())
					{
						m_edges[edgeIndex].pair = opposite->second;
						m_edges[opposite->second].pair = edgeIndex;
					}
					else
					{
						innerEdges.push_back({ { a, b }, edgeIndex });
					}
				}
				computePlane(triangle);
				m_faces.push_back(triangle);
			}
		}
	}

	for (size_t ii = 0; ii < carveEdges.size(); ++ii)
	{
		if (carveEdges[ii] && carveEdges[ii]->rev)
		{
			m_edges[firstEdge + ii].pair = edgeMap[meshset.edgeIndex(carveEdges[ii]->rev)];
		}
	}
}

shared_ptr<carve::mesh::MeshSet<3> > PolygonMesh::createMeshSet(double eps) const
{
	std::vector<int> polygons;
	polygons.reserve(m_edges.size() + m_faces.size());
	size_t numPolygons = 0;
	PolygonTriangulator triangulator;
	std::vector<int> faceEdges;
	for (const Face& face : m_faces)
	{
		faceEdges.resize(face.numEdges);
		std::iota(faceEdges.begin(), faceEdges.end(), face.firstEdge);
		addPolygons(faceEdges, face.normal, triangulator, polygons, numPolygons);
	}

	if (numPolygons == 0)
	{
		return shared_ptr<carve::mesh::MeshSet<3> >();
	}
	return std::make_shared<carve::mesh::MeshSet<3> >(m_points, numPolygons, polygons, eps);
}

void PolygonMesh::append(const PolygonMesh& other)
{
	const int firstPoint = int(m_points.size());
	const int firstEdge = int(m_edges.size());
	const int firstFace = int(m_faces.size());
	m_points.insert(m_points.end(), other.m_points.begin(), other.m_points.end());
	m_edges.insert(m_edges.end(), other.m_edges.begin(), other.m_edges.end());
	m_faces.insert(m_faces.end(), other.m_faces.begin(), other.m_faces.end());
	for (size_t ii = firstEdge; ii < m_edges.size(); ++ii)
	{
		HalfEdge& edge = m_edges[ii];
		edge.start += firstPoint;
		edge.end += firstPoint;
		edge.face += firstFace;
		if (edge.pair >= 0)
		{
			edge.pair += firstEdge;
		}
	}
	for (size_t ii = firstFace; ii < m_faces.size(); ++ii)
	{
		m_faces[ii].firstEdge += firstEdge;
		markAsChanged(int(ii));
	}
}

void PolygonMesh::addOppositeFaces()
{
	const int numEdges = int(m_edges.size());
	const int numFaces = int(m_faces.size());
	for (int ii = 0; ii < numEdges; ++ii)
	{
		const HalfEdge edge = m_edges[ii];
		m_edges.push_back({ edge.end, edge.start, edge.pair >= 0 ? edge.pair + numEdges : -1, edge.face + numFaces });
	}
	for (int ii = 0; ii < numFaces; ++ii)
	{
		const Face face = m_faces[ii];
		m_faces.push_back({ -face.normal, face.center, face.firstEdge + numEdges, face.numEdges });
	}
}

void PolygonMesh::invert()
{
	for (HalfEdge& edge : m_edges)
	{
		std::swap(edge.start, edge.end);
	}
	for (Face& face : m_faces)
	{
		face.normal = -face.normal;
	}
	resetSteps();
}

bool PolygonMesh::isClosed() const
{
	for (const HalfEdge& edge : m_edges)
	{
		if (edge.pair < 0)
		{
			return false;
		}
	}
	return true;
}

double PolygonMesh::computeVolume() const
{
	if (m_points.empty())
	{
		return 0;
	}

	const vec3& origin = m_points[0];
	double volume = 0;
	for (const Face& face : m_faces)
	{
		if (face.numEdges > 0)
		{
			const vec3 apex = m_points[m_edges[face.firstEdge].start] - origin;
			for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
			{
				volume += dot(apex, cross(m_points[m_edges[ii].start] - origin, m_points[m_edges[ii].end] - origin));
			}
		}
	}
	return volume / 6.0;
}

void PolygonMesh::computeFaceBoxes(std::vector<AxisAlignedBox>& boxes) const
{
	boxes.assign(m_faces.size(), AxisAlignedBox());
	for (const HalfEdge& edge : m_edges)
	{
		boxes[edge.face].extend(m_points[edge.start]);
	}
}

void PolygonMesh::simplify(double tolerance)
{
	if (tolerance != m_lastTolerance)
	{
		resetSteps();
		m_lastTolerance = tolerance;
	}
	for (Face& face : m_faces)
	{
		face.lastChange = std::min(face.lastChange, m_time);	// new faces
	}
	compact();

	// Only one folded face of each big face is merged at a time, for example at one of many openings in a wall. So rounds with folded faces have a higher limit
	const int maxNumRounds = 10;
	const int maxNumFoldedRounds = 200;
	int numFoldedRounds = 0;
	bool isFolded = true;
	bool isMoved = false;
	for (int round = 0; round - numFoldedRounds < maxNumRounds; ++round)
	{
		const bool isRemoved = removeSmallEdgesAndFaces(tolerance);
		if (!isRemoved && !isFolded && !isMoved)
		{
			break;
		}
		// Merged faces can have thin parts, where they touch themselves. The boundary can also touch itself where points have been removed or moved, so it has to be checked again
		isFolded = mergeFoldedFaces(tolerance);	// first, because bigger faces are often only partly covered
		const bool isMerged = mergeCoplanarFaces(tolerance);
		isFolded |= mergeFoldedFaces(tolerance);
		numFoldedRounds += isFolded && numFoldedRounds < maxNumFoldedRounds ? 1 : 0;
		const bool isStraightened = removePointsInStraightEdges(tolerance);
		if (!isRemoved && !isMerged && !isFolded && !isStraightened)
		{
			break;
		}
		isMoved = movePointsToPlanes(tolerance);	// faces that were not in the same plane before can be in the same plane now
	}
}

/// \brief findChangedFacesAndNeighbors: marks all faces that have been changed since the last run of a step, and the faces around them. Empty if there are no changed faces
std::vector<char> PolygonMesh::findChangedFacesAndNeighbors(int lastRun) const
{
	std::vector<char> isFound;
	for (size_t ii = 0; ii < m_faces.size(); ++ii)
	{
		const Face& face = m_faces[ii];
		if (face.lastChange < lastRun)
		{
			continue;
		}
		if (isFound.empty())
		{
			isFound.resize(m_faces.size(), 0);
		}
		isFound[ii] = 1;
		for (int jj = face.firstEdge; jj < face.firstEdge + face.numEdges; ++jj)
		{
			if (m_edges[jj].pair >= 0)
			{
				isFound[m_edges[m_edges[jj].pair].face] = 1;
			}
		}
	}
	return isFound;
}

/// \brief computeArea: two times the area of the face
double PolygonMesh::computeArea(const Face& face) const
{
	double area = 0;
	for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
	{
		area += dot(face.normal, cross(m_points[m_edges[ii].start] - face.center, m_points[m_edges[ii].end] - face.center));
	}
	return area;
}

/// \brief mergeCoplanarFaces: merges adjacent faces in the same plane
bool PolygonMesh::mergeCoplanarFaces(double tolerance)
{
	// only changed faces and the faces around them can be merged. A face without changes around it can only become a part of a region that begins at one of these faces
	const int lastRun = startStep(MERGE_COPLANAR_FACES);
	const std::vector<char> isCandidate = findChangedFacesAndNeighbors(lastRun);
	std::vector<int> order;
	for (int ii = 0; ii < int(isCandidate.size()); ++ii)
	{
		if (isCandidate[ii])
		{
			order.push_back(ii);
		}
	}
	if (order.empty())
	{
		return false;
	}

	// start with the biggest faces, since their planes are most accurate
	std::vector<double> areas(m_faces.size(), -1.0);
	const auto getArea = [&](int index)
	{
		double& area = areas[index];
		if (area < 0)
		{
			area = computeArea(m_faces[index]);
			if (area < 0)
			{
				// The points of a thin part have been moved to the other side. The direction of the boundary is always right
				m_faces[index].normal = -m_faces[index].normal;
				markAsChanged(index);
				area = -area;
			}
		}
		return area;
	};
	for (int index : order)
	{
		getArea(index);
	}
	std::stable_sort(order.begin(), order.end(), [&areas](int a, int b) { return areas[a] > areas[b]; });
	const auto isBigger = [&getArea](int a, int b)
	{
		const double areaA = getArea(a);
		const double areaB = getArea(b);
		return areaA > areaB || (areaA == areaB && a < b);
	};

	std::vector<int> regions(m_faces.size(), -1);
	std::vector<int> stack;
	bool anyMerged = false;
	for (int seed : order)
	{
		const Face& seedFace = m_faces[seed];
		if (regions[seed] >= 0)
		{
			continue;
		}
		regions[seed] = seed;
		if (seedFace.normal.length2() == 0)
		{
			continue;
		}

		stack.assign(1, seed);
		while (stack.size() > 0)
		{
			const Face& current = m_faces[stack.back()];
			stack.pop_back();
			for (int ii = current.firstEdge; ii < current.firstEdge + current.numEdges; ++ii)
			{
				const int pair = m_edges[ii].pair;
				if (pair < 0 || regions[m_edges[pair].face] >= 0)
				{
					continue;
				}
				const int neighbor = m_edges[pair].face;
				if (!isCandidate[neighbor] && isBigger(neighbor, seed))
				{
					continue;	// its own region, without other faces
				}
				const Face& neighborFace = m_faces[neighbor];
				if (neighborFace.normal.length2() > 0 && dot(neighborFace.normal, seedFace.normal) < COS_MAX_ANGLE_COPLANAR)
				{
					continue;
				}

				bool isCoplanar = true;
				for (int jj = neighborFace.firstEdge; jj < neighborFace.firstEdge + neighborFace.numEdges; ++jj)
				{
					if (std::abs(dot(seedFace.normal, m_points[m_edges[jj].start] - seedFace.center)) > tolerance)
					{
						isCoplanar = false;
						break;
					}
				}
				if (isCoplanar)
				{
					regions[neighbor] = seed;
					stack.push_back(neighbor);
					anyMerged = true;
					markAsChanged(seed);
				}
			}
		}
	}

	if (!anyMerged)
	{
		return false;
	}

	for (HalfEdge& edge : m_edges)
	{
		if (regions[edge.face] >= 0)
		{
			edge.face = regions[edge.face];
		}
	}
	removeInnerEdges();
	compact();
	return true;
}

/// \brief removePointsInStraightEdges: points that belong to only two faces are in the middle of an edge, if they are on the line between the adjacent points
bool PolygonMesh::removePointsInStraightEdges(double tolerance)
{
	std::vector<char> isPointOfChangedFace;
	if (!findPointsOfChangedFaces(startStep(REMOVE_POINTS), isPointOfChangedFace))
	{
		return false;
	}

	bool anyRemoved = false;
	struct PointEdges
	{
		int numOutgoing = 0;
		int outgoing[2] = { -1, -1 };
	};
	std::vector<PointEdges> pointEdges(m_points.size());
	for (size_t ii = 0; ii < m_edges.size(); ++ii)
	{
		if (m_edges[ii].face >= 0 && isPointOfChangedFace[m_edges[ii].start])
		{
			PointEdges& point = pointEdges[m_edges[ii].start];
			if (point.numOutgoing < 2)
			{
				point.outgoing[point.numOutgoing] = int(ii);
			}
			++point.numOutgoing;
		}
	}

	for (size_t ii = 0; ii < m_points.size(); ++ii)
	{
		if (pointEdges[ii].numOutgoing != 2)
		{
			continue;
		}
		const int toB = pointEdges[ii].outgoing[0];
		const int toA = pointEdges[ii].outgoing[1];
		const int fromB = m_edges[toB].pair;
		const int fromA = m_edges[toA].pair;
		if (fromA < 0 || fromB < 0 || m_edges[fromA].face != m_edges[toB].face || m_edges[fromB].face != m_edges[toA].face || m_edges[toA].face == m_edges[toB].face)
		{
			continue;
		}

		const int pointA = m_edges[toA].end;
		const int pointB = m_edges[toB].end;
		const vec3 direction = m_points[pointB] - m_points[pointA];
		const vec3 offset = m_points[ii] - m_points[pointA];
		const double length2 = direction.length2();
		const double position = dot(offset, direction);
		if (position <= 0 || position >= length2 || cross(offset, direction).length2() > tolerance * tolerance * length2)
		{
			continue;
		}

		m_edges[fromA].end = pointB;
		m_edges[fromB].end = pointA;
		m_edges[fromA].pair = fromB;
		m_edges[fromB].pair = fromA;
		markAsChanged(m_edges[toA].face);
		markAsChanged(m_edges[toB].face);
		m_edges[toA].face = -1;
		m_edges[toB].face = -1;
		anyRemoved = true;
	}
	if (anyRemoved)
	{
		compact();
	}
	return anyRemoved;
}

/// \brief movePointsToPlanes: after faces have been merged, or thin parts between them have been removed, points can have a distance to the planes of their faces. If it would stay, faces would not be
/// recognized as faces in the same plane in the next operation
/// \return true if a point has been moved by a distance that is relevant for the other steps
bool PolygonMesh::movePointsToPlanes(double tolerance)
{
	std::vector<char> isPointOfChangedFace;
	if (!findPointsOfChangedFaces(startStep(MOVE_POINTS), isPointOfChangedFace))
	{
		return false;
	}

	const double maxDistance = 0.01 * tolerance;
	const auto computeDistance = [this](const HalfEdge& edge) { return dot(m_faces[edge.face].normal, m_points[edge.start] - m_faces[edge.face].center); };
	std::vector<int> movementIndices;	// for each point, -1 if it is not moved
	int numMoved = 0;
	for (const HalfEdge& edge : m_edges)
	{
		if (isPointOfChangedFace[edge.start] && std::abs(computeDistance(edge)) > maxDistance)
		{
			if (movementIndices.empty())
			{
				movementIndices.resize(m_points.size(), -1);
			}
			if (movementIndices[edge.start] < 0)
			{
				movementIndices[edge.start] = numMoved++;
			}
		}
	}
	if (numMoved == 0)
	{
		return false;
	}

	std::vector<PointMovement> movements(numMoved);
	for (const HalfEdge& edge : m_edges)
	{
		if (movementIndices[edge.start] >= 0)
		{
			movements[movementIndices[edge.start]].addPlane(m_faces[edge.face].normal, -computeDistance(edge), 1.0);
			markAsChanged(edge.face);
		}
	}
	const double minRelevantDistance = 0.1 * tolerance;
	bool isMoved = false;
	for (size_t ii = 0; ii < m_points.size(); ++ii)
	{
		if (movementIndices[ii] >= 0)
		{
			const vec3 movement = movements[movementIndices[ii]].compute(3.0 * tolerance);
			m_points[ii] += movement;
			isMoved |= movement.length2() > minRelevantDistance * minRelevantDistance;
		}
	}
	return isMoved;
}

/// \brief removeSmallEdgesAndFaces: removes edges that are shorter than the tolerance, and faces or parts of faces that are thinner than the tolerance
bool PolygonMesh::removeSmallEdgesAndFaces(double tolerance)
{
	const int maxNumRounds = 50;
	bool anyChanged = false;
	std::vector<int> faceEdges;
	std::vector<AxisAlignedBox> edgeBoxes;
	for (int round = 0; round < maxNumRounds; ++round)
	{
		bool changed = mergeClosePoints(tolerance);
		if (changed)
		{
			compact();
		}

		// new half edges are added at the end while the faces are adapted, they are checked in the next round
		bool isClosed = false;
		const int lastRun = startStep(CLOSE_THIN_PARTS);
		for (const Face& face : m_faces)
		{
			if (face.lastChange < lastRun)
			{
				continue;
			}
			faceEdges.clear();
			for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
			{
				if (m_edges[ii].face >= 0)
				{
					faceEdges.push_back(ii);
				}
			}
			isClosed |= closeThinParts(faceEdges, edgeBoxes, face.normal, tolerance);
		}
		if (isClosed)
		{
			compact();
			changed = true;
		}
		if (!changed)
		{
			break;
		}
		anyChanged = true;
	}
	return anyChanged;
}

/// \brief mergeClosePoints: merges points of the same face if their distance is smaller than the tolerance, and removes edges between merged points
bool PolygonMesh::mergeClosePoints(double tolerance)
{
	std::vector<int> mergedPoints;	// the point that replaces each point. Empty if there are no merged points
	const auto findPoint = [&mergedPoints](int point)
	{
		while (mergedPoints[point] != point)
		{
			mergedPoints[point] = mergedPoints[mergedPoints[point]];
			point = mergedPoints[point];
		}
		return point;
	};
	const auto mergeIfClose = [&](int a, int b, const PlaneDistance& distance)
	{
		if (a == b || !distance.isClose(m_points[a], m_points[b]))
		{
			return;
		}
		if (mergedPoints.empty())
		{
			mergedPoints.resize(m_points.size());
			std::iota(mergedPoints.begin(), mergedPoints.end(), 0);
		}
		a = findPoint(a);
		b = findPoint(b);
		if (distance.isClose(m_points[a], m_points[b]))	// otherwise a chain of short edges would be merged to one point
		{
			mergedPoints[std::max(a, b)] = std::min(a, b);
		}
	};

	const int lastRun = startStep(MERGE_CLOSE_POINTS);
	const int maxEdgesWithoutSort = 12;
	std::vector<std::pair<double, int> > sortedPoints;
	for (const Face& face : m_faces)
	{
		if (face.lastChange < lastRun)
		{
			continue;
		}
		const int firstEdge = face.firstEdge;
		const int endEdge = face.firstEdge + face.numEdges;
		const PlaneDistance distance(face.normal, tolerance);
		if (face.numEdges <= maxEdgesWithoutSort)
		{
			for (int ii = firstEdge; ii < endEdge; ++ii)
			{
				for (int jj = ii + 1; jj < endEdge; ++jj)
				{
					mergeIfClose(m_edges[ii].start, m_edges[jj].start, distance);
				}
			}
			continue;
		}

		AxisAlignedBox box;
		for (int ii = firstEdge; ii < endEdge; ++ii)
		{
			box.extend(m_points[m_edges[ii].start]);
		}
		const int axis = box.longestAxis();
		sortedPoints.clear();
		for (int ii = firstEdge; ii < endEdge; ++ii)
		{
			sortedPoints.push_back({ m_points[m_edges[ii].start].v[axis], m_edges[ii].start });
		}
		std::sort(sortedPoints.begin(), sortedPoints.end());
		for (size_t ii = 0; ii < sortedPoints.size(); ++ii)
		{
			for (size_t jj = ii + 1; jj < sortedPoints.size() && sortedPoints[jj].first - sortedPoints[ii].first < 3.0 * tolerance; ++jj)
			{
				mergeIfClose(sortedPoints[ii].second, sortedPoints[jj].second, distance);
			}
		}
	}

	if (mergedPoints.empty())
	{
		return false;
	}
	for (HalfEdge& edge : m_edges)
	{
		const int start = findPoint(edge.start);
		const int end = findPoint(edge.end);
		if (start != edge.start || end != edge.end)
		{
			edge.start = start;
			edge.end = end;
			markAsChanged(edge.face);
			if (start == end)
			{
				edge.face = -1;
			}
		}
	}
	return true;
}

/// \brief closeThinParts: removes parts of a face that are thinner than the tolerance. The boundary edges on both sides of such a part run along each other in opposite directions.
/// Where the boundary only touches an edge at a corner, the corner becomes a point of the edge
/// \param faceEdges: all half edges of the face. New ones are added if edges have to be divided
/// \param boxes: temporary memory
bool PolygonMesh::closeThinParts(std::vector<int>& faceEdges, std::vector<AxisAlignedBox>& boxes, const vec3& normal, double tolerance)
{
	bool changed = false;
	const auto checkEdges = [&](size_t index1, size_t index2)
	{
		const int edge1 = faceEdges[index1];
		const int edge2 = faceEdges[index2];
		if (m_edges[edge1].face >= 0 && m_edges[edge2].face >= 0)
		{
			changed |= closeThinPart(edge1, edge2, normal, tolerance, faceEdges) || connectTouchingEdges(edge1, edge2, normal, tolerance, faceEdges, faceEdges);
		}
	};
	const auto addBoxes = [&]()
	{
		while (boxes.size() < faceEdges.size())
		{
			const HalfEdge& edge = m_edges[faceEdges[boxes.size()]];
			AxisAlignedBox box;
			box.extend(m_points[edge.start]);
			box.extend(m_points[edge.end]);
			box.addMargin(2.0 * tolerance);
			boxes.push_back(box);
		}
	};
	boxes.clear();
	addBoxes();
	const size_t maxEdgesWithoutTree = 64;
	if (faceEdges.size() <= maxEdgesWithoutTree)
	{
		for (size_t ii = 0; ii < faceEdges.size(); ++ii)
		{
			for (size_t jj = ii + 1; jj < faceEdges.size() && m_edges[faceEdges[ii]].face >= 0; ++jj)
			{
				if (boxes[ii].overlaps(boxes[jj]))
				{
					checkEdges(ii, jj);
					addBoxes();
				}
			}
		}
		return changed;
	}

	BoxTree tree;
	tree.build(boxes);
	for (int ii = 0; ii < int(boxes.size()); ++ii)
	{
		tree.query(boxes[ii], [&](int other)
		{
			if (other > ii)
			{
				checkEdges(ii, other);
			}
		});
	}
	return changed;
}

/// \brief closeThinPart: if two half edges of a face run along each other in opposite directions, the part of the face in between is removed, by connecting the adjacent faces directly
bool PolygonMesh::closeThinPart(int edge1, int edge2, const vec3& normal, double tolerance, std::vector<int>& faceEdges)
{
	const HalfEdge first = m_edges[edge1];
	const HalfEdge second = m_edges[edge2];
	if (first.start != second.end || first.end != second.start)
	{
		const vec3& start1 = m_points[first.start];
		const vec3& start2 = m_points[second.start];
		const vec3 direction1 = m_points[first.end] - start1;
		const vec3 direction2 = m_points[second.end] - start2;
		if (dot(direction1, direction2) >= 0)
		{
			return false;
		}

		// positions of the second edge along the first edge
		const double length2 = direction1.length2();
		const double position2 = dot(start2 - start1, direction1);
		const double positionEnd2 = position2 + dot(direction2, direction1);
		const double commonLength = std::min(position2, length2) - std::max(positionEnd2, 0.0);
		if (commonLength <= 0 || commonLength * commonLength <= tolerance * tolerance * length2)
		{
			return false;
		}

		const PlaneDistance distance(normal, tolerance);
		const bool startsAtFirst = positionEnd2 < 0;
		const bool endsAtFirst = position2 > length2;
		if (!(startsAtFirst ? distance.isOnLine(start1, start2, direction2) : distance.isOnLine(m_points[second.end], start1, direction1))
			|| !(endsAtFirst ? distance.isOnLine(m_points[first.end], start2, direction2) : distance.isOnLine(start2, start1, direction1)))
		{
			return false;
		}

		// divide the edges, so that edge1 and edge2 are only the common part
		const int commonStart = startsAtFirst ? first.start : second.end;
		const int commonEnd = endsAtFirst ? first.end : second.start;
		if (!canDivideEdge(first, commonStart, commonEnd) || !canDivideEdge(second, commonEnd, commonStart))
		{
			return false;
		}
		if (commonStart != first.start)
		{
			edge1 = divideEdge(edge1, commonStart, faceEdges);
		}
		if (commonEnd != first.end)
		{
			divideEdge(edge1, commonEnd, faceEdges);
		}
		if (commonEnd != second.start)
		{
			edge2 = divideEdge(edge2, commonEnd, faceEdges);
		}
		if (commonStart != second.end)
		{
			divideEdge(edge2, commonStart, faceEdges);
		}
	}

	const int pair1 = m_edges[edge1].pair;
	const int pair2 = m_edges[edge2].pair;
	if (pair1 != edge2)
	{
		if (pair1 >= 0)
		{
			m_edges[pair1].pair = pair2;
			markAsChanged(m_edges[pair1].face);
		}
		if (pair2 >= 0)
		{
			m_edges[pair2].pair = pair1;
			markAsChanged(m_edges[pair2].face);
		}
	}
	markAsChanged(first.face);
	m_edges[edge1].face = -1;
	m_edges[edge2].face = -1;
	return true;
}

/// \brief connectTouchingEdges: if a half edge starts in the middle of another one, the other one is divided at this point
/// \param faceEdges1, faceEdges2: half edges of the faces that the two edges belong to, new half edges are added
bool PolygonMesh::connectTouchingEdges(int edge1, int edge2, const vec3& normal, double tolerance, std::vector<int>& faceEdges1, std::vector<int>& faceEdges2)
{
	const auto divideIfTouching = [&](int edge, int point, std::vector<int>& faceEdges)
	{
		const HalfEdge& halfEdge = m_edges[edge];
		if (point == halfEdge.start || point == halfEdge.end)
		{
			return false;
		}
		const vec3& start = m_points[halfEdge.start];
		const vec3 direction = m_points[halfEdge.end] - start;
		const double position = dot(m_points[point] - start, direction);
		if (position <= 0 || position >= direction.length2() || !PlaneDistance(normal, tolerance).isOnLine(m_points[point], start, direction) || !canDivideEdge(halfEdge, point, halfEdge.end))
		{
			return false;
		}
		divideEdge(edge, point, faceEdges);
		return true;
	};
	return divideIfTouching(edge1, m_edges[edge2].start, faceEdges1) || divideIfTouching(edge2, m_edges[edge1].start, faceEdges2);
}

/// \brief canDivideEdge: an edge is only divided if all parts are shorter, otherwise edges between very close points could be divided again and again
/// \param a, b: the edge would go from its start point to a, b and its end point. They can be equal to the start and end point
bool PolygonMesh::canDivideEdge(const HalfEdge& edge, int a, int b) const
{
	const auto distance2 = [this](int p, int q) { return (m_points[p] - m_points[q]).length2(); };
	double length2 = distance2(edge.start, edge.end);
	if (a != edge.start)
	{
		const double remaining2 = distance2(a, edge.end);
		if (distance2(edge.start, a) >= length2 || remaining2 >= length2)
		{
			return false;
		}
		length2 = remaining2;
	}
	return b == edge.end || (distance2(a, b) < length2 && distance2(b, edge.end) < length2);
}

/// \brief divideEdge: divides a half edge and its pair at a point. The given half edge ends at the point afterwards
/// \param faceEdges: new half edges are added if they belong to the same face as the given half edge
/// \return new half edge, that starts at the point
int PolygonMesh::divideEdge(int edge, int point, std::vector<int>& faceEdges)
{
	const int face = m_edges[edge].face;
	const int pair = m_edges[edge].pair;
	const int remaining = int(m_edges.size());
	m_edges.push_back({ point, m_edges[edge].end, pair, face });
	m_edges[edge].end = point;
	markAsChanged(face);
	faceEdges.push_back(remaining);
	if (pair >= 0)
	{
		const int remainingPair = int(m_edges.size());
		m_edges.push_back({ point, m_edges[pair].end, edge, m_edges[pair].face });
		m_edges[pair].end = point;
		m_edges[pair].pair = remaining;
		m_edges[edge].pair = remainingPair;
		markAsChanged(m_edges[pair].face);
		if (m_edges[pair].face == face)
		{
			faceEdges.push_back(remainingPair);
		}
	}
	return remaining;
}

/// \brief mergeFoldedFaces: adjacent faces in the same plane with opposite normal vectors have no volume in between. They are replaced by the parts that are not covered by the other one
bool PolygonMesh::mergeFoldedFaces(double tolerance)
{
	const int lastRun = startStep(MERGE_FOLDED_FACES);
	const std::vector<char> isCandidate = findChangedFacesAndNeighbors(lastRun);
	bool anyMerged = false;
	const int numFaces = int(isCandidate.size());
	std::vector<char> isChanged(numFaces, 0);
	std::vector<int> lastTested(numFaces, -1);
	std::vector<int> remainingEdges;
	for (int ii = 0; ii < numFaces; ++ii)
	{
		if (!isCandidate[ii])
		{
			continue;
		}
		for (int jj = m_faces[ii].firstEdge; jj < m_faces[ii].firstEdge + m_faces[ii].numEdges && !isChanged[ii]; ++jj)
		{
			const int neighbor = m_edges[jj].pair >= 0 ? m_edges[m_edges[jj].pair].face : -1;
			if (neighbor <= ii || neighbor >= numFaces || isChanged[neighbor] || lastTested[neighbor] == ii || dot(m_faces[ii].normal, m_faces[neighbor].normal) > -COS_MAX_ANGLE_COPLANAR)
			{
				continue;
			}
			lastTested[neighbor] = ii;
			const bool isNeighborBigger = computeArea(m_faces[neighbor]) > computeArea(m_faces[ii]);
			const int bigger = isNeighborBigger ? neighbor : ii;
			const int smaller = isNeighborBigger ? ii : neighbor;

			// The smaller face has the opposite orientation, so that its boundary is the boundary of a hole
			bool isInPlane = true;
			remainingEdges.clear();
			for (int face : { bigger, smaller })
			{
				for (int kk = m_faces[face].firstEdge; kk < m_faces[face].firstEdge + m_faces[face].numEdges; ++kk)
				{
					const int pair = m_edges[kk].pair;
					if (pair < 0 || m_edges[pair].face != (face == bigger ? smaller : bigger))
					{
						remainingEdges.push_back(kk);
						isInPlane &= std::abs(dot(m_faces[bigger].normal, m_points[m_edges[kk].start] - m_faces[bigger].center)) <= tolerance;
					}
				}
			}
			if (!isInPlane)
			{
				continue;
			}

			// Parts of the smaller face that are not covered by the bigger one keep their orientation
			const std::vector<Region> regions = findRegions(remainingEdges, m_faces[bigger].normal);
			const bool isValid = std::all_of(regions.begin(), regions.end(), [&](const Region& region)
				{
					return isValidRegion(region.edges, region.isCounterClockwise ? m_faces[bigger].normal : -m_faces[bigger].normal, tolerance);
				});
			if (!isValid)
			{
				// Maybe the boundaries cross each other without a common point, or only separate parts of the faces belong together. The faces are checked again in the next round
				const size_t numEdges = m_edges.size();
				if (connectCrossingEdges(m_faces[bigger], m_faces[smaller], tolerance))
				{
					for (size_t kk = numEdges; kk < m_edges.size(); ++kk)
					{
						if (m_edges[kk].face >= 0 && m_edges[kk].face < numFaces)
						{
							isChanged[m_edges[kk].face] = 1;	// its edges are not in one range any more
						}
					}
				}
				else
				{
					isChanged[bigger] = separateRegions(bigger) ? 1 : 0;
					isChanged[smaller] = separateRegions(smaller) ? 1 : 0;
				}
				anyMerged |= isChanged[bigger] || isChanged[smaller];
				continue;
			}

			for (int face : { bigger, smaller })
			{
				markAsChanged(face);
				for (int kk = m_faces[face].firstEdge; kk < m_faces[face].firstEdge + m_faces[face].numEdges; ++kk)
				{
					m_edges[kk].face = -1;
				}
			}
			bool isFaceUsed[2] = { false, false };
			for (const Region& region : regions)
			{
				int face = region.isCounterClockwise ? bigger : smaller;
				if (isFaceUsed[region.isCounterClockwise ? 0 : 1])
				{
					const Face copy = m_faces[face];
					face = int(m_faces.size());
					m_faces.push_back(copy);
				}
				isFaceUsed[region.isCounterClockwise ? 0 : 1] = true;
				for (int edge : region.edges)
				{
					m_edges[edge].face = face;
				}
			}
			// The edges are not sorted by face any more, so the faces are checked again in the next round
			isChanged[bigger] = 1;
			isChanged[smaller] = 1;
			anyMerged = true;
		}
	}

	if (anyMerged)
	{
		compact();
	}
	return anyMerged;
}

/// \brief connectCrossingEdges: where edges of two faces in the same plane cross or touch each other, both are divided at a common point
bool PolygonMesh::connectCrossingEdges(const Face& face1, const Face& face2, double tolerance)
{
	const vec3 normal = face1.normal;
	std::vector<int> edges1(face1.numEdges);
	std::iota(edges1.begin(), edges1.end(), face1.firstEdge);
	std::vector<int> edges2(face2.numEdges);
	std::iota(edges2.begin(), edges2.end(), face2.firstEdge);
	bool anyConnected = false;
	for (size_t ii = 0; ii < edges1.size(); ++ii)
	{
		for (size_t jj = 0; jj < edges2.size(); ++jj)
		{
			const HalfEdge first = m_edges[edges1[ii]];
			const HalfEdge second = m_edges[edges2[jj]];
			if (first.start == second.start || first.start == second.end || first.end == second.start || first.end == second.end)
			{
				continue;
			}
			if (connectTouchingEdges(edges1[ii], edges2[jj], normal, tolerance, edges1, edges2))
			{
				anyConnected = true;
				continue;
			}

			const vec3 direction1 = m_points[first.end] - m_points[first.start];
			const vec3 direction2 = m_points[second.end] - m_points[second.start];
			const vec3 distance = m_points[second.start] - m_points[first.start];
			const double determinant = dot(normal, cross(direction1, direction2));
			const double length1 = direction1.length();
			const double length2 = direction2.length();
			if (std::abs(determinant) <= tolerance * std::max(length1, length2))
			{
				continue;
			}
			const double position1 = dot(normal, cross(distance, direction2)) / determinant;
			const double position2 = dot(normal, cross(distance, direction1)) / determinant;
			if (std::min(position1, 1.0 - position1) * length1 > tolerance && std::min(position2, 1.0 - position2) * length2 > tolerance)
			{
				const int point = int(m_points.size());
				m_points.push_back((m_points[first.start] + direction1 * position1 + m_points[second.start] + direction2 * position2) * 0.5);
				divideEdge(edges1[ii], point, edges1);
				divideEdge(edges2[jj], point, edges2);
				anyConnected = true;
			}
		}
	}
	return anyConnected;
}

/// \brief isValidRegion: checks if half edges are the boundary of a region with the given normal vector, so that no part of it has the opposite orientation
bool PolygonMesh::isValidRegion(const std::vector<int>& edges, const vec3& normal, double tolerance) const
{
	PolygonTriangulator triangulator;
	std::vector<int> polygons;
	size_t numPolygons = 0;
	addPolygons(edges, normal, triangulator, polygons, numPolygons);

	const Projection project(normal);
	std::vector<vec2> points;
	std::vector<int> triangles;
	for (size_t ii = 0; ii < polygons.size(); ii += polygons[ii] + 1)
	{
		points.clear();
		for (int jj = 1; jj <= polygons[ii]; ++jj)
		{
			points.push_back(project(m_points[polygons[ii + jj]]));
		}
		triangles.clear();
		triangulator.triangulate(points, { polygons[ii] }, triangles);
		for (size_t jj = 0; jj + 2 < triangles.size(); jj += 3)
		{
			const vec2 ab = points[triangles[jj + 1]] - points[triangles[jj]];
			const vec2 ac = points[triangles[jj + 2]] - points[triangles[jj]];
			const double maxLength2 = std::max(std::max(ab.length2(), ac.length2()), (ac - ab).length2());
			if (carve::geom::cross(ab, ac) < -tolerance * std::sqrt(maxLength2))
			{
				return false;
			}
		}
	}
	return true;
}

/// \brief removeInnerEdges: edges that have the same face on both sides are not part of its boundary
void PolygonMesh::removeInnerEdges()
{
	for (HalfEdge& edge : m_edges)
	{
		if (edge.face >= 0 && edge.pair >= 0 && m_edges[edge.pair].face == edge.face)
		{
			m_edges[edge.pair].face = -1;
			edge.face = -1;
		}
	}
}

void PolygonMesh::compact()
{
	// count edges per face
	std::vector<int> faceMap(m_faces.size(), 0);
	std::vector<int> pointMap(m_points.size(), -1);
	for (const HalfEdge& edge : m_edges)
	{
		if (edge.face >= 0)
		{
			++faceMap[edge.face];
			pointMap[edge.start] = 0;
			pointMap[edge.end] = 0;
		}
	}

	int numFaces = 0;
	int numEdges = 0;
	std::vector<int> nextEdge(m_faces.size(), 0);
	for (size_t ii = 0; ii < m_faces.size(); ++ii)
	{
		const int numFaceEdges = faceMap[ii];
		if (numFaceEdges > 0)
		{
			Face face = m_faces[ii];
			face.firstEdge = numEdges;
			face.numEdges = numFaceEdges;
			nextEdge[ii] = numEdges;
			faceMap[ii] = numFaces;
			m_faces[numFaces++] = face;
			numEdges += numFaceEdges;
		}
	}
	m_faces.resize(numFaces);

	int numPoints = 0;
	for (size_t ii = 0; ii < m_points.size(); ++ii)
	{
		if (pointMap[ii] == 0)
		{
			pointMap[ii] = numPoints;
			m_points[numPoints++] = m_points[ii];
		}
	}
	m_points.resize(numPoints);

	std::vector<int> edgeMap(m_edges.size(), -1);
	for (size_t ii = 0; ii < m_edges.size(); ++ii)
	{
		if (m_edges[ii].face >= 0)
		{
			edgeMap[ii] = nextEdge[m_edges[ii].face]++;
		}
	}
	std::vector<HalfEdge> edges(numEdges);
	for (size_t ii = 0; ii < m_edges.size(); ++ii)
	{
		const HalfEdge& edge = m_edges[ii];
		if (edge.face >= 0)
		{
			edges[edgeMap[ii]] = { pointMap[edge.start], pointMap[edge.end], edge.pair >= 0 ? edgeMap[edge.pair] : -1, faceMap[edge.face] };
		}
	}
	m_edges.swap(edges);
}

/// \brief separateTouchingEdges: where more than two faces meet at an edge, connects the faces that have a part of the volume between them
void PolygonMesh::separateTouchingEdges()
{
	std::vector<std::pair<std::pair<int, int>, int> > sortedEdges;	// lower and upper point index, half edge
	sortedEdges.reserve(m_edges.size() / 2);
	for (int ii = 0; ii < int(m_edges.size()); ++ii)
	{
		if (m_edges[ii].pair > ii)
		{
			sortedEdges.push_back({ std::minmax(m_edges[ii].start, m_edges[ii].end), ii });
		}
	}
	std::sort(sortedEdges.begin(), sortedEdges.end());

	std::vector<std::pair<double, int> > facesAroundEdge;	// angle, half edge
	for (size_t begin = 0, end = 0; begin < sortedEdges.size(); begin = end)
	{
		while (end < sortedEdges.size() && sortedEdges[end].first == sortedEdges[begin].first)
		{
			++end;
		}
		if (end - begin == 1)
		{
			continue;
		}

		// sort the faces by their angle around the edge
		const int edgeStart = sortedEdges[begin].first.first;
		const vec3 direction = m_points[sortedEdges[begin].first.second] - m_points[edgeStart];
		const auto directionIntoFace = [&](int edge)
		{
			const vec3 intoFace = cross(m_faces[m_edges[edge].face].normal, direction);
			return m_edges[edge].start == edgeStart ? intoFace : -intoFace;
		};
		const vec3 axisX = directionIntoFace(sortedEdges[begin].second);
		const vec3 axisY = cross(direction, axisX) / std::max(direction.length(), std::numeric_limits<double>::min());
		facesAroundEdge.clear();
		for (size_t ii = begin; ii < end; ++ii)
		{
			for (int edge : { sortedEdges[ii].second, m_edges[sortedEdges[ii].second].pair })
			{
				const vec3 intoFace = directionIntoFace(edge);
				facesAroundEdge.push_back({ std::atan2(dot(intoFace, axisY), dot(intoFace, axisX)), edge });
			}
		}
		std::sort(facesAroundEdge.begin(), facesAroundEdge.end());

		// The volume begins at a half edge in opposite direction, and ends at the next half edge in forward direction
		const size_t numFaces = facesAroundEdge.size();
		const auto isForward = [&](size_t index) { return m_edges[facesAroundEdge[index % numFaces].second].start == edgeStart; };
		bool isAlternating = true;
		for (size_t ii = 0; ii < numFaces; ++ii)
		{
			isAlternating &= isForward(ii) != isForward(ii + 1);
		}
		for (size_t ii = 0; ii < numFaces && isAlternating; ++ii)
		{
			if (!isForward(ii))
			{
				const int edge = facesAroundEdge[ii].second;
				const int pair = facesAroundEdge[(ii + 1) % numFaces].second;
				m_edges[edge].pair = pair;
				m_edges[pair].pair = edge;
			}
		}
	}
}

void PolygonMesh::separateTouchingParts()
{
	separateTouchingEdges();
	resetSteps();	// faces can get several points at the same position

	std::vector<int> previousEdges(m_edges.size(), -1);
	std::vector<int> faceEdges;
	std::vector<int> loopEdges;
	std::vector<int> loopSizes;
	for (const Face& face : m_faces)
	{
		faceEdges.resize(face.numEdges);
		std::iota(faceEdges.begin(), faceEdges.end(), face.firstEdge);
		loopEdges.clear();
		loopSizes.clear();
		traceLoops(faceEdges, face.normal, loopEdges, loopSizes);
		size_t loopBegin = 0;
		for (int loopSize : loopSizes)
		{
			for (int ii = 0; ii < loopSize; ++ii)
			{
				previousEdges[loopEdges[loopBegin + (ii + 1) % loopSize]] = loopEdges[loopBegin + ii];
			}
			loopBegin += loopSize;
		}
	}

	// All half edges that are found by going from face to face around the point can keep it
	std::vector<char> isUsed(m_points.size(), 0);
	std::vector<char> isVisited(m_edges.size(), 0);
	for (int ii = 0; ii < int(m_edges.size()); ++ii)
	{
		if (isVisited[ii])
		{
			continue;
		}
		int point = m_edges[ii].start;
		if (isUsed[point])
		{
			m_points.push_back(vec3(m_points[point]));
			isUsed.push_back(0);
			point = int(m_points.size()) - 1;
		}
		isUsed[point] = 1;
		for (int edge = ii; edge >= 0 && !isVisited[edge]; edge = m_edges[previousEdges[edge]].pair)
		{
			isVisited[edge] = 1;
			m_edges[edge].start = point;
			m_edges[previousEdges[edge]].end = point;
		}
	}
}

/// \brief traceLoops: sorts the half edges of a face along its boundary loops. Each loop passes through a point only once
void PolygonMesh::traceLoops(const std::vector<int>& edges, const vec3& normal, std::vector<int>& loopEdges, std::vector<int>& loopSizes) const
{
	std::vector<std::pair<int, int> > sorted(edges.size());	// start point, index in edges
	for (size_t ii = 0; ii < edges.size(); ++ii)
	{
		sorted[ii] = { m_edges[edges[ii]].start, int(ii) };
	}
	std::sort(sorted.begin(), sorted.end());
	const bool hasCommonPoints = std::adjacent_find(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first == b.first; }) != sorted.end();

	std::vector<char> isUsed(edges.size(), 0);
	std::vector<int> path;
	for (int first = 0; first < int(edges.size()); ++first)
	{
		if (isUsed[first])
		{
			continue;
		}

		const size_t loopBegin = loopEdges.size();
		int current = first;
		while (current >= 0)
		{
			isUsed[current] = 1;
			loopEdges.push_back(edges[current]);
			const HalfEdge& currentEdge = m_edges[edges[current]];
			const int point = currentEdge.end;
			if (point == m_edges[edges[first]].start)
			{
				break;
			}

			// If several edges begin at this point, take the first one clockwise from the current edge, so that the loop encloses only one part of the face
			int next = -1;
			double minAngle = 0;
			auto it = std::lower_bound(sorted.begin(), sorted.end(), std::make_pair(point, 0));
			for (; it != sorted.end() && it->first == point; ++it)
			{
				if (isUsed[it->second])
				{
					continue;
				}
				double angle = 0;
				const bool hasAlternative = next >= 0 || (it + 1 != sorted.end() && (it + 1)->first == point);
				if (hasAlternative)
				{
					const vec3 outgoing = m_points[m_edges[edges[it->second]].end] - m_points[point];
					const vec3 backward = m_points[currentEdge.start] - m_points[point];
					angle = std::atan2(dot(normal, cross(outgoing, backward)), dot(outgoing, backward));
					if (angle <= 0)
					{
						angle += 2.0 * M_PI;
					}
				}
				if (next < 0 || angle < minAngle)
				{
					next = it->second;
					minAngle = angle;
				}
			}
			current = next;
		}
		if (!hasCommonPoints)
		{
			loopSizes.push_back(int(loopEdges.size() - loopBegin));
			continue;
		}

		// divide the loop where it passes through the same point again
		const std::vector<int> loop(loopEdges.begin() + loopBegin, loopEdges.end());
		loopEdges.resize(loopBegin);
		path.clear();
		for (int edge : loop)
		{
			path.push_back(edge);
			const auto isStart = [&](int other) { return m_edges[other].start == m_edges[edge].end; };
			const auto it = std::find_if(path.begin(), path.end(), isStart);
			if (it != path.end())
			{
				loopSizes.push_back(int(path.end() - it));
				loopEdges.insert(loopEdges.end(), it, path.end());
				path.erase(it, path.end());
			}
		}
		if (path.size() > 0)
		{
			loopSizes.push_back(int(path.size()));
			loopEdges.insert(loopEdges.end(), path.begin(), path.end());
		}
	}
}

/// \brief findLoops: traces the boundary loops of a region and finds the outer loop of each hole
/// \param loopEdges: the half edges, sorted along the loops
std::vector<PolygonMesh::Loop> PolygonMesh::findLoops(const std::vector<int>& edges, const vec3& normal, std::vector<int>& loopEdges) const
{
	std::vector<int> loopSizes;
	loopEdges.clear();
	loopEdges.reserve(edges.size());
	traceLoops(edges, normal, loopEdges, loopSizes);
	if (loopSizes.size() == 1)
	{
		return { { 0, loopEdges.size(), true, -1 } };
	}

	const Projection project(normal);
	std::vector<vec2> projected;
	projected.reserve(loopEdges.size());
	for (int edge : loopEdges)
	{
		projected.push_back(project(m_points[m_edges[edge].start]));
	}
	std::vector<Loop> loops;
	std::vector<double> areas;
	size_t loopBegin = 0;
	for (int loopSize : loopSizes)
	{
		areas.push_back(signedArea(projected, loopBegin, loopBegin + loopSize));
		loops.push_back({ loopBegin, loopBegin + loopSize, areas.back() > 0, -1 });
		loopBegin += loopSize;
	}

	for (Loop& hole : loops)
	{
		if (hole.isCounterClockwise)
		{
			continue;
		}

		// Find the smallest loop around the hole. Corners of the hole can be on the boundary of the loop, so check also the middle of each edge. At least half of these points need to be inside
		size_t maxPointsInside = hole.end - hole.begin;
		for (size_t ii = 0; ii < loops.size(); ++ii)
		{
			if (!loops[ii].isCounterClockwise)
			{
				continue;
			}
			size_t numPointsInside = 0;
			for (size_t jj = hole.begin, previous = hole.end - 1; jj < hole.end; previous = jj++)
			{
				const vec2 middle = (projected[previous] + projected[jj]) * 0.5;
				numPointsInside += isPointInPolygon(projected[jj], projected, loops[ii].begin, loops[ii].end) ? 1 : 0;
				numPointsInside += isPointInPolygon(middle, projected, loops[ii].begin, loops[ii].end) ? 1 : 0;
			}
			if (numPointsInside > maxPointsInside || (numPointsInside == maxPointsInside && (hole.outerLoop < 0 || areas[ii] < areas[hole.outerLoop])))
			{
				maxPointsInside = numPointsInside;
				hole.outerLoop = int(ii);
			}
		}
	}
	return loops;
}

/// \brief addPolygons: converts a region, given by the half edges of its boundary, to polygons without holes. Each one is the number of points followed by the point indices
void PolygonMesh::addPolygons(const std::vector<int>& edges, const vec3& normal, PolygonTriangulator& triangulator, std::vector<int>& polygons, size_t& numPolygons) const
{
	std::vector<int> loopPoints;
	const std::vector<Loop> loops = findLoops(edges, normal, loopPoints);
	for (int& point : loopPoints)
	{
		point = m_edges[point].start;
	}

	const Projection project(normal);
	std::vector<vec2> points2D;
	std::vector<int> points3D;
	std::vector<int> sizes;
	std::vector<int> triangles;
	for (size_t ii = 0; ii < loops.size(); ++ii)
	{
		// A hole without outer loop is a very thin part of the face, where the orientation depends on rounding errors
		if (loops[ii].outerLoop >= 0)
		{
			continue;
		}
		points3D.assign(loopPoints.begin() + loops[ii].begin, loopPoints.begin() + loops[ii].end);
		sizes.assign(1, int(points3D.size()));
		for (const Loop& hole : loops)
		{
			if (hole.outerLoop == int(ii))
			{
				points3D.insert(points3D.end(), loopPoints.begin() + hole.begin, loopPoints.begin() + hole.end);
				sizes.push_back(int(hole.end - hole.begin));
			}
		}

		if (sizes.size() == 1)
		{
			if (points3D.size() >= 3)
			{
				polygons.push_back(int(points3D.size()));
				polygons.insert(polygons.end(), points3D.begin(), points3D.end());
				++numPolygons;
			}
			continue;
		}

		points2D.clear();
		for (int point : points3D)
		{
			points2D.push_back(project(m_points[point]));
		}
		triangles.clear();
		triangulator.triangulate(points2D, sizes, triangles, false);
		for (size_t jj = 0; jj + 2 < triangles.size(); jj += 3)
		{
			const int a = points3D[triangles[jj]];
			const int b = points3D[triangles[jj + 1]];
			const int c = points3D[triangles[jj + 2]];
			if (a != b && b != c && c != a)
			{
				polygons.insert(polygons.end(), { 3, a, b, c });
				++numPolygons;
			}
		}
	}
}

/// \brief findRegions: divides half edges in the same plane into the boundaries of connected regions
std::vector<PolygonMesh::Region> PolygonMesh::findRegions(const std::vector<int>& edges, const vec3& normal) const
{
	std::vector<int> loopEdges;
	const std::vector<Loop> loops = findLoops(edges, normal, loopEdges);
	std::vector<Region> regions;
	for (size_t ii = 0; ii < loops.size(); ++ii)
	{
		if (loops[ii].outerLoop >= 0)
		{
			continue;
		}
		regions.push_back({ {}, loops[ii].isCounterClockwise });
		for (size_t jj = 0; jj < loops.size(); ++jj)
		{
			if (jj == ii || loops[jj].outerLoop == int(ii))
			{
				regions.back().edges.insert(regions.back().edges.end(), loopEdges.begin() + loops[jj].begin, loopEdges.begin() + loops[jj].end);
			}
		}
	}
	return regions;
}

/// \brief separateRegions: creates a new face for each separate part of a face
/// \return false if the face has only one part
bool PolygonMesh::separateRegions(int faceIndex)
{
	const Face face = m_faces[faceIndex];
	std::vector<int> edges(face.numEdges);
	std::iota(edges.begin(), edges.end(), face.firstEdge);
	const std::vector<Region> regions = findRegions(edges, face.normal);
	for (size_t ii = 1; ii < regions.size(); ++ii)
	{
		for (int edge : regions[ii].edges)
		{
			m_edges[edge].face = int(m_faces.size());
		}
		m_faces.push_back({ face.normal, face.center, 0, 0 });
		markAsChanged(int(m_faces.size()) - 1);
	}
	if (regions.size() > 1)
	{
		markAsChanged(faceIndex);
	}
	return regions.size() > 1;
}
