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

#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"
#include "MeshBoolean.h"

class ItemShapeData;

/// \brief CSG_Adapter: boolean operations with mesh sets
class IFCQUERY_EXPORT CSG_Adapter
{
public:
	/// Computes the boolean operation of op1 with each of the second operands. The mesh sets are not modified, op1 is replaced by a new mesh set, or by null if nothing is left.
	/// An operand that is null or without meshes is an empty volume. The meshes of one operand form a common volume. The boundary of a void inside of a mesh has its normal vectors on the side of the void.
	///
	/// Operands that are not closed are repaired with MeshRepair::createClosedMeshSet. If a mesh is still open afterwards:
	/// - first operand: its faces are cut, without new faces in the openings
	/// - second operand: it is ignored with a warning. In case of an intersection, the other meshes of the operand are ignored too
	/// - UNION: the mesh is added to the result unchanged, with a warning
	static void computeCSG(shared_ptr<carve::mesh::MeshSet<3> >& op1, const std::vector<shared_ptr<carve::mesh::MeshSet<3> > >& operands2, MeshBoolean::Operation operation, const GeomProcessingParams& params);

	/// Computes the boolean operation A_MINUS_B or INTERSECTION for each mesh set of an item, without its child items. Mesh sets are removed if nothing is left
	static void computeCSG(ItemShapeData& item, const std::vector<shared_ptr<carve::mesh::MeshSet<3> > >& operands2, MeshBoolean::Operation operation, const GeomProcessingParams& params);

	/// Divides the closed meshes of a mesh set into solids, in the format for MeshBoolean. Each solid includes the voids inside of it
	static std::vector<PolygonMesh> createSolids(const shared_ptr<carve::mesh::MeshSet<3> >& meshset, double tolerance);
};
