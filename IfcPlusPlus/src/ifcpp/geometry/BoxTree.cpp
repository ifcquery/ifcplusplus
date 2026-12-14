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
#include <numeric>

#include "BoxTree.h"

void BoxTree::build(const std::vector<AxisAlignedBox>& boxes)
{
	m_nodes.clear();
	m_items.resize(boxes.size());
	std::iota(m_items.begin(), m_items.end(), 0);
	if (boxes.size() > 0)
	{
		m_nodes.reserve(boxes.size());
		buildNode(boxes, 0, int(boxes.size()));
	}
}

void BoxTree::buildNode(const std::vector<AxisAlignedBox>& boxes, int begin, int end)
{
	const int maxItemsPerLeaf = 4;
	const size_t nodeIndex = m_nodes.size();
	m_nodes.emplace_back();

	AxisAlignedBox box;
	AxisAlignedBox centers;
	for (int ii = begin; ii < end; ++ii)
	{
		const AxisAlignedBox& item = boxes[m_items[ii]];
		box.extend(item);
		centers.extend(carve::geom::VECTOR(item.min[0] + item.max[0], item.min[1] + item.max[1], item.min[2] + item.max[2]));
	}
	m_nodes[nodeIndex].box = box;

	if (end - begin <= maxItemsPerLeaf)
	{
		m_nodes[nodeIndex].first = begin;
		m_nodes[nodeIndex].numItems = end - begin;
		return;
	}

	const int axis = centers.longestAxis();
	const int middle = begin + (end - begin) / 2;
	std::nth_element(m_items.begin() + begin, m_items.begin() + middle, m_items.begin() + end, [&boxes, axis](int a, int b)
	{
		const double centerA = boxes[a].min[axis] + boxes[a].max[axis];
		const double centerB = boxes[b].min[axis] + boxes[b].max[axis];
		return centerA != centerB ? centerA < centerB : a < b;
	});

	buildNode(boxes, begin, middle);
	m_nodes[nodeIndex].first = int(m_nodes.size());
	m_nodes[nodeIndex].numItems = 0;
	buildNode(boxes, middle, end);
}
