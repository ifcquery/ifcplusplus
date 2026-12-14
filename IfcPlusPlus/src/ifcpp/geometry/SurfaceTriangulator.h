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
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"
#include "PolygonTriangulator.h"
#include "PolyInputCache3D.h"
#include "SurfaceMapping.h"

/// \brief SurfaceTriangulator: triangulates a face on a curved surface. The points of the boundary are not changed, so that the face stays connected to its neighbors.
/// If the surface is curved in two directions, points inside of the face are added.
class IFCQUERY_EXPORT SurfaceTriangulator
{
public:
	/// \param isCounterClockwise: direction of the outer loop, if it is seen from the side of the surface normal. The face is always at the left side of its boundary.
	/// That is only relevant for closed surfaces, where one loop can be the boundary of two different faces, for example of both parts of a ball
	explicit SurfaceTriangulator(const SurfaceMapping& surface, bool isCounterClockwise = true);

	/// Adds a loop of the boundary. The direction of the outer loop defines the direction of the triangles. Returns false if the points are not on the surface
	bool addLoop(const std::vector<vec3>& points, const uint32_t* indices, size_t numPoints);

	/// Creates the triangles. Without any loop, the face is the complete surface if it has no border, like a ball. Returns false if the loops are not the boundary of a part of the surface
	bool triangulate(PolygonTriangulator& polygonTriangulator);

	/// The points that don't belong to the boundary
	const std::vector<vec3>& getNewPoints() const { return m_newPoints; }

	/// Adds the triangles to the mesh that contains the points of the boundary
	void addTriangles(PolyInputCache3D& mesh) const;

private:
	struct Vertex
	{
		vec2 parameters;
		int index;			// of the point in the mesh, or -1 - index of a new point
	};

	struct Loop
	{
		std::vector<Vertex> vertices;	// only one for a pole
		int winding[2] = { 0, 0 };		// number of turns around a closed surface

		bool isRing() const { return winding[0] != 0 || winding[1] != 0; }
		bool isPole() const { return vertices.size() == 1; }
		void move(int axis, double distance);
		void reverse();
		double getArea() const;				// greater than 0 if the loop is counter clockwise
		void getBounds(vec2& minimum, vec2& maximum) const;
		size_t getLowestVertex(int axis) const;
		size_t getNext(size_t vertex) const { return vertex + 1 < vertices.size() ? vertex + 1 : 0; }
		size_t getPrevious(size_t vertex) const { return vertex > 0 ? vertex - 1 : vertices.size() - 1; }
	};

	// boundary of the face
	static int getPoleAxis(const Vertex& vertex);
	void connectAtPoles(Loop& loop, const std::vector<size_t>& poles, int axis) const;
	bool createOuterLoop();
	int getClosedAxis() const;
	bool createCompleteBoundary(int axis);
	bool arrangeRings(size_t numRings);
	Vertex createVertex(const vec2& parameters);
	Loop createPole(int axis, double position, int winding);
	Loop createRing(int axis, double position, int winding);
	bool findGap(int axis, double& position) const;
	bool connectRings(int axis);
	bool findStraightSeam(int axis, size_t& upperVertex, size_t& lowerVertex);
	bool findVisibleVertex(int axis, const vec2& point, const std::vector<char>& isUsed, size_t& loopIndex, size_t& vertexIndex);
	bool moveIntoOuterLoop(Loop& hole) const;
	bool isInsideOuterLoop(const vec2& point) const;

	// points inside of the face
	void initLines(const vec2& minimum, const vec2& maximum);
	double getNumSteps(int axis, double begin, double end) const;
	double getOppositePointDistance(int axis, double begin, double end) const;
	std::vector<double> getLines(int axis) const;
	bool addInnerPoints();
	void flipEdges(int curvedAxis);
	bool isAreaComplete(double area) const;

	const SurfaceMapping& m_surface;
	const bool m_isCounterClockwise;
	std::vector<Loop> m_loops;				// the outer boundary is the first one, all others are holes
	std::vector<vec3> m_newPoints;
	double m_distances[2] = { 0, 0 };		// between the surface and a straight line from the begin to the end of the face
	double m_stepDistances[2] = { 0, 0 };	// the same between adjacent lines with inner points
	double m_minNumSteps[2] = { 0, 0 };		// smallest allowed distance between adjacent lines
	bool m_hasLines[2] = { false, false };	// false if such lines are not necessary

	// the result
	double m_mirror = 1.0;					// -1 if the outer loop is clockwise, then the first parameter is mirrored
	std::vector<vec3> m_points;				// the parameters are x and y
	std::vector<int> m_pointIndices;		// same as in Vertex
	std::vector<int> m_triangles;			// three indices into m_points for each triangle
};
