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

#include <limits>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "BoxTree.h"
#include "IncludeCarveHeaders.h"

class PolygonTriangulator;

/// \brief PointMovement: computes how a point has to be moved, so that its distances to several planes change by given values. Least squares solution if that is not possible for all planes
class IFCQUERY_EXPORT PointMovement
{
public:
	void addPlane(const vec3& normal, double distance, double weight);
	vec3 compute(double maxLength) const;

private:
	double m_xx = 0, m_xy = 0, m_xz = 0, m_yy = 0, m_yz = 0, m_zz = 0;	// symmetric matrix
	vec3 m_rightSide = carve::geom::VECTOR(0, 0, 0);
};

/// \brief PolygonMesh: polygon mesh in flat arrays, the working format for boolean operations.
/// A face is a region in a plane with any number of boundary loops (holes or separate parts). It is given by the half edges of its boundary, with the region on the left side.
/// Half edges of a face are stored one after the other, but they are not sorted along the loops.
class IFCQUERY_EXPORT PolygonMesh
{
public:
	struct HalfEdge
	{
		int start;	// index of the start point
		int end;	// index of the end point
		int pair;	// half edge of the adjacent face, in opposite direction. -1 at the border of an open mesh
		int face;
	};

	struct Face
	{
		vec3 normal;	// unit length, or zero if the face has no area
		vec3 center;	// a point in the plane of the face
		int firstEdge;
		int numEdges;
		int lastChange = std::numeric_limits<int>::max();	// see markAsChanged
	};

	std::vector<vec3> m_points;
	std::vector<HalfEdge> m_edges;
	std::vector<Face> m_faces;

	void clear();

	/// Adds meshes of a mesh set, with the same connections between the faces. Faces that are not plane are triangulated.
	void addMeshes(const std::vector<carve::mesh::Mesh<3>*>& meshes, const carve::mesh::MeshSet<3>& meshset, double tolerance);

	/// Creates a mesh set. Faces with holes are triangulated. The result is null if there are no faces.
	shared_ptr<carve::mesh::MeshSet<3> > createMeshSet(double eps) const;

	/// Adds all faces of another mesh, as a separate part
	void append(const PolygonMesh& other);

	/// Adds a second face with opposite orientation at the same place for each face
	void addOppositeFaces();

	/// Reverses the orientation of all faces
	void invert();

	/// True if each edge has two faces, so a mesh without faces is also closed
	bool isClosed() const;

	/// Volume of a closed mesh, negative if the normal vectors point to the inside
	double computeVolume() const;

	void computeFaceBoxes(std::vector<AxisAlignedBox>& boxes) const;

	/// Removes edges that are shorter than the tolerance, and faces or parts of them that are thinner than the tolerance. Merges adjacent faces in the same plane, and removes points in the middle of
	/// straight edges. The connections between the remaining faces are adapted, so a closed mesh stays closed. Merged faces are in the plane of the biggest one.
	void simplify(double tolerance);

	/// Separates parts of a closed mesh that only touch each other at an edge or a point, so that the parts don't have common points
	void separateTouchingParts();

	/// Sorts the half edges by face, and removes half edges without face (index -1), faces without half edges, and unused points
	void compact();

	/// Computes normal vector and center from the half edges
	void computePlane(Face& face) const;

	/// Copies the faces, but not the half edges and points. The caller has to mark all faces as changed that get other half edges than in the source mesh
	void copyFaces(const PolygonMesh& source);

	/// When a mesh is simplified again, each step only checks faces that have been changed since its last run. Faces of a new mesh are always checked
	void markAsChanged(int face) { m_faces[face].lastChange = m_time; }

private:
	/// Steps of simplify
	enum Step { MERGE_CLOSE_POINTS, CLOSE_THIN_PARTS, MERGE_FOLDED_FACES, MERGE_COPLANAR_FACES, REMOVE_POINTS, MOVE_POINTS, NUM_STEPS };

	struct Loop
	{
		size_t begin;	// range of the half edges
		size_t end;
		bool isCounterClockwise;	// false for holes
		int outerLoop;	// the loop around a hole, otherwise -1
	};

	/// Connected part of a plane
	struct Region
	{
		std::vector<int> edges;		// half edges of the boundary, including holes
		bool isCounterClockwise;
	};

	int startStep(Step step);
	void resetSteps();
	std::vector<char> findChangedFacesAndNeighbors(int lastRun) const;
	bool findPointsOfChangedFaces(int lastRun, std::vector<char>& isPointOfChangedFace) const;
	double computeArea(const Face& face) const;
	void separateTouchingEdges();
	bool mergeCoplanarFaces(double tolerance);
	bool removeSmallEdgesAndFaces(double tolerance);
	bool mergeClosePoints(double tolerance);
	bool closeThinParts(std::vector<int>& faceEdges, std::vector<AxisAlignedBox>& boxes, const vec3& normal, double tolerance);
	bool closeThinPart(int edge1, int edge2, const vec3& normal, double tolerance, std::vector<int>& faceEdges);
	bool connectTouchingEdges(int edge1, int edge2, const vec3& normal, double tolerance, std::vector<int>& faceEdges1, std::vector<int>& faceEdges2);
	bool canDivideEdge(const HalfEdge& edge, int a, int b) const;
	int divideEdge(int edge, int point, std::vector<int>& faceEdges);
	bool mergeFoldedFaces(double tolerance);
	bool connectCrossingEdges(const Face& face1, const Face& face2, double tolerance);
	bool isValidRegion(const std::vector<int>& edges, const vec3& normal, double tolerance) const;
	void removeInnerEdges();
	bool removePointsInStraightEdges(double tolerance);
	bool movePointsToPlanes(double tolerance);
	void traceLoops(const std::vector<int>& edges, const vec3& normal, std::vector<int>& loopEdges, std::vector<int>& loopSizes) const;
	std::vector<Loop> findLoops(const std::vector<int>& edges, const vec3& normal, std::vector<int>& loopEdges) const;
	void addPolygons(const std::vector<int>& edges, const vec3& normal, PolygonTriangulator& triangulator, std::vector<int>& polygons, size_t& numPolygons) const;
	std::vector<Region> findRegions(const std::vector<int>& edges, const vec3& normal) const;
	bool separateRegions(int faceIndex);

	int m_time = 0;						// number of steps that have been started
	int m_lastRuns[NUM_STEPS] = {};		// time of the last run of each step
	double m_lastTolerance = 0;			// tolerance of these runs
};
