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

#include "PolyInputCache3D.h"

namespace
{
	// up to this number of points, comparing with all points is faster than a hash table
	const size_t MAX_POINTS_WITHOUT_TABLE = 12;

	// Size of the grid cells, relative to epsilon. With large cells, a point is rarely so close to the border of its cell that adjacent cells need to be searched too
	const double RELATIVE_CELL_SIZE = 1000.0;

	// coordinates of damaged files can exceed the range of the integer type
	const double MAX_CELL = 4e18;
}

PolyInputCache3D::PolyInputCache3D(double eps) : m_poly_data(std::make_shared<carve::input::PolyhedronData>()), epsilon(eps)
{
}

int64_t PolyInputCache3D::getCell(double value) const
{
	// coordinates are often exactly 0, so this should be in the middle of a cell
	const double position = std::min(MAX_CELL, std::max(-MAX_CELL, value / (RELATIVE_CELL_SIZE * epsilon) + 0.5));	// in this order, NaN is replaced too
	const int64_t cell = static_cast<int64_t>(position);
	return cell - (position < static_cast<double>(cell) ? 1 : 0);
}

size_t PolyInputCache3D::getSlot(int64_t cellX, int64_t cellY, int64_t cellZ) const
{
	uint64_t hash = static_cast<uint64_t>(cellX) * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(cellY) * 0xC2B2AE3D27D4EB4Full + static_cast<uint64_t>(cellZ) * 0x165667B19E3779F9ull;
	hash ^= hash >> 32;
	hash *= 0xD6E8FEB86659FD93ull;
	hash ^= hash >> 32;
	return static_cast<size_t>(hash) & (m_table.size() - 1);
}

void PolyInputCache3D::insertInTable(uint32_t index)
{
	const vec3& point = m_poly_data->points[index];
	size_t slot = getSlot(getCell(point.x), getCell(point.y), getCell(point.z));
	while (m_table[slot] != 0)
	{
		slot = (slot + 1) & (m_table.size() - 1);
	}
	m_table[slot] = index + 1;
}

uint32_t PolyInputCache3D::addPoint(const vec3& point)
{
	std::vector<vec3>& points = m_poly_data->points;
	const uint32_t newIndex = static_cast<uint32_t>(points.size());
	if (points.size() < MAX_POINTS_WITHOUT_TABLE)
	{
		for (uint32_t ii = 0; ii < newIndex; ++ii)
		{
			if (isEqual(points[ii], point))
			{
				return ii;
			}
		}
		points.push_back(point);
		return newIndex;
	}

	if (m_table.size() < 2 * (points.size() + 1))
	{
		m_table.assign(m_table.empty() ? 64 : 4 * m_table.size(), 0);
		while (m_table.size() < 2 * (points.size() + 1))
		{
			m_table.resize(2 * m_table.size(), 0);
		}
		for (uint32_t ii = 0; ii < newIndex; ++ii)
		{
			insertInTable(ii);
		}
	}

	const int64_t maxX = getCell(point.x + epsilon);
	const int64_t maxY = getCell(point.y + epsilon);
	const int64_t maxZ = getCell(point.z + epsilon);
	for (int64_t x = getCell(point.x - epsilon); x <= maxX; ++x)
	{
		for (int64_t y = getCell(point.y - epsilon); y <= maxY; ++y)
		{
			for (int64_t z = getCell(point.z - epsilon); z <= maxZ; ++z)
			{
				for (size_t slot = getSlot(x, y, z); m_table[slot] != 0; slot = (slot + 1) & (m_table.size() - 1))
				{
					if (isEqual(points[m_table[slot] - 1], point))
					{
						return m_table[slot] - 1;
					}
				}
			}
		}
	}
	points.push_back(point);
	insertInTable(newIndex);
	return newIndex;
}

void PolyInputCache3D::addFace(const uint32_t* indices, size_t numIndices)
{
	m_faceIndices.clear();
	for (size_t ii = 0; ii < numIndices; ++ii)
	{
		const int index = static_cast<int>(indices[ii]);
		if (m_faceIndices.empty() || m_faceIndices.back() != index)
		{
			m_faceIndices.push_back(index);
		}
	}
	while (m_faceIndices.size() > 1 && m_faceIndices.front() == m_faceIndices.back())
	{
		m_faceIndices.pop_back();
	}
	if (m_faceIndices.size() > 2)
	{
		m_poly_data->addFace(m_faceIndices.begin(), m_faceIndices.end());
	}
}

void PolyInputCache3D::addFaceCheckIndexes(uint32_t idxA, uint32_t idxB, uint32_t idxC)
{
	if (idxA != idxB && idxB != idxC && idxC != idxA)
	{
		m_poly_data->addFace(static_cast<int>(idxA), static_cast<int>(idxB), static_cast<int>(idxC));
	}
}
