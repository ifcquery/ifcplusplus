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

/// \brief PolyInputCache3D: collects the faces of a mesh. Points with a distance lower than epsilon are merged, so that faces with common points are connected
class IFCQUERY_EXPORT PolyInputCache3D
{
public:
	shared_ptr<carve::input::PolyhedronData> m_poly_data;
	double epsilon;

	PolyInputCache3D(double eps = 1e-6);

	/// Adds a point to the cache. Returns the index of the existing or newly inserted point.
	uint32_t addPoint(const vec3& point);

	/// Adds a face. Points that are the same as the previous point are removed, and the face is skipped if it has less than 3 different points
	void addFace(const uint32_t* indices, size_t numIndices);

	/// Adds a triangle, if its corners are different points
	void addFaceCheckIndexes(uint32_t idxA, uint32_t idxB, uint32_t idxC);

private:
	bool isEqual(const vec3& a, const vec3& b) const { return std::abs(a.x - b.x) < epsilon && std::abs(a.y - b.y) < epsilon && std::abs(a.z - b.z) < epsilon; }
	int64_t getCell(double value) const;
	size_t getSlot(int64_t cellX, int64_t cellY, int64_t cellZ) const;
	void insertInTable(uint32_t index);

	std::vector<uint32_t> m_table;	// hash table with the points in the cells of a grid: point index + 1, or 0 if the slot is empty. Only used if there are many points
	std::vector<int> m_faceIndices;
};
