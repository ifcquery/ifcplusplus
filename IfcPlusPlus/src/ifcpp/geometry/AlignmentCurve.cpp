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
#include <ifcpp/IFC4X3/include/IfcAxis2Placement2D.h>
#include <ifcpp/IFC4X3/include/IfcAxis2Placement3D.h>
#include <ifcpp/IFC4X3/include/IfcCartesianPoint.h>
#include <ifcpp/IFC4X3/include/IfcCircle.h>
#include <ifcpp/IFC4X3/include/IfcClothoid.h>
#include <ifcpp/IFC4X3/include/IfcCompositeCurve.h>
#include <ifcpp/IFC4X3/include/IfcCosineSpiral.h>
#include <ifcpp/IFC4X3/include/IfcCurveSegment.h>
#include <ifcpp/IFC4X3/include/IfcDirection.h>
#include <ifcpp/IFC4X3/include/IfcGradientCurve.h>
#include <ifcpp/IFC4X3/include/IfcLengthMeasure.h>
#include <ifcpp/IFC4X3/include/IfcLine.h>
#include <ifcpp/IFC4X3/include/IfcParameterValue.h>
#include <ifcpp/IFC4X3/include/IfcPolynomialCurve.h>
#include <ifcpp/IFC4X3/include/IfcPositiveLengthMeasure.h>
#include <ifcpp/IFC4X3/include/IfcSecondOrderPolynomialSpiral.h>
#include <ifcpp/IFC4X3/include/IfcSegmentedReferenceCurve.h>
#include <ifcpp/IFC4X3/include/IfcSeventhOrderPolynomialSpiral.h>
#include <ifcpp/IFC4X3/include/IfcSineSpiral.h>
#include <ifcpp/IFC4X3/include/IfcThirdOrderPolynomialSpiral.h>
#include <ifcpp/IFC4X3/include/IfcVector.h>

#include <ifcpp/model/BuildingException.h>
#include <ifcpp/model/UnitConverter.h>
#include "AlignmentCurve.h"
#include "CurveConverter.h"
#include "GeomUtils.h"
#include "PointConverter.h"

using namespace IFC4X3;
using carve::geom::VECTOR;

namespace
{
	constexpr double MIN_SEGMENT_LENGTH = 1e-7;
	constexpr double MIN_POINT_SPACING = 1e-3;		// positions with a lower distance are merged
	constexpr double MAX_CHORD_DISTANCE = 0.01;		// distance between the curve and its approximation by straight lines, in meter
	constexpr double MAX_ANGLE_PER_PART = 0.5;		// for the numerical integration
	constexpr double MAX_ANGLE = 2.0 * M_PI;		// for the product of length and highest curvature of a segment, see isValidCurve
	constexpr double MAX_NUM_TURNS = 100;
	constexpr double MIN_COS_BEND = -0.9;			// at sharper bends, the sections are not stretched
	constexpr int NUM_PARTS_CANT_TRANSITION = 8;
	constexpr int MAX_PARTS_PER_SEGMENT = 10000;

	vec2 rotate(const vec2& vector, double cosAngle, double sinAngle)
	{
		return VECTOR(vector.x * cosAngle - vector.y * sinAngle, vector.x * sinAngle + vector.y * cosAngle);
	}

	/// \param order: 0 for the value, 1 for the first derivative, 2 for the second derivative
	double evaluatePolynomial(const std::vector<double>& coefficients, double x, int order = 0)
	{
		double result = 0;
		for (size_t ii = coefficients.size(); ii > static_cast<size_t>(order); --ii)
		{
			const double exponent = static_cast<double>(ii - 1);
			const double factor = order == 0 ? 1.0 : (order == 1 ? exponent : exponent * (exponent - 1.0));
			result = result * x + coefficients[ii - 1] * factor;
		}
		return result;
	}

	/// The coefficients are defined for a parameter and a result in the length unit of the file
	std::vector<double> getPolynomial(const std::vector<double>& coefficients, double lengthFactor)
	{
		std::vector<double> result(coefficients);
		for (size_t ii = 0; ii < result.size(); ++ii)
		{
			result[ii] *= std::pow(lengthFactor, 1.0 - static_cast<double>(ii));
		}
		return result;
	}

	/// Gauss-Legendre quadrature with 8 points in each part
	template<typename T, typename Func>
	T integrate(T result, double begin, double end, int numParts, Func&& func)
	{
		constexpr double POSITIONS[4] = { 0.18343464249564980, 0.52553240991632899, 0.79666647741362674, 0.96028985649753623 };
		constexpr double WEIGHTS[4] = { 0.36268378337836198, 0.31370664587788729, 0.22238103445337447, 0.10122853629037626 };
		const double halfPart = (end - begin) / numParts * 0.5;
		for (int ii = 0; ii < numParts; ++ii)
		{
			const double center = begin + (2 * ii + 1) * halfPart;
			for (int jj = 0; jj < 4; ++jj)
			{
				result += (func(center - POSITIONS[jj] * halfPart) + func(center + POSITIONS[jj] * halfPart)) * (WEIGHTS[jj] * halfPart);
			}
		}
		return result;
	}

	/// Returns the last segment that begins before the given distance
	template<typename T>
	const T& findSegment(const std::vector<T>& segments, double distance)
	{
		auto it = std::upper_bound(segments.begin(), segments.end(), distance + MIN_SEGMENT_LENGTH, [](double value, const T& segment) { return value < segment.m_beginDistance; });
		return it == segments.begin() ? segments.front() : *(it - 1);
	}

	double clamp(double value, double min, double max)
	{
		return std::max(min, std::min(value, max));
	}

	/// Rotation of a cross section around the direction of the curve. If the left side is higher, the angle is positive
	double getTilt(const shared_ptr<IfcPlacement>& placement)
	{
		const shared_ptr<IfcAxis2Placement3D> placement3D = dynamic_pointer_cast<IfcAxis2Placement3D>(placement);
		vec3 axis = VECTOR(0, 0, 1);
		if (placement3D)
		{
			PointConverter::convertIfcDirection(placement3D->m_Axis, axis);
		}
		return std::atan2(-axis.y, axis.z);
	}

	vec3 getLocation(const shared_ptr<IfcPlacement>& placement, double lengthFactor)
	{
		vec3 location = VECTOR(0, 0, 0);
		if (!placement || !PointConverter::convertIfcCartesianPoint(dynamic_pointer_cast<IfcCartesianPoint>(placement->m_Location), location, lengthFactor))
		{
			throw BuildingException("Alignment: segment without valid placement", __FUNC__);
		}
		return location;
	}

	vec3 getRefDirection(const shared_ptr<IfcPlacement>& placement)
	{
		vec3 direction = VECTOR(1, 0, 0);
		if (const shared_ptr<IfcAxis2Placement2D> placement2D = dynamic_pointer_cast<IfcAxis2Placement2D>(placement))
		{
			PointConverter::convertIfcDirection(placement2D->m_RefDirection, direction);
		}
		else if (const shared_ptr<IfcAxis2Placement3D> placement3D = dynamic_pointer_cast<IfcAxis2Placement3D>(placement))
		{
			PointConverter::convertIfcDirection(placement3D->m_RefDirection, direction);
		}
		return direction;
	}

	/// Placement at the end of a segment: the begin of the next one, or the end point of the curve, which is optional
	shared_ptr<IfcPlacement> getEndPlacement(const std::vector<shared_ptr<IfcSegment> >& segments, size_t index, const shared_ptr<IfcPlacement>& endPoint)
	{
		return index + 1 < segments.size() ? dynamic_pointer_cast<IfcCurveSegment>(segments[index + 1])->m_Placement : endPoint;
	}

	double getParameter(const shared_ptr<IfcCurveMeasureSelect>& measure)
	{
		const IfcParameterValue* parameter = dynamic_cast<const IfcParameterValue*>(measure.get());
		return parameter ? parameter->m_value : 0.0;
	}

	/// Length along the parent curve. A parameter value is an angle in case of a circle, and a multiple of the vector in case of a line. In case of a polynomial, it is not the length
	double getLengthOnCurve(const shared_ptr<IfcCurveMeasureSelect>& measure, const IfcCurve& parentCurve, double lengthFactor, double angleFactor)
	{
		if (const shared_ptr<IfcLengthMeasure> length = dynamic_pointer_cast<IfcLengthMeasure>(measure))
		{
			return length->m_value * lengthFactor;
		}
		const shared_ptr<IfcParameterValue> parameter = dynamic_pointer_cast<IfcParameterValue>(measure);
		if (!parameter)
		{
			return 0;
		}
		if (const IfcCircle* circle = dynamic_cast<const IfcCircle*>(&parentCurve))
		{
			return circle->m_Radius ? parameter->m_value * angleFactor * circle->m_Radius->m_value * lengthFactor : 0.0;
		}
		const IfcLine* line = dynamic_cast<const IfcLine*>(&parentCurve);
		if (line && line->m_Dir && line->m_Dir->m_Magnitude)
		{
			return parameter->m_value * line->m_Dir->m_Magnitude->m_value * lengthFactor;
		}
		return parameter->m_value * lengthFactor;
	}
}

/// \brief getPolynomialSpeed: derivative of the length
double AlignmentCurve::PlaneCurve::getPolynomialSpeed(double parameter) const
{
	const double x = evaluatePolynomial(m_polynomialX, parameter, 1);
	const double y = evaluatePolynomial(m_polynomialY, parameter, 1);
	return std::sqrt(x * x + y * y);
}

/// \brief getPolynomialLength: length along the curve, beginning at the parameter 0
double AlignmentCurve::PlaneCurve::getPolynomialLength(double parameter) const
{
	constexpr int NUM_PARTS = 4;
	return m_isParameterLength ? parameter : integrate(0.0, 0.0, parameter, NUM_PARTS, [this](double value) { return getPolynomialSpeed(value); });
}

/// \brief getPolynomialParameter: inverse function of getPolynomialLength (Newton iterations)
double AlignmentCurve::PlaneCurve::getPolynomialParameter(double length) const
{
	constexpr int MAX_ITERATIONS = 20;
	double parameter = length;
	for (int ii = 0; ii < MAX_ITERATIONS && !m_isParameterLength; ++ii)
	{
		const double error = getPolynomialLength(parameter) - length;
		if (!(std::abs(error) > 1e-12 * std::max(1.0, std::abs(length))))
		{
			break;
		}
		parameter -= error / std::max(getPolynomialSpeed(parameter), 1e-3);
	}
	return parameter;
}

double AlignmentCurve::PlaneCurve::getCurvature(double length) const
{
	if (!m_polynomialX.empty())
	{
		const double parameter = getPolynomialParameter(length);
		const double x1 = evaluatePolynomial(m_polynomialX, parameter, 1);
		const double y1 = evaluatePolynomial(m_polynomialY, parameter, 1);
		const double x2 = evaluatePolynomial(m_polynomialX, parameter, 2);
		const double y2 = evaluatePolynomial(m_polynomialY, parameter, 2);
		const double speed = std::sqrt(x1 * x1 + y1 * y1);
		return speed > 0 ? (x1 * y2 - y1 * x2) / (speed * speed * speed) : 0.0;
	}
	double result = 0;
	for (int ii = 7; ii >= 0; --ii)
	{
		result = result * length + m_curvature[ii];
	}
	if (m_cosineTerm != 0)
	{
		result += m_cosineTerm * std::cos(M_PI * length / m_termLength);
	}
	if (m_sineTerm != 0)
	{
		result += m_sineTerm * std::sin(2.0 * M_PI * length / m_termLength);
	}
	return result;
}

/// \brief getAngle: integral of the curvature
double AlignmentCurve::PlaneCurve::getAngle(double length) const
{
	double result = 0;
	for (int ii = 7; ii >= 0; --ii)
	{
		result = (result + m_curvature[ii] / (ii + 1.0)) * length;
	}
	if (m_cosineTerm != 0)
	{
		result += m_cosineTerm * std::sin(M_PI * length / m_termLength) * m_termLength / M_PI;
	}
	if (m_sineTerm != 0)
	{
		result += m_sineTerm * (1.0 - std::cos(2.0 * M_PI * length / m_termLength)) * m_termLength / (2.0 * M_PI);
	}
	return result;
}

/// \brief getTangent: direction with the length 1
vec2 AlignmentCurve::PlaneCurve::getTangent(double length) const
{
	if (!m_polynomialX.empty())
	{
		const double parameter = getPolynomialParameter(length);
		return VECTOR(evaluatePolynomial(m_polynomialX, parameter, 1), evaluatePolynomial(m_polynomialY, parameter, 1)).normalized();
	}
	const double angle = getAngle(length);
	return VECTOR(std::cos(angle), std::sin(angle));
}

/// \brief getVector: vector between two positions on the curve, which is the integral of the tangent
vec2 AlignmentCurve::PlaneCurve::getVector(double begin, double end) const
{
	if (!m_polynomialX.empty())
	{
		const double beginParameter = getPolynomialParameter(begin);
		const double endParameter = getPolynomialParameter(end);
		return VECTOR(evaluatePolynomial(m_polynomialX, endParameter) - evaluatePolynomial(m_polynomialX, beginParameter), evaluatePolynomial(m_polynomialY, endParameter) - evaluatePolynomial(m_polynomialY, beginParameter));
	}
	const double maxCurvature = std::max(std::abs(getCurvature(begin)), std::max(std::abs(getCurvature((begin + end) * 0.5)), std::abs(getCurvature(end))));
	const int numParts = maxCurvature > 0 ? 2 + static_cast<int>(std::min(maxCurvature * std::abs(end - begin), MAX_NUM_TURNS * 2.0 * M_PI) / MAX_ANGLE_PER_PART) : 1;
	return integrate(VECTOR(0, 0), begin, end, numParts, [this](double length) { return getTangent(length); });
}

vec2 AlignmentCurve::Segment::getPoint(double length) const
{
	return m_beginPoint + rotate(m_parent.getVector(m_parentBegin, m_parentBegin + std::copysign(length, m_parentLength)), m_rotation.x, m_rotation.y);
}

vec2 AlignmentCurve::Segment::getTangent(double length) const
{
	return rotate(m_parent.getTangent(m_parentBegin + std::copysign(length, m_parentLength)), m_rotation.x, m_rotation.y) * std::copysign(1.0, m_parentLength);
}

double AlignmentCurve::Segment::getMaxCurvature() const
{
	constexpr int NUM_POSITIONS = 8;
	double result = 0;
	for (int ii = 0; ii <= NUM_POSITIONS; ++ii)
	{
		result = std::max(result, std::abs(m_parent.getCurvature(m_parentBegin + m_parentLength * ii / NUM_POSITIONS)));
	}
	return result;
}

AlignmentCurve::AlignmentCurve(const shared_ptr<IfcCurve>& curve, CurveConverter& curveConverter)
{
	const int numVerticesPerCircle = curveConverter.getGeomSettings()->getNumVerticesPerCircle();
	const double lengthFactor = curveConverter.getPointConverter()->getUnitConverter()->getLengthInMeterFactor();
	shared_ptr<IfcCurve> baseCurve = curve;
	if (const shared_ptr<IfcSegmentedReferenceCurve> cantCurve = dynamic_pointer_cast<IfcSegmentedReferenceCurve>(baseCurve))
	{
		m_cant = createSegments(cantCurve->m_Segments, curveConverter);
		setCantValues(cantCurve->m_Segments, cantCurve->m_EndPoint, lengthFactor);
		baseCurve = cantCurve->m_BaseCurve;
	}
	if (const shared_ptr<IfcGradientCurve> gradientCurve = dynamic_pointer_cast<IfcGradientCurve>(baseCurve))
	{
		m_vertical = createSegments(gradientCurve->m_Segments, curveConverter);
		if (!replaceInvalidCurves(gradientCurve->m_Segments, gradientCurve->m_EndPoint, true, lengthFactor, m_vertical))
		{
			curveConverter.messageCallback("IfcGradientCurve: the curvature of a segment is not valid, a cubic parabola is used instead", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, gradientCurve.get());
		}
		for (size_t ii = 0; ii < m_vertical.size(); ++ii)
		{
			m_vertical[ii].m_beginDistance = m_vertical[ii].m_beginPoint.x;
			m_vertical[ii].m_endDistance = ii + 1 < m_vertical.size() ? m_vertical[ii + 1].m_beginPoint.x : m_vertical[ii].getPoint(std::abs(m_vertical[ii].m_parentLength)).x;
		}
		removeShortSegments(m_vertical);
		baseCurve = gradientCurve->m_BaseCurve;
	}
	if (!baseCurve)
	{
		throw BuildingException("Alignment without base curve", __FUNC__);
	}

	const shared_ptr<IfcCompositeCurve> compositeCurve = dynamic_pointer_cast<IfcCompositeCurve>(baseCurve);
	if (compositeCurve && isAlignment(*compositeCurve))
	{
		m_horizontal = createSegments(compositeCurve->m_Segments, curveConverter);
		if (!replaceInvalidCurves(compositeCurve->m_Segments, nullptr, false, lengthFactor, m_horizontal))
		{
			curveConverter.messageCallback("Alignment: the curvature of a segment is not valid, a cubic curve is used instead", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, compositeCurve.get());
		}
		for (Segment& segment : m_horizontal)
		{
			segment.m_beginDistance = m_length;
			m_length += std::abs(segment.m_parentLength);
			segment.m_endDistance = m_length;
		}
		removeShortSegments(m_horizontal);
		addDistances(m_horizontal, numVerticesPerCircle);
	}
	else
	{
		m_points = curveConverter.getCurvePoints(baseCurve);
		if (!m_vertical.empty())
		{
			for (vec3& point : m_points)
			{
				point.z = 0;
			}
		}
		GeomUtils::removeDuplicates(m_points, MIN_SEGMENT_LENGTH);
		for (size_t ii = 0; ii < m_points.size(); ++ii)
		{
			m_length += ii > 0 ? (m_points[ii] - m_points[ii - 1]).length() : 0.0;
			m_pointDistances.push_back(m_length);
		}
		m_distances = m_pointDistances;
	}
	if (!(m_length > MIN_SEGMENT_LENGTH) || (m_horizontal.empty() && m_points.size() < 2))
	{
		throw BuildingException("Alignment without length", __FUNC__);
	}

	addDistances(m_vertical, numVerticesPerCircle);
	for (const Segment& segment : m_cant)
	{
		const bool isConstant = segment.m_beginTilt == segment.m_endTilt && segment.m_beginPoint.y == segment.m_endHeight;
		const int numParts = isConstant ? 1 : NUM_PARTS_CANT_TRANSITION;
		for (int ii = 0; ii <= numParts; ++ii)
		{
			m_distances.push_back(segment.m_beginDistance + (segment.m_endDistance - segment.m_beginDistance) * ii / numParts);
		}
	}
	std::sort(m_distances.begin(), m_distances.end());
	m_distances.erase(std::unique(m_distances.begin(), m_distances.end(), [](double first, double second) { return second - first < MIN_POINT_SPACING; }), m_distances.end());
}

bool AlignmentCurve::isAlignment(const IfcCompositeCurve& curve)
{
	return !curve.m_Segments.empty() && fastDynamicCast<IfcCurveSegment>(curve.m_Segments.front().get());
}

std::vector<AlignmentCurve::Segment> AlignmentCurve::createSegments(const std::vector<shared_ptr<IfcSegment> >& ifcSegments, const CurveConverter& curveConverter)
{
	UnitConverter& unitConverter = *curveConverter.getPointConverter()->getUnitConverter();
	const double lengthFactor = unitConverter.getLengthInMeterFactor();
	std::vector<Segment> segments;
	for (const shared_ptr<IfcSegment>& ifcSegment : ifcSegments)
	{
		const shared_ptr<IfcCurveSegment> curveSegment = dynamic_pointer_cast<IfcCurveSegment>(ifcSegment);
		if (!curveSegment || !curveSegment->m_ParentCurve)
		{
			throw BuildingException("Alignment: segment is not a valid IfcCurveSegment", __FUNC__);
		}
		const IfcCurve& parentCurve = *curveSegment->m_ParentCurve;
		const double beginParameter = getParameter(curveSegment->m_SegmentStart);
		const double lengthParameter = getParameter(curveSegment->m_SegmentLength);
		const double angleFactor = parentCurve.classID() == IFCCIRCLE ? unitConverter.getAngleInRadiantFactor(std::max(std::abs(beginParameter), std::abs(lengthParameter))) : 1.0;
		Segment segment;
		segment.m_parentBegin = getLengthOnCurve(curveSegment->m_SegmentStart, parentCurve, lengthFactor, angleFactor);
		segment.m_parentLength = getLengthOnCurve(curveSegment->m_SegmentLength, parentCurve, lengthFactor, angleFactor);
		segment.m_parent = createParentCurve(parentCurve, std::abs(segment.m_parentLength), lengthFactor);
		if (!segment.m_parent.m_polynomialX.empty() && (beginParameter != 0 || lengthParameter != 0))
		{
			const double begin = beginParameter != 0 ? segment.m_parentBegin : segment.m_parent.getPolynomialParameter(segment.m_parentBegin);
			const double beginLength = segment.m_parent.getPolynomialLength(begin);
			segment.m_parentLength = lengthParameter != 0 ? segment.m_parent.getPolynomialLength(begin + segment.m_parentLength) - beginLength : segment.m_parentLength;
			segment.m_parentBegin = beginLength;
		}

		// The begin of the segment is moved to the location of the placement, and the direction at the begin is the direction of the placement. Some files have polynomial curves
		// where the direction belongs to the coordinate system of the polynomial. It is always the x-axis, so there is no rotation in this case
		const vec3 location = getLocation(curveSegment->m_Placement, lengthFactor);
		const vec3 direction = getRefDirection(curveSegment->m_Placement);
		segment.m_beginPoint = VECTOR(location.x, location.y);
		if (segment.m_parent.m_polynomialX.empty() || std::abs(direction.y) > MIN_SEGMENT_LENGTH || direction.x < 0)
		{
			const vec2 parentDirection = segment.m_parent.getTangent(segment.m_parentBegin).normalized() * std::copysign(1.0, segment.m_parentLength);
			const vec2 beginDirection = VECTOR(direction.x, direction.y).normalized();
			segment.m_rotation = VECTOR(dot(parentDirection, beginDirection), cross(parentDirection, beginDirection));
		}
		segments.push_back(segment);
	}
	return segments;
}

AlignmentCurve::PlaneCurve AlignmentCurve::createParentCurve(const IfcCurve& curve, double segmentLength, double lengthFactor)
{
	PlaneCurve result;
	result.m_termLength = std::max(segmentLength, MIN_SEGMENT_LENGTH);

	// Each term A of a polynomial spiral adds the curvature sign(A) * length^n / |A|^(n + 1)
	const auto addTerm = [&](size_t exponent, const shared_ptr<IfcLengthMeasure>& term)
	{
		if (term && term->m_value != 0)
		{
			const double value = term->m_value * lengthFactor;
			result.m_curvature[exponent] = std::copysign(std::pow(std::abs(value), -1.0 - static_cast<double>(exponent)), value);
		}
	};
	const auto getInverse = [&](const shared_ptr<IfcLengthMeasure>& term)
	{
		return term && term->m_value != 0 ? 1.0 / (term->m_value * lengthFactor) : 0.0;
	};

	switch (curve.classID())
	{
	case IFCLINE:
		break;
	case IFCCIRCLE:
		result.m_curvature[0] = getInverse(dynamic_cast<const IfcCircle&>(curve).m_Radius);
		break;
	case IFCCLOTHOID:
		addTerm(1, dynamic_cast<const IfcClothoid&>(curve).m_ClothoidConstant);
		break;
	case IFCSECONDORDERPOLYNOMIALSPIRAL:
	{
		const IfcSecondOrderPolynomialSpiral& spiral = dynamic_cast<const IfcSecondOrderPolynomialSpiral&>(curve);
		addTerm(2, spiral.m_QuadraticTerm);
		addTerm(1, spiral.m_LinearTerm);
		addTerm(0, spiral.m_ConstantTerm);
		break;
	}
	case IFCTHIRDORDERPOLYNOMIALSPIRAL:
	{
		const IfcThirdOrderPolynomialSpiral& spiral = dynamic_cast<const IfcThirdOrderPolynomialSpiral&>(curve);
		addTerm(3, spiral.m_CubicTerm);
		addTerm(2, spiral.m_QuadraticTerm);
		addTerm(1, spiral.m_LinearTerm);
		addTerm(0, spiral.m_ConstantTerm);
		break;
	}
	case IFCSEVENTHORDERPOLYNOMIALSPIRAL:
	{
		const IfcSeventhOrderPolynomialSpiral& spiral = dynamic_cast<const IfcSeventhOrderPolynomialSpiral&>(curve);
		addTerm(7, spiral.m_SepticTerm);
		addTerm(6, spiral.m_SexticTerm);
		addTerm(5, spiral.m_QuinticTerm);
		addTerm(4, spiral.m_QuarticTerm);
		addTerm(3, spiral.m_CubicTerm);
		addTerm(2, spiral.m_QuadraticTerm);
		addTerm(1, spiral.m_LinearTerm);
		addTerm(0, spiral.m_ConstantTerm);
		break;
	}
	case IFCCOSINESPIRAL:
	{
		const IfcCosineSpiral& spiral = dynamic_cast<const IfcCosineSpiral&>(curve);
		result.m_cosineTerm = getInverse(spiral.m_CosineTerm);
		addTerm(0, spiral.m_ConstantTerm);
		break;
	}
	case IFCSINESPIRAL:
	{
		const IfcSineSpiral& spiral = dynamic_cast<const IfcSineSpiral&>(curve);
		result.m_sineTerm = getInverse(spiral.m_SineTerm);
		addTerm(1, spiral.m_LinearTerm);
		addTerm(0, spiral.m_ConstantTerm);
		break;
	}
	case IFCPOLYNOMIALCURVE:
	{
		const IfcPolynomialCurve& polynomialCurve = dynamic_cast<const IfcPolynomialCurve&>(curve);
		result.m_polynomialX = getPolynomial(polynomialCurve.m_CoefficientsX, lengthFactor);
		result.m_polynomialY = getPolynomial(polynomialCurve.m_CoefficientsY, lengthFactor);
		if (result.m_polynomialX.size() < 2)
		{
			throw BuildingException("Alignment: invalid IfcPolynomialCurve", __FUNC__);
		}
		break;
	}
	default:
		throw BuildingException(std::string("Alignment: parent curve not supported: ") + curve.getStepClassName(), __FUNC__);
	}
	return result;
}

/// \brief isValidCurve: a vertical segment never turns by more than 90 degrees. A horizontal segment can be a ramp with several turns, but then it ends where the next segment begins
bool AlignmentCurve::isValidCurve(const Segment& segment, const shared_ptr<IfcPlacement>& endPlacement, bool isVertical, double lengthFactor)
{
	const double length = std::abs(segment.m_parentLength);
	const double angle = segment.getMaxCurvature() * length;
	if (isVertical || !(angle >= MAX_ANGLE) || !(angle < MAX_NUM_TURNS * 2.0 * M_PI))
	{
		return angle < MAX_ANGLE;
	}
	const vec3 endLocation = endPlacement ? getLocation(endPlacement, lengthFactor) : VECTOR(0, 0, 0);
	return !endPlacement || (segment.getPoint(length) - VECTOR(endLocation.x, endLocation.y)).length() < 0.01 * length;
}

/// \brief replaceInvalidCurves: some files have wrong constants, so that a transition would be a spiral with many turns. It is replaced by a cubic curve with the given positions and directions
/// at the begin and at the end. Returns false if there was an invalid segment
bool AlignmentCurve::replaceInvalidCurves(const std::vector<shared_ptr<IfcSegment> >& ifcSegments, const shared_ptr<IfcPlacement>& endPoint, bool isVertical, double lengthFactor, std::vector<Segment>& segments)
{
	// the directions are derivatives: the x-coordinate of a vertical segment is the horizontal distance, so the y-coordinate is the slope
	const auto getDirection = [isVertical](const vec2& direction) { return isVertical ? VECTOR(1.0, direction.y / std::max(direction.x, 0.01)) : direction.normalized(); };
	bool isValid = true;
	for (size_t ii = 0; ii < segments.size(); ++ii)
	{
		Segment& segment = segments[ii];
		const shared_ptr<IfcPlacement> endPlacement = getEndPlacement(ifcSegments, ii, endPoint);
		if (isValidCurve(segment, endPlacement, isVertical, lengthFactor))
		{
			continue;
		}
		isValid = false;
		const vec2 beginDirection = getDirection(segment.getTangent(0));
		vec2 endDirection = beginDirection;
		vec2 meanDirection = beginDirection;
		double length = std::abs(segment.m_parentLength);
		if (endPlacement)
		{
			const vec3 endLocation = getLocation(endPlacement, lengthFactor);
			const vec3 refDirection = getRefDirection(endPlacement);
			const vec2 vector = VECTOR(endLocation.x, endLocation.y) - segment.m_beginPoint;
			length = isVertical ? std::max(vector.x, MIN_SEGMENT_LENGTH) : length;
			endDirection = getDirection(VECTOR(refDirection.x, refDirection.y));
			meanDirection = vector / length;

			// if the position at the end is not valid either, only the directions are used
			const double chordRatio = meanDirection.length();
			if (isVertical ? (meanDirection.y - beginDirection.y) * (meanDirection.y - endDirection.y) > 0 : !(chordRatio > 0.5 && chordRatio < 1.01))
			{
				meanDirection = (beginDirection + endDirection) * 0.5;
			}
		}
		const vec2 quadraticTerm = (meanDirection * 3.0 - beginDirection * 2.0 - endDirection) / length;
		const vec2 cubicTerm = (beginDirection + endDirection - meanDirection * 2.0) / (length * length);
		segment.m_rotation = VECTOR(1, 0);
		segment.m_parentBegin = 0;
		segment.m_parentLength = length;
		segment.m_parent = PlaneCurve();
		segment.m_parent.m_polynomialX = { 0.0, beginDirection.x, quadraticTerm.x, cubicTerm.x };
		segment.m_parent.m_polynomialY = { 0.0, beginDirection.y, quadraticTerm.y, cubicTerm.y };
		segment.m_parent.m_isParameterLength = true;
	}
	return isValid;
}

/// \brief setCantValues: height and rotation at the begin and at the end of the segments
void AlignmentCurve::setCantValues(const std::vector<shared_ptr<IfcSegment> >& ifcSegments, const shared_ptr<IfcPlacement>& endPoint, double lengthFactor)
{
	for (size_t ii = 0; ii < m_cant.size(); ++ii)
	{
		Segment& segment = m_cant[ii];
		segment.m_beginDistance = segment.m_beginPoint.x;
		segment.m_beginTilt = getTilt(dynamic_pointer_cast<IfcCurveSegment>(ifcSegments[ii])->m_Placement);
		const shared_ptr<IfcPlacement> endPlacement = getEndPlacement(ifcSegments, ii, endPoint);
		if (!endPlacement)
		{
			segment.m_endDistance = segment.m_beginDistance + std::abs(segment.m_parentLength);
			segment.m_endHeight = segment.m_beginPoint.y;
			segment.m_endTilt = segment.m_beginTilt;
			break;
		}
		const vec3 endLocation = getLocation(endPlacement, lengthFactor);
		segment.m_endDistance = endLocation.x;
		segment.m_endHeight = endLocation.y;
		segment.m_endTilt = getTilt(endPlacement);
	}
	removeShortSegments(m_cant);
}

/// \brief removeShortSegments: the last segment often has no length, it only defines the end point
void AlignmentCurve::removeShortSegments(std::vector<Segment>& segments)
{
	segments.erase(std::remove_if(segments.begin(), segments.end(), [](const Segment& segment) { return segment.m_endDistance - segment.m_beginDistance < MIN_SEGMENT_LENGTH; }), segments.end());
}

/// \brief addDistances: adds the positions that are necessary to replace the segments by straight lines
void AlignmentCurve::addDistances(const std::vector<Segment>& segments, int numVerticesPerCircle)
{
	for (const Segment& segment : segments)
	{
		const double length = segment.m_endDistance - segment.m_beginDistance;
		const double curvature = segment.getMaxCurvature();
		const double numParts = std::max(length * curvature * numVerticesPerCircle / (2.0 * M_PI), length * std::sqrt(curvature / (8.0 * MAX_CHORD_DISTANCE)));
		const int numPartsRounded = numParts > 1.0 ? static_cast<int>(std::ceil(std::min<double>(numParts, MAX_PARTS_PER_SEGMENT))) : 1;
		for (int ii = 0; ii <= numPartsRounded; ++ii)
		{
			const double distance = segment.m_beginDistance + length * ii / numPartsRounded;
			if (distance >= 0 && distance <= m_length)
			{
				m_distances.push_back(distance);
			}
		}
	}
}

std::vector<double> AlignmentCurve::getDistances(double begin, double end) const
{
	std::vector<double> distances = { begin };
	for (auto it = std::upper_bound(m_distances.begin(), m_distances.end(), begin + MIN_POINT_SPACING); it != m_distances.end() && *it < end - MIN_POINT_SPACING; ++it)
	{
		distances.push_back(*it);
	}
	distances.push_back(end);
	return distances;
}

carve::math::Matrix AlignmentCurve::getMatrix(double distance) const
{
	vec3 bend;
	return getMatrix(distance, bend);
}

carve::math::Matrix AlignmentCurve::getSectionMatrix(double distance) const
{
	vec3 bend;		// difference between the directions after and before the position. It is perpendicular to the mean direction
	carve::math::Matrix matrix = getMatrix(distance, bend);
	const double bendLength2 = bend.length2();
	const double cosAngle = 1.0 - 0.5 * bendLength2;
	if (bendLength2 > 1e-16 && cosAngle > MIN_COS_BEND)
	{
		const double stretch = (1.0 / std::sqrt(0.5 + 0.5 * cosAngle) - 1.0) / bendLength2;
		for (double* axis : { matrix.m[1], matrix.m[2] })
		{
			const double factor = (axis[0] * bend.x + axis[1] * bend.y + axis[2] * bend.z) * stretch;
			axis[0] += bend.x * factor;
			axis[1] += bend.y * factor;
			axis[2] += bend.z * factor;
		}
	}
	return matrix;
}

carve::math::Matrix AlignmentCurve::getMatrix(double distance, vec3& bend) const
{
	vec3 position;
	vec3 direction;
	if (!m_horizontal.empty())
	{
		const Segment& segment = findSegment(m_horizontal, distance);
		const double distanceOnSegment = clamp(distance, segment.m_beginDistance, segment.m_endDistance);
		const vec2 tangent = segment.getTangent(distanceOnSegment - segment.m_beginDistance).normalized();
		const vec2 point = segment.getPoint(distanceOnSegment - segment.m_beginDistance) + tangent * (distance - distanceOnSegment);
		position = VECTOR(point.x, point.y, 0);
		direction = VECTOR(tangent.x, tangent.y, 0);
	}
	else
	{
		getPolylinePosition(distance, position, direction, bend);
	}

	if (!m_vertical.empty())
	{
		double slope = 0;
		position.z = getHeight(distance, slope);
		direction = VECTOR(direction.x, direction.y, slope).normalized();
	}

	vec3 left = VECTOR(-direction.y, direction.x, 0);
	const double leftLength = left.length();
	left = leftLength > 1e-6 ? left / leftLength : VECTOR(0, 1, 0);
	vec3 up = cross(direction, left);
	if (!m_cant.empty())
	{
		// The curvature of the parent curve has the same shape as the cant. Only the shape is used, because some files have wrong factors, but correct values at the begin and at the end
		const Segment& segment = findSegment(m_cant, distance);
		const double parameter = clamp((distance - segment.m_beginDistance) / (segment.m_endDistance - segment.m_beginDistance), 0.0, 1.0);
		const double beginCurvature = segment.m_parent.getCurvature(segment.m_parentBegin);
		const double curvatureDifference = segment.m_parent.getCurvature(segment.m_parentBegin + segment.m_parentLength) - beginCurvature;
		const double curvature = segment.m_parent.getCurvature(segment.m_parentBegin + segment.m_parentLength * parameter);
		const double ratio = std::abs(curvatureDifference) > 1e-12 ? (curvature - beginCurvature) / curvatureDifference : parameter;
		const double tilt = segment.m_beginTilt + (segment.m_endTilt - segment.m_beginTilt) * ratio;
		position.z += segment.m_beginPoint.y + (segment.m_endHeight - segment.m_beginPoint.y) * ratio;
		const vec3 levelLeft = left;
		left = levelLeft * std::cos(tilt) + up * std::sin(tilt);
		up = up * std::cos(tilt) - levelLeft * std::sin(tilt);
	}

	return carve::math::Matrix(
		direction.x, left.x, up.x, position.x,
		direction.y, left.y, up.y, position.y,
		direction.z, left.z, up.z, position.z,
		0, 0, 0, 1);
}

/// \param bend: difference between the directions after and before the position, if it is a point between two lines
void AlignmentCurve::getPolylinePosition(double distance, vec3& position, vec3& direction, vec3& bend) const
{
	const size_t nextPoint = std::upper_bound(m_pointDistances.begin(), m_pointDistances.end(), distance) - m_pointDistances.begin();
	const size_t index = std::min(std::max(nextPoint, size_t(1)), m_points.size() - 1) - 1;
	direction = (m_points[index + 1] - m_points[index]).normalized();
	position = m_points[index] + direction * (distance - m_pointDistances[index]);

	// average direction at a point between two lines
	vec3 otherDirection = direction;
	if (distance - m_pointDistances[index] < MIN_SEGMENT_LENGTH && index > 0)
	{
		otherDirection = (m_points[index] - m_points[index - 1]).normalized();
	}
	else if (m_pointDistances[index + 1] - distance < MIN_SEGMENT_LENGTH && index + 2 < m_points.size())
	{
		otherDirection = (m_points[index + 2] - m_points[index + 1]).normalized();
	}
	const vec3 sum = direction + otherDirection;
	if (sum.length2() > 1e-12)
	{
		bend = otherDirection - direction;
		direction = sum.normalized();
	}
}

/// \brief getHeight: height of the gradient curve at a horizontal distance
double AlignmentCurve::getHeight(double distance, double& slope) const
{
	const Segment& segment = findSegment(m_vertical, distance);
	const double distanceOnSegment = clamp(distance, segment.m_beginDistance, segment.m_endDistance);

	// The segment is given by its length along the slope. Newton iterations to find the length at the horizontal distance
	constexpr int MAX_ITERATIONS = 20;
	constexpr double MAX_ERROR = 1e-9;
	double length = distanceOnSegment - segment.m_beginDistance;
	vec2 point = segment.m_beginPoint;
	for (int ii = 0; ii < MAX_ITERATIONS; ++ii)
	{
		point = segment.getPoint(length);
		const vec2 tangent = segment.getTangent(length);
		slope = tangent.y / std::max(tangent.x, 0.01);
		if (std::abs(point.x - distanceOnSegment) < MAX_ERROR)
		{
			break;
		}
		length -= (point.x - distanceOnSegment) / std::max(tangent.x, 0.01);
	}
	return point.y + (distance - point.x) * slope;
}
