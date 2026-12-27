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

#include <cstdint>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"
#include "PolygonTriangulator.h"
#include "PolyInputCache3D.h"

class SurfaceMapping;

/// \brief FaceBuilder: adds faces with any number of points and holes to a mesh.
/// A plane face without holes is added as one polygon, all other faces are triangulated. All points of the boundary are used, so that adjacent faces with the same points stay connected.
class IFCQUERY_EXPORT FaceBuilder
{
public:
	explicit FaceBuilder(PolyInputCache3D& mesh);

	/// Adds a loop to the current face. Loops with less than 3 different points are ignored
	void addLoop(const std::vector<vec3>& points);

	/// Adds a loop of points that are already in the mesh
	void addLoop(const uint32_t* pointIndices, size_t numPoints);

	/// Adds the current face to the mesh, and begins a new face. The largest loop is the outer boundary. Loops inside of it are holes, their orientation is not relevant. Loops outside of it are
	/// separate parts of a plane face. The orientation of the outer boundary defines the normal vector. Returns false if the face has no valid loop.
	/// \param surface: surface of the face if it is curved. Without it, or if the loops don't fit to the surface, a curved face is approximated by triangles between the points of the boundary
	/// \param isSameSense: false if the loops are defined in relation to the opposite direction of the surface normal
	/// \param isRounded: true if the coordinates can be rounded. Then a face that is nearly plane can have separate parts too. Otherwise, all loops of a face that is not plane belong together
	bool createFace(bool isReversed = false, const SurfaceMapping* surface = nullptr, bool isSameSense = true, bool isRounded = false);

	/// Adds a complete surface without a boundary, for example a ball. Returns false if the surface has a border
	bool createCompleteFace(const SurfaceMapping& surface, bool isSameSense = true);

	/// Returns false if the boundary of the last face does not fit to its surface
	bool isOnSurface() const { return m_isOnSurface; }

	/// Removes the loops of the current face
	void clear();

private:
	struct Loop
	{
		size_t begin;
		size_t size;
	};

	void addIndex(size_t loopBegin, uint32_t index);
	void finishLoop(size_t loopBegin);
	void moveOuterLoopToFront();
	bool createFaceOnSurface(const SurfaceMapping& surface, bool isCounterClockwise, const vec3& areaVector, double planeTolerance);
	std::vector<Loop> removeSeparateLoops(const vec3& areaVector);
	void triangulate(const vec3& areaVector, bool isPlane);

	PolyInputCache3D& m_mesh;
	bool m_isOnSurface = true;
	std::vector<uint32_t> m_indices;	// points of all loops, one loop after the other
	std::vector<Loop> m_loops;

	// temporary data
	PolygonTriangulator m_triangulator;
	std::vector<uint32_t> m_sortedIndices;
	std::vector<vec3> m_points3D;
	std::vector<vec2> m_points2D;
	std::vector<int> m_loopSizes;
	std::vector<int> m_triangles;
};
