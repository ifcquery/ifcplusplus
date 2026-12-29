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
#include "BoxTree.h"
#include "GeometryInputData.h"
#include "IncludeCarveHeaders.h"

/// Triangles with normals for rendering. A vertex at a sharp edge is stored several times, once for each normal
struct RenderMesh
{
	vec3 origin;						// all points are relative to this point, see MeshOps::getRenderOrigin
	std::vector<float> points;			// x, y and z of each vertex
	std::vector<float> normals;			// x, y and z for each vertex, with the length 1
	std::vector<uint32_t> triangles;	// three vertices of each triangle
	std::vector<uint32_t> edges;		// two vertices of each sharp edge, and of each edge at the boundary of an open mesh
};

/// \brief MeshOps: measures and triangulates mesh sets
class IFCQUERY_EXPORT MeshOps
{
public:
	static double computeFaceArea(const carve::mesh::Face<3>* face);
	static double computeMeshSetSurface(const shared_ptr<carve::mesh::MeshSet<3> >& meshset);

	/// Surface area of all mesh sets, including child items
	static double computeShapeSurfaceArea(const shared_ptr<ItemShapeData>& item_data);

	/// Surface area of all mesh sets, including child products
	static double computeShapeSurfaceArea(const shared_ptr<ProductShapeData>& product_data);

	/// Volume of all closed meshes, without the voids inside of them
	static double computeMeshsetVolume(const carve::mesh::MeshSet<3>* meshset);

	/// Returns 1 if the face is above the point and its normal vector points upwards, -1 if it points downwards, and 0 if the face is not above the point.
	/// The sum of all faces of a closed mesh is 1 if the point is inside (-1 if the normal vectors point to the inside), and 0 if it is outside
	static int countCrossings(const carve::mesh::Face<3>& face, const vec3& point);

	/// Triangulates all faces, for rendering or export. All points of a face are used, so there are no gaps between adjacent faces.
	/// \param triangles: three indices into meshset.vertex_storage for each triangle
	static void triangulateMeshSet(const carve::mesh::MeshSet<3>& meshset, std::vector<uint32_t>& triangles);

	/// Creates the triangles and normals for rendering
	/// \param maxSmoothAngle: the surface looks smooth if the angle between the normals of two adjacent faces is smaller [rad]
	static void createRenderMesh(const carve::mesh::MeshSet<3>& meshset, RenderMesh& renderMesh, double maxSmoothAngle);

	/// Texture coordinates u and v for each corner of the triangles that createRenderMesh creates
	/// \param corners: StyleData::m_texture_corners
	/// \return empty if the mesh set is not the original one any more, for example because of openings
	static std::vector<float> getTextureCoordinates(const carve::mesh::MeshSet<3>& meshset, const std::vector<TextureCorner>& corners);

	/// Splits the vertices that have several texture coordinates
	/// \param textureCoordinates: before: the result of getTextureCoordinates, afterwards: u and v for each vertex
	static void splitVertices(RenderMesh& renderMesh, std::vector<float>& textureCoordinates);

	/// Float values are not exact enough for coordinates far away from the origin, for example map coordinates.
	/// \return (0, 0, 0) if the box is near the origin, otherwise its center. It needs to be subtracted from all points before they are converted to float values
	static vec3 getRenderOrigin(const AxisAlignedBox& box);
};
