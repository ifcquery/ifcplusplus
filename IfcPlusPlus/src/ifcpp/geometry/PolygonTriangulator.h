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

#include <utility>
#include <vector>
#include <ifcpp/model/GlobalDefines.h>
#include "BoxTree.h"
#include "IncludeCarveHeaders.h"

/// \brief PolygonTriangulator: triangulates polygons with holes by ear clipping.
/// All points of the boundary are used, also collinear ones, and each edge of the boundary belongs to exactly one triangle. So the triangles stay connected to adjacent faces
/// that use the same points. The object can be reused for several polygons, to avoid memory allocations.
class IFCQUERY_EXPORT PolygonTriangulator
{
public:
	/// \param points: points of all loops, one loop after the other. The outer boundary comes first and is counter clockwise, holes are clockwise
	/// \param loopSizes: number of points in each loop
	/// \param triangles: three indices into points for each triangle, the triangles are counter clockwise. New triangles are appended.
	/// \param canDivideEdges: if an edge touches a point of another loop, it can be divided at this point. Otherwise, the edge belongs to a triangle without area
	void triangulate(const std::vector<vec2>& points, const std::vector<int>& loopSizes, std::vector<int>& triangles, bool canDivideEdges = true);

	/// Triangulates a loop that has no reasonable projection to a plane, for example the boundary of a cylinder. The corners with the smallest angles are cut off first
	static void triangulateCurvedLoop(const std::vector<vec3>& points, std::vector<int>& triangles);

private:
	struct Node
	{
		double x;
		double y;
		int point;		// index of the input point
		int prev;
		int next;		// -1 if the node has been removed
		bool isConnected;	// false for holes that are not connected to the outer polygon yet
		int blockedCorners = -1;	// first corner in m_blockedCorners that can't be cut off because of this node
		int touchingCorners = -1;	// the same for corners at the same position as this node
		unsigned int zOrder = 0;	// position on a z-order curve, to find the points close to a triangle
		int prevZ = -1;
		int nextZ = -1;
	};

	enum CornerState : char
	{
		NOT_CHECKED,
		NOT_CHECKED_EXACTLY,	// can't be cut off with the tolerance
		BLOCKED					// can't be cut off until something changes around it, or it has been removed
	};

	struct BlockedCorner
	{
		int node;
		int next;		// index in m_blockedCorners
	};

	void triangulateLoops(const std::vector<vec2>& points, const std::vector<int>& loopSizes, std::vector<int>& triangles);
	int addLoop(const std::vector<vec2>& points, int begin, int end, bool isConnected);
	int connectHoles(int start, std::vector<int>& holes);
	void sortNodes(int start);
	std::vector<std::pair<double, double> > findCommonPoints() const;
	int findCommonPoint(const Node& node) const;
	int findBridge(int hole) const;
	int connectNodes(int a, int b);
	const Node& getPrevPoint(int node) const;
	const Node& getNextPoint(int node) const;
	bool isInsideCorner(int node, double x, double y) const;
	bool isCloserCorner(int corner, int otherCorner, double x, double y) const;
	void indexEdges();
	void sortByZOrder();
	unsigned int computeZOrder(double x, double y) const;
	template<typename Function> void visitConnectedEdges(const AxisAlignedBox& box, Function function) const;
	static AxisAlignedBox createBox(double x1, double y1, double x2, double y2);
	static bool isSamePosition(const Node& a, const Node& b) { return a.x == b.x && a.y == b.y; }
	void cutOffEars(std::vector<int>& triangles);
	void addTriangle(int corner, std::vector<int>& triangles) const;
	int findEar(int start, bool exact);
	int findSmallestTriangle(int start) const;
	int findCorner(int start, CornerState state) const;
	int findObstacle(int corner, bool exact) const;
	bool isBlocked(const Node& node, const Node& a, const Node& b, const Node& c, bool exact) const;
	void releaseCorners(int firstCorner);
	void removeNode(int node);

	std::vector<Node> m_nodes;
	std::vector<Node> m_sortedNodes;
	std::vector<CornerState> m_cornerStates;	// for each node
	std::vector<BlockedCorner> m_blockedCorners;
	bool m_useZOrder = false;
	double m_minX = 0;
	double m_minY = 0;
	double m_scaleZOrder = 0;
	BoxTree m_tree;		// the edges that start at the first nodes
	size_t m_numIndexed = 0;	// number of edges in the tree
	AxisAlignedBox m_indexBox;
	std::vector<AxisAlignedBox> m_boxes;
};
