/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include <osg/Geometry>
#include <osgUtil/IntersectionVisitor>
#include <osgUtil/LineSegmentIntersector>
#include "IntersectionHandler.h"

bool IntersectionHandler::intersect( osg::Node* node, const osg::Vec3d& ray_start, const osg::Vec3d& ray_direction, Intersection& result )
{
	// the ray ends behind the model
	const osg::BoundingSphere sphere = node->getBound();
	if( !sphere.valid() )
	{
		return false;
	}
	const double length = ( osg::Vec3d( sphere.center() ) - ray_start ).length() + sphere.radius();
	osg::ref_ptr<osgUtil::LineSegmentIntersector> intersector = new osgUtil::LineSegmentIntersector( osgUtil::Intersector::MODEL, ray_start, ray_start + ray_direction*length );
	intersector->setIntersectionLimit( osgUtil::Intersector::LIMIT_NEAREST );
	osgUtil::IntersectionVisitor visitor( intersector );
	node->accept( visitor );
	if( !intersector->containsIntersections() )
	{
		return false;
	}

	const osgUtil::LineSegmentIntersector::Intersection intersection = intersector->getFirstIntersection();
	result.m_point = intersection.getWorldIntersectPoint();
	result.m_node_path = intersection.nodePath;
	result.m_vertex = result.m_point;

	const osg::Geometry* geometry = intersection.drawable ? intersection.drawable->asGeometry() : nullptr;
	const osg::Vec3Array* vertices = geometry ? dynamic_cast<const osg::Vec3Array*>( geometry->getVertexArray() ) : nullptr;
	double min_distance = std::numeric_limits<double>::max();
	for( const unsigned int index : intersection.indexList )
	{
		if( vertices && index < vertices->size() )
		{
			const osg::Vec3d vertex = osg::Vec3d( ( *vertices )[index] )*( intersection.matrix.valid() ? *intersection.matrix : osg::Matrixd() );
			const double distance = ( vertex - result.m_point ).length();
			if( distance < min_distance )
			{
				min_distance = distance;
				result.m_vertex = vertex;
			}
		}
	}
	return true;
}
