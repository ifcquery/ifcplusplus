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

#if defined(_DEBUG) || defined(_DEBUG_RELEASE)

#include <string>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "GeometryInputData.h"
#include "IncludeCarveHeaders.h"

/// Writes geometry as text to the file dump_mesh_debug.txt in the current directory. Only available in debug builds
namespace GeomDebugDump
{
	IFCQUERY_EXPORT void setDumpEnabled(bool enabled);

	/// Removes all objects from the file
	IFCQUERY_EXPORT void clearMeshsetDump();

	/// Moves the next objects in y-direction, so that they don't overlap with the previous ones
	IFCQUERY_EXPORT void moveOffset(double deltaY);

	IFCQUERY_EXPORT void dumpPolyline(const std::vector<vec3>& points, const vec4& color, double lineThickness = 1.0, bool moveDumpPosition = false, bool depthTestOff = false);
	IFCQUERY_EXPORT void dumpPolyline(const std::vector<vec2>& points, const vec4& color, double lineThickness = 1.0, bool moveDumpPosition = false, bool depthTestOff = false);
	IFCQUERY_EXPORT void dumpVertex(const vec3& point, const vec4& color, const std::string& label);
	IFCQUERY_EXPORT void dumpCoordinateSystem(const carve::math::Matrix& matrix, double size);
	IFCQUERY_EXPORT void dumpMeshset(const carve::mesh::MeshSet<3>* meshset, const vec4& color, bool dumpOpenEdges, bool moveDumpPosition);
	IFCQUERY_EXPORT void dumpItemShapeInputData(const shared_ptr<ItemShapeData>& item, const vec4& color);
	IFCQUERY_EXPORT void dumpShapeInputData(const shared_ptr<ProductShapeData>& product, const vec4& color);
}

#endif
