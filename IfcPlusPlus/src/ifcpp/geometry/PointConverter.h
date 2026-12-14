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

#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/List2D.h>
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/model/UnitConverter.h>
#include "IncludeCarveHeaders.h"

namespace IFC4X3
{
	class IfcCartesianPoint;
	class IfcDirection;
	class IfcVertex;
}

//\brief class to convert IFC point representations into carve input geometry
class IFCQUERY_EXPORT PointConverter : public StatusCallback
{
public:
	explicit PointConverter(const shared_ptr<UnitConverter>& uc) : m_unit_converter(uc) {}
	~PointConverter() override = default;

	const shared_ptr<UnitConverter>& getUnitConverter() const { return m_unit_converter; }
	void setUnitConverter(const shared_ptr<UnitConverter>& unit_converter) { m_unit_converter = unit_converter; }

	//\brief Coordinates that are not defined are 0. The return value is false if there is no coordinate at all.
	static bool convertIfcCartesianPoint(const shared_ptr<IFC4X3::IfcCartesianPoint>& ifc_point, vec3& point, double length_factor);

	//\brief The resulting vector is normalized. If there is no valid direction, it is not changed, and the return value is false.
	static bool convertIfcDirection(const shared_ptr<IFC4X3::IfcDirection>& ifc_direction, vec3& direction);

	void convertIfcCartesianPointVector(const std::vector<shared_ptr<IFC4X3::IfcCartesianPoint> >& points, std::vector<vec3>& loop) const;
	void convertIfcCartesianPointVector2D(const std::vector<std::vector<shared_ptr<IFC4X3::IfcCartesianPoint> > >& points, std::vector<vec3>& vertices) const;

	//\brief Same as convertIfcCartesianPointVector, but without points that have the same coordinates as the previous point
	void convertIfcCartesianPointVectorSkipDuplicates(const std::vector<shared_ptr<IFC4X3::IfcCartesianPoint> >& points, std::vector<vec3>& loop, double eps) const;

	//\brief Converts the coordinates of IfcCartesianPointList2D and IfcCartesianPointList3D
	void convertPointList(const List2D<double>& point_list, std::vector<vec3>& points) const;

	//\brief Returns the point of an IfcVertexPoint, or nullptr if the vertex is not defined by an IfcCartesianPoint
	static shared_ptr<IFC4X3::IfcCartesianPoint> getVertexPoint(const shared_ptr<IFC4X3::IfcVertex>& vertex);
	static bool convertIfcVertex(const shared_ptr<IFC4X3::IfcVertex>& vertex, vec3& point_result, double length_factor);

private:
	shared_ptr<UnitConverter> m_unit_converter;
};
