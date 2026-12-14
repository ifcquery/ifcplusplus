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

#include <cmath>
#include <ifcpp/IFC4X3/include/IfcCartesianPoint.h>
#include <ifcpp/IFC4X3/include/IfcDirection.h>
#include <ifcpp/IFC4X3/include/IfcVertex.h>
#include <ifcpp/IFC4X3/include/IfcVertexPoint.h>

#include "PointConverter.h"

using namespace IFC4X3;

//\brief Coordinates are NaN if they are not defined, for example z in a 2D point
static double getCoordinate(double coordinate)
{
	return std::isnan(coordinate) ? 0.0 : coordinate;
}

bool PointConverter::convertIfcCartesianPoint(const shared_ptr<IfcCartesianPoint>& ifc_point, vec3& point, double length_factor)
{
	if (!ifc_point || std::isnan(ifc_point->m_Coordinates[0]))
	{
		return false;
	}
	const double(&coordinates)[3] = ifc_point->m_Coordinates;
	point = carve::geom::VECTOR(coordinates[0] * length_factor, getCoordinate(coordinates[1]) * length_factor, getCoordinate(coordinates[2]) * length_factor);
	return true;
}

bool PointConverter::convertIfcDirection(const shared_ptr<IfcDirection>& ifc_direction, vec3& direction)
{
	if (!ifc_direction || std::isnan(ifc_direction->m_DirectionRatios[0]))
	{
		return false;
	}
	const double(&ratios)[3] = ifc_direction->m_DirectionRatios;
	const vec3 result = carve::geom::VECTOR(ratios[0], getCoordinate(ratios[1]), getCoordinate(ratios[2]));
	const double length = result.length();
	if (!(length > 0) || !std::isfinite(length))
	{
		return false;
	}
	direction = result / length;
	return true;
}

void PointConverter::convertIfcCartesianPointVector(const std::vector<shared_ptr<IfcCartesianPoint> >& points, std::vector<vec3>& loop) const
{
	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	loop.reserve(loop.size() + points.size());
	vec3 point;
	for (const shared_ptr<IfcCartesianPoint>& ifc_point : points)
	{
		if (convertIfcCartesianPoint(ifc_point, point, length_factor))
		{
			loop.push_back(point);
		}
	}
}

void PointConverter::convertIfcCartesianPointVector2D(const std::vector<std::vector<shared_ptr<IfcCartesianPoint> > >& points, std::vector<vec3>& vertices) const
{
	for (const std::vector<shared_ptr<IfcCartesianPoint> >& row : points)
	{
		convertIfcCartesianPointVector(row, vertices);
	}
}

void PointConverter::convertIfcCartesianPointVectorSkipDuplicates(const std::vector<shared_ptr<IfcCartesianPoint> >& points, std::vector<vec3>& loop, double eps) const
{
	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	const size_t num_points_before = loop.size();
	loop.reserve(loop.size() + points.size());
	vec3 point;
	for (const shared_ptr<IfcCartesianPoint>& ifc_point : points)
	{
		if (!convertIfcCartesianPoint(ifc_point, point, length_factor))
		{
			continue;
		}
		if (loop.size() > num_points_before)
		{
			const vec3& previous = loop.back();
			if (std::abs(point.x - previous.x) < eps && std::abs(point.y - previous.y) < eps && std::abs(point.z - previous.z) < eps)
			{
				continue;
			}
		}
		loop.push_back(point);
	}
}

void PointConverter::convertPointList(const List2D<double>& point_list, std::vector<vec3>& points) const
{
	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	points.reserve(points.size() + point_list.size());
	for (size_t ii = 0; ii < point_list.size(); ++ii)
	{
		// the points are referenced by their index, so add also incomplete points
		const auto coordinates = point_list[ii];
		vec3 point = carve::geom::VECTOR(0, 0, 0);
		for (unsigned int jj = 0; jj < coordinates.size() && jj < 3; ++jj)
		{
			point[jj] = coordinates[jj] * length_factor;
		}
		points.push_back(point);
	}
}

shared_ptr<IfcCartesianPoint> PointConverter::getVertexPoint(const shared_ptr<IfcVertex>& vertex)
{
	// ENTITY IfcPoint ABSTRACT SUPERTYPE OF(ONEOF(IfcCartesianPoint, IfcPointByDistanceExpression, IfcPointOnCurve, IfcPointOnSurface))
	const shared_ptr<IfcVertexPoint> vertex_point = dynamic_pointer_cast<IfcVertexPoint>(vertex);
	return vertex_point ? dynamic_pointer_cast<IfcCartesianPoint>(vertex_point->m_VertexGeometry) : shared_ptr<IfcCartesianPoint>();
}

bool PointConverter::convertIfcVertex(const shared_ptr<IfcVertex>& vertex, vec3& point_result, double length_factor)
{
	return convertIfcCartesianPoint(getVertexPoint(vertex), point_result, length_factor);
}
