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
#include <iterator>
#include <ifcpp/model/StatusCallback.h>

#include "BoxTree.h"
#include "CSG_Adapter.h"
#include "GeometryInputData.h"
#include "MeshRepair.h"
#include "PolygonMesh.h"

namespace
{
	using MeshSet3 = carve::mesh::MeshSet<3>;
	using Mesh3 = carve::mesh::Mesh<3>;

	// Edges that are shorter can be removed, and faces that are closer to each other are treated as faces in the same plane [m]
	const double MAX_TOLERANCE = 1.0e-5;

	// maximum tolerance relative to the size of the first operand
	const double MAX_RELATIVE_TOLERANCE = 1.0e-5;

	// distance between bounding boxes, from which on operands can be used together in one operation, in multiples of the tolerance
	const double OPERAND_DISTANCE = 20.0;

	/// A connected volume of a second operand
	struct Solid
	{
		PolygonMesh mesh;
		AxisAlignedBox box;
	};

	AxisAlignedBox computeBox(const PolygonMesh& mesh)
	{
		AxisAlignedBox box;
		for (const vec3& point : mesh.m_points)
		{
			box.extend(point);
		}
		return box;
	}

	AxisAlignedBox computeBox(const MeshSet3& meshset)
	{
		AxisAlignedBox box;
		const carve::geom::aabb<3> bounds = meshset.getAABB();
		box.extend(bounds.pos - bounds.extent);
		box.extend(bounds.pos + bounds.extent);
		return box;
	}

	/// \brief getDirection: normally, the faces of a body point away from its center
	/// \return 1 if this is the case for most faces, -1 if most faces point to the center, and 0 if the meshes are too flat
	int getDirection(const std::vector<Mesh3*>& openMeshes, double tolerance)
	{
		AxisAlignedBox box;
		for (const Mesh3* mesh : openMeshes)
		{
			for (const carve::mesh::Face<3>* face : mesh->faces)
			{
				const carve::mesh::Edge<3>* edge = face->edge;
				do
				{
					box.extend(edge->vert->v);
					edge = edge->next;
				} while (edge != face->edge);
			}
		}
		const vec3 center = carve::geom::VECTOR(0.5 * (box.min[0] + box.max[0]), 0.5 * (box.min[1] + box.max[1]), 0.5 * (box.min[2] + box.max[2]));

		double volume = 0;
		double area = 0;
		for (const Mesh3* mesh : openMeshes)
		{
			for (const carve::mesh::Face<3>* face : mesh->faces)
			{
				const vec3& apex = face->edge->vert->v;
				vec3 areaVector = carve::geom::VECTOR(0, 0, 0);
				for (const carve::mesh::Edge<3>* edge = face->edge->next; edge->next != face->edge; edge = edge->next)
				{
					areaVector += cross(edge->vert->v - apex, edge->next->vert->v - apex) * 0.5;
				}
				volume += dot(areaVector, apex - center) / 3.0;
				area += areaVector.length();
			}
		}
		return std::abs(volume) <= tolerance * area ? 0 : (volume > 0 ? 1 : -1);
	}

	/// \brief orientOpenMeshes: inverts meshes if their faces point to the inside. Flat meshes are considered together, because they can be the sides of a body
	void orientOpenMeshes(const std::vector<Mesh3*>& openMeshes, double tolerance)
	{
		std::vector<Mesh3*> flatMeshes;
		for (Mesh3* mesh : openMeshes)
		{
			const int direction = getDirection({ mesh }, tolerance);
			if (direction < 0)
			{
				mesh->invert();
			}
			else if (direction == 0)
			{
				flatMeshes.push_back(mesh);
			}
		}
		if (getDirection(flatMeshes, tolerance) < 0)
		{
			for (Mesh3* mesh : flatMeshes)
			{
				mesh->invert();
			}
		}
	}

	/// \brief repairOperand: closes gaps, and corrects the orientation of the meshes
	shared_ptr<MeshSet3> repairOperand(const shared_ptr<MeshSet3>& operand, double eps)
	{
		if (!operand->isClosed())
		{
			return MeshRepair::createClosedMeshSet(*operand, eps);
		}
		if (std::any_of(operand->meshes.begin(), operand->meshes.end(), [](const Mesh3* mesh) { return mesh->isNegative(); }))
		{
			shared_ptr<MeshSet3> copy(operand->clone());	// the operand can be used at several places
			MeshRepair::orientClosedMeshes(*copy);
			return copy;
		}
		return operand;
	}

	/// \brief divideIntoSolids: divides the closed meshes of a mesh set into solids. Each solid includes the voids inside of it
	std::vector<Solid> divideIntoSolids(const MeshSet3& meshset, double tolerance)
	{
		const std::vector<int> solidsAroundVoids = MeshRepair::findSolidsAroundVoids(meshset);
		std::vector<std::vector<Mesh3*> > meshesOfSolids(meshset.meshes.size());
		for (size_t ii = 0; ii < meshset.meshes.size(); ++ii)
		{
			if (meshset.meshes[ii]->isClosed())
			{
				meshesOfSolids[solidsAroundVoids[ii] >= 0 ? solidsAroundVoids[ii] : ii].push_back(meshset.meshes[ii]);
			}
		}

		std::vector<Solid> solids;
		for (const std::vector<Mesh3*>& meshes : meshesOfSolids)
		{
			if (meshes.empty())
			{
				continue;
			}
			Solid solid;
			solid.mesh.addMeshes(meshes, meshset, tolerance);
			solid.box = computeBox(solid.mesh);
			if (solid.mesh.computeVolume() < 0)
			{
				solid.mesh.invert();
			}
			solid.mesh.simplify(tolerance);
			solid.mesh.separateTouchingParts();
			solids.push_back(std::move(solid));
		}
		return solids;
	}

	/// \brief computeWithSolids: computes the operation with each solid. Solids with a distance to each other are used together in one operation
	void computeWithSolids(PolygonMesh& mesh, const std::vector<Solid>& solids, MeshBoolean::Operation operation, double tolerance)
	{
		std::vector<char> isDone(solids.size(), 0);
		std::vector<AxisAlignedBox> usedBoxes;
		PolygonMesh operand;
		PolygonMesh result;
		for (size_t first = 0; first < solids.size(); ++first)
		{
			if (isDone[first])
			{
				continue;
			}
			operand.clear();
			usedBoxes.clear();
			for (size_t ii = first; ii < solids.size(); ++ii)
			{
				AxisAlignedBox box = solids[ii].box;
				box.addMargin(OPERAND_DISTANCE * tolerance);
				const auto overlaps = [&box](const AxisAlignedBox& other) { return other.overlaps(box); };
				if (!isDone[ii] && std::none_of(usedBoxes.begin(), usedBoxes.end(), overlaps))
				{
					operand.append(solids[ii].mesh);
					usedBoxes.push_back(solids[ii].box);
					isDone[ii] = 1;
				}
			}
			MeshBoolean::compute(mesh, operand, operation, tolerance, result);
			std::swap(mesh, result);
		}
	}

	std::vector<Mesh3*> getOpenMeshes(const MeshSet3& meshset)
	{
		std::vector<Mesh3*> meshes;
		std::copy_if(meshset.meshes.begin(), meshset.meshes.end(), std::back_inserter(meshes), [](const Mesh3* mesh) { return !mesh->isClosed(); });
		return meshes;
	}

	void sendWarning(const char* message, const GeomProcessingParams& params)
	{
		if (params.callbackFunc)
		{
			params.callbackFunc->messageCallback(message, StatusCallback::MESSAGE_TYPE_WARNING, "", params.ifc_entity);
		}
	}
}

void CSG_Adapter::computeCSG(shared_ptr<MeshSet3>& op1, const std::vector<shared_ptr<MeshSet3> >& operands2, MeshBoolean::Operation operation, const GeomProcessingParams& params)
{
	const auto isEmpty = [](const shared_ptr<MeshSet3>& operand) { return !operand || operand->meshes.empty(); };
	if (isEmpty(op1) && operation != MeshBoolean::Operation::UNION)
	{
		op1.reset();
		return;
	}

	AxisAlignedBox box1;
	if (!isEmpty(op1))
	{
		box1 = computeBox(*op1);
	}
	else
	{
		for (const shared_ptr<MeshSet3>& operand2 : operands2)
		{
			box1.extend(isEmpty(operand2) ? AxisAlignedBox() : computeBox(*operand2));
		}
	}
	const double tolerance = std::min(MAX_TOLERANCE, MAX_RELATIVE_TOLERANCE * box1.diagonal());
	AxisAlignedBox box1Margin = box1;
	box1Margin.addMargin(OPERAND_DISTANCE * tolerance);

	std::vector<std::vector<Solid> > operandSolids;
	PolygonMesh notMerged;
	for (const shared_ptr<MeshSet3>& operand2 : operands2)
	{
		std::vector<Solid> solids;
		if (!isEmpty(operand2) && (operation == MeshBoolean::Operation::UNION || computeBox(*operand2).overlaps(box1Margin)))
		{
			const shared_ptr<MeshSet3> repaired = repairOperand(operand2, params.epsMergePoints);
			if (!repaired->isClosed())
			{
				if (operation == MeshBoolean::Operation::UNION)
				{
					notMerged.addMeshes(getOpenMeshes(*repaired), *repaired, tolerance);
				}
				else
				{
					sendWarning("Boolean operation: second operand is not closed, it is ignored", params);
				}
				if (operation == MeshBoolean::Operation::INTERSECTION)
				{
					continue;
				}
			}
			solids = divideIntoSolids(*repaired, tolerance);
		}
		if (solids.size() > 0)
		{
			operandSolids.push_back(std::move(solids));
		}
		else if (operation == MeshBoolean::Operation::INTERSECTION)
		{
			op1.reset();
			return;
		}
	}
	if (operandSolids.empty() && notMerged.m_faces.empty())
	{
		return;
	}

	if (operation == MeshBoolean::Operation::INTERSECTION)
	{
		// each operand needs to be one mesh without overlapping parts
		for (std::vector<Solid>& solids : operandSolids)
		{
			if (solids.size() > 1)
			{
				Solid united = std::move(solids[0]);
				solids.erase(solids.begin());
				computeWithSolids(united.mesh, solids, MeshBoolean::Operation::UNION, tolerance);
				united.mesh.separateTouchingParts();
				united.box = computeBox(united.mesh);
				solids.clear();
				solids.push_back(std::move(united));
			}
		}
	}
	else
	{
		// the order doesn't matter, so solids of all operands can be combined
		for (size_t ii = 1; ii < operandSolids.size(); ++ii)
		{
			operandSolids[0].insert(operandSolids[0].end(), std::make_move_iterator(operandSolids[ii].begin()), std::make_move_iterator(operandSolids[ii].end()));
		}
		operandSolids.resize(1);
	}

	PolygonMesh closedMesh;
	PolygonMesh openMesh;
	if (!isEmpty(op1))
	{
		const shared_ptr<MeshSet3> repaired = op1->isClosed() ? op1 : MeshRepair::createClosedMeshSet(*op1, params.epsMergePoints);
		std::vector<Mesh3*> meshes;
		std::copy_if(repaired->meshes.begin(), repaired->meshes.end(), std::back_inserter(meshes), [](const Mesh3* mesh) { return mesh->isClosed(); });
		closedMesh.addMeshes(meshes, *repaired, tolerance);
		if (closedMesh.computeVolume() < 0)
		{
			closedMesh.invert();
		}

		// If a face of an open mesh is in the same plane as a face of a second operand, the orientation is important
		meshes = getOpenMeshes(*repaired);
		orientOpenMeshes(meshes, tolerance);	// op1 itself has no open meshes if it isn't a copy here
		openMesh.addMeshes(meshes, *repaired, tolerance);
	}
	if (operation == MeshBoolean::Operation::UNION)
	{
		notMerged.append(openMesh);
		openMesh.clear();
		if (notMerged.m_faces.size() > 0)
		{
			sendWarning("Boolean operation: an operand is not closed, it is not merged with the other operands", params);
		}
	}

	const auto computeWithOperands = [&](PolygonMesh& mesh)
	{
		mesh.simplify(tolerance);
		for (const std::vector<Solid>& solids : operandSolids)
		{
			computeWithSolids(mesh, solids, operation, tolerance);
		}
	};
	if (closedMesh.m_faces.size() > 0 || operation == MeshBoolean::Operation::UNION)
	{
		computeWithOperands(closedMesh);
	}
	if (openMesh.m_faces.size() > 0)
	{
		computeWithOperands(openMesh);
	}
	closedMesh.append(openMesh);
	closedMesh.append(notMerged);
	op1 = closedMesh.createMeshSet(params.epsMergePoints);
}

void CSG_Adapter::computeCSG(ItemShapeData& item, const std::vector<shared_ptr<MeshSet3> >& operands2, MeshBoolean::Operation operation, const GeomProcessingParams& params)
{
	for (shared_ptr<MeshSet3>& meshset : item.m_meshsets)
	{
		computeCSG(meshset, operands2, operation, params);
	}
	for (shared_ptr<MeshSet3>& meshset : item.m_meshsets_open)
	{
		const shared_ptr<MeshSet3> original = meshset;
		computeCSG(meshset, operands2, operation, params);
		if (meshset && meshset != original && meshset->isClosed())
		{
			// it has been repaired
			item.m_meshsets.push_back(std::move(meshset));
		}
	}
	for (std::vector<shared_ptr<MeshSet3> >* meshsets : { &item.m_meshsets, &item.m_meshsets_open })
	{
		meshsets->erase(std::remove(meshsets->begin(), meshsets->end(), nullptr), meshsets->end());
	}
}
