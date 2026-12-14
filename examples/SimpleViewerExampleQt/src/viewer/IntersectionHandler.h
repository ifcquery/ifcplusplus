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

#include <osg/Node>
#include <osg/Vec3d>

//\brief Class IntersectionHandler: finds the part of the model at the mouse pointer
class IntersectionHandler
{
public:
	struct Intersection
	{
		osg::Vec3d		m_point;		// point on the surface
		osg::NodePath	m_node_path;	// nodes from the root to the geometry
		osg::Vec3d		m_vertex;		// next corner of the triangle with the point
	};

	/*\brief Finds the first visible surface in the direction of the ray
	  \param[in] node Only this node and its child nodes are tested
	  \return false if the ray does not hit a surface
	*/
	static bool intersect( osg::Node* node, const osg::Vec3d& ray_start, const osg::Vec3d& ray_direction, Intersection& result );
};
