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

#include <ifcpp/model/ParallelLoop.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include "BoxTree.h"
#include "CSG_Adapter.h"
#include "ClashCheck.h"
#include "GeomUtils.h"
#include "GeometryInputData.h"
#include "GeometrySettings.h"

namespace
{
	using MeshSet3 = carve::mesh::MeshSet<3>;
	using carve::math::Matrix;

	// Edges that are shorter can be removed, and faces that are closer to each other are treated as faces in the same plane [m]
	const double MESH_TOLERANCE = 1.0e-5;

	// Faces of the overlap can have this distance from the face of the product [m]
	const double PLANE_TOLERANCE = 5.0e-5;

	/// Solid of a product, with its position
	struct PlacedSolid
	{
		const PolygonMesh* mesh;
		Matrix matrix;
		AxisAlignedBox box;		// in global coordinates
	};

	struct Interval
	{
		double min = std::numeric_limits<double>::max();
		double max = -std::numeric_limits<double>::max();
		void extend(double value)
		{
			min = std::min(min, value);
			max = std::max(max, value);
		}
	};

	Interval project(const std::vector<vec3>& points, const vec3& direction)
	{
		Interval interval;
		for (const vec3& point : points)
		{
			interval.extend(dot(point, direction));
		}
		return interval;
	}

	AxisAlignedBox computeBox(const std::vector<vec3>& points)
	{
		AxisAlignedBox box;
		for (const vec3& point : points)
		{
			box.extend(point);
		}
		return box;
	}

	bool overlapsMoreThan(const AxisAlignedBox& a, const AxisAlignedBox& b, double tolerance)
	{
		for (int ii = 0; ii < 3; ++ii)
		{
			if (std::min(a.max[ii], b.max[ii]) - std::max(a.min[ii], b.min[ii]) <= tolerance)
			{
				return false;
			}
		}
		return true;
	}

	void collectMeshSets(const ItemShapeData& item, const Matrix& parentMatrix, std::vector<std::pair<shared_ptr<MeshSet3>, Matrix> >& meshsets)
	{
		const Matrix matrix = item.m_transform ? parentMatrix * *item.m_transform : parentMatrix;
		for (const shared_ptr<MeshSet3>& meshset : item.m_meshsets)
		{
			meshsets.push_back({ meshset, matrix });
		}
		for (const shared_ptr<ItemShapeData>& child : item.m_child_items)
		{
			collectMeshSets(*child, matrix, meshsets);
		}
	}

	/// Moves the mesh to another coordinate system
	void transform(const PolygonMesh& mesh, const Matrix& matrix, PolygonMesh& result)
	{
		result = mesh;
		for (vec3& point : result.m_points)
		{
			point = matrix * point;
		}
		for (PolygonMesh::Face& face : result.m_faces)
		{
			result.computePlane(face);
		}
	}

	/// True if the mesh has a face with this normal vector through this point. The distance is measured along the normal vector of the face of the mesh:
	/// its center can be far away from the point, so with the given normal vector a small error of the direction would be a large distance
	bool hasFace(const PolygonMesh& mesh, const vec3& normal, const vec3& point)
	{
		return std::any_of(mesh.m_faces.begin(), mesh.m_faces.end(), [&](const PolygonMesh::Face& face)
			{
				return dot(face.normal, normal) > 0.9999 && std::abs(dot(face.center - point, face.normal)) < PLANE_TOLERANCE;
			});
	}

	/// How far one of the solids a and b has to be moved, so that this part of their overlap does not exist any more
	double computeDepth(const PolygonMesh& overlap, const PolygonMesh& a, const PolygonMesh& b)
	{
		double depth = std::numeric_limits<double>::max();
		for (const PolygonMesh::Face& face : overlap.m_faces)
		{
			const vec3& normal = face.normal;
			const Interval interval = project(overlap.m_points, normal);
			double distance = interval.max - interval.min;
			if (distance >= depth || normal.length2() < 0.5)
			{
				continue;
			}
			// points of the two planes that enclose the overlap in this direction
			const double offset = dot(face.center, normal);
			const vec3 high = face.center + normal * (interval.max - offset);
			const vec3 low = face.center + normal * (interval.min - offset);
			if (hasFace(overlap, normal, high) && hasFace(overlap, -normal, low))
			{
				// If both sides are faces of the same solid, it is thinner than the other one, for example a sheet that is crossed by a beam. Then the beam has to be moved out of it
				const bool isFaceOfA[2] = { hasFace(a, normal, high), hasFace(a, -normal, low) };
				const bool isFaceOfB[2] = { hasFace(b, normal, high), hasFace(b, -normal, low) };
				const bool isInsideB = isFaceOfA[0] && isFaceOfA[1] && !isFaceOfB[0] && !isFaceOfB[1];
				const bool isInsideA = isFaceOfB[0] && isFaceOfB[1] && !isFaceOfA[0] && !isFaceOfA[1];
				if (isInsideA || isInsideB)
				{
					const Interval other = project((isInsideA ? a : b).m_points, normal);
					distance = std::min(other.max - interval.min, interval.max - other.min);
				}
			}
			depth = std::min(depth, distance);
		}
		return depth;
	}

	/// Divides the overlap of two solids into its separate parts
	std::vector<PolygonMesh> computeOverlap(const PolygonMesh& a, const PolygonMesh& b)
	{
		PolygonMesh overlap;
		MeshBoolean::compute(a, b, MeshBoolean::Operation::INTERSECTION, MESH_TOLERANCE, overlap);
		const shared_ptr<MeshSet3> meshset = overlap.createMeshSet(EPS_DEFAULT);
		return meshset ? CSG_Adapter::createSolids(meshset, MESH_TOLERANCE) : std::vector<PolygonMesh>();
	}

	/// If faces of both solids are almost in the same planes, their overlap is a thin layer. It can go around a corner or along a curve, so it is long in all directions.
	/// The depth of such a layer is the distance by which b has to be moved until the layer vanishes. It is found by trying the tolerance, and then distances that are twice as long each time
	double computeDepthOfLayer(const PolygonMesh& part, const PolygonMesh& a, const PolygonMesh& b, double tolerance, double depth)
	{
		// b has to leave a through the faces of a
		std::vector<std::pair<double, vec3> > faces;	// area and normal vector
		vec3 areaVector = carve::geom::VECTOR(0, 0, 0);
		double area = 0;
		for (const PolygonMesh::Face& face : part.m_faces)
		{
			if (face.normal.length2() < 0.5 || !hasFace(a, face.normal, face.center))
			{
				continue;
			}
			double areaOfFace = 0;
			for (int ii = face.firstEdge; ii < face.firstEdge + face.numEdges; ++ii)
			{
				areaOfFace += dot(cross(part.m_points[part.m_edges[ii].start] - face.center, part.m_points[part.m_edges[ii].end] - face.center), face.normal) / 2;
			}
			faces.push_back({ areaOfFace, face.normal });
			areaVector += face.normal * areaOfFace;
			area += areaOfFace;
		}
		const double volume = part.computeVolume();
		if (4 * volume > area * depth || areaVector.length() < 0.5 * area)
		{
			return depth;	// not thin, or b goes through a
		}

		// up to three main directions and their sums
		std::sort(faces.begin(), faces.end(), [](const auto& face1, const auto& face2) { return face1.first > face2.first; });
		std::vector<vec3> mainNormals;
		for (const auto& face : faces)
		{
			if (mainNormals.size() < 3 && std::none_of(mainNormals.begin(), mainNormals.end(), [&](const vec3& normal) { return std::abs(dot(normal, face.second)) > 0.7; }))
			{
				mainNormals.push_back(face.second);
			}
		}
		std::vector<vec3> directions = { areaVector };
		for (const vec3& normal : mainNormals)
		{
			const size_t numDirections = directions.size();
			directions.push_back(normal);
			for (size_t ii = 1; ii < numDirections; ++ii)
			{
				directions.push_back(directions[ii] + normal);
			}
		}

		const AxisAlignedBox box = computeBox(part.m_points);
		for (double distance = tolerance; distance < depth && (distance == tolerance || distance * area < 8 * volume); distance *= 2)
		{
			const auto isRemoved = [&](const vec3& direction)
			{
				PolygonMesh movedB;
				transform(b, Matrix::TRANS(direction * (distance / direction.length())), movedB);
				const std::vector<PolygonMesh> parts = computeOverlap(a, movedB);
				return std::none_of(parts.begin(), parts.end(), [&](const PolygonMesh& rest) { return overlapsMoreThan(computeBox(rest.m_points), box, 0) && computeDepth(rest, a, movedB) > 0.05 * distance; });
			};
			if (distance * area >= volume && std::any_of(directions.begin(), directions.end(), isRemoved))
			{
				return distance;
			}
		}
		return depth;
	}

	/// Finds the deepest overlap of two solids. Depth and position are only changed if it is deeper than the tolerance and the present depth
	void findOverlap(const PlacedSolid& solid1, const PlacedSolid& solid2, double tolerance, double& depth, vec3& position)
	{
		// the computation is done in the coordinate system of the bigger solid
		const bool isFirstBigger = solid1.mesh->m_faces.size() >= solid2.mesh->m_faces.size();
		const PlacedSolid& a = isFirstBigger ? solid1 : solid2;
		const PlacedSolid& b = isFirstBigger ? solid2 : solid1;
		Matrix inverse;
		if (!GeomUtils::computeInverse(a.matrix, inverse))
		{
			return;
		}
		PolygonMesh movedB;
		transform(*b.mesh, inverse * b.matrix, movedB);
		if (!overlapsMoreThan(computeBox(a.mesh->m_points), computeBox(movedB.m_points), tolerance))
		{
			return;
		}

		for (const PolygonMesh& part : computeOverlap(*a.mesh, movedB))
		{
			double depthOfPart = computeDepth(part, *a.mesh, movedB);
			if (depthOfPart > tolerance && depthOfPart > depth)
			{
				depthOfPart = computeDepthOfLayer(part, *a.mesh, movedB, tolerance, depthOfPart);
			}
			if (depthOfPart > tolerance && depthOfPart > depth)
			{
				const AxisAlignedBox box = computeBox(part.m_points);
				depth = depthOfPart;
				position = a.matrix * carve::geom::VECTOR((box.min[0] + box.max[0]) / 2, (box.min[1] + box.max[1]) / 2, (box.min[2] + box.max[2]) / 2);
			}
		}
	}
}

ClashCheck::Result ClashCheck::compute(const std::vector<shared_ptr<ProductShapeData> >& products, double tolerance, const std::function<bool(size_t, size_t)>& isChecked)
{
	// Products with the same shape have the same mesh sets, so each one is divided into solids only once
	std::vector<std::vector<std::pair<shared_ptr<MeshSet3>, Matrix> > > meshsetsOfProducts(products.size());
	parallelFor(products.size(), 64, [&](size_t ii)
	{
		const Matrix matrix = products[ii]->getTransform();
		for (const shared_ptr<ItemShapeData>& item : products[ii]->getGeometricItems())
		{
			collectMeshSets(*item, matrix, meshsetsOfProducts[ii]);
		}
	});
	std::unordered_map<const MeshSet3*, size_t> indexOfMeshSet;
	std::vector<shared_ptr<MeshSet3> > meshsets;
	for (const auto& meshsetsOfProduct : meshsetsOfProducts)
	{
		for (const auto& meshset : meshsetsOfProduct)
		{
			if (indexOfMeshSet.insert({ meshset.first.get(), meshsets.size() }).second)
			{
				meshsets.push_back(meshset.first);
			}
		}
	}
	std::vector<std::vector<PolygonMesh> > solidsOfMeshSets(meshsets.size());
	parallelFor(meshsets.size(), 16, [&](size_t ii) { solidsOfMeshSets[ii] = CSG_Adapter::createSolids(meshsets[ii], MESH_TOLERANCE); });

	Result result;
	std::vector<std::vector<PlacedSolid> > solids(products.size());
	std::vector<AxisAlignedBox> boxes(products.size());
	parallelFor(products.size(), 64, [&](size_t ii)
	{
		for (const auto& meshset : meshsetsOfProducts[ii])
		{
			for (const PolygonMesh& mesh : solidsOfMeshSets[indexOfMeshSet.at(meshset.first.get())])
			{
				PlacedSolid solid = { &mesh, meshset.second, {} };
				for (const vec3& point : mesh.m_points)
				{
					solid.box.extend(solid.matrix * point);
				}
				boxes[ii].extend(solid.box);
				solids[ii].push_back(solid);
			}
		}
	});
	result.numWithoutBody = std::count_if(solids.begin(), solids.end(), [](const std::vector<PlacedSolid>& solidsOfProduct) { return solidsOfProduct.empty(); });

	BoxTree tree;
	tree.build(boxes);
	std::vector<std::vector<size_t> > neighbors(products.size());
	parallelFor(products.size(), 64, [&](size_t ii)
	{
		if (solids[ii].empty())
		{
			return;
		}
		tree.query(boxes[ii], [&](int other)
		{
			const size_t jj = static_cast<size_t>(other);
			if (jj > ii && !solids[jj].empty() && overlapsMoreThan(boxes[ii], boxes[jj], tolerance) && (!isChecked || isChecked(ii, jj)))
			{
				neighbors[ii].push_back(jj);
			}
		});
		std::sort(neighbors[ii].begin(), neighbors[ii].end());
	});
	std::vector<Clash> pairs;
	for (size_t ii = 0; ii < neighbors.size(); ++ii)
	{
		for (size_t jj : neighbors[ii])
		{
			pairs.push_back({ ii, jj, 0, carve::geom::VECTOR(0, 0, 0) });
		}
	}
	result.numPairs = pairs.size();

	parallelFor(pairs.size(), 16, [&](size_t ii)
	{
		Clash& pair = pairs[ii];
		for (const PlacedSolid& a : solids[pair.first])
		{
			for (const PlacedSolid& b : solids[pair.second])
			{
				if (overlapsMoreThan(a.box, b.box, tolerance))
				{
					findOverlap(a, b, tolerance, pair.depth, pair.position);
				}
			}
		}
	});
	std::copy_if(pairs.begin(), pairs.end(), std::back_inserter(result.clashes), [](const Clash& pair) { return pair.depth > 0; });
	return result;
}

void ClashCheck::setCircleTolerance(GeometrySettings& settings, double tolerance)
{
	settings.setNumVerticesPerCircleGivenRadius([tolerance](double radius)
	{
		return std::max(12, static_cast<int>(std::ceil(M_PI / std::acos(std::max(0.5, 1.0 - tolerance / radius)))));
	});
}
