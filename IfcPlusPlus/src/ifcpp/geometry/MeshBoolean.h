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

#include <ifcpp/model/GlobalDefines.h>
#include "PolygonMesh.h"

/// \brief MeshBoolean: boolean operations with closed polygon meshes.
///
/// The algorithm follows the idea of J. M. Smith, "Towards robust inexact geometric computation" (2009): The position of a point, edge or face of one mesh relative to a face, edge or point
/// of the other mesh is decided only once, and the faces of the result are assembled only from these decisions. So the result of closed meshes is always closed. Rounding errors have an influence
/// on the position of points, but not on the connections between the faces.
///
/// Faces of both meshes that are in the same plane within the tolerance are treated explicitly. For example an opening that ends at the surface of a wall, instead of going through it,
/// doesn't leave a thin face in front of the opening.
class IFCQUERY_EXPORT MeshBoolean
{
public:
	enum class Operation
	{
		UNION,
		INTERSECTION,
		A_MINUS_B	// not DIFFERENCE, that is a macro in windows.h
	};

	/// Separate parts of the second operand need to have at least this distance to each other, because their faces can be moved if they are in the same plane as faces of the first operand
	static double getMinDistanceOfParts(Operation operation, double tolerance);

	/// \param a: first operand. It can be open if the operation is A_MINUS_B or INTERSECTION, then only its faces are cut, without adding faces of b
	/// \param b: second operand, needs to be closed, without parts that overlap each other
	/// \param tolerance: edges shorter than this length can be removed, faces closer than this distance are in the same plane
	static void compute(const PolygonMesh& a, const PolygonMesh& b, Operation operation, double tolerance, PolygonMesh& result);
};
