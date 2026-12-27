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
#include <numeric>
#include <optional>

#include "BoxTree.h"
#include "FaceBuilder.h"
#include "GeomUtils.h"
#include "MeshOps.h"
#include "MeshRepair.h"

namespace
{
	// Distances up to which points on open edges are merged, one after the other until the mesh is closed. Different positions come mostly from numbers with few decimals [m]
	const double MERGE_TOLERANCES[] = { 1.0e-6, 1.0e-5, 1.0e-4 };

	// maximum tolerance relative to the size of the mesh, and to its smallest size in the direction of an axis. Otherwise, both sides of a thin plate could be merged
	const double MAX_RELATIVE_TOLERANCE = 1.0e-4;
	const double MAX_TOLERANCE_PER_THICKNESS = 0.1;

	// If merged points make the surface smaller than that, a part of it is gone
	const double MIN_RELATIVE_SURFACE = 0.99;

	// Holes are only closed if they are small compared with the existing surface. Otherwise it is not clear how the closed surface should look like
	const double MAX_RELATIVE_HOLE_AREA = 0.35;
	const double MAX_RELATIVE_CURVED_HOLE_AREA = 0.01;

	// Curved holes that are so small compared with the surface of all parts are always closed, otherwise the complete body would be open because of a tiny part
	const double MAX_RELATIVE_TINY_HOLE_AREA = 0.001;

	// maximum distance of the points of a plane hole to its plane, relative to the size of the hole
	const double MAX_RELATIVE_HOLE_DEPTH = 0.05;

	// relative tolerance for the comparison of volumes and boxes
	const double RELATIVE_EPSILON = 1.0e-6;

	// The bounding box of a void can be a little greater than the box of the solid around it, relative to the size of the solid
	const double BOX_TOLERANCE = 2.0e-5;

	// number of points that are compared with the faces of a mesh, before it is worth to create a tree with these faces
	const int MIN_TESTS_FOR_TREE = 64;

	/// Sets of connected objects, given by their indices
	class ConnectedSets
	{
	public:
		explicit ConnectedSets(size_t numObjects) : m_parents(numObjects) { std::iota(m_parents.begin(), m_parents.end(), 0); }
		int find(int index)
		{
			while (m_parents[index] != index)
			{
				m_parents[index] = m_parents[m_parents[index]];
				index = m_parents[index];
			}
			return index;
		}
		void unite(int index, int other) { m_parents[find(index)] = find(other); }

	private:
		std::vector<int> m_parents;
	};

	/// Polygons with common points. The connections between the polygons are only given by the point indices
	class ConnectedPolygons
	{
	public:
		ConnectedPolygons(const carve::input::PolyhedronData& polyhedron) : m_points(polyhedron.points)
		{
			m_firstIndices.reserve(polyhedron.faceCount + 1);
			m_indices.reserve(polyhedron.faceIndices.size());
			for (size_t pos = 0; pos < polyhedron.faceIndices.size(); pos += polyhedron.faceIndices[pos] + 1)
			{
				m_firstIndices.push_back(int(m_indices.size()));
				const auto first = polyhedron.faceIndices.begin() + pos + 1;
				m_indices.insert(m_indices.end(), first, first + polyhedron.faceIndices[pos]);
			}
			m_firstIndices.push_back(int(m_indices.size()));
			update();
		}

		size_t getNumOpenEdges() const { return m_openEdges.size(); }
		double computeSurfaceArea() const;
		double getRemovedArea() const { return m_removedArea; }

		/// Merges points and divides edges, until nothing changes any more
		void connect(double tolerance)
		{
			const int maxNumRounds = 10;
			for (int round = 0; round < maxNumRounds && m_openEdges.size() > 0; ++round)
			{
				const bool isMerged = mergePoints(tolerance);
				if (isMerged)
				{
					update();
				}
				const bool isDivided = divideEdges(tolerance);
				if (isDivided)
				{
					update();
				}
				if (!isMerged && !isDivided)
				{
					break;
				}
			}
		}

		bool orientPolygons();
		void closeHoles();

		shared_ptr<carve::mesh::MeshSet<3> > createMeshSet(double eps) const
		{
			std::vector<int> faceIndices;
			faceIndices.reserve(m_indices.size() + m_firstIndices.size());
			for (size_t ii = 0; ii < getNumPolygons(); ++ii)
			{
				faceIndices.push_back(m_firstIndices[ii + 1] - m_firstIndices[ii]);
				faceIndices.insert(faceIndices.end(), m_indices.begin() + m_firstIndices[ii], m_indices.begin() + m_firstIndices[ii + 1]);
			}
			return std::make_shared<carve::mesh::MeshSet<3> >(m_points, getNumPolygons(), faceIndices, eps);
		}

	private:
		struct PolygonEdge
		{
			int point1;		// lower point index
			int point2;
			int position;	// index in m_indices of the start point
			bool isReversed;
			bool operator<(const PolygonEdge& other) const
			{
				if (point1 != other.point1) { return point1 < other.point1; }
				if (point2 != other.point2) { return point2 < other.point2; }
				return position < other.position;
			}
		};

		/// Loop of edges around a missing polygon, with the orientation that the polygon needs to have
		struct Hole
		{
			std::vector<uint32_t> points;
			vec3 origin;
			vec3 normal;
			AxisAlignedBox box;
			double size;
			double area;
			bool isPlane;
			bool isConnected = false;	// to another hole
			bool isTube = false;		// connected by a tube, so there is no polygon in the hole
			std::vector<int> tubeTriangles;	// of the tube that begins at this hole
			double tubeArea = 0;
			bool isTubeBetweenParts = false;
			bool isEndOfBody = false;	// at a gap between two bodies
			int outerHole;		// the hole that contains this one, or -1
			std::vector<int> innerHoles;
		};

		size_t getNumPolygons() const { return m_firstIndices.size() - 1; }
		bool findHoles(std::vector<Hole>& holes, ConnectedSets& parts) const;
		void computeHoleProperties(Hole& hole) const;
		bool isInsideHole(const Hole& hole, const Hole& other) const;
		double createTube(const Hole& hole, const Hole& other, std::vector<int>& triangles) const;
		bool isOnSurface(const std::vector<int>& triangles, double tolerance, const BoxTree& polygonTree) const;
		bool isGapBetweenBodies(const Hole& hole, const Hole& other, const BoxTree& polygonTree, ConnectedSets& parts) const;
		void connectHoles(std::vector<Hole>& holes, const BoxTree& tree, ConnectedSets& parts) const;
		void getSortedEdges(std::vector<PolygonEdge>& edges) const;
		void update();
		void findOpenEdges();
		bool isOpenEdge(int start, int end) const;
		void removeSpikes();
		bool removeRepeatedPolygons();
		bool haveSamePoints(int polygon, int otherPolygon) const;
		vec3 computeAreaVector(const int* indices, int numIndices) const;
		double computeArea(const int* indices, int numIndices) const { return computeAreaVector(indices, numIndices).length(); }
		bool mergePoints(double tolerance);
		bool divideEdges(double tolerance);

		std::vector<vec3> m_points;
		std::vector<int> m_indices;			// point indices of all polygons, one polygon after the other
		std::vector<int> m_firstIndices;	// index of the first point of each polygon, and the end of the last one
		std::vector<PolygonEdge> m_openEdges;
		double m_removedArea = 0;			// of polygons that were given twice
	};

	void ConnectedPolygons::getSortedEdges(std::vector<PolygonEdge>& edges) const
	{
		const auto forEachEdge = [this](const auto& func)
		{
			for (size_t ii = 0; ii < getNumPolygons(); ++ii)
			{
				int start = m_indices[m_firstIndices[ii + 1] - 1];
				int position = m_firstIndices[ii + 1] - 1;
				for (int jj = m_firstIndices[ii]; jj < m_firstIndices[ii + 1]; ++jj)
				{
					const int end = m_indices[jj];
					func(start, end, position);
					start = end;
					position = jj;
				}
			}
		};

		// Each point has only a few edges, so this is much faster than sorting all edges at once
		std::vector<int> firstEdges(m_points.size() + 1, 0);
		forEachEdge([&](int start, int end, int) { ++firstEdges[std::min(start, end) + 1]; });
		std::partial_sum(firstEdges.begin(), firstEdges.end(), firstEdges.begin());
		std::vector<int> nextEdges(firstEdges);
		edges.resize(m_indices.size());
		forEachEdge([&](int start, int end, int position) { edges[nextEdges[std::min(start, end)]++] = { std::min(start, end), std::max(start, end), position, start > end }; });
		for (size_t ii = 0; ii < m_points.size(); ++ii)
		{
			std::sort(edges.begin() + firstEdges[ii], edges.begin() + firstEdges[ii + 1]);
		}
	}

	/// \brief update: has to be called after each change of the polygons
	void ConnectedPolygons::update()
	{
		removeSpikes();
		findOpenEdges();
		if (removeRepeatedPolygons())
		{
			findOpenEdges();
		}
	}

	/// \brief findOpenEdges: an edge is open if it is used by an odd number of polygons. The orientation of the polygons doesn't matter here
	void ConnectedPolygons::findOpenEdges()
	{
		std::vector<PolygonEdge> edges;
		getSortedEdges(edges);
		m_openEdges.clear();
		for (size_t begin = 0, end = 0; begin < edges.size(); begin = end)
		{
			while (end < edges.size() && edges[end].point1 == edges[begin].point1 && edges[end].point2 == edges[begin].point2)
			{
				++end;
			}
			if ((end - begin) % 2 != 0)
			{
				m_openEdges.insert(m_openEdges.end(), edges.begin() + begin, edges.begin() + end);
			}
		}
	}

	/// \brief removeSpikes: removes parts of polygons without area, that go to a point and back on the same way, and polygons with less than 3 points
	void ConnectedPolygons::removeSpikes()
	{
		std::vector<int> polygon;
		size_t numPolygons = 0;
		int numIndices = 0;
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			polygon.clear();
			for (int jj = m_firstIndices[ii]; jj < m_firstIndices[ii + 1]; ++jj)
			{
				const int point = m_indices[jj];
				if (polygon.size() > 0 && polygon.back() == point)
				{
					continue;
				}
				if (polygon.size() > 1 && polygon[polygon.size() - 2] == point)
				{
					polygon.pop_back();
					continue;
				}
				polygon.push_back(point);
			}

			// the same at the begin of the loop
			size_t first = 0;
			while (polygon.size() - first > 2)
			{
				if (polygon.back() == polygon[first])
				{
					polygon.pop_back();
				}
				else if (polygon[polygon.size() - 2] == polygon[first])
				{
					polygon.pop_back();
				}
				else if (polygon.back() == polygon[first + 1])
				{
					++first;
				}
				else
				{
					break;
				}
			}

			if (polygon.size() - first > 2)
			{
				m_firstIndices[numPolygons++] = numIndices;
				numIndices = int(std::copy(polygon.begin() + first, polygon.end(), m_indices.begin() + numIndices) - m_indices.begin());
			}
		}
		m_firstIndices[numPolygons] = numIndices;
		m_firstIndices.resize(numPolygons + 1);
		m_indices.resize(numIndices);
	}

	bool ConnectedPolygons::isOpenEdge(int start, int end) const
	{
		const PolygonEdge edge = { std::min(start, end), std::max(start, end), 0, false };
		const auto it = std::lower_bound(m_openEdges.begin(), m_openEdges.end(), edge);
		return it != m_openEdges.end() && it->point1 == edge.point1 && it->point2 == edge.point2;
	}

	bool ConnectedPolygons::haveSamePoints(int polygon, int otherPolygon) const
	{
		std::vector<int> points(m_indices.begin() + m_firstIndices[polygon], m_indices.begin() + m_firstIndices[polygon + 1]);
		std::vector<int> otherPoints(m_indices.begin() + m_firstIndices[otherPolygon], m_indices.begin() + m_firstIndices[otherPolygon + 1]);
		std::sort(points.begin(), points.end());
		std::sort(otherPoints.begin(), otherPoints.end());
		return points == otherPoints;
	}

	/// \brief removeRepeatedPolygons: if a part of the surface is given twice, there are three polygons at each edge around this part. Removes the second copy. Returns true if there is one
	bool ConnectedPolygons::removeRepeatedPolygons()
	{
		bool anyCandidate = false;
		for (size_t ii = 2; ii < m_openEdges.size() && !anyCandidate; ++ii)
		{
			anyCandidate = m_openEdges[ii].point1 == m_openEdges[ii - 2].point1 && m_openEdges[ii].point2 == m_openEdges[ii - 2].point2;
		}
		if (!anyCandidate)
		{
			return false;
		}

		// find polygons with the same points
		std::vector<std::pair<uint64_t, int> > polygons;	// hash value and index
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			uint64_t hash = 0;
			for (int jj = m_firstIndices[ii]; jj < m_firstIndices[ii + 1]; ++jj)
			{
				const uint64_t value = (uint64_t(m_indices[jj]) + 1) * 0x9E3779B97F4A7C15ull;
				hash += (value ^ (value >> 32)) * 0xC2B2AE3D27D4EB4Full;
			}
			polygons.push_back({ hash, int(ii) });
		}
		std::sort(polygons.begin(), polygons.end());
		std::vector<int> copies;
		std::vector<int> originals;
		for (size_t ii = 1; ii < polygons.size(); ++ii)
		{
			if (polygons[ii].first == polygons[ii - 1].first && haveSamePoints(polygons[ii].second, polygons[ii - 1].second))
			{
				copies.push_back(polygons[ii].second);
				originals.push_back(polygons[ii - 1].second);
			}
		}

		// divide the copies into connected parts
		struct CopyEdge
		{
			int point1;
			int point2;
			int copy;
			bool operator<(const CopyEdge& other) const
			{
				if (point1 != other.point1) { return point1 < other.point1; }
				if (point2 != other.point2) { return point2 < other.point2; }
				return copy < other.copy;
			}
		};
		std::vector<CopyEdge> edges;
		for (size_t ii = 0; ii < copies.size(); ++ii)
		{
			const int first = m_firstIndices[copies[ii]];
			const int end = m_firstIndices[copies[ii] + 1];
			for (int jj = first; jj < end; ++jj)
			{
				const int point = m_indices[jj];
				const int nextPoint = m_indices[jj + 1 < end ? jj + 1 : first];
				edges.push_back({ std::min(point, nextPoint), std::max(point, nextPoint), int(ii) });
			}
		}
		std::sort(edges.begin(), edges.end());
		std::vector<int> parts(copies.size());
		std::iota(parts.begin(), parts.end(), 0);
		const auto findPart = [&parts](int copy)
		{
			while (parts[copy] != copy)
			{
				parts[copy] = parts[parts[copy]];
				copy = parts[copy];
			}
			return copy;
		};
		for (size_t ii = 1; ii < edges.size(); ++ii)
		{
			if (edges[ii].point1 == edges[ii - 1].point1 && edges[ii].point2 == edges[ii - 1].point2)
			{
				parts[findPart(edges[ii].copy)] = findPart(edges[ii - 1].copy);
			}
		}

		// A part is not needed if most of the edges around it are open
		std::vector<int> numOpenEdges(copies.size(), 0);
		for (size_t begin = 0, end = 0; begin < edges.size(); begin = end)
		{
			while (end < edges.size() && edges[end].point1 == edges[begin].point1 && edges[end].point2 == edges[begin].point2)
			{
				++end;
			}
			if ((end - begin) % 2 != 0)
			{
				numOpenEdges[findPart(edges[begin].copy)] += isOpenEdge(edges[begin].point1, edges[begin].point2) ? 1 : -1;
			}
		}
		std::vector<char> isRemoved(getNumPolygons(), 0);
		bool anyRemoved = false;
		for (size_t ii = 0; ii < copies.size(); ++ii)
		{
			if (numOpenEdges[findPart(int(ii))] > 0)
			{
				// If the directions are opposite, it can be the other side of a thin part, and not a copy
				const vec3 areaVector = computeAreaVector(&m_indices[m_firstIndices[copies[ii]]], m_firstIndices[copies[ii] + 1] - m_firstIndices[copies[ii]]);
				const vec3 originalAreaVector = computeAreaVector(&m_indices[m_firstIndices[originals[ii]]], m_firstIndices[originals[ii] + 1] - m_firstIndices[originals[ii]]);
				m_removedArea += dot(areaVector, originalAreaVector) > 0 ? areaVector.length() : 0;
				isRemoved[copies[ii]] = 1;
				anyRemoved = true;
			}
		}
		if (!anyRemoved)
		{
			return false;
		}

		size_t numPolygons = 0;
		int numIndices = 0;
		for (size_t ii = 0; ii < isRemoved.size(); ++ii)
		{
			const int begin = m_firstIndices[ii];
			const int end = m_firstIndices[ii + 1];
			if (!isRemoved[ii])
			{
				m_firstIndices[numPolygons++] = numIndices;
				numIndices = int(std::copy(m_indices.begin() + begin, m_indices.begin() + end, m_indices.begin() + numIndices) - m_indices.begin());
			}
		}
		m_firstIndices[numPolygons] = numIndices;
		m_firstIndices.resize(numPolygons + 1);
		m_indices.resize(numIndices);
		return true;
	}

	/// \brief computeAreaVector: normal vector of a polygon with its area as length
	vec3 ConnectedPolygons::computeAreaVector(const int* indices, int numIndices) const
	{
		vec3 areaVector;
		const vec3& origin = m_points[indices[0]];
		for (int ii = 2; ii < numIndices; ++ii)
		{
			areaVector += cross(m_points[indices[ii - 1]] - origin, m_points[indices[ii]] - origin);
		}
		return areaVector * 0.5;
	}

	double ConnectedPolygons::computeSurfaceArea() const
	{
		double area = 0;
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			area += computeArea(&m_indices[m_firstIndices[ii]], m_firstIndices[ii + 1] - m_firstIndices[ii]);
		}
		return area;
	}

	/// \brief mergePoints: merges points of open edges that are closer than the tolerance
	bool ConnectedPolygons::mergePoints(double tolerance)
	{
		std::vector<int> candidates;
		for (const PolygonEdge& edge : m_openEdges)
		{
			candidates.push_back(edge.point1);
			candidates.push_back(edge.point2);
		}
		std::sort(candidates.begin(), candidates.end());
		candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

		// Sort the points into the cells of a grid. Points that are close to each other are in the same cell or in adjacent cells
		const double cellSize = 100.0 * tolerance;
		const auto computeHash = [](int64_t x, int64_t y, int64_t z)
		{
			return uint64_t(x) * 0x9E3779B97F4A7C15ull ^ uint64_t(y) * 0xC2B2AE3D27D4EB4Full ^ uint64_t(z) * 0x165667B19E3779F9ull;
		};
		const double maxCell = 4e18;		// limit of the integer type
		const auto getCell = [cellSize, maxCell](double value) { return int64_t(std::floor(std::min(maxCell, std::max(-maxCell, value / cellSize)))); };	// NaN is converted too
		std::vector<std::pair<uint64_t, int> > cells;
		cells.reserve(candidates.size());
		for (int candidate : candidates)
		{
			const vec3& point = m_points[candidate];
			cells.push_back({ computeHash(getCell(point.x), getCell(point.y), getCell(point.z)), candidate });
		}
		std::sort(cells.begin(), cells.end());

		std::vector<int> mergedPoints(m_points.size());
		std::iota(mergedPoints.begin(), mergedPoints.end(), 0);
		bool anyMerged = false;
		for (int candidate : candidates)
		{
			const vec3& point = m_points[candidate];
			const int64_t minX = getCell(point.x - tolerance), maxX = getCell(point.x + tolerance);
			const int64_t minY = getCell(point.y - tolerance), maxY = getCell(point.y + tolerance);
			const int64_t minZ = getCell(point.z - tolerance), maxZ = getCell(point.z + tolerance);
			int closest = candidate;
			double minDistance2 = tolerance * tolerance;
			for (int64_t x = minX; x <= maxX; ++x)
			{
				for (int64_t y = minY; y <= maxY; ++y)
				{
					for (int64_t z = minZ; z <= maxZ; ++z)
					{
						const uint64_t hash = computeHash(x, y, z);
						for (auto it = std::lower_bound(cells.begin(), cells.end(), std::make_pair(hash, -1)); it != cells.end() && it->first == hash && it->second < candidate; ++it)
						{
							const double distance2 = (m_points[it->second] - point).length2();
							if (distance2 < minDistance2 && mergedPoints[it->second] == it->second)
							{
								minDistance2 = distance2;
								closest = it->second;
							}
						}
					}
				}
			}
			if (closest != candidate)
			{
				mergedPoints[candidate] = closest;
				anyMerged = true;
			}
		}

		if (anyMerged)
		{
			for (int& index : m_indices)
			{
				index = mergedPoints[index];
			}
		}
		return anyMerged;
	}

	/// \brief divideEdges: divides open edges at points of other open edges that are in between
	bool ConnectedPolygons::divideEdges(double tolerance)
	{
		std::vector<int> candidates;
		for (const PolygonEdge& edge : m_openEdges)
		{
			candidates.push_back(edge.point1);
			candidates.push_back(edge.point2);
		}
		std::sort(candidates.begin(), candidates.end());
		candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
		std::vector<AxisAlignedBox> boxes(candidates.size());
		for (size_t ii = 0; ii < candidates.size(); ++ii)
		{
			boxes[ii].extend(m_points[candidates[ii]]);
		}
		BoxTree tree;
		tree.build(boxes);

		struct NewPoint
		{
			int position;		// index in m_indices of the start point of the edge
			double distance;	// from the start point
			int point;
			bool operator<(const NewPoint& other) const
			{
				if (position != other.position) { return position < other.position; }
				if (distance != other.distance) { return distance < other.distance; }
				return point < other.point;
			}
		};
		std::vector<NewPoint> newPoints;
		for (const PolygonEdge& edge : m_openEdges)
		{
			const int startIndex = edge.isReversed ? edge.point2 : edge.point1;
			const vec3& start = m_points[startIndex];
			const vec3& end = m_points[edge.isReversed ? edge.point1 : edge.point2];
			const vec3 edgeVector = end - start;
			const double length = edgeVector.length();
			if (length <= 2.0 * tolerance)
			{
				continue;
			}
			tree.queryLine(start, end, tolerance, [&](int candidate)
			{
				const int index = candidates[candidate];
				const vec3 offset = m_points[index] - start;
				const double distance = dot(offset, edgeVector) / length;
				if (index != edge.point1 && index != edge.point2 && distance > tolerance && distance < length - tolerance && cross(offset, edgeVector).length2() < tolerance * tolerance * length * length)
				{
					newPoints.push_back({ edge.position, distance, index });
				}
			});
		}
		if (newPoints.empty())
		{
			return false;
		}

		std::sort(newPoints.begin(), newPoints.end());
		std::vector<int> indices;
		indices.reserve(m_indices.size() + newPoints.size());
		size_t nextNewPoint = 0;
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			const int first = int(indices.size());
			for (int jj = m_firstIndices[ii]; jj < m_firstIndices[ii + 1]; ++jj)
			{
				indices.push_back(m_indices[jj]);
				for (; nextNewPoint < newPoints.size() && newPoints[nextNewPoint].position == jj; ++nextNewPoint)
				{
					indices.push_back(newPoints[nextNewPoint].point);
				}
			}
			m_firstIndices[ii] = first;	// not needed any more for the next polygons
		}
		m_firstIndices.back() = int(indices.size());
		m_indices.swap(indices);
		return true;
	}

	/// \brief orientPolygons: adjacent polygons have the same orientation if their common edge has opposite directions. Reverses as few polygons as possible.
	/// Returns true if all polygons had the same orientation already
	bool ConnectedPolygons::orientPolygons()
	{
		std::vector<PolygonEdge> edges;
		getSortedEdges(edges);
		std::vector<int> polygonOfIndex(m_indices.size());
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			std::fill(polygonOfIndex.begin() + m_firstIndices[ii], polygonOfIndex.begin() + m_firstIndices[ii + 1], int(ii));
		}

		// the other polygon at each edge, if the edge has exactly two polygons
		struct Connection
		{
			int neighbor = -1;
			bool isOpposite = false;
		};
		std::vector<Connection> connections(m_indices.size());
		bool anyOpposite = false;
		for (size_t begin = 0, end = 0; begin < edges.size(); begin = end)
		{
			while (end < edges.size() && edges[end].point1 == edges[begin].point1 && edges[end].point2 == edges[begin].point2)
			{
				++end;
			}
			if (end - begin == 2)
			{
				const int position1 = edges[begin].position;
				const int position2 = edges[begin + 1].position;
				const bool isOpposite = edges[begin].isReversed == edges[begin + 1].isReversed;
				connections[position1] = { polygonOfIndex[position2], isOpposite };
				connections[position2] = { polygonOfIndex[position1], isOpposite };
				anyOpposite |= isOpposite;
			}
		}
		if (!anyOpposite)
		{
			return true;
		}

		enum State : char { UNKNOWN, KEEP, REVERSE };
		std::vector<char> states(getNumPolygons(), UNKNOWN);
		std::vector<int> part;
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			if (states[ii] != UNKNOWN)
			{
				continue;
			}
			states[ii] = KEEP;
			part.assign(1, int(ii));
			size_t numReversed = 0;
			bool isOrientable = true;
			for (size_t jj = 0; jj < part.size(); ++jj)
			{
				const int polygon = part[jj];
				for (int kk = m_firstIndices[polygon]; kk < m_firstIndices[polygon + 1]; ++kk)
				{
					const Connection& connection = connections[kk];
					if (connection.neighbor < 0)
					{
						continue;
					}
					const char expected = connection.isOpposite == (states[polygon] == KEEP) ? REVERSE : KEEP;
					if (states[connection.neighbor] == UNKNOWN)
					{
						states[connection.neighbor] = expected;
						numReversed += expected == REVERSE ? 1 : 0;
						part.push_back(connection.neighbor);
					}
					else if (states[connection.neighbor] != expected)
					{
						isOrientable = false;
					}
				}
			}

			const char reverseState = numReversed * 2 > part.size() ? KEEP : REVERSE;
			for (int polygon : part)
			{
				if (isOrientable && states[polygon] == reverseState)
				{
					std::reverse(m_indices.begin() + m_firstIndices[polygon], m_indices.begin() + m_firstIndices[polygon + 1]);
				}
			}
		}
		return false;
	}

	/// \brief findHoles: follows the open edges. A part is ignored if it has polygons with different orientation at a common edge. Returns false if there is such a part
	/// \param parts: connected points
	bool ConnectedPolygons::findHoles(std::vector<Hole>& holes, ConnectedSets& parts) const
	{
		// A missing polygon goes along the open edges in the opposite direction
		std::vector<PolygonEdge> edges;
		getSortedEdges(edges);
		std::vector<std::pair<int, int> > holeEdges;
		std::vector<int> ignoredParts;
		for (size_t begin = 0, end = 0; begin < edges.size(); begin = end)
		{
			int balance = 0;
			while (end < edges.size() && edges[end].point1 == edges[begin].point1 && edges[end].point2 == edges[begin].point2)
			{
				balance += edges[end].isReversed ? -1 : 1;
				++end;
			}
			if (std::abs(balance) > 1)
			{
				ignoredParts.push_back(parts.find(edges[begin].point1));
			}
			else if (balance > 0)
			{
				holeEdges.push_back({ edges[begin].point2, edges[begin].point1 });
			}
			else if (balance < 0)
			{
				holeEdges.push_back({ edges[begin].point1, edges[begin].point2 });
			}
		}
		if (ignoredParts.size() > 0)
		{
			std::sort(ignoredParts.begin(), ignoredParts.end());
			const auto isIgnored = [&](const std::pair<int, int>& edge) { return std::binary_search(ignoredParts.begin(), ignoredParts.end(), parts.find(edge.first)); };
			holeEdges.erase(std::remove_if(holeEdges.begin(), holeEdges.end(), isIgnored), holeEdges.end());
		}
		std::sort(holeEdges.begin(), holeEdges.end());

		// The same number of hole edges begins and ends in each point, so each path ends in its first point. Each path is divided into loops without common points
		std::vector<char> isUsed(holeEdges.size(), 0);
		std::vector<int> path;
		std::vector<int> positionInPath(m_points.size(), -1);
		for (size_t ii = 0; ii < holeEdges.size(); ++ii)
		{
			if (isUsed[ii])
			{
				continue;
			}
			isUsed[ii] = 1;
			path = { holeEdges[ii].first, holeEdges[ii].second };
			positionInPath[path[0]] = 0;
			positionInPath[path[1]] = 1;
			while (path.size() > 1)
			{
				size_t next = std::lower_bound(holeEdges.begin(), holeEdges.end(), std::make_pair(path.back(), -1)) - holeEdges.begin();
				while (isUsed[next])
				{
					++next;
				}
				isUsed[next] = 1;
				const int point = holeEdges[next].second;
				if (positionInPath[point] < 0)
				{
					positionInPath[point] = int(path.size());
					path.push_back(point);
					continue;
				}

				Hole hole;
				hole.points.assign(path.begin() + positionInPath[point], path.end());
				while (path.back() != point)
				{
					positionInPath[path.back()] = -1;
					path.pop_back();
				}
				computeHoleProperties(hole);
				holes.push_back(hole);
			}
			positionInPath[path[0]] = -1;
		}
		return ignoredParts.empty();
	}

	void ConnectedPolygons::computeHoleProperties(Hole& hole) const
	{
		hole.outerHole = -1;
		hole.origin = m_points[hole.points[0]];
		hole.box.extend(hole.origin);
		for (size_t ii = 1; ii < hole.points.size(); ++ii)
		{
			const vec3& point = m_points[hole.points[ii]];
			hole.box.extend(point);
			hole.normal += cross(m_points[hole.points[ii - 1]] - hole.origin, point - hole.origin);
		}
		hole.size = hole.box.diagonal();
		const double length = hole.normal.length();
		hole.area = 0.5 * length;
		hole.isPlane = length > 1.0e-6 * hole.size * hole.size;
		if (hole.isPlane)
		{
			hole.normal /= length;
			for (uint32_t index : hole.points)
			{
				hole.isPlane &= std::abs(dot(m_points[index] - hole.origin, hole.normal)) <= MAX_RELATIVE_HOLE_DEPTH * hole.size;
			}
		}
	}

	/// \brief isInsideHole: true for the inner boundary of a missing polygon
	bool ConnectedPolygons::isInsideHole(const Hole& hole, const Hole& other) const
	{
		if (!hole.isPlane || !other.isPlane || hole.size >= other.size || dot(hole.normal, other.normal) > -0.99 || std::abs(dot(hole.origin - other.origin, other.normal)) > MAX_RELATIVE_HOLE_DEPTH * hole.size)
		{
			return false;
		}
		const int axis = carve::geom::largestAxis(other.normal);
		const int axisX = (axis + 1) % 3;
		const int axisY = (axis + 2) % 3;
		std::vector<vec2> polygon;
		polygon.reserve(other.points.size());
		for (uint32_t index : other.points)
		{
			polygon.push_back(carve::geom::VECTOR(m_points[index][axisX], m_points[index][axisY]));
		}
		for (uint32_t index : hole.points)
		{
			// both boundaries can have common points
			const GeomUtils::PointPosition position = GeomUtils::getPointPosition(carve::geom::VECTOR(m_points[index][axisX], m_points[index][axisY]), polygon, 0);
			if (position != GeomUtils::ON_EDGE)
			{
				return position == GeomUtils::INSIDE;
			}
		}
		return false;
	}

	/// \brief createTube: creates triangles between two holes with opposite orientation. Returns their area
	double ConnectedPolygons::createTube(const Hole& hole, const Hole& other, std::vector<int>& triangles) const
	{
		// Goes along both loops, and continues on the side with the shorter connection to the point of the other loop
		const std::vector<uint32_t>& loop1 = hole.points;
		const std::vector<uint32_t>& loop2 = other.points;
		const auto getDistance2 = [this](uint32_t index1, uint32_t index2) { return (m_points[index1] - m_points[index2]).length2(); };
		size_t pos1 = 0;
		size_t pos2 = std::min_element(loop2.begin(), loop2.end(), [&](uint32_t index1, uint32_t index2) { return getDistance2(loop1[0], index1) < getDistance2(loop1[0], index2); }) - loop2.begin();
		size_t numEdges1 = loop1.size();
		size_t numEdges2 = loop2.size();
		double area = 0;
		while (numEdges1 + numEdges2 > 0)
		{
			const size_t next1 = pos1 + 1 < loop1.size() ? pos1 + 1 : 0;
			const size_t next2 = pos2 > 0 ? pos2 - 1 : loop2.size() - 1;
			const bool isNext1 = numEdges2 == 0 || (numEdges1 > 0 && getDistance2(loop1[next1], loop2[pos2]) <= getDistance2(loop1[pos1], loop2[next2]));
			const int triangle[3] = { int(isNext1 ? loop1[pos1] : loop2[next2]), int(isNext1 ? loop1[next1] : loop2[pos2]), int(isNext1 ? loop2[pos2] : loop1[pos1]) };
			if (triangle[0] != triangle[2] && triangle[1] != triangle[2])
			{
				triangles.insert(triangles.end(), triangle, triangle + 3);
				area += computeArea(triangle, 3);
			}
			if (isNext1)
			{
				pos1 = next1;
				--numEdges1;
			}
			else
			{
				pos2 = next2;
				--numEdges2;
			}
		}
		return area;
	}

	/// \brief isOnSurface: true if there are polygons at the position of most of the triangles
	bool ConnectedPolygons::isOnSurface(const std::vector<int>& triangles, double tolerance, const BoxTree& polygonTree) const
	{
		double areaOnSurface = 0;
		double area = 0;
		std::vector<vec2> polygon;
		for (size_t ii = 0; ii < triangles.size(); ii += 3)
		{
			const vec3 center = (m_points[triangles[ii]] + m_points[triangles[ii + 1]] + m_points[triangles[ii + 2]]) / 3.0;
			AxisAlignedBox box;
			box.extend(center);
			box.addMargin(tolerance);
			bool isFound = false;
			polygonTree.query(box, [&](int index)
			{
				const int* indices = &m_indices[m_firstIndices[index]];
				const int numIndices = m_firstIndices[index + 1] - m_firstIndices[index];
				const vec3 areaVector = computeAreaVector(indices, numIndices);
				if (isFound || std::abs(dot(center - m_points[indices[0]], areaVector)) > tolerance * areaVector.length())
				{
					return;
				}
				const int axis = carve::geom::largestAxis(areaVector);
				const int axisX = (axis + 1) % 3;
				const int axisY = (axis + 2) % 3;
				polygon.clear();
				for (int jj = 0; jj < numIndices; ++jj)
				{
					polygon.push_back(carve::geom::VECTOR(m_points[indices[jj]][axisX], m_points[indices[jj]][axisY]));
				}
				isFound = GeomUtils::getPointPosition(carve::geom::VECTOR(center[axisX], center[axisY]), polygon, 0) != GeomUtils::OUTSIDE;
			});
			const double triangleArea = computeArea(&triangles[ii], 3);
			area += triangleArea;
			areaOnSurface += isFound ? triangleArea : 0;
		}
		return areaOnSurface > 0.5 * area;
	}

	/// \brief isGapBetweenBodies: two bodies in a row can have open ends that face each other. Then each end needs its own polygon, and not a tube through the gap
	bool ConnectedPolygons::isGapBetweenBodies(const Hole& hole, const Hole& other, const BoxTree& polygonTree, ConnectedSets& parts) const
	{
		if (!hole.isPlane || !other.isPlane || parts.find(hole.points[0]) == parts.find(other.points[0]))
		{
			return false;
		}
		// If only the narrow sides of a plate are missing, there are already polygons in both holes: its top and its bottom.
		// The direction of the holes is not useful here, because the complete surface can still be inside out
		const auto isCovered = [&](const Hole& end)
		{
			std::vector<int> triangles;
			for (size_t ii = 2; ii < end.points.size(); ++ii)
			{
				triangles.insert(triangles.end(), { int(end.points[0]), int(end.points[ii - 1]), int(end.points[ii]) });
			}
			return isOnSurface(triangles, MAX_RELATIVE_HOLE_DEPTH * end.size, polygonTree);
		};
		return !isCovered(hole) && !isCovered(other);
	}

	/// \brief connectHoles: two holes with opposite orientation can be both ends of a missing tube, for example of the inner surface of a pipe. This is the case if the tube is smaller
	/// than the polygons in both holes, and if it is not a part of the existing surface. The triangles of the tube are stored in the first hole.
	/// If one hole is inside of the other one, both are the boundaries of a ring
	void ConnectedPolygons::connectHoles(std::vector<Hole>& holes, const BoxTree& tree, ConnectedSets& parts) const
	{
		struct Tube
		{
			int hole1;
			int hole2;
			double area;
			std::vector<int> triangles;
		};
		std::vector<Tube> tubes;
		for (size_t ii = 0; ii < holes.size(); ++ii)
		{
			const Hole& hole = holes[ii];
			AxisAlignedBox box = hole.box;
			box.addMargin(0.5 * hole.size);
			tree.query(box, [&](int jj)
			{
				const Hole& other = holes[jj];
				if (jj > int(ii) && dot(hole.normal, other.normal) < -0.5 && hole.size < 2.0 * other.size && other.size < 2.0 * hole.size)
				{
					Tube tube = { int(ii), jj, 0, {} };
					tube.area = createTube(hole, other, tube.triangles);
					if (tube.area < hole.area + other.area)
					{
						tubes.push_back(std::move(tube));
					}
				}
			});
		}
		if (tubes.empty())
		{
			return;
		}

		BoxTree polygonTree;
		std::vector<AxisAlignedBox> boxes(getNumPolygons());
		for (size_t ii = 0; ii < boxes.size(); ++ii)
		{
			for (int jj = m_firstIndices[ii]; jj < m_firstIndices[ii + 1]; ++jj)
			{
				boxes[ii].extend(m_points[m_indices[jj]]);
			}
		}
		polygonTree.build(boxes);

		// the smallest tubes first
		std::stable_sort(tubes.begin(), tubes.end(), [](const Tube& first, const Tube& second) { return first.area < second.area; });
		for (Tube& tube : tubes)
		{
			Hole& hole1 = holes[tube.hole1];
			Hole& hole2 = holes[tube.hole2];
			if (hole1.isConnected || hole2.isConnected || isOnSurface(tube.triangles, 1.0e-4 * hole1.size, polygonTree))
			{
				continue;
			}
			if (isInsideHole(hole1, hole2))
			{
				hole1.outerHole = tube.hole2;
			}
			else if (isInsideHole(hole2, hole1))
			{
				hole2.outerHole = tube.hole1;
			}
			else if (hole1.isEndOfBody || hole2.isEndOfBody)
			{
				// A longer tube to another hole would be wrong too
				continue;
			}
			else if (isGapBetweenBodies(hole1, hole2, polygonTree, parts))
			{
				hole1.isEndOfBody = hole2.isEndOfBody = true;
				continue;
			}
			else
			{
				hole1.isTube = hole2.isTube = true;
				hole1.tubeTriangles.swap(tube.triangles);
				hole1.tubeArea = tube.area;
				hole1.isTubeBetweenParts = parts.find(hole1.points[0]) != parts.find(hole2.points[0]);
			}
			hole1.isConnected = hole2.isConnected = true;
			parts.unite(hole1.points[0], hole2.points[0]);
		}
	}

	/// \brief closeHoles: adds the missing polygons of a surface that is nearly closed. Each part of the surface that is not connected with the others is closed completely or not at all
	void ConnectedPolygons::closeHoles()
	{
		if (m_openEdges.empty())
		{
			return;
		}
		ConnectedSets parts(m_points.size());
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			for (int jj = m_firstIndices[ii] + 1; jj < m_firstIndices[ii + 1]; ++jj)
			{
				parts.unite(m_indices[jj], m_indices[jj - 1]);
			}
		}
		std::vector<Hole> holes;
		bool isAllClosable = findHoles(holes, parts);
		if (holes.empty())
		{
			return;
		}
		std::vector<AxisAlignedBox> boxes;
		for (const Hole& hole : holes)
		{
			boxes.push_back(hole.box);
		}
		BoxTree tree;
		tree.build(boxes);
		connectHoles(holes, tree, parts);
		for (size_t ii = 0; ii < holes.size(); ++ii)
		{
			AxisAlignedBox box = holes[ii].box;
			box.addMargin(MAX_RELATIVE_HOLE_DEPTH * holes[ii].size);
			tree.query(box, [&](int jj)
			{
				const int outerHole = holes[ii].outerHole;
				const bool isSmaller = outerHole < 0 || holes[jj].size < holes[outerHole].size || (holes[jj].size == holes[outerHole].size && jj < outerHole);
				if (!holes[ii].isConnected && !holes[jj].isTube && isSmaller && isInsideHole(holes[ii], holes[jj]))
				{
					holes[ii].outerHole = jj;
				}
			});
			if (holes[ii].outerHole >= 0)
			{
				holes[holes[ii].outerHole].innerHoles.push_back(int(ii));
				parts.unite(holes[ii].points[0], holes[holes[ii].outerHole].points[0]);
			}
		}

		// If all holes can be closed, they must be small compared with the complete surface. Otherwise only parts are closed that are nearly closed without the others: if something is missing
		// anyway, it is not clear if two parts belong together, or if a flat part needs a back side
		struct PartArea
		{
			double surface = 0;
			double holes = 0;
			bool isClosable = true;
			bool isIndependent = true;
			bool isTooOpen() const { return holes > MAX_RELATIVE_HOLE_AREA * surface; }
		};
		std::vector<PartArea> partAreas(m_points.size());		// for the index that represents the part
		PartArea total;
		for (size_t ii = 0; ii < getNumPolygons(); ++ii)
		{
			const double area = computeArea(&m_indices[m_firstIndices[ii]], m_firstIndices[ii + 1] - m_firstIndices[ii]);
			partAreas[parts.find(m_indices[m_firstIndices[ii]])].surface += area;
			total.surface += area;
		}
		for (const Hole& hole : holes)
		{
			PartArea& part = partAreas[parts.find(hole.points[0])];
			part.holes += hole.tubeArea;
			part.isIndependent &= !hole.isTubeBetweenParts;
			total.holes += hole.tubeArea;
		}
		PolyInputCache3D newPolygons(0);
		newPolygons.m_poly_data->points = m_points;
		const std::vector<int>& newIndices = newPolygons.m_poly_data->faceIndices;
		std::vector<size_t> newIndicesEnds;		// for each hole
		FaceBuilder faceBuilder(newPolygons);
		for (size_t ii = 0; ii < holes.size(); ++ii)
		{
			PartArea& part = partAreas[parts.find(holes[ii].points[0])];
			bool isInnerBoundary = false;
			for (int outer = holes[ii].outerHole; outer >= 0; outer = holes[outer].outerHole)
			{
				isInnerBoundary = !isInnerBoundary;
			}
			if (!isInnerBoundary && !holes[ii].isTube && part.isClosable && !(part.isTooOpen() && total.isTooOpen()))
			{
				faceBuilder.addLoop(holes[ii].points.data(), holes[ii].points.size());
				for (const int innerHole : holes[ii].innerHoles)
				{
					faceBuilder.addLoop(holes[innerHole].points.data(), holes[innerHole].points.size());
				}
				const size_t begin = newIndices.size();
				faceBuilder.createFace();
				double area = 0;
				for (size_t pos = begin; pos < newIndices.size(); pos += newIndices[pos] + 1)
				{
					area += computeArea(&newIndices[pos + 1], newIndices[pos]);
				}
				part.holes += area;
				total.holes += area;
				// A curved hole in a small part can be greater, but it must not decide about the shape of the part
				const double maxAreaInSmallPart = std::min(MAX_RELATIVE_CURVED_HOLE_AREA * total.surface, MAX_RELATIVE_HOLE_AREA * part.surface);
				part.isClosable = holes[ii].isPlane || area <= std::max({ MAX_RELATIVE_CURVED_HOLE_AREA * part.surface, maxAreaInSmallPart, MAX_RELATIVE_TINY_HOLE_AREA * total.surface });
				isAllClosable &= part.isClosable;
			}
			newIndicesEnds.push_back(newIndices.size());
		}

		const auto isClosed = [&](const Hole& hole)
		{
			const PartArea& part = partAreas[parts.find(hole.points[0])];
			return (isAllClosable && !total.isTooOpen()) || (part.isClosable && part.isIndependent && !part.isTooOpen());
		};
		size_t pos = 0;
		for (size_t ii = 0; ii < holes.size(); ++ii)
		{
			for (; pos < newIndicesEnds[ii]; pos += newIndices[pos] + 1)
			{
				if (isClosed(holes[ii]))
				{
					m_indices.insert(m_indices.end(), newIndices.begin() + pos + 1, newIndices.begin() + pos + 1 + newIndices[pos]);
					m_firstIndices.push_back(int(m_indices.size()));
				}
			}
		}
		for (const Hole& hole : holes)
		{
			for (size_t ii = 0; ii < hole.tubeTriangles.size() && isClosed(hole); ii += 3)
			{
				m_indices.insert(m_indices.end(), hole.tubeTriangles.begin() + ii, hole.tubeTriangles.begin() + ii + 3);
				m_firstIndices.push_back(int(m_indices.size()));
			}
		}
	}

	/// \brief addPolygons: adds the faces of all meshes for which the condition is true
	template<typename Condition>
	void addPolygons(const carve::mesh::MeshSet<3>& meshset, Condition&& condition, carve::input::PolyhedronData& polyhedron)
	{
		std::vector<int> pointMap(meshset.vertex_storage.size(), -1);
		std::vector<int> polygon;
		for (const carve::mesh::Mesh<3>* mesh : meshset.meshes)
		{
			if (!condition(mesh))
			{
				continue;
			}
			for (const carve::mesh::Face<3>* face : mesh->faces)
			{
				polygon.clear();
				const carve::mesh::Edge<3>* edge = face->edge;
				do
				{
					int& index = pointMap[meshset.vertexIndex(edge->vert)];
					if (index < 0)
					{
						index = int(polyhedron.addVertex(edge->vert->v));
					}
					polygon.push_back(index);
					edge = edge->next;
				} while (edge != face->edge);
				polyhedron.addFace(polygon.begin(), polygon.end());
			}
		}
	}

	AxisAlignedBox computeFaceBox(const carve::mesh::Face<3>& face)
	{
		AxisAlignedBox box;
		const carve::mesh::Edge<3>* edge = face.edge;
		do
		{
			box.extend(edge->vert->v);
			edge = edge->next;
		} while (edge != face.edge);
		return box;
	}

	AxisAlignedBox computeMeshBox(const carve::mesh::Mesh<3>& mesh)
	{
		AxisAlignedBox box;
		for (const carve::mesh::Face<3>* face : mesh.faces)
		{
			box.extend(computeFaceBox(*face));
		}
		return box;
	}

	/// Closed mesh, that can be the outer surface of a solid or the surface of a void in it
	struct Component
	{
		explicit Component(carve::mesh::Mesh<3>& mesh) : m_mesh(&mesh)
		{
			const double volume = mesh.volume();
			m_volume = std::abs(volume);
			m_isNegative = volume < 0;
		}

		/// Point close to the center of the biggest face. Points on the surface are not useful, because other components can have faces in the same plane
		const vec3& getInnerPoint()
		{
			if (!m_innerPoint)
			{
				m_innerPoint = computeInnerPoint();
			}
			return *m_innerPoint;
		}

		/// Number of times the surface goes around the point: 0 outside, 1 inside, and -1 if it is inside and the normal vectors of the mesh point to the inside
		int computeWindingNumber(const vec3& point)
		{
			int windingNumber = 0;
			if (++m_numTests < MIN_TESTS_FOR_TREE)
			{
				for (const carve::mesh::Face<3>* face : m_mesh->faces)
				{
					windingNumber += MeshOps::countCrossings(*face, point);
				}
				return windingNumber;
			}

			if (m_numTests == MIN_TESTS_FOR_TREE)
			{
				std::vector<AxisAlignedBox> boxes;
				for (const carve::mesh::Face<3>* face : m_mesh->faces)
				{
					boxes.push_back(computeFaceBox(*face));
				}
				m_tree.build(boxes);
			}
			AxisAlignedBox line;
			line.extend(point);
			line.max[2] = std::numeric_limits<double>::max();
			m_tree.query(line, [&](int index) { windingNumber += MeshOps::countCrossings(*m_mesh->faces[index], point); });
			return windingNumber;
		}

		carve::mesh::Mesh<3>* m_mesh;
		double m_volume;
		bool m_isNegative;
		bool m_isInverted = false;

	private:
		vec3 computeInnerPoint() const
		{
			const carve::mesh::Face<3>* biggestFace = m_mesh->faces[0];
			double maxArea = 0;
			double surfaceArea = 0;
			for (const carve::mesh::Face<3>* face : m_mesh->faces)
			{
				const double area = MeshOps::computeFaceArea(face);
				surfaceArea += area;
				if (area > maxArea && face->containsPointInProjection(face->centroid()))
				{
					maxArea = area;
					biggestFace = face;
				}
			}
			const vec3 center = biggestFace->centroid();
			const double thickness = 2.0 * m_volume / surfaceArea;		// of a thin plate
			const double distance = std::min(1.0e-4 * (center - biggestFace->edge->vert->v).length(), 0.1 * thickness);
			return center + biggestFace->plane.N * (m_isNegative ? distance : -distance);
		}

		BoxTree m_tree;		// faces of the mesh
		int m_numTests = 0;
		std::optional<vec3> m_innerPoint;
	};

	/// \brief repairPolygons: connects the polygons and closes holes. The closed meshes of the result can still be inside out
	/// \param meshset: created from the same polygons without a repair
	/// \param isOrientationKnown: result, false if adjacent polygons had different orientations
	shared_ptr<carve::mesh::MeshSet<3> > repairPolygons(const carve::input::PolyhedronData& polyhedron, const carve::mesh::MeshSet<3>& meshset, double eps, bool& isOrientationKnown)
	{
		ConnectedPolygons polygons(polyhedron);
		ConnectedPolygons best(polygons);
		const double surfaceArea = polygons.computeSurfaceArea() + polygons.getRemovedArea();
		const vec3 size = meshset.getAABB().extent * 2.0;
		const double maxTolerance = std::min(MAX_RELATIVE_TOLERANCE * size.length(), MAX_TOLERANCE_PER_THICKNESS * std::min({ size.x, size.y, size.z }));
		for (double mergeTolerance : MERGE_TOLERANCES)
		{
			if (best.getNumOpenEdges() == 0 || maxTolerance <= 0)
			{
				break;
			}
			const double tolerance = std::min(mergeTolerance, maxTolerance);
			polygons.connect(tolerance);
			if (polygons.computeSurfaceArea() + polygons.getRemovedArea() < MIN_RELATIVE_SURFACE * surfaceArea)
			{
				break;
			}
			if (polygons.getNumOpenEdges() < best.getNumOpenEdges())
			{
				best = polygons;
			}
			if (tolerance == maxTolerance)
			{
				break;
			}
		}

		isOrientationKnown = best.orientPolygons();
		best.closeHoles();
		return best.createMeshSet(eps);
	}

	/// \brief orientMeshes: inverts closed meshes if their normal vectors point to the inside, see MeshRepair::orientClosedMeshes. Open meshes are not changed
	/// \param numKnownFaces: the orientation of meshes that begin with a later face is not known
	void orientMeshes(carve::mesh::MeshSet<3>& meshset, size_t numKnownFaces)
	{
		const auto isKnownMesh = [&](const carve::mesh::Mesh<3>& mesh) { return meshset.faceIndex(mesh.faces[0]) < numKnownFaces; };
		std::vector<Component> components;
		components.reserve(meshset.meshes.size());
		bool isAllKnown = true;
		for (carve::mesh::Mesh<3>* mesh : meshset.meshes)
		{
			if (mesh->isClosed())
			{
				components.emplace_back(*mesh);
				isAllKnown &= isKnownMesh(*mesh);
			}
		}
		if (isAllKnown && std::none_of(components.begin(), components.end(), [](const Component& component) { return component.m_isNegative; }))
		{
			return;
		}

		std::vector<AxisAlignedBox> openBoxes;
		for (const carve::mesh::Mesh<3>* mesh : meshset.meshes)
		{
			if (!mesh->isClosed())
			{
				openBoxes.push_back(computeMeshBox(*mesh));
			}
		}

		// From the outside to the inside: a component has a smaller volume than the components around it
		std::stable_sort(components.begin(), components.end(), [](const Component& first, const Component& second) { return first.m_volume > second.m_volume; });
		std::vector<AxisAlignedBox> boxes;
		boxes.reserve(components.size());
		for (const Component& component : components)
		{
			boxes.push_back(computeMeshBox(*component.m_mesh));
		}
		BoxTree tree;
		tree.build(boxes);
		for (size_t ii = 0; ii < components.size(); ++ii)
		{
			Component& component = components[ii];
			int directContainer = -1;
			int numSurroundingSolids = 0;
			bool isKnown = isKnownMesh(*component.m_mesh);
			tree.query(boxes[ii], [&](size_t jj)
				{
					const Component& other = components[jj];
					if (other.m_volume * (1.0 - RELATIVE_EPSILON) > component.m_volume && boxes[jj].contains(boxes[ii], BOX_TOLERANCE * boxes[jj].diagonal())
						&& components[jj].computeWindingNumber(component.getInnerPoint()) != 0)
					{
						directContainer = std::max(directContainer, int(jj));
						numSurroundingSolids += other.m_isNegative ? -1 : 1;
						isKnown = isKnown && !other.m_isInverted;
					}
				});

			const auto isAround = [&](const AxisAlignedBox& openBox) { return openBox.contains(boxes[ii], BOX_TOLERANCE * openBox.diagonal()); };
			if (directContainer < 0 && std::any_of(openBoxes.begin(), openBoxes.end(), isAround))
			{
				// It can be a void in a solid that is still open, so the orientation stays as it is
				continue;
			}
			if (!isKnown)
			{
				// Solids and voids alternate from the outside to the inside
				component.m_isNegative = directContainer >= 0 && !components[directContainer].m_isNegative;
			}
			else if (component.m_isNegative && numSurroundingSolids <= 0)
			{
				// It is not a void, because there is no solid around it
				component.m_isNegative = false;
				component.m_isInverted = true;
			}
		}
		for (const Component& component : components)
		{
			if (component.m_isNegative != component.m_mesh->isNegative())
			{
				component.m_mesh->invert();
			}
		}
	}
}

shared_ptr<carve::mesh::MeshSet<3> > MeshRepair::createClosedMeshSet(const carve::input::PolyhedronData& polyhedron, double eps)
{
	shared_ptr<carve::mesh::MeshSet<3> > meshset(polyhedron.createMesh(eps));
	bool isOrientationKnown = true;
	if (!meshset->isClosed())
	{
		meshset = repairPolygons(polyhedron, *meshset, eps, isOrientationKnown);
	}
	// If a part is still open, only meshes that are clearly inside out are inverted. The orientation of the other parts can be right although it was not in the open part
	orientClosedMeshes(*meshset, isOrientationKnown || !meshset->isClosed());
	return meshset;
}

shared_ptr<carve::mesh::MeshSet<3> > MeshRepair::createClosedMeshSet(const carve::mesh::MeshSet<3>& meshset, double eps)
{
	const auto isClosed = [](const carve::mesh::Mesh<3>* mesh) { return mesh->isClosed(); };
	const auto isOpen = [](const carve::mesh::Mesh<3>* mesh) { return !mesh->isClosed(); };
	carve::input::PolyhedronData openPolyhedron;
	addPolygons(meshset, isOpen, openPolyhedron);
	if (std::none_of(meshset.meshes.begin(), meshset.meshes.end(), isClosed))
	{
		return createClosedMeshSet(openPolyhedron, eps);
	}

	shared_ptr<carve::mesh::MeshSet<3> > repaired(openPolyhedron.createMesh(eps));
	bool isOrientationKnown = true;
	if (!repaired->isClosed())
	{
		repaired = repairPolygons(openPolyhedron, *repaired, eps, isOrientationKnown);
	}
	carve::input::PolyhedronData polyhedron;
	addPolygons(meshset, isClosed, polyhedron);
	const size_t numKnownFaces = isOrientationKnown || !repaired->isClosed() ? std::numeric_limits<size_t>::max() : polyhedron.getFaceCount();
	addPolygons(*repaired, [](const carve::mesh::Mesh<3>*) { return true; }, polyhedron);

	// The orientation needs all meshes, because one of them can be a void inside of another one
	const shared_ptr<carve::mesh::MeshSet<3> > result(polyhedron.createMesh(eps));
	orientMeshes(*result, numKnownFaces);
	return result;
}

void MeshRepair::orientClosedMeshes(carve::mesh::MeshSet<3>& meshset, bool isOrientationKnown)
{
	orientMeshes(meshset, isOrientationKnown ? std::numeric_limits<size_t>::max() : 0);
}

std::vector<int> MeshRepair::findSolidsAroundVoids(const carve::mesh::MeshSet<3>& meshset)
{
	std::vector<Component> components;
	std::vector<AxisAlignedBox> boxes;
	for (carve::mesh::Mesh<3>* mesh : meshset.meshes)
	{
		components.emplace_back(*mesh);
		boxes.push_back(computeMeshBox(*mesh));
	}

	std::vector<int> result(components.size(), -1);
	BoxTree tree;
	tree.build(boxes);
	for (size_t ii = 0; ii < components.size(); ++ii)
	{
		if (!components[ii].m_isNegative || !components[ii].m_mesh->isClosed())
		{
			continue;
		}
		tree.query(boxes[ii], [&](int jj)
		{
			// if there are several solids around the void, it belongs to the smallest one
			const Component& other = components[jj];
			const auto isSmaller = [&](const Component& solid) { return other.m_volume != solid.m_volume ? other.m_volume < solid.m_volume : jj < result[ii]; };
			if (!other.m_isNegative && other.m_mesh->isClosed() && other.m_volume > components[ii].m_volume && (result[ii] < 0 || isSmaller(components[result[ii]]))
				&& boxes[jj].contains(boxes[ii], BOX_TOLERANCE * boxes[jj].diagonal()) && components[jj].computeWindingNumber(components[ii].getInnerPoint()) > 0)
			{
				result[ii] = jj;
			}
		});
	}
	return result;
}
