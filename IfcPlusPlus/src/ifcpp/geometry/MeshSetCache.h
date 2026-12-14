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

#include <array>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

class ItemShapeData;

/// \brief MeshSetCache: finds mesh sets with identical vertices and faces. In many models the same shape is written again for each product, then only one of the mesh sets is kept in memory.
/// The functions can be called from several threads at the same time, except clear
class IFCQUERY_EXPORT MeshSetCache
{
public:
	/// Replaces each mesh set of the item and its child items by an identical one that was passed to this function before. All these mesh sets are marked as shared, so they must not be changed after that
	void shareMeshSets(ItemShapeData& itemData);
	void clear();

private:
	shared_ptr<carve::mesh::MeshSet<3> > getSharedMeshSet(const shared_ptr<carve::mesh::MeshSet<3> >& meshset);

	struct Bucket
	{
		std::mutex mutex;
		std::unordered_multimap<uint64_t, weak_ptr<carve::mesh::MeshSet<3> > > meshsets;	// key is the hash value of the vertices
	};
	std::array<Bucket, 256> m_buckets;		// so that the threads rarely have to wait for each other
};
