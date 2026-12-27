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
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

class PointConverter;

namespace IFC4X3
{
	class IfcBSplineCurve;
}

//\brief Converts B-spline curves into points. Faces on B-spline surfaces are defined by their boundary curves, see FaceConverter
class IFCQUERY_EXPORT SplineConverter
{
public:
	SplineConverter( const shared_ptr<GeometrySettings>& geom_settings, const shared_ptr<PointConverter>& point_converter );

	//\brief Adds the points of the curve. There is at least one point for each knot, and more points if the curve is bent, with the same angles as in a circle
	//\param begin, end: if they are given, only the part between these two points on the curve is added
	//\param begin_parameter, end_parameter: same as begin and end, as values between the first and the last knot. They are only used if there is no point
	//\return false if the parameters are not valid, so that the complete curve is added
	bool convertBSplineCurve( const IFC4X3::IfcBSplineCurve& bspline_curve, std::vector<vec3>& points, const vec3* begin = nullptr, const vec3* end = nullptr,
		const double* begin_parameter = nullptr, const double* end_parameter = nullptr ) const;

	//\brief Returns a list that contains each knot as often as its multiplicity
	//\param max_num_knots: number of knots that are necessary for the control points. With more knots, the spline is not valid, and the result is cut off
	static std::vector<double> getKnots( const std::vector<double>& knots, const std::vector<int>& multiplicities, size_t max_num_knots );

private:
	shared_ptr<GeometrySettings> m_geom_settings;
	shared_ptr<PointConverter> m_point_converter;
};
