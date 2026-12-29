// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include <cmath>
#include <cstdint>

#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/model/BuildingModel.h>

#include "Tower.h"

using namespace IFC4X3;

// The wire mesh of the hull as a picture. It is embedded in the file, and it has the real size of the mesh.
// Viewers without textures show the style "wire mesh" instead, a smooth metal that is partly transparent.

namespace
{
	// 51 % of the area are open, and the weight is 6 kg/m2. This fits to the product in the drawings, DOKA-MONO 1601
	constexpr double WIRE = 1.7, PITCH = 6;
	constexpr double TILE = 2 * PITCH;		// after two wires the weave repeats
	constexpr int PIXELS = 64;

	// Red, green, blue and opacity of the woven wires, seen from the front
	std::vector<uint8_t> weave()
	{
		constexpr int SAMPLES = 4;
		std::vector<uint8_t> pixels;
		for (int y = 0; y < PIXELS; ++y)
		{
			for (int x = 0; x < PIXELS; ++x)
			{
				double light = 0, covered = 0;
				for (int s = 0; s < SAMPLES * SAMPLES; ++s)
				{
					const double at[2] = { (x + (s % SAMPLES + 0.5) / SAMPLES) * TILE / PIXELS, (y + (s / SAMPLES + 0.5) / SAMPLES) * TILE / PIXELS };
					double top = -1e9, brightness = 0;
					for (int k : { 0, 1 })		// vertical and horizontal wires
					{
						const int number = static_cast<int>(at[k] / PITCH);
						const double across = at[k] - (number + 0.5) * PITCH, sign = (number + k) % 2 == 0 ? 1 : -1, phase = PI * (at[1 - k] / PITCH - 0.5);
						if (std::abs(across) >= WIRE / 2) { continue; }
						const double height = sign * WIRE / 2 * std::cos(phase) + std::sqrt(WIRE * WIRE / 4 - across * across), slope = sign * WIRE / 2 * PI / PITCH * std::sin(phase);
						if (height > top)
						{
							// polished wires are bright where they look at the viewer
							top = height;
							const double facing = std::sqrt(1 - 4 * across * across / (WIRE * WIRE)) / std::hypot(1, slope);
							brightness = 0.22 + 0.74 * std::pow(facing, 3);
						}
					}
					if (top > -1e9) { light += brightness; covered += 1; }
				}
				const uint8_t grey = static_cast<uint8_t>(std::lround(255 * (covered > 0 ? light / covered : 0.22)));
				pixels.insert(pixels.end(), { grey, grey, grey, static_cast<uint8_t>(std::lround(255 * covered / (SAMPLES * SAMPLES))) });
			}
		}
		return pixels;
	}

	// PNG file without compression
	std::vector<uint8_t> png(const std::vector<uint8_t>& pixels)
	{
		std::vector<uint8_t> file = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
		auto number = [](std::vector<uint8_t>& out, uint32_t v) { for (int shift : { 24, 16, 8, 0 }) { out.push_back(static_cast<uint8_t>(v >> shift)); } };
		auto chunk = [&](const char* name, const std::vector<uint8_t>& data)
		{
			number(file, static_cast<uint32_t>(data.size()));
			const size_t begin = file.size();
			file.insert(file.end(), name, name + 4);
			file.insert(file.end(), data.begin(), data.end());
			uint32_t crc = 0xFFFFFFFF;
			for (size_t i = begin; i < file.size(); ++i)
			{
				crc ^= file[i];
				for (int bit = 0; bit < 8; ++bit) { crc = crc & 1 ? crc >> 1 ^ 0xEDB88320 : crc >> 1; }
			}
			number(file, ~crc);
		};
		std::vector<uint8_t> header, rows, data = { 0x78, 0x01, 0x01 };
		number(header, PIXELS);
		number(header, PIXELS);
		header.insert(header.end(), { 8, 6, 0, 0, 0 });		// 8 bit, RGBA
		for (int y = 0; y < PIXELS; ++y)
		{
			rows.push_back(0);
			rows.insert(rows.end(), pixels.begin() + y * PIXELS * 4, pixels.begin() + (y + 1) * PIXELS * 4);
		}
		const uint16_t size = static_cast<uint16_t>(rows.size());
		for (int v : { size & 255, size >> 8, ~size & 255, ~size >> 8 & 255 }) { data.push_back(static_cast<uint8_t>(v)); }
		data.insert(data.end(), rows.begin(), rows.end());
		uint32_t a = 1, b = 0;
		for (uint8_t v : rows) { a = (a + v) % 65521; b = (b + a) % 65521; }
		number(data, b << 16 | a);
		chunk("IHDR", header);
		chunk("IDAT", data);
		chunk("IEND", {});
		return file;
	}
}

void addMeshTexture(Tower& t, PartDef* part, const std::vector<std::vector<Vec3> >& grid)
{
	if (!t.textured.insert(part).second)
	{
		return;
	}
	if (!t.texture)
	{
		std::string code = "0";		// the number of unused bits
		for (uint8_t v : png(weave())) { code += "0123456789ABCDEF"[v >> 4]; code += "0123456789ABCDEF"[v & 15]; }
		t.texture = std::make_shared<IfcBlobTexture>();
		t.texture->m_RepeatS = std::make_shared<IfcBoolean>(true);
		t.texture->m_RepeatT = std::make_shared<IfcBoolean>(true);
		t.texture->m_Mode = std::make_shared<IfcIdentifier>("DIFFUSE");
		t.texture->m_RasterFormat = std::make_shared<IfcIdentifier>("PNG");
		t.texture->m_RasterCode = std::make_shared<IfcBinary>(code);
		t.a.add(t.texture);
	}
	// Each facet is a flat web of its own: u is horizontal, from the middle of the facet, and v runs down along the web
	const int rows = static_cast<int>(grid.size()), columns = static_cast<int>(grid.front().size());
	const auto list = std::make_shared<IfcTextureVertexList>();
	for (int j = 0; j + 1 < columns; ++j)
	{
		double length_above = 0;
		auto middle = [&](int i) { i = std::clamp(i, 0, rows - 1); return mix(grid[i][j], grid[i][j + 1], 0.5); };
		const Vec3 chord = grid[0][j + 1] - grid[0][j], u = normalized({ chord.x, chord.y, 0 });
		for (int i = 0; i < rows; ++i)
		{
			const Vec3 way = middle(i + 1) - middle(i - 1), v = normalized(way - u * dot(way, u));
			if (i > 0) { length_above += length(middle(i) - middle(i - 1)); }
			for (const Vec3& p : { grid[i][j], grid[i][j + 1] })
			{
				auto rounded = [](double value) { return std::round(value * 1000) / 1000 + 0.0; };
				list->m_TexCoordsList.push_back({ rounded(dot(p, u) / TILE), rounded((length_above + dot(p - middle(i), v)) / TILE) });
			}
		}
	}
	const auto faces = std::dynamic_pointer_cast<IfcTriangulatedFaceSet>(t.a.ifc(part)->m_RepresentationMaps[0]->m_MappedRepresentation->m_Items[0]);
	const auto map = std::make_shared<IfcIndexedTriangleTextureMap>();
	map->m_Maps.push_back(t.texture);
	map->m_MappedTo = faces;
	map->m_TexCoords = list;
	for (const auto& triangle : faces->m_CoordIndex)
	{
		// both sides of the sheet have the points of the grid, row by row
		auto column = [&](int point) { return (point - 1) % columns; };
		const int first = std::min({ column(triangle[0]), column(triangle[1]), column(triangle[2]), columns - 2 });
		auto index = [&](int point) { return 2 * (first * rows + (point - 1) / columns % rows) + column(point) - first + 1; };
		map->m_TexCoordIndex.push_back({ index(triangle[0]), index(triangle[1]), index(triangle[2]) });
	}
	t.a.add(list);
	t.a.add(map);
}

void useMeshTexture(Tower& t)
{
	const auto textures = std::make_shared<IfcSurfaceStyleWithTextures>();
	textures->m_Textures.push_back(t.texture);
	t.a.add(textures);
	for (const auto& [tag, entity] : t.a.finish()->getMapIfcEntities())
	{
		const auto style = std::dynamic_pointer_cast<IfcSurfaceStyle>(entity);
		if (style && style->m_Name && style->m_Name->m_value == "wire mesh") { style->m_Styles.push_back(textures); }
	}
}
