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
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include "IncludeCarveHeaders.h"

class CurveConverter;

namespace IFC4X3
{
	class IfcArbitraryClosedProfileDef;
	class IfcArbitraryOpenProfileDef;
	class IfcAsymmetricIShapeProfileDef;
	class IfcCShapeProfileDef;
	class IfcCenterLineProfileDef;
	class IfcCircleProfileDef;
	class IfcDerivedProfileDef;
	class IfcEllipseProfileDef;
	class IfcIShapeProfileDef;
	class IfcLShapeProfileDef;
	class IfcParameterizedProfileDef;
	class IfcPlaneAngleMeasure;
	class IfcProfileDef;
	class IfcRectangleProfileDef;
	class IfcTShapeProfileDef;
	class IfcTrapeziumProfileDef;
	class IfcUShapeProfileDef;
	class IfcZShapeProfileDef;
}

/// \brief ProfileConverter: converts profiles into polygons
class IFCQUERY_EXPORT ProfileConverter : public StatusCallback
{
public:
	using ProfileLoops = std::vector<std::vector<vec2> >;

	explicit ProfileConverter(const shared_ptr<CurveConverter>& curveConverter);

	/// Adds the boundaries of a profile. Their direction and order are arbitrary, and the first point of a closed boundary is not repeated at the end
	/// \param parts: a composite profile has several parts with their own boundaries, for example steel and concrete. All other profiles have one part
	void convertIfcProfileDef(const shared_ptr<IFC4X3::IfcProfileDef>& profile, std::vector<ProfileLoops>& parts);

private:
	/// Corner of a polygon, with the radius of its rounding
	struct Corner
	{
		double x;
		double y;
		double radius = 0;
	};

	/// Flange of an I-shaped profile. The thickness is measured at a quarter of the width
	struct Flange
	{
		double width;
		double thickness;
		double filletRadius;	// rounding between flange and web
		double edgeRadius;
		double slope;			// tangent of the angle of the inner side
	};

	void convertArbitraryClosedProfile(const IFC4X3::IfcArbitraryClosedProfileDef& profile, ProfileLoops& loops);
	void addBoundaries(const IFC4X3::IfcArbitraryClosedProfileDef& profile, CurveConverter& curveConverter, ProfileLoops& loops) const;
	void convertArbitraryOpenProfile(const IFC4X3::IfcArbitraryOpenProfileDef& profile, ProfileLoops& loops);
	void convertCenterLineProfile(const IFC4X3::IfcCenterLineProfileDef& profile, ProfileLoops& loops);
	void convertDerivedProfile(const IFC4X3::IfcDerivedProfileDef& profile, std::vector<ProfileLoops>& parts);

	void convertParameterizedProfile(const shared_ptr<IFC4X3::IfcParameterizedProfileDef>& profile, ProfileLoops& loops);
	void convertRectangle(const IFC4X3::IfcRectangleProfileDef& profile, ProfileLoops& loops) const;
	void convertTrapezium(const IFC4X3::IfcTrapeziumProfileDef& profile, ProfileLoops& loops) const;
	void convertCircle(const IFC4X3::IfcCircleProfileDef& profile, ProfileLoops& loops) const;
	void convertIShape(const IFC4X3::IfcIShapeProfileDef& profile, ProfileLoops& loops) const;
	void convertAsymmetricIShape(const IFC4X3::IfcAsymmetricIShapeProfileDef& profile, ProfileLoops& loops) const;
	void convertLShape(const IFC4X3::IfcLShapeProfileDef& profile, ProfileLoops& loops);
	void convertUShape(const IFC4X3::IfcUShapeProfileDef& profile, ProfileLoops& loops) const;
	void convertCShape(const IFC4X3::IfcCShapeProfileDef& profile, ProfileLoops& loops) const;
	void convertZShape(const IFC4X3::IfcZShapeProfileDef& profile, ProfileLoops& loops) const;
	void convertTShape(const IFC4X3::IfcTShapeProfileDef& profile, ProfileLoops& loops) const;

	void addIShape(double depth, double webThickness, const Flange& bottomFlange, const Flange& topFlange, ProfileLoops& loops) const;
	void addRectangle(double width, double height, double radius, ProfileLoops& loops) const;
	void addEllipse(double radiusX, double radiusY, int numPoints, ProfileLoops& loops) const;
	void addPolygon(const std::vector<Corner>& corners, ProfileLoops& loops) const;

	/// Length in meter, or 0 if it is not given
	template<typename T> double getLength(const shared_ptr<T>& measure) const;

	/// Radius in meter, or 0 if it is not given or if roundings are ignored
	template<typename T> double getRadius(const shared_ptr<T>& measure) const;

	/// Tangent of the angle, or 0 if it is not given
	double getSlope(const shared_ptr<IFC4X3::IfcPlaneAngleMeasure>& angle) const;

	shared_ptr<CurveConverter> m_curve_converter;
};
