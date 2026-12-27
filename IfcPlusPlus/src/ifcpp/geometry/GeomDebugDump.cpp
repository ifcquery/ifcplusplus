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

#if defined(_DEBUG) || defined(_DEBUG_RELEASE)

#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>

#include "GeomDebugDump.h"

namespace
{
	const char* DUMP_FILE_NAME = "dump_mesh_debug.txt";

	std::recursive_mutex dumpMutex;
	bool isDumpEnabled = true;
	double offsetY = 0.0;

	void appendToOutput(const std::stringstream& text)
	{
		if (isDumpEnabled)
		{
			std::ofstream file(DUMP_FILE_NAME, std::ofstream::app);
			file << text.str();
		}
	}

	void writeColor(const vec4& color, std::ostream& stream)
	{
		stream << "color{" << color.r << ", " << color.g << ", " << color.b << ", " << color.a << "}\n";
	}

	void writePoint(const vec3& point, std::ostream& stream)
	{
		stream << "{" << point.x << ", " << point.y + offsetY << ", " << point.z << "}";
	}
}

void GeomDebugDump::setDumpEnabled(bool enabled)
{
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	isDumpEnabled = enabled;
}

void GeomDebugDump::clearMeshsetDump()
{
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	std::ofstream file(DUMP_FILE_NAME, std::ofstream::trunc);
	offsetY = 0.0;
}

void GeomDebugDump::moveOffset(double deltaY)
{
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	offsetY += deltaY;
}

void GeomDebugDump::dumpPolyline(const std::vector<vec3>& points, const vec4& color, double lineThickness, bool moveDumpPosition, bool depthTestOff)
{
	if (points.empty())
	{
		return;
	}
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	std::stringstream text;
	text.precision(std::numeric_limits<double>::max_digits10);
	text << "Polyline{\nthickness: " << lineThickness << ",\n";
	writeColor(color, text);
	if (depthTestOff)
	{
		text << "depthTest: \"off\",\n";
	}
	text << "vertices{";
	for (size_t ii = 0; ii < points.size(); ++ii)
	{
		text << (ii > 0 ? ", " : "");
		writePoint(points[ii], text);
	}
	text << "}\n}\n";
	appendToOutput(text);
	if (moveDumpPosition)
	{
		moveOffset(carve::geom::aabb<3>(points.begin(), points.end()).extent.y * 3.0);
	}
}

void GeomDebugDump::dumpPolyline(const std::vector<vec2>& points, const vec4& color, double lineThickness, bool moveDumpPosition, bool depthTestOff)
{
	std::vector<vec3> points3D;
	for (const vec2& point : points)
	{
		points3D.push_back(carve::geom::VECTOR(point.x, point.y, 0.0));
	}
	dumpPolyline(points3D, color, lineThickness, moveDumpPosition, depthTestOff);
}

void GeomDebugDump::dumpVertex(const vec3& point, const vec4& color, const std::string& label)
{
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	std::stringstream text;
	text.precision(std::numeric_limits<double>::max_digits10);
	text << "Vertex{\n";
	writeColor(color, text);
	text << "coords";
	writePoint(point, text);
	text << "\nlabel{\"" << label << "\"}\n}\n";
	appendToOutput(text);
}

void GeomDebugDump::dumpCoordinateSystem(const carve::math::Matrix& matrix, double size)
{
	const vec3 center = matrix * carve::geom::VECTOR(0, 0, 0);
	dumpPolyline(std::vector<vec3>{ center, matrix * carve::geom::VECTOR(size * 0.25, 0, 0) }, vec4(0.94f, 0.3f, 0.3f, 0.6f), 2.0);
	dumpPolyline(std::vector<vec3>{ center, matrix * carve::geom::VECTOR(0, size * 0.35, 0) }, vec4(0.3f, 0.93f, 0.3f, 0.6f), 2.0);
	dumpPolyline(std::vector<vec3>{ center, matrix * carve::geom::VECTOR(0, 0, size * 0.5) }, vec4(0.3f, 0.3f, 0.94f, 0.6f), 3.0);
}

void GeomDebugDump::dumpMeshset(const carve::mesh::MeshSet<3>* meshset, const vec4& color, bool dumpOpenEdges, bool moveDumpPosition)
{
	if (!meshset || meshset->meshes.empty())
	{
		return;
	}
	std::lock_guard<std::recursive_mutex> lock(dumpMutex);
	std::stringstream text;
	text.precision(std::numeric_limits<double>::max_digits10);
	text << "Polyhedron{\n";
	writeColor(color, text);
	text << "vertices{";
	for (const carve::mesh::Vertex<3>& vertex : meshset->vertex_storage)
	{
		text << (&vertex != meshset->vertex_storage.data() ? ",\n" : "");
		writePoint(vertex.v, text);
	}
	text << "}\nfaces{";
	const char* separator = "";
	for (const carve::mesh::Mesh<3>* mesh : meshset->meshes)
	{
		for (const carve::mesh::Face<3>* face : mesh->faces)
		{
			text << separator << "{";
			separator = ",\n";
			const carve::mesh::Edge<3>* edge = face->edge;
			do
			{
				text << (edge != face->edge ? "," : "") << meshset->vertexIndex(edge->vert);
				edge = edge->next;
			}
			while (edge != face->edge);
			text << "}";
		}
	}
	text << "}\n}\n";
	appendToOutput(text);

	if (dumpOpenEdges)
	{
		const vec4 colorOpenEdges(0.6f, 0.2f, 0.2f, 1.0f);
		for (const carve::mesh::Mesh<3>* mesh : meshset->meshes)
		{
			for (const carve::mesh::Edge<3>* edge : mesh->open_edges)
			{
				const vec3 offset = edge->face->plane.N * 0.01;
				dumpPolyline(std::vector<vec3>{ edge->v1()->v, edge->v1()->v + offset, edge->v2()->v + offset, edge->v2()->v }, colorOpenEdges);
			}
		}
	}
	if (moveDumpPosition)
	{
		moveOffset(meshset->getAABB().extent.y * 2.2);
	}
}

void GeomDebugDump::dumpItemShapeInputData(const shared_ptr<ItemShapeData>& item, const vec4& color)
{
	if (item->m_transform)
	{
		const shared_ptr<ItemShapeData> copy = item->createSharedCopy();
		copy->bakeTransform(EPS_DEFAULT);
		dumpItemShapeInputData(copy, color);
		return;
	}
	for (const shared_ptr<carve::mesh::MeshSet<3> >& meshset : item->m_meshsets_open)
	{
		dumpMeshset(meshset.get(), color, false, false);
	}
	for (const shared_ptr<carve::mesh::MeshSet<3> >& meshset : item->m_meshsets)
	{
		dumpMeshset(meshset.get(), color, false, false);
	}
	for (const shared_ptr<ItemShapeData>& child : item->m_child_items)
	{
		dumpItemShapeInputData(child, color);
	}
}

void GeomDebugDump::dumpShapeInputData(const shared_ptr<ProductShapeData>& product, const vec4& color)
{
	for (const shared_ptr<ItemShapeData>& item : product->getGeometricItems())
	{
		dumpItemShapeInputData(item, color);
	}
	for (const shared_ptr<ProductShapeData>& child : product->getChildElements())
	{
		dumpShapeInputData(child, color);
	}
}

#endif
