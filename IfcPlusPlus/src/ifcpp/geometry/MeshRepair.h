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
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

/// \brief MeshRepair: connects faces that should form a closed surface, but don't have the same points along their common edges, or have different orientations
class IFCQUERY_EXPORT MeshRepair
{
public:
	/// Creates a mesh set. If it has open edges, points along these edges are merged if they are close to each other, edges are divided at points of adjacent faces, and the orientation of the faces
	/// is made consistent. Small holes are closed with new faces, separately for each part of the surface that is not connected with the others. The result is still open if bigger parts of the surface
	/// are missing. The normal vectors of its closed meshes point to the outside, or to the inside of a void.
	static shared_ptr<carve::mesh::MeshSet<3> > createClosedMeshSet(const carve::input::PolyhedronData& polyhedron, double eps);

	/// Creates a copy of a mesh set with open meshes, and repairs them in the same way. The closed meshes are only inverted if their normal vectors point to the wrong side
	static shared_ptr<carve::mesh::MeshSet<3> > createClosedMeshSet(const carve::mesh::MeshSet<3>& meshset, double eps);

	/// Inverts closed meshes if their normal vectors point to the inside. The boundary of a void inside of another mesh is not changed. Open meshes are ignored.
	/// If the orientation isn't known, each mesh inside of another one is the boundary of a void.
	static void orientClosedMeshes(carve::mesh::MeshSet<3>& meshset, bool isOrientationKnown = true);

	/// Finds the solids around the voids of a mesh set. The normal vectors of a void point to its inside
	/// \return For each void the index of the mesh around it, and -1 for all other meshes, including open ones
	static std::vector<int> findSolidsAroundVoids(const carve::mesh::MeshSet<3>& meshset);
};
