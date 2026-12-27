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

#include <algorithm>
#include <cmath>
#include <ifcpp/IFC4X3/Entities.h>

#include <ifcpp/model/UnitConverter.h>
#include "CurveConverter.h"
#include "GeomUtils.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "ProfileConverter.h"
#include "RecursionGuard.h"
#include "SplineConverter.h"

using namespace IFC4X3;
using carve::geom::VECTOR;
using carve::math::Matrix;

namespace
{
	constexpr double MIN_RADIUS = 1e-6;		// [m]
	constexpr double MIN_CROSSING_DISTANCE = 1e-6;		// [m]
	constexpr size_t MAX_NESTED_PROFILES = 100000;
	thread_local GeomUtils::ConversionCounter::State s_profileCounter;

	/// \param distance: positive values are on the left side
	std::vector<vec2> getOffsetPolyline2D(const std::vector<vec3>& points, double distance)
	{
		std::vector<vec2> result;
		for (const vec3& point : GeomUtils::getOffsetPolyline(points, VECTOR(0, 0, 1), distance))
		{
			result.push_back(VECTOR(point.x, point.y));
		}
		return result;
	}

	/// Checks if any of the lines cross each other. Lines that only touch each other don't count
	bool haveCrossings(const ProfileConverter::ProfileLoops& loops)
	{
		struct Line
		{
			vec2 start;		// the point with the lower x value
			vec2 end;
		};
		std::vector<Line> lines;
		for (const std::vector<vec2>& loop : loops)
		{
			for (size_t ii = 0; ii < loop.size(); ++ii)
			{
				const vec2& next = loop[ii + 1 < loop.size() ? ii + 1 : 0];
				lines.push_back(loop[ii].x < next.x ? Line{ loop[ii], next } : Line{ next, loop[ii] });
			}
		}
		std::sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.start.x < b.start.x; });

		// checks if the end points of b are on different sides of a
		const auto isDivided = [](const Line& a, const Line& b)
		{
			const vec2 direction = a.end - a.start;
			const double start = direction.x * (b.start.y - a.start.y) - direction.y * (b.start.x - a.start.x);
			const double end = direction.x * (b.end.y - a.start.y) - direction.y * (b.end.x - a.start.x);
			return start * end < 0 && std::min(std::abs(start), std::abs(end)) > MIN_CROSSING_DISTANCE * direction.length();
		};
		for (size_t ii = 0; ii < lines.size(); ++ii)
		{
			for (size_t jj = ii + 1; jj < lines.size() && lines[jj].start.x < lines[ii].end.x; ++jj)
			{
				if (isDivided(lines[ii], lines[jj]) && isDivided(lines[jj], lines[ii]))
				{
					return true;
				}
			}
		}
		return false;
	}

	/// The inner curves of a profile are always holes. The Sweeper finds out from the position of the loops what is a hole, so inner curves outside of the outer curve or inside of another inner curve
	/// would create additional parts. They don't change the shape of the profile, and are removed
	void removeIneffectiveHoles(ProfileConverter::ProfileLoops& loops)
	{
		std::vector<double> areas;
		for (const std::vector<vec2>& loop : loops)
		{
			areas.push_back(std::abs(GeomUtils::signedArea(loop)));
		}
		if (loops.empty() || *std::max_element(areas.begin(), areas.end()) > areas.front())
		{
			return;		// some files have the outer curve in the list of the inner curves
		}
		std::vector<carve::geom::aabb<2> > boxes;
		for (const std::vector<vec2>& loop : loops)
		{
			boxes.emplace_back(loop.begin(), loop.end());
		}
		std::vector<bool> isIneffective(loops.size(), false);
		for (size_t ii = 1; ii < loops.size(); ++ii)
		{
			isIneffective[ii] = !GeomUtils::isPolygonInside(loops[ii], loops[0], MIN_CROSSING_DISTANCE);
			for (size_t jj = 1; jj < loops.size() && !isIneffective[ii]; ++jj)
			{
				isIneffective[ii] = areas[jj] > areas[ii] && boxes[ii].intersects(boxes[jj], MIN_CROSSING_DISTANCE) && GeomUtils::isPolygonInside(loops[ii], loops[jj], MIN_CROSSING_DISTANCE);
			}
		}
		size_t numLoops = 0;
		for (size_t ii = 0; ii < loops.size(); ++ii)
		{
			if (!isIneffective[ii])
			{
				std::swap(loops[numLoops++], loops[ii]);
			}
		}
		loops.resize(numLoops);
	}

	/// Applies a transform in the xy plane
	void transformLoops(const Matrix& matrix, ProfileConverter::ProfileLoops& loops)
	{
		for (std::vector<vec2>& loop : loops)
		{
			for (vec2& point : loop)
			{
				point = VECTOR(matrix._11 * point.x + matrix._21 * point.y + matrix._41, matrix._12 * point.x + matrix._22 * point.y + matrix._42);
			}
		}
	}
}

ProfileConverter::ProfileConverter(const shared_ptr<CurveConverter>& curveConverter) : m_curve_converter(curveConverter)
{
}

void ProfileConverter::convertIfcProfileDef(const shared_ptr<IfcProfileDef>& profile, std::vector<ProfileLoops>& parts)
{
	// ENTITY IfcProfileDef SUPERTYPE OF(ONEOF(IfcArbitraryClosedProfileDef, IfcArbitraryOpenProfileDef, IfcCompositeProfileDef, IfcDerivedProfileDef, IfcOpenCrossProfileDef, IfcParameterizedProfileDef))
	const RecursionGuard recursionGuard("Profile contains itself");
	const GeomUtils::ConversionCounter conversionCounter(s_profileCounter, MAX_NESTED_PROFILES, "Profile has too many nested parts");
	if (const IfcCompositeProfileDef* compositeProfile = fastDynamicCast<const IfcCompositeProfileDef>(profile.get()))
	{
		for (const shared_ptr<IfcProfileDef>& part : compositeProfile->m_Profiles)
		{
			convertIfcProfileDef(part, parts);
		}
		return;
	}
	if (const IfcDerivedProfileDef* derivedProfile = fastDynamicCast<const IfcDerivedProfileDef>(profile.get()))
	{
		convertDerivedProfile(*derivedProfile, parts);
		return;
	}

	ProfileLoops loops;
	if (const shared_ptr<IfcParameterizedProfileDef> parameterized = fastDynamicPointerCast<IfcParameterizedProfileDef>(profile))
	{
		convertParameterizedProfile(parameterized, loops);
		if (parameterized->m_Position)
		{
			transformLoops(m_curve_converter->getPlacementConverter()->getMatrix(parameterized->m_Position), loops);
		}
	}
	else if (const IfcArbitraryClosedProfileDef* closedProfile = fastDynamicCast<const IfcArbitraryClosedProfileDef>(profile.get()))
	{
		convertArbitraryClosedProfile(*closedProfile, loops);
		if (loops.size() > 1)
		{
			removeIneffectiveHoles(loops);
			if (haveCrossings(loops))
			{
				messageCallback("The boundaries of the profile cross each other", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, profile.get());
			}
		}
	}
	else if (const IfcCenterLineProfileDef* centerLineProfile = fastDynamicCast<const IfcCenterLineProfileDef>(profile.get()))
	{
		convertCenterLineProfile(*centerLineProfile, loops);
	}
	else if (const IfcArbitraryOpenProfileDef* openProfile = fastDynamicCast<const IfcArbitraryOpenProfileDef>(profile.get()))
	{
		convertArbitraryOpenProfile(*openProfile, loops);
	}
	else if (profile)
	{
		messageCallback("Profile not supported", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, profile.get());
	}
	if (!loops.empty())
	{
		parts.push_back(std::move(loops));
	}
}

void ProfileConverter::convertArbitraryClosedProfile(const IfcArbitraryClosedProfileDef& profile, ProfileLoops& loops)
{
	addBoundaries(profile, *m_curve_converter, loops);
	if (fastDynamicCast<const IfcPolyline>(profile.m_OuterCurve.get()) || !haveCrossings(loops))
	{
		return;
	}

	// The inner and the outer side of a thin curved profile cross each other if the distance between an arc and its lines is bigger than the thickness. Then more points are necessary
	const shared_ptr<GeometrySettings>& settings = m_curve_converter->getGeomSettings();
	const shared_ptr<PointConverter>& pointConverter = m_curve_converter->getPointConverter();
	for (const int factor : { 4, 16 })
	{
		const shared_ptr<GeometrySettings> fineSettings = std::make_shared<GeometrySettings>(*settings);
		fineSettings->setNumVerticesPerCircleGivenRadius([settings, factor](double radius) { return factor * settings->getNumVerticesPerCircleWithRadius(radius); });
		fineSettings->setMinNumVerticesPerArc(factor * (settings->getMinNumVerticesPerArc() - 1) + 1);
		fineSettings->setNumVerticesPerControlPoint(factor * settings->getNumVerticesPerControlPoint());
		CurveConverter fineConverter(fineSettings, m_curve_converter->getPlacementConverter(), pointConverter, std::make_shared<SplineConverter>(fineSettings, pointConverter));
		ProfileLoops fineLoops;
		addBoundaries(profile, fineConverter, fineLoops);
		if (!haveCrossings(fineLoops))
		{
			loops = std::move(fineLoops);
			return;
		}
	}
}

void ProfileConverter::addBoundaries(const IfcArbitraryClosedProfileDef& profile, CurveConverter& curveConverter, ProfileLoops& loops) const
{
	const double eps = m_curve_converter->getGeomSettings()->getEpsilonMergePoints();
	const IfcArbitraryProfileDefWithVoids* profileWithVoids = fastDynamicCast<const IfcArbitraryProfileDefWithVoids>(&profile);
	for (std::vector<vec2>& loop : curveConverter.getBoundaries2D(profile.m_OuterCurve, profileWithVoids ? profileWithVoids->m_InnerCurves : std::vector<shared_ptr<IfcCurve> >()))
	{
		GeomUtils::unClosePolygon(loop, eps);
		if (!loop.empty())
		{
			loops.push_back(std::move(loop));
		}
	}
}

void ProfileConverter::convertArbitraryOpenProfile(const IfcArbitraryOpenProfileDef& profile, ProfileLoops& loops)
{
	std::vector<vec2> points = m_curve_converter->getCurvePoints2D(profile.m_Curve);
	if (!points.empty())
	{
		loops.push_back(std::move(points));
	}
}

void ProfileConverter::convertCenterLineProfile(const IfcCenterLineProfileDef& profile, ProfileLoops& loops)
{
	const double halfThickness = 0.5 * getLength(profile.m_Thickness);
	std::vector<vec3> centerLine = m_curve_converter->getCurvePoints(profile.m_Curve);
	GeomUtils::removeDuplicates(centerLine, m_curve_converter->getGeomSettings()->getEpsilonMergePoints());
	if (centerLine.size() < 2 || !(halfThickness > 0))
	{
		messageCallback("Invalid curve or thickness", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, const_cast<IfcCenterLineProfileDef*>(&profile));
		return;
	}

	const bool isClosed = centerLine.size() > 3 && (centerLine.front() - centerLine.back()).length() < 1e-3 * halfThickness;
	if (isClosed)
	{
		centerLine.back() = centerLine.front();
	}
	std::vector<vec2> rightSide = getOffsetPolyline2D(centerLine, -halfThickness);
	std::vector<vec2> leftSide = getOffsetPolyline2D(centerLine, halfThickness);
	if (isClosed)
	{
		// the profile is a ring with two boundaries
		rightSide.pop_back();
		leftSide.pop_back();
		loops.push_back(std::move(rightSide));
		loops.push_back(std::move(leftSide));
		return;
	}
	rightSide.insert(rightSide.end(), leftSide.rbegin(), leftSide.rend());
	loops.push_back(std::move(rightSide));
}

void ProfileConverter::convertDerivedProfile(const IfcDerivedProfileDef& profile, std::vector<ProfileLoops>& parts)
{
	// the operator of a mirrored profile is a derived attribute: it is mirrored at the y-axis
	const bool isMirrored = !profile.m_Operator && fastDynamicCast<const IfcMirroredProfileDef>(&profile);
	const Matrix matrix = isMirrored ? Matrix::SCALE(-1, 1, 1) : m_curve_converter->getPlacementConverter()->getMatrix(profile.m_Operator);
	const size_t numPartsBefore = parts.size();
	convertIfcProfileDef(profile.m_ParentProfile, parts);
	for (size_t ii = numPartsBefore; ii < parts.size(); ++ii)
	{
		transformLoops(matrix, parts[ii]);
	}
}

void ProfileConverter::convertParameterizedProfile(const shared_ptr<IfcParameterizedProfileDef>& profile, ProfileLoops& loops)
{
	// ENTITY IfcParameterizedProfileDef ABSTRACT SUPERTYPE OF(ONEOF(IfcAsymmetricIShapeProfileDef, IfcCShapeProfileDef, IfcCircleProfileDef, IfcEllipseProfileDef, IfcIShapeProfileDef,
	//	IfcLShapeProfileDef, IfcRectangleProfileDef, IfcTShapeProfileDef, IfcTrapeziumProfileDef, IfcUShapeProfileDef, IfcZShapeProfileDef))
	const size_t numLoopsBefore = loops.size();
	if (const IfcRectangleProfileDef* rectangle = fastDynamicCast<const IfcRectangleProfileDef>(profile.get()))
	{
		convertRectangle(*rectangle, loops);
	}
	else if (const IfcCircleProfileDef* circle = fastDynamicCast<const IfcCircleProfileDef>(profile.get()))
	{
		convertCircle(*circle, loops);
	}
	else if (const IfcIShapeProfileDef* iShape = fastDynamicCast<const IfcIShapeProfileDef>(profile.get()))
	{
		convertIShape(*iShape, loops);
	}
	else if (const IfcAsymmetricIShapeProfileDef* asymmetricIShape = fastDynamicCast<const IfcAsymmetricIShapeProfileDef>(profile.get()))
	{
		convertAsymmetricIShape(*asymmetricIShape, loops);
	}
	else if (const IfcLShapeProfileDef* lShape = fastDynamicCast<const IfcLShapeProfileDef>(profile.get()))
	{
		convertLShape(*lShape, loops);
	}
	else if (const IfcUShapeProfileDef* uShape = fastDynamicCast<const IfcUShapeProfileDef>(profile.get()))
	{
		convertUShape(*uShape, loops);
	}
	else if (const IfcCShapeProfileDef* cShape = fastDynamicCast<const IfcCShapeProfileDef>(profile.get()))
	{
		convertCShape(*cShape, loops);
	}
	else if (const IfcZShapeProfileDef* zShape = fastDynamicCast<const IfcZShapeProfileDef>(profile.get()))
	{
		convertZShape(*zShape, loops);
	}
	else if (const IfcTShapeProfileDef* tShape = fastDynamicCast<const IfcTShapeProfileDef>(profile.get()))
	{
		convertTShape(*tShape, loops);
	}
	else if (const IfcTrapeziumProfileDef* trapezium = fastDynamicCast<const IfcTrapeziumProfileDef>(profile.get()))
	{
		convertTrapezium(*trapezium, loops);
	}
	else if (const IfcEllipseProfileDef* ellipse = fastDynamicCast<const IfcEllipseProfileDef>(profile.get()))
	{
		const double radiusX = getLength(ellipse->m_SemiAxis1);
		const double radiusY = getLength(ellipse->m_SemiAxis2);
		addEllipse(radiusX, radiusY, m_curve_converter->getGeomSettings()->getNumVerticesPerCircleWithRadius(std::max(radiusX, radiusY)), loops);
	}

	if (loops.size() == numLoopsBefore)
	{
		messageCallback("Profile not supported, or its dimensions are not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, profile.get());
	}
}

void ProfileConverter::convertRectangle(const IfcRectangleProfileDef& profile, ProfileLoops& loops) const
{
	const double width = getLength(profile.m_XDim);
	const double height = getLength(profile.m_YDim);
	if (const IfcRectangleHollowProfileDef* hollowRectangle = fastDynamicCast<const IfcRectangleHollowProfileDef>(&profile))
	{
		const double thickness = getLength(hollowRectangle->m_WallThickness);
		addRectangle(width, height, getRadius(hollowRectangle->m_OuterFilletRadius), loops);
		if (thickness > 0)
		{
			addRectangle(width - 2.0 * thickness, height - 2.0 * thickness, getRadius(hollowRectangle->m_InnerFilletRadius), loops);
		}
		return;
	}
	const IfcRoundedRectangleProfileDef* roundedRectangle = fastDynamicCast<const IfcRoundedRectangleProfileDef>(&profile);
	addRectangle(width, height, roundedRectangle ? getRadius(roundedRectangle->m_RoundingRadius) : 0.0, loops);
}

void ProfileConverter::convertTrapezium(const IfcTrapeziumProfileDef& profile, ProfileLoops& loops) const
{
	const double bottomWidth = getLength(profile.m_BottomXDim);
	const double topWidth = getLength(profile.m_TopXDim);
	const double topOffset = getLength(profile.m_TopXOffset);
	const double height = getLength(profile.m_YDim);
	if (bottomWidth > 0 && topWidth > 0 && height > 0)
	{
		const double left = -0.5 * bottomWidth;
		addPolygon({ { left, -0.5 * height }, { -left, -0.5 * height }, { left + topOffset + topWidth, 0.5 * height }, { left + topOffset, 0.5 * height } }, loops);
	}
}

void ProfileConverter::convertCircle(const IfcCircleProfileDef& profile, ProfileLoops& loops) const
{
	const double radius = getLength(profile.m_Radius);
	const int numPoints = m_curve_converter->getGeomSettings()->getNumVerticesPerCircleWithRadius(radius);
	addEllipse(radius, radius, numPoints, loops);
	if (const IfcCircleHollowProfileDef* hollowCircle = fastDynamicCast<const IfcCircleHollowProfileDef>(&profile))
	{
		const double innerRadius = radius - getLength(hollowCircle->m_WallThickness);
		if (innerRadius < radius)
		{
			// with a different number of points, the polygons of a thin pipe would intersect each other
			addEllipse(innerRadius, innerRadius, numPoints, loops);
		}
	}
}

void ProfileConverter::convertIShape(const IfcIShapeProfileDef& profile, ProfileLoops& loops) const
{
	const Flange flange = { getLength(profile.m_OverallWidth), getLength(profile.m_FlangeThickness), getRadius(profile.m_FilletRadius), getRadius(profile.m_FlangeEdgeRadius), getSlope(profile.m_FlangeSlope) };
	addIShape(getLength(profile.m_OverallDepth), getLength(profile.m_WebThickness), flange, flange, loops);
}

void ProfileConverter::convertAsymmetricIShape(const IfcAsymmetricIShapeProfileDef& profile, ProfileLoops& loops) const
{
	const double bottomThickness = getLength(profile.m_BottomFlangeThickness);
	const double topThickness = getLength(profile.m_TopFlangeThickness);

	// in IFC2X3 files, the attribute at this position is the center of gravity
	const double bottomEdgeRadius = getRadius(profile.m_BottomFlangeEdgeRadius);
	const Flange bottomFlange = { getLength(profile.m_BottomFlangeWidth), bottomThickness, getRadius(profile.m_BottomFlangeFilletRadius), bottomEdgeRadius > bottomThickness ? 0.0 : bottomEdgeRadius,
		getSlope(profile.m_BottomFlangeSlope) };
	const Flange topFlange = { getLength(profile.m_TopFlangeWidth), topThickness > 0 ? topThickness : bottomThickness, getRadius(profile.m_TopFlangeFilletRadius), getRadius(profile.m_TopFlangeEdgeRadius),
		getSlope(profile.m_TopFlangeSlope) };
	addIShape(getLength(profile.m_OverallDepth), getLength(profile.m_WebThickness), bottomFlange, topFlange, loops);
}

void ProfileConverter::addIShape(double depth, double webThickness, const Flange& bottomFlange, const Flange& topFlange, ProfileLoops& loops) const
{
	if (!(depth > 0 && webThickness > 0 && bottomFlange.width > 0 && bottomFlange.thickness > 0 && topFlange.width > 0 && topFlange.thickness > 0))
	{
		return;
	}

	std::vector<Corner> corners;	// right side from bottom to top
	const auto getInnerSide = [](const Flange& flange, double x) { return flange.thickness + flange.slope * (0.25 * flange.width - x); };
	const double halfWeb = 0.5 * webThickness;
	const double bottomEdge = 0.5 * bottomFlange.width;
	const double topEdge = 0.5 * topFlange.width;
	corners.push_back({ bottomEdge, -0.5 * depth });
	corners.push_back({ bottomEdge, -0.5 * depth + getInnerSide(bottomFlange, bottomEdge), bottomFlange.edgeRadius });
	corners.push_back({ halfWeb, -0.5 * depth + getInnerSide(bottomFlange, halfWeb), bottomFlange.filletRadius });
	corners.push_back({ halfWeb, 0.5 * depth - getInnerSide(topFlange, halfWeb), topFlange.filletRadius });
	corners.push_back({ topEdge, 0.5 * depth - getInnerSide(topFlange, topEdge), topFlange.edgeRadius });
	corners.push_back({ topEdge, 0.5 * depth });
	for (size_t ii = corners.size(); ii-- > 0;)
	{
		const Corner corner = corners[ii];
		corners.push_back({ -corner.x, corner.y, corner.radius });
	}
	addPolygon(corners, loops);
}

void ProfileConverter::convertLShape(const IfcLShapeProfileDef& profile, ProfileLoops& loops)
{
	const double depth = getLength(profile.m_Depth);
	const double width = profile.m_Width ? getLength(profile.m_Width) : depth;
	const double thickness = getLength(profile.m_Thickness);
	if (!(depth > 0 && width > 0 && thickness > 0))
	{
		return;
	}

	// The thickness is measured at the ends of the legs. The inner sides meet at (innerX, innerY), measured from the outer corner
	const double slope = getSlope(profile.m_LegSlope);
	const double edgeRadius = getRadius(profile.m_EdgeRadius);
	double innerX = (thickness * (1.0 - slope) + slope * depth - slope * slope * width) / (1.0 - slope * slope);
	double innerY = (thickness * (1.0 - slope) + slope * width - slope * slope * depth) / (1.0 - slope * slope);
	if (!(innerX > 0 && innerX < width && innerY > 0 && innerY < depth))
	{
		messageCallback("LegSlope is not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, const_cast<IfcLShapeProfileDef*>(&profile));
		innerX = thickness;
		innerY = thickness;
	}
	const double left = -0.5 * width;
	const double bottom = -0.5 * depth;
	addPolygon({ { left, bottom }, { -left, bottom }, { -left, bottom + thickness, edgeRadius }, { left + innerX, bottom + innerY, getRadius(profile.m_FilletRadius) },
		{ left + thickness, -bottom, edgeRadius }, { left, -bottom } }, loops);
}

void ProfileConverter::convertUShape(const IfcUShapeProfileDef& profile, ProfileLoops& loops) const
{
	const double depth = getLength(profile.m_Depth);
	const double width = getLength(profile.m_FlangeWidth);
	const double webThickness = getLength(profile.m_WebThickness);
	const double flangeThickness = getLength(profile.m_FlangeThickness);
	if (!(depth > 0 && width > 0 && webThickness > 0 && flangeThickness > 0))
	{
		return;
	}

	// the thickness of the flanges is measured at half of the width
	const double slope = getSlope(profile.m_FlangeSlope);
	const double edgeRadius = getRadius(profile.m_EdgeRadius);
	const double filletRadius = getRadius(profile.m_FilletRadius);
	const double edgeY = 0.5 * depth - flangeThickness + slope * 0.5 * width;
	const double webX = -0.5 * width + webThickness;
	const double webY = 0.5 * depth - flangeThickness + slope * webX;
	addPolygon({ { -0.5 * width, -0.5 * depth }, { 0.5 * width, -0.5 * depth }, { 0.5 * width, -edgeY, edgeRadius }, { webX, -webY, filletRadius },
		{ webX, webY, filletRadius }, { 0.5 * width, edgeY, edgeRadius }, { 0.5 * width, 0.5 * depth }, { -0.5 * width, 0.5 * depth } }, loops);
}

void ProfileConverter::convertCShape(const IfcCShapeProfileDef& profile, ProfileLoops& loops) const
{
	const double depth = getLength(profile.m_Depth);
	const double width = getLength(profile.m_Width);
	const double girth = getLength(profile.m_Girth);
	const double thickness = getLength(profile.m_WallThickness);
	if (!(depth > 0 && width > 0 && girth > 0 && thickness > 0))
	{
		return;
	}

	const double x = 0.5 * width;
	const double y = 0.5 * depth;
	const double innerRadius = getRadius(profile.m_InternalFilletRadius);
	const double outerRadius = innerRadius > 0 ? innerRadius + thickness : 0.0;
	addPolygon({ { -x, -y, outerRadius }, { x, -y, outerRadius }, { x, -y + girth }, { x - thickness, -y + girth }, { x - thickness, -y + thickness, innerRadius }, { -x + thickness, -y + thickness, innerRadius },
		{ -x + thickness, y - thickness, innerRadius }, { x - thickness, y - thickness, innerRadius }, { x - thickness, y - girth }, { x, y - girth }, { x, y, outerRadius }, { -x, y, outerRadius } }, loops);
}

void ProfileConverter::convertZShape(const IfcZShapeProfileDef& profile, ProfileLoops& loops) const
{
	const double depth = getLength(profile.m_Depth);
	const double width = getLength(profile.m_FlangeWidth);
	const double webThickness = getLength(profile.m_WebThickness);
	const double flangeThickness = getLength(profile.m_FlangeThickness);
	if (!(depth > 0 && width > 0 && webThickness > 0 && flangeThickness > 0))
	{
		return;
	}

	const double halfWeb = 0.5 * webThickness;
	std::vector<Corner> corners = { { -halfWeb, -0.5 * depth }, { width - halfWeb, -0.5 * depth }, { width - halfWeb, -0.5 * depth + flangeThickness, getRadius(profile.m_EdgeRadius) },
		{ halfWeb, -0.5 * depth + flangeThickness, getRadius(profile.m_FilletRadius) } };
	for (size_t ii = 0; ii < 4; ++ii)
	{
		const Corner corner = corners[ii];
		corners.push_back({ -corner.x, -corner.y, corner.radius });
	}
	addPolygon(corners, loops);
}

void ProfileConverter::convertTShape(const IfcTShapeProfileDef& profile, ProfileLoops& loops) const
{
	const double depth = getLength(profile.m_Depth);
	const double width = getLength(profile.m_FlangeWidth);
	const double webThickness = getLength(profile.m_WebThickness);
	const double flangeThickness = getLength(profile.m_FlangeThickness);
	if (!(depth > 0 && width > 0 && webThickness > 0 && flangeThickness > 0))
	{
		return;
	}

	// The thickness of the flange is measured at a quarter of the width, and the thickness of the web at half of the depth
	const double flangeSlope = getSlope(profile.m_FlangeSlope);
	const double webSlope = getSlope(profile.m_WebSlope);
	const double edgeRadius = getRadius(profile.m_FlangeEdgeRadius);
	const double filletRadius = getRadius(profile.m_FilletRadius);
	const double webEdgeRadius = getRadius(profile.m_WebEdgeRadius);
	const double edgeY = 0.5 * depth - flangeThickness + flangeSlope * 0.25 * width;
	const double innerY = (0.5 * depth - flangeThickness - flangeSlope * (0.25 * width - 0.5 * webThickness)) / (1.0 - flangeSlope * webSlope);
	const double innerX = 0.5 * webThickness + webSlope * innerY;
	const double webEndX = 0.5 * webThickness - webSlope * 0.5 * depth;
	addPolygon({ { -0.5 * width, 0.5 * depth }, { -0.5 * width, edgeY, edgeRadius }, { -innerX, innerY, filletRadius }, { -webEndX, -0.5 * depth, webEdgeRadius },
		{ webEndX, -0.5 * depth, webEdgeRadius }, { innerX, innerY, filletRadius }, { 0.5 * width, edgeY, edgeRadius }, { 0.5 * width, 0.5 * depth } }, loops);
}

void ProfileConverter::addRectangle(double width, double height, double radius, ProfileLoops& loops) const
{
	if (width > 0 && height > 0)
	{
		addPolygon({ { -0.5 * width, -0.5 * height, radius }, { 0.5 * width, -0.5 * height, radius }, { 0.5 * width, 0.5 * height, radius }, { -0.5 * width, 0.5 * height, radius } }, loops);
	}
}

void ProfileConverter::addEllipse(double radiusX, double radiusY, int numPoints, ProfileLoops& loops) const
{
	if (!(radiusX > MIN_RADIUS && radiusY > MIN_RADIUS))
	{
		return;
	}
	std::vector<vec2> loop;
	for (int ii = 0; ii < numPoints; ++ii)
	{
		const double angle = 2.0 * M_PI * ii / numPoints;
		loop.push_back(VECTOR(radiusX * cos(angle), radiusY * sin(angle)));
	}
	loops.push_back(std::move(loop));
}

/// Adds a closed polygon with rounded corners
void ProfileConverter::addPolygon(const std::vector<Corner>& corners, ProfileLoops& loops) const
{
	std::vector<vec2> loop;
	if (std::none_of(corners.begin(), corners.end(), [](const Corner& corner) { return corner.radius > 0; }))
	{
		loop.reserve(corners.size());
		for (const Corner& corner : corners)
		{
			loop.push_back(VECTOR(corner.x, corner.y));
		}
		loops.push_back(std::move(loop));
		return;
	}

	std::vector<vec3> points;
	std::vector<double> radii;
	for (const Corner& corner : corners)
	{
		points.push_back(VECTOR(corner.x, corner.y, 0));
		radii.push_back(corner.radius);
	}
	for (const vec3& point : GeomUtils::roundCorners(points, radii, true, [this](double radius, double openingAngle) { return m_curve_converter->getNumArcPoints(radius, openingAngle); }))
	{
		loop.push_back(VECTOR(point.x, point.y));
	}
	loops.push_back(std::move(loop));
}

template<typename T>
double ProfileConverter::getLength(const shared_ptr<T>& measure) const
{
	return measure ? measure->m_value * m_curve_converter->getPointConverter()->getUnitConverter()->getLengthInMeterFactor() : 0.0;
}

template<typename T>
double ProfileConverter::getRadius(const shared_ptr<T>& measure) const
{
	const double radius = m_curve_converter->getGeomSettings()->isIgnoreProfileRadius() ? 0.0 : getLength(measure);
	return radius > MIN_RADIUS ? radius : 0.0;
}

double ProfileConverter::getSlope(const shared_ptr<IfcPlaneAngleMeasure>& angle) const
{
	constexpr double MAX_SLOPE_ANGLE = 0.25 * M_PI;
	return angle && angle->m_value != 0 ? std::tan(angle->m_value * m_curve_converter->getPointConverter()->getUnitConverter()->getAngleInRadiantFactor(angle->m_value, MAX_SLOPE_ANGLE)) : 0.0;
}
