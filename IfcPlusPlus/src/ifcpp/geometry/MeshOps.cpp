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
#include <iterator>
#include <limits>
#include <numeric>

#include "MeshOps.h"
#include "PolygonTriangulator.h"

namespace
{
	using Edge3 = carve::mesh::Edge<3>;
	using Face3 = carve::mesh::Face<3>;
	using Mesh3 = carve::mesh::Mesh<3>;
	using MeshSet3 = carve::mesh::MeshSet<3>;

	vec3 computeTriangleNormal(const vec3& a, const vec3& b, const vec3& c)
	{
		return cross(b - a, c - a);
	}

	/// normal vector with the length of two times the face area
	vec3 computeAreaVector(const Face3& face)
	{
		const vec3& origin = face.edge->vert->v;
		vec3 areaVector = carve::geom::VECTOR(0, 0, 0);
		for (const Edge3* edge = face.edge->next; edge->next != face.edge; edge = edge->next)
		{
			areaVector += computeTriangleNormal(origin, edge->vert->v, edge->next->vert->v);
		}
		return areaVector;
	}

	/// \brief triangulateQuad: divides a quad along the shorter diagonal, if both triangles have the same orientation as the quad
	template<typename GetIndex>
	bool triangulateQuad(const Edge3* firstEdge, const GetIndex& getIndex, std::vector<uint32_t>& triangles)
	{
		const Edge3* edges[4] = { firstEdge, firstEdge->next, firstEdge->next->next, firstEdge->prev };
		const vec3& a = edges[0]->vert->v;
		const vec3& b = edges[1]->vert->v;
		const vec3& c = edges[2]->vert->v;
		const vec3& d = edges[3]->vert->v;
		const int begin = (c - a).length2() <= (d - b).length2() ? 0 : 1;
		for (int ii = 0; ii < 2; ++ii)
		{
			const int start = (begin + ii) % 2;
			const bool isSameOrientation = start == 0 ? dot(computeTriangleNormal(a, b, c), computeTriangleNormal(a, c, d)) > 0 : dot(computeTriangleNormal(b, c, d), computeTriangleNormal(b, d, a)) > 0;
			if (isSameOrientation)
			{
				for (int corner : { 0, 1, 2, 0, 2, 3 })
				{
					triangles.push_back(getIndex(*edges[(start + corner) % 4]));
				}
				return true;
			}
		}
		return false;
	}

	/// Triangulates faces and keeps the memory for the next ones
	class FaceTriangulator
	{
	public:
		/// Appends the index of the three corners of each triangle
		/// \param getIndex: returns the index of a corner, which is given by the edge that begins there
		template<typename GetIndex>
		void triangulate(const Face3& face, const GetIndex& getIndex, std::vector<uint32_t>& triangles)
		{
			const size_t numEdges = face.nEdges();
			if (numEdges < 3 || (numEdges == 4 && triangulateQuad(face.edge, getIndex, triangles)))
			{
				return;
			}
			if (numEdges == 3)
			{
				triangles.insert(triangles.end(), { getIndex(*face.edge), getIndex(*face.edge->next), getIndex(*face.edge->prev) });
				return;
			}

			// project the face along the largest component of its normal vector
			const vec3 normal = computeAreaVector(face);
			const int axis = carve::geom::largestAxis(normal);
			const int axisX = (axis + 1) % 3;
			const int axisY = (axis + 2) % 3;
			const double orientation = normal.v[axis] < 0 ? -1.0 : 1.0;
			m_indices.clear();
			m_points.clear();
			const Edge3* edge = face.edge;
			do
			{
				m_indices.push_back(getIndex(*edge));
				const vec3& point = edge->vert->v;
				m_points.push_back(carve::geom::VECTOR(point.v[axisX] * orientation, point.v[axisY]));
				edge = edge->next;
			}
			while (edge != face.edge);
			m_loopSizes[0] = static_cast<int>(m_points.size());
			m_faceTriangles.clear();
			m_triangulator.triangulate(m_points, m_loopSizes, m_faceTriangles);
			for (int index : m_faceTriangles)
			{
				triangles.push_back(m_indices[index]);
			}
		}

	private:
		PolygonTriangulator m_triangulator;
		std::vector<uint32_t> m_indices;
		std::vector<vec2> m_points;
		std::vector<int> m_loopSizes = { 0 };
		std::vector<int> m_faceTriangles;
	};
}

double MeshOps::computeFaceArea(const Face3* face)
{
	return face->edge ? 0.5 * computeAreaVector(*face).length() : 0.0;
}

double MeshOps::computeMeshSetSurface(const shared_ptr<MeshSet3>& meshset)
{
	double area = 0;
	if (meshset)
	{
		for (const Mesh3* mesh : meshset->meshes)
		{
			for (const Face3* face : mesh->faces)
			{
				area += computeFaceArea(face);
			}
		}
	}
	return area;
}

double MeshOps::computeShapeSurfaceArea(const shared_ptr<ItemShapeData>& item_data)
{
	double area = 0;
	if (item_data)
	{
		for (const shared_ptr<MeshSet3>& meshset : item_data->m_meshsets)
		{
			area += computeMeshSetSurface(meshset);
		}
		for (const shared_ptr<MeshSet3>& meshset : item_data->m_meshsets_open)
		{
			area += computeMeshSetSurface(meshset);
		}
		for (const shared_ptr<ItemShapeData>& child : item_data->m_child_items)
		{
			area += computeShapeSurfaceArea(child);
		}
		if (item_data->m_transform)
		{
			// the scale is the same in all directions
			const carve::math::Matrix& mat = *item_data->m_transform;
			area *= carve::geom::VECTOR(mat._11, mat._12, mat._13).length2();
		}
	}
	return area;
}

double MeshOps::computeShapeSurfaceArea(const shared_ptr<ProductShapeData>& product_data)
{
	double area = 0;
	if (product_data)
	{
		for (const shared_ptr<ItemShapeData>& item : product_data->getGeometricItems())
		{
			area += computeShapeSurfaceArea(item);
		}
		for (const shared_ptr<ProductShapeData>& child : product_data->getChildElements())
		{
			area += computeShapeSurfaceArea(child);
		}
	}
	return area;
}

double MeshOps::computeMeshsetVolume(const MeshSet3* meshset)
{
	double volume = 0;
	if (meshset)
	{
		for (const Mesh3* mesh : meshset->meshes)
		{
			if (mesh->isClosed())
			{
				volume += mesh->volume();
			}
		}
	}
	return std::abs(volume);
}

/// If an edge is exactly above the point, the result is 0 for one of its faces, because the side of the edge is computed in the same way for both faces
int MeshOps::countCrossings(const Face3& face, const vec3& point)
{
	int windingNumber = 0;
	double minZ = std::numeric_limits<double>::max();
	double maxZ = -std::numeric_limits<double>::max();
	const Edge3* edge = face.edge;
	do
	{
		const vec3& start = edge->vert->v;
		const vec3& end = edge->next->vert->v;
		if ((start.y > point.y) != (end.y > point.y))
		{
			const bool isUpwards = end.y > start.y;
			const vec3& lower = isUpwards ? start : end;
			const vec3& upper = isUpwards ? end : start;
			if ((upper.x - lower.x) * (point.y - lower.y) - (upper.y - lower.y) * (point.x - lower.x) > 0)
			{
				windingNumber += isUpwards ? 1 : -1;
			}
		}
		minZ = std::min(minZ, start.z);
		maxZ = std::max(maxZ, start.z);
		edge = edge->next;
	} while (edge != face.edge);
	if (windingNumber == 0 || maxZ <= point.z)
	{
		return 0;
	}
	const vec3& normal = face.plane.N;
	const double z = normal.z != 0 ? -(face.plane.d + normal.x * point.x + normal.y * point.y) / normal.z : minZ;
	return std::min(std::max(z, minZ), maxZ) > point.z ? windingNumber : 0;
}

void MeshOps::triangulateMeshSet(const MeshSet3& meshset, std::vector<uint32_t>& triangles)
{
	triangles.clear();
	const auto getVertexIndex = [&meshset](const Edge3& edge) { return static_cast<uint32_t>(meshset.vertexIndex(edge.vert)); };
	FaceTriangulator triangulator;
	for (const Mesh3* mesh : meshset.meshes)
	{
		for (const Face3* face : mesh->faces)
		{
			triangulator.triangulate(*face, getVertexIndex, triangles);
		}
	}
}

vec3 MeshOps::getRenderOrigin(const AxisAlignedBox& box)
{
	constexpr double MAX_COORDINATE = 1000.0;	// distance of float values at this distance: 6e-5 m
	vec3 center;
	bool isNearOrigin = true;
	for (int ii = 0; ii < 3; ++ii)
	{
		center.v[ii] = std::round((box.min[ii] + box.max[ii]) * 0.5);
		isNearOrigin = isNearOrigin && box.min[ii] > -MAX_COORDINATE && box.max[ii] < MAX_COORDINATE;
	}
	return isNearOrigin || box.isEmpty() ? carve::geom::VECTOR(0, 0, 0) : center;
}

void MeshOps::createRenderMesh(const MeshSet3& meshset, RenderMesh& renderMesh, double maxSmoothAngle)
{
	renderMesh = RenderMesh();
	struct FaceNormal
	{
		vec3 normal;
		vec3 areaVector;	// zero if the face has no area
	};
	std::vector<FaceNormal> faceNormals(meshset.faceIndexEnd());

	// Each face has a corner where one of its edges begins. All corners at a vertex: corners[firstCorner[vertex]] ... corners[firstCorner[vertex + 1] - 1]
	const size_t numVertices = meshset.vertex_storage.size();
	std::vector<uint32_t> firstCorner(numVertices + 2, 0);
	AxisAlignedBox box;
	size_t numTriangles = 0;
	const auto forEachEdge = [&meshset](const auto& func)
	{
		for (const Mesh3* mesh : meshset.meshes)
		{
			for (const Face3* face : mesh->faces)
			{
				const Edge3* edge = face->edge;
				do
				{
					func(*edge);
					edge = edge->next;
				}
				while (edge != face->edge);
			}
		}
	};
	forEachEdge([&](const Edge3& edge)
	{
		if (edge.face->edge == &edge)
		{
			FaceNormal& faceNormal = faceNormals[meshset.faceIndex(edge.face)];
			// the plane of a face without area was computed from the adjacent faces
			faceNormal.areaVector = computeAreaVector(*edge.face);
			faceNormal.normal = edge.face->plane.N;
			numTriangles += edge.face->nEdges() - 2;
		}
		++firstCorner[meshset.vertexIndex(edge.vert) + 2];
		box.extend(edge.vert->v);
	});
	std::partial_sum(firstCorner.begin(), firstCorner.end(), firstCorner.begin());
	std::vector<const Edge3*> corners(firstCorner.back());
	forEachEdge([&](const Edge3& edge)
	{
		corners[firstCorner[meshset.vertexIndex(edge.vert) + 1]++] = &edge;
	});

	// The normal at the corner of a face is the average of all adjacent faces with a similar direction, weighted by their area. Corners with the same normal share a vertex
	constexpr double MIN_COS_SAME_DIRECTION = 1.0 - 1e-10;
	const double minCosAngle = std::cos(maxSmoothAngle);
	std::vector<uint32_t> cornerVertices(meshset.edgeIndexEnd());	// vertex in renderMesh at the begin of each edge
	std::vector<FaceNormal> directions;
	std::vector<uint32_t> directionVertices;
	renderMesh.origin = getRenderOrigin(box);
	for (size_t vertex = 0; vertex < numVertices; ++vertex)
	{
		// faces with the same direction are added first, because a vertex can have thousands of triangles
		directions.clear();
		for (uint32_t corner = firstCorner[vertex]; corner < firstCorner[vertex + 1]; ++corner)
		{
			const FaceNormal& face = faceNormals[meshset.faceIndex(corners[corner]->face)];
			size_t direction = 0;
			while (direction < directions.size() && dot(face.normal, directions[direction].normal) < MIN_COS_SAME_DIRECTION)
			{
				++direction;
			}
			if (direction == directions.size())
			{
				directions.push_back(face);
			}
			else
			{
				directions[direction].areaVector += face.areaVector;
			}
			cornerVertices[meshset.edgeIndex(corners[corner])] = static_cast<uint32_t>(direction);
		}

		directionVertices.clear();
		const size_t firstNormal = renderMesh.normals.size();
		for (const FaceNormal& direction : directions)
		{
			vec3 normal = carve::geom::VECTOR(0, 0, 0);
			for (const FaceNormal& other : directions)
			{
				if (dot(direction.normal, other.normal) > minCosAngle)
				{
					normal += other.areaVector;
				}
			}
			const double length = normal.length();
			if (length > 0)
			{
				normal /= length;
			}
			const float coordinates[3] = { static_cast<float>(normal.x), static_cast<float>(normal.y), static_cast<float>(normal.z) };
			size_t index = firstNormal;
			while (index < renderMesh.normals.size() && !std::equal(coordinates, coordinates + 3, renderMesh.normals.data() + index))
			{
				index += 3;
			}
			if (index == renderMesh.normals.size())
			{
				const vec3 point = meshset.vertex_storage[vertex].v - renderMesh.origin;
				renderMesh.normals.insert(renderMesh.normals.end(), coordinates, coordinates + 3);
				renderMesh.points.insert(renderMesh.points.end(), { static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z) });
			}
			directionVertices.push_back(static_cast<uint32_t>(index / 3));
		}
		for (uint32_t corner = firstCorner[vertex]; corner < firstCorner[vertex + 1]; ++corner)
		{
			uint32_t& cornerVertex = cornerVertices[meshset.edgeIndex(corners[corner])];
			cornerVertex = directionVertices[cornerVertex];
		}
	}

	const auto getCornerVertex = [&](const Edge3& edge) { return cornerVertices[meshset.edgeIndex(&edge)]; };
	renderMesh.triangles.reserve(numTriangles * 3);
	FaceTriangulator triangulator;
	for (const Mesh3* mesh : meshset.meshes)
	{
		for (const Face3* face : mesh->faces)
		{
			triangulator.triangulate(*face, getCornerVertex, renderMesh.triangles);
		}
	}
	forEachEdge([&](const Edge3& edge)
	{
		const Edge3* reverseEdge = edge.rev;
		if (!reverseEdge || (&edge < reverseEdge && dot(faceNormals[meshset.faceIndex(edge.face)].normal, faceNormals[meshset.faceIndex(reverseEdge->face)].normal) <= minCosAngle))
		{
			renderMesh.edges.insert(renderMesh.edges.end(), { getCornerVertex(edge), getCornerVertex(*edge.next) });
		}
	});
}

std::vector<float> MeshOps::getTextureCoordinates(const MeshSet3& meshset, const std::vector<TextureCorner>& corners)
{
	std::vector<float> coordinates;
	coordinates.reserve(corners.size() * 2);
	for (const Mesh3* mesh : meshset.meshes)
	{
		for (const Face3* face : mesh->faces)
		{
			if (face->nEdges() != 3)
			{
				return std::vector<float>();
			}
			// The number of an edge is the position of its corner in the face set, also after copies and transformations. If the mesh was mirrored, the edge begins at another corner of the triangle
			const Edge3* const edges[3] = { face->edge, face->edge->next, face->edge->prev };	// same order as in FaceTriangulator
			for (const Edge3* edge : edges)
			{
				const uint32_t vertex = static_cast<uint32_t>(meshset.vertexIndex(edge->vert));
				const auto it = std::find_if(std::begin(edges), std::end(edges), [&](const Edge3* other)
				{
					const size_t index = meshset.edgeIndex(other);
					return index < corners.size() && corners[index].m_vertex == vertex;
				});
				if (it == std::end(edges))
				{
					return std::vector<float>();
				}
				const TextureCorner& corner = corners[meshset.edgeIndex(*it)];
				coordinates.insert(coordinates.end(), { corner.m_u, corner.m_v });
			}
		}
	}
	return coordinates;
}

void MeshOps::splitVertices(RenderMesh& renderMesh, std::vector<float>& textureCoordinates)
{
	// All copies of a vertex are a list: nextCopies is the next one, or NO_COPY
	constexpr uint32_t NOT_USED = 0xFFFFFFFF;
	constexpr uint32_t NO_COPY = 0xFFFFFFFE;
	std::vector<uint32_t> nextCopies(renderMesh.points.size() / 3, NOT_USED);
	std::vector<float> vertexCoordinates(nextCopies.size() * 2, 0.f);
	for (size_t ii = 0; ii < renderMesh.triangles.size(); ++ii)
	{
		const float u = textureCoordinates[ii * 2];
		const float v = textureCoordinates[ii * 2 + 1];
		uint32_t& vertex = renderMesh.triangles[ii];
		while (nextCopies[vertex] != NOT_USED && (vertexCoordinates[vertex * 2] != u || vertexCoordinates[vertex * 2 + 1] != v))
		{
			if (nextCopies[vertex] == NO_COPY)
			{
				nextCopies[vertex] = static_cast<uint32_t>(nextCopies.size());
				nextCopies.push_back(NOT_USED);
				vertexCoordinates.resize(nextCopies.size() * 2, 0.f);
				for (size_t axis = 0; axis < 3; ++axis)
				{
					const float point = renderMesh.points[vertex * 3 + axis];
					const float normal = renderMesh.normals[vertex * 3 + axis];
					renderMesh.points.push_back(point);
					renderMesh.normals.push_back(normal);
				}
			}
			vertex = nextCopies[vertex];
		}
		if (nextCopies[vertex] == NOT_USED)
		{
			nextCopies[vertex] = NO_COPY;
			vertexCoordinates[vertex * 2] = u;
			vertexCoordinates[vertex * 2 + 1] = v;
		}
	}
	textureCoordinates = std::move(vertexCoordinates);
}
