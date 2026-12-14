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

#include <algorithm>
#include <limits>
#include <vector>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

/// \brief Axis aligned bounding box, given by its corners
struct AxisAlignedBox
{
	double min[3] = { (std::numeric_limits<double>::max)(), (std::numeric_limits<double>::max)(), (std::numeric_limits<double>::max)() };
	double max[3] = { -(std::numeric_limits<double>::max)(), -(std::numeric_limits<double>::max)(), -(std::numeric_limits<double>::max)() };

	void extend(const vec3& point)
	{
		for (int ii = 0; ii < 3; ++ii)
		{
			min[ii] = (std::min)(min[ii], point.v[ii]);
			max[ii] = (std::max)(max[ii], point.v[ii]);
		}
	}

	void extend(const AxisAlignedBox& other)
	{
		for (int ii = 0; ii < 3; ++ii)
		{
			min[ii] = (std::min)(min[ii], other.min[ii]);
			max[ii] = (std::max)(max[ii], other.max[ii]);
		}
	}

	void addMargin(double margin)
	{
		for (int ii = 0; ii < 3; ++ii)
		{
			min[ii] -= margin;
			max[ii] += margin;
		}
	}

	/// touching boxes overlap
	bool overlaps(const AxisAlignedBox& other) const
	{
		return min[0] <= other.max[0] && other.min[0] <= max[0] && min[1] <= other.max[1] && other.min[1] <= max[1] && min[2] <= other.max[2] && other.min[2] <= max[2];
	}

	bool contains(const AxisAlignedBox& other, double tolerance) const
	{
		for (int ii = 0; ii < 3; ++ii)
		{
			if (other.min[ii] < min[ii] - tolerance || other.max[ii] > max[ii] + tolerance)
			{
				return false;
			}
		}
		return true;
	}

	/// checks if the distance between the box and a line is less than the margin. At the corners of the box, the distance can be a little greater
	bool overlapsLine(const vec3& start, const vec3& end, double margin) const
	{
		double first = 0.0;
		double last = 1.0;
		for (int ii = 0; ii < 3; ++ii)
		{
			const double direction = end.v[ii] - start.v[ii];
			const double toMin = min[ii] - margin - start.v[ii];
			const double toMax = max[ii] + margin - start.v[ii];
			if (direction == 0)
			{
				if (toMin > 0 || toMax < 0)
				{
					return false;
				}
				continue;
			}
			first = (std::max)(first, (direction > 0 ? toMin : toMax) / direction);
			last = (std::min)(last, (direction > 0 ? toMax : toMin) / direction);
		}
		return first <= last;
	}

	bool isEmpty() const { return min[0] > max[0]; }

	int longestAxis() const
	{
		const double lengthX = max[0] - min[0];
		const double lengthY = max[1] - min[1];
		const double lengthZ = max[2] - min[2];
		return lengthX >= lengthY && lengthX >= lengthZ ? 0 : (lengthY >= lengthZ ? 1 : 2);
	}

	double diagonal() const
	{
		return isEmpty() ? 0.0 : carve::geom::VECTOR(max[0] - min[0], max[1] - min[1], max[2] - min[2]).length();
	}
};

/// \brief BoxTree: static tree of bounding boxes in two flat arrays, to find overlapping boxes
class IFCQUERY_EXPORT BoxTree
{
public:
	void build(const std::vector<AxisAlignedBox>& boxes);

	/// calls the function with the index of each box that overlaps with the given box
	template<typename Function>
	void query(const AxisAlignedBox& box, Function&& callback) const
	{
		visit([&box](const AxisAlignedBox& nodeBox) { return nodeBox.overlaps(box); }, callback);
	}

	/// calls the function with the index of each box that is close to the line
	template<typename Function>
	void queryLine(const vec3& start, const vec3& end, double margin, Function&& callback) const
	{
		visit([&](const AxisAlignedBox& nodeBox) { return nodeBox.overlapsLine(start, end, margin); }, callback);
	}

private:
	template<typename Condition, typename Function>
	void visit(Condition&& condition, Function&& callback) const
	{
		if (m_nodes.empty())
		{
			return;
		}

		int stack[64];	// the depth of the tree is log2( number of boxes ), since each node divides its boxes in two halves
		int stackSize = 0;
		stack[stackSize++] = 0;
		while (stackSize > 0)
		{
			const int nodeIndex = stack[--stackSize];
			const Node& node = m_nodes[nodeIndex];
			if (!condition(node.box))
			{
				continue;
			}
			if (node.numItems == 0)
			{
				stack[stackSize++] = node.first;
				stack[stackSize++] = nodeIndex + 1;
				continue;
			}
			for (int ii = node.first; ii < node.first + node.numItems; ++ii)
			{
				callback(m_items[ii]);
			}
		}
	}

	struct Node
	{
		AxisAlignedBox box;
		int first;		// leaf: first item, inner node: second child. The first child is the next node
		int numItems;	// 0 for inner nodes
	};

	void buildNode(const std::vector<AxisAlignedBox>& boxes, int begin, int end);

	std::vector<Node> m_nodes;
	std::vector<int> m_items;
};
