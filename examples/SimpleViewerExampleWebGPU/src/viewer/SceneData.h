/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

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
#include <ifcpp/geometry/BoxTree.h>

//\brief Objects with consecutive numbers: m_begin, m_begin + 1 ... m_end - 1. An object and all its child objects are always such a range
struct ObjectRange
{
	uint32_t m_begin = 0;
	uint32_t m_end = 0;
};

// The following structures have the same memory layout as in shaders.wgsl

struct SceneVertex
{
	float		m_position[3];
	int8_t		m_normal[4];		// surfaces: normal vector with the length 127, lines: x is 127 for dashed lines, points: x and y are the corner of the square that is drawn
	uint32_t	m_part;				// index in SceneData::m_parts, SceneInstance::m_part is added to it
};

//\brief Position of a mesh. Vertices of meshes that are used only once have their final position, they are drawn with an instance that does not change them
struct SceneInstance
{
	float		m_matrix[12];		// three rows with four values
	uint32_t	m_part;
	uint32_t	m_cell;				// index in SceneData::m_cells
};

//\brief Everything with the same object and the same material
struct ScenePart
{
	uint32_t	m_object;
	uint32_t	m_material;
};

struct SceneMaterial
{
	float		m_ambient[3];
	float		m_shininess;		// negative: the color is m_diffuse, without lights
	float		m_diffuse[4];		// the last value is the opacity
	float		m_specular[3];
	float		m_point_size;		// [pixels], negative: the point is in front of everything else
};

//\brief Origin for float coordinates. They are not exact enough for a large distance to the origin, for example for map coordinates
struct SceneCell
{
	vec3		m_origin;
	double		m_scale = 1.0;
};

enum class SceneItemType { CLOSED_SURFACE, OPEN_SURFACE, LINES, POINTS };

//\brief One piece of geometry of an object
struct SceneItem
{
	AxisAlignedBox	m_box;
	SceneItemType	m_type = SceneItemType::CLOSED_SURFACE;
	uint32_t		m_object = 0;
	uint32_t		m_first_index = 0;
	uint32_t		m_num_indices = 0;
	uint32_t		m_instance = 0;
};

//\brief Several items that are drawn at once
struct SceneBatch
{
	AxisAlignedBox	m_box;
	SceneItemType	m_type = SceneItemType::CLOSED_SURFACE;
	uint32_t		m_first_index = 0;
	uint32_t		m_num_indices = 0;
	uint32_t		m_first_instance = 0;
	uint32_t		m_num_instances = 1;
};

/*\brief Class SceneData: 3D scene in plain arrays. They are used to draw it, and to find the object at the mouse pointer.
  It does not depend on Qt or WebGPU
*/
struct SceneData
{
	static constexpr uint32_t	SELECTED_MATERIAL = 0;		// selected objects are drawn with this material instead of their own one

	std::vector<SceneVertex>	m_vertices;
	std::vector<uint32_t>		m_indices;					// three for each triangle, two for each line
	std::vector<SceneInstance>	m_instances;
	std::vector<ScenePart>		m_parts;
	std::vector<SceneMaterial>	m_materials;
	std::vector<SceneCell>		m_cells;
	std::vector<SceneItem>		m_items;					// all items, also the ones in m_batches and m_transparent_items
	std::vector<SceneBatch>		m_batches;					// everything except transparent surfaces
	std::vector<uint32_t>		m_transparent_items;		// index in m_items. They are sorted for each picture, so they are drawn one by one
	uint32_t					m_num_objects = 0;
};
