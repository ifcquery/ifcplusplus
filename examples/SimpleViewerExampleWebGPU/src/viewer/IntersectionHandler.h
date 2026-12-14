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

#include <functional>
#include "SceneData.h"

//\brief Class IntersectionHandler: finds the part of the model at the mouse pointer
class IntersectionHandler
{
public:
	struct Intersection
	{
		vec3		m_point;			// point on the surface
		uint32_t	m_object = 0;		// number of the object
		vec3		m_vertex;			// next corner of the triangle with the point
	};

	/*\brief Finds the first visible surface in the direction of the ray
	  \param[in] is_visible Objects are ignored if this function returns false for their number
	  \return false if the ray does not hit a surface
	*/
	static bool intersect( const SceneData& scene, const std::function<bool( uint32_t )>& is_visible, const vec3& ray_start, const vec3& ray_direction, Intersection& result );
};
