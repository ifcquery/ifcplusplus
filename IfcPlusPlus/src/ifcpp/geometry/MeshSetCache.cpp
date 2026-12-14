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

#include "MeshSetCache.h"
#include "GeometryInputData.h"

#include <algorithm>
#include <cstring>
#include <ifcpp/model/ParallelLoop.h>

namespace
{
	using MeshSet3 = carve::mesh::MeshSet<3>;

	/// Hash value of the numbers of vertices and faces, and of the coordinates
	uint64_t computeHash(const MeshSet3& meshset)
	{
		constexpr size_t MAX_VERTICES = 256;		// a mesh set can be used by thousands of products, so not all vertices of big mesh sets are used
		uint64_t hash = meshset.vertex_storage.size();
		const auto addValue = [&hash](uint64_t value)
		{
			hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
			hash ^= hash >> 32;
		};
		addValue(meshset.faceIndexEnd());
		addValue(meshset.edgeIndexEnd());

		const size_t step = (meshset.vertex_storage.size() + MAX_VERTICES - 1) / MAX_VERTICES;
		for (size_t ii = 0; ii < meshset.vertex_storage.size(); ii += step)
		{
			uint64_t coordinates[3];
			static_assert(sizeof(coordinates) == sizeof(meshset.vertex_storage[ii].v.v), "wrong number of coordinates");
			std::memcpy(coordinates, meshset.vertex_storage[ii].v.v, sizeof(coordinates));
			for (uint64_t coordinate : coordinates)
			{
				addValue(coordinate);
			}
		}
		return hash;
	}
}

shared_ptr<MeshSet3> MeshSetCache::getSharedMeshSet(const shared_ptr<MeshSet3>& meshset)
{
	if (meshset->is_shared)
	{
		return meshset;
	}
	const uint64_t hash = computeHash(*meshset);
	Bucket& bucket = m_buckets[hash % m_buckets.size()];
	const std::lock_guard<std::mutex> lock(bucket.mutex);
	const auto range = bucket.meshsets.equal_range(hash);
	for (auto it = range.first; it != range.second; ++it)
	{
		const shared_ptr<MeshSet3> other = it->second.lock();
		if (other && other->isIdentical(*meshset))
		{
			return other;
		}
	}
	meshset->is_shared = true;
	bucket.meshsets.emplace(hash, meshset);
	return meshset;
}

void MeshSetCache::shareMeshSets(ItemShapeData& itemData)
{
	for (std::vector<shared_ptr<MeshSet3> >* meshsets : { &itemData.m_meshsets, &itemData.m_meshsets_open })
	{
		for (shared_ptr<MeshSet3>& meshset : *meshsets)
		{
			meshset = getSharedMeshSet(meshset);
		}
	}
	parallelFor(itemData.m_child_items.size(), 64, [&](size_t ii) { shareMeshSets(*itemData.m_child_items[ii]); });
}

void MeshSetCache::clear()
{
	parallelFor(m_buckets.size(), 4, [&](size_t ii) { m_buckets[ii].meshsets.clear(); });
}
