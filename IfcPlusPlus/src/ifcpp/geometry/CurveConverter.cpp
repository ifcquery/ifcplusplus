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

#include <ifcpp/model/BuildingException.h>
#include <ifcpp/model/UnitConverter.h>
#include "AlignmentCurve.h"
#include "CurveConverter.h"
#include "GeomUtils.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "RecursionGuard.h"
#include "SplineConverter.h"

using namespace IFC4X3;
using carve::geom::VECTOR;

namespace
{
	using CurveSegment = CurveConverter::CurveSegment;

	constexpr double TWO_PI = 2.0 * M_PI;
	constexpr double MAX_CONNECTION_DISTANCE = 1e-6;	// in meter. Two points at the connection of segments with a lower distance are equal
	constexpr double ANGLE_TOLERANCE = 1e-6;
	constexpr double METER_PER_FOOT = 0.3048;
	constexpr double MIN_GAP_OF_WRONG_UNIT = 1e-3;		// [m]
	constexpr size_t MAX_NESTED_CURVES = 1000000;
	thread_local GeomUtils::ConversionCounter::State s_curveCounter;

	/// Circle or ellipse
	struct Conic
	{
		vec3 m_center;
		vec3 m_axisX;
		vec3 m_axisY;
		double m_radiusX = 0;
		double m_radiusY = 0;

		vec3 getPoint(double angle) const
		{
			return m_center + m_axisX * (m_radiusX * std::cos(angle)) + m_axisY * (m_radiusY * std::sin(angle));
		}

		/// Parameter of a point. In case of an ellipse, this is not the angle to the x-axis
		double getAngle(const vec3& point) const
		{
			const vec3 vector = point - m_center;
			return std::atan2(dot(vector, m_axisY) * m_radiusX, dot(vector, m_axisX) * m_radiusY);
		}
	};

	/// Some files have trim points in the local coordinate system of the circle. The points might not be very accurate, so check only if they are much closer to the circle in local coordinates
	vec3 getTrimPointOnCircle(const vec3& point, const Conic& circle, const carve::math::Matrix& position)
	{
		const vec3 transformedPoint = position * point;
		const double distance = std::abs((point - circle.m_center).length() - circle.m_radiusX);
		const double distanceTransformed = std::abs((transformedPoint - circle.m_center).length() - circle.m_radiusX);
		return distance > circle.m_radiusX * ANGLE_TOLERANCE && distanceTransformed * 100 < distance ? transformedPoint : point;
	}

	/// Returns the angle from begin to end: positive if sense is true, and negative if it is false. If begin and end are equal, the result is a complete circle
	double getOpeningAngle(double begin, double end, double radius, bool sense)
	{
		double angle = sense ? end - begin : begin - end;
		const bool isRoundedCircle = angle > TWO_PI && angle < TWO_PI + 1e-3;
		angle = std::fmod(angle, TWO_PI);
		if (angle < 0)
		{
			angle += TWO_PI;
		}
		const double tolerance = std::max(1e-9, 0.1 * MAX_CONNECTION_DISTANCE / radius);
		if (isRoundedCircle || angle < tolerance || angle > TWO_PI - tolerance)
		{
			angle = TWO_PI;
		}
		return sense ? angle : -angle;
	}

	bool isConnected(const vec3& first, const vec3& second)
	{
		return (first - second).length2() <= MAX_CONNECTION_DISTANCE * MAX_CONNECTION_DISTANCE;
	}

	/// Returns the closest position on a polyline: the integral part is the index of a line, and the fractional part the position on this line
	double getPolylineParameter(const std::vector<vec3>& points, const vec3& point)
	{
		double parameter = 0;
		double minDistance = std::numeric_limits<double>::max();
		for (size_t ii = 0; ii + 1 < points.size(); ++ii)
		{
			const vec3 line = points[ii + 1] - points[ii];
			const double lineLength2 = line.length2();
			const double ratio = lineLength2 > 0 ? std::max(0.0, std::min(1.0, dot(point - points[ii], line) / lineLength2)) : 0.0;
			const double distance = (points[ii] + line * ratio - point).length2();
			if (distance < minDistance)
			{
				minDistance = distance;
				parameter = static_cast<double>(ii) + ratio;
			}
		}
		return parameter;
	}

	/// Returns the points between two positions, see getPolylineParameter. Positions before the begin or after the end are replaced by the first or last point
	/// \param sense: only used if the polyline is closed, so that there are two ways from begin to end. If begin and end are equal, the result is the complete polyline
	std::vector<vec3> getPolylinePart(const std::vector<vec3>& points, double begin, double end, bool sense)
	{
		const double numLines = static_cast<double>(points.size() - 1);
		const bool isClosed = isConnected(points.front(), points.back());
		for (double* parameter : { &begin, &end })
		{
			if (!(*parameter > 0))
			{
				*parameter = 0;
			}
			else if (*parameter > numLines)
			{
				*parameter = isClosed ? std::fmod(*parameter, numLines) : numLines;
			}
		}
		if (isClosed)
		{
			if (sense && end <= begin)
			{
				end += numLines;
			}
			else if (!sense && begin <= end)
			{
				begin += numLines;
			}
		}
		const auto getPoint = [&](double parameter)
		{
			parameter = parameter > numLines ? parameter - numLines : parameter;
			const size_t index = std::min(static_cast<size_t>(std::max(parameter, 0.0)), points.size() - 2);
			return points[index] + (points[index + 1] - points[index]) * (parameter - static_cast<double>(index));
		};

		std::vector<vec3> result = { getPoint(begin) };
		if (begin < end)
		{
			for (double parameter = std::floor(begin) + 1; parameter < end; ++parameter)
			{
				result.push_back(getPoint(parameter));
			}
		}
		else
		{
			for (double parameter = std::ceil(begin) - 1; parameter > end; --parameter)
			{
				result.push_back(getPoint(parameter));
			}
		}
		result.push_back(getPoint(end));
		return result;
	}

	std::vector<vec3> getPolylinePart(const std::vector<vec3>& points, const vec3& begin, const vec3& end, bool sense)
	{
		return getPolylinePart(points, getPolylineParameter(points, begin), getPolylineParameter(points, end), sense);
	}

	/// Adds points, but not the first point if it is equal to the last point of the curve
	void appendPoints(const std::vector<vec3>& newPoints, std::vector<vec3>& points)
	{
		const bool skipFirst = !points.empty() && !newPoints.empty() && isConnected(points.back(), newPoints.front());
		points.insert(points.end(), newPoints.begin() + (skipFirst ? 1 : 0), newPoints.end());
	}

	std::vector<vec3> joinPoints(std::vector<CurveSegment>& segments)
	{
		std::vector<vec3> points;
		if (segments.size() == 1)
		{
			points.swap(segments.front().m_points);
			return points;
		}
		for (const CurveSegment& segment : segments)
		{
			appendPoints(segment.m_points, points);
		}
		return points;
	}

	void reverse(std::vector<vec3>& points) { std::reverse(points.begin(), points.end()); }
	const vec3& getFirstPoint(const std::vector<vec3>& points) { return points.front(); }
	const vec3& getLastPoint(const std::vector<vec3>& points) { return points.back(); }

	void reverse(std::vector<CurveSegment>& segments)
	{
		std::reverse(segments.begin(), segments.end());
		for (CurveSegment& segment : segments)
		{
			segment.reverseOrientation();
		}
	}
	const vec3& getFirstPoint(const std::vector<CurveSegment>& segments) { return segments.front().m_points.front(); }
	const vec3& getLastPoint(const std::vector<CurveSegment>& segments) { return segments.back().m_points.back(); }

	/// Some files have wrong directions of edges or curve segments. If there is a gap between the curve and its next part, the directions are changed if that closes the gap
	/// \param isSecondPart: if the curve has only one part, its direction can be wrong, too
	template<typename T>
	void checkDirection(std::vector<T>& curve, std::vector<T>& nextPart, bool isSecondPart)
	{
		if (isConnected(getLastPoint(curve), getFirstPoint(nextPart)))
		{
			return;
		}
		const double maxDistance = 1e-4 * (getFirstPoint(nextPart) - getLastPoint(curve)).length2();
		if ((getLastPoint(nextPart) - getLastPoint(curve)).length2() < maxDistance)
		{
			reverse(nextPart);
		}
		else if (isSecondPart && (getFirstPoint(nextPart) - getFirstPoint(curve)).length2() < maxDistance)
		{
			reverse(curve);
		}
		else if (isSecondPart && (getLastPoint(nextPart) - getFirstPoint(curve)).length2() < maxDistance)
		{
			reverse(curve);
			reverse(nextPart);
		}
	}

	std::vector<vec2> joinPoints2D(std::vector<CurveSegment>& segments)
	{
		const std::vector<vec3> points = joinPoints(segments);
		std::vector<vec2> points2D;
		points2D.reserve(points.size());
		for (const vec3& point : points)
		{
			points2D.push_back(VECTOR(point.x, point.y));
		}
		return points2D;
	}

	/// Largest distance between the end of a segment and the begin of the next one, in a closed curve
	double getMaxGap(const std::vector<CurveSegment>& segments)
	{
		double maxGap = 0;
		for (size_t ii = 0; ii < segments.size(); ++ii)
		{
			const CurveSegment& next = segments[ii + 1 < segments.size() ? ii + 1 : 0];
			maxGap = std::max(maxGap, (next.m_points.front() - segments[ii].m_points.back()).length());
		}
		return maxGap;
	}

	/// Arcs with the same center and the same angle get the same number of points, for example both sides of a curved wall. Otherwise the lines are not parallel, and the thickness varies
	/// \param otherSegments: other boundary of the profile, or the same curve
	void equalizeConcentricArcs(const std::vector<CurveSegment>& otherSegments, std::vector<CurveSegment>& segments)
	{
		for (CurveSegment& arc : segments)
		{
			const double radius = arc.arcOrCircleRadius;
			if (!(radius > 0))
			{
				continue;
			}

			const size_t numPointsBefore = arc.m_points.size();
			size_t numPoints = numPointsBefore;
			for (const CurveSegment& other : otherSegments)
			{
				const size_t otherNumPoints = other.m_points.size();
				if (otherNumPoints > numPoints && std::abs(other.arcOrCircleRadius - radius) < 0.25 * std::max(other.arcOrCircleRadius, radius) && (other.arcOrCircleCenter - arc.arcOrCircleCenter).length2() < 1e-4 * radius * radius
					&& std::abs(std::abs(other.arcOpeningAngle) - std::abs(arc.arcOpeningAngle)) * otherNumPoints < 0.5 * std::abs(arc.arcOpeningAngle))
				{
					numPoints = otherNumPoints;
				}
			}
			if (numPoints == numPointsBefore)
			{
				continue;
			}

			const vec3 axisX = (arc.m_points.front() - arc.arcOrCircleCenter).normalized();
			const Conic circle{ arc.arcOrCircleCenter, axisX, cross(arc.arcOrCircleAxis, axisX), radius, radius };
			std::vector<vec3> points{ arc.m_points.front() };
			for (size_t ii = 1; ii + 1 < numPoints; ++ii)
			{
				points.push_back(circle.getPoint(arc.arcOpeningAngle * ii / (numPoints - 1)));
			}
			points.push_back(arc.m_points.back());
			arc.m_points.swap(points);
		}
	}

	bool hasLength(const std::vector<CurveSegment>& segments)
	{
		return std::any_of(segments.begin(), segments.end(), [&segments](const CurveSegment& segment)
		{
			return std::any_of(segment.m_points.begin(), segment.m_points.end(), [&segments](const vec3& point) { return !isConnected(point, segments.front().m_points.front()); });
		});
	}

	double getLength(const shared_ptr<IfcLengthMeasure>& measure, double lengthFactor)
	{
		return measure ? measure->m_value * lengthFactor : 0.0;
	}

	bool isTrue(const shared_ptr<IfcBoolean>& value)
	{
		return !value || value->m_value;
	}

	/// Returns true if there is no curve, or if it is a line, so that an edge is defined by its vertices
	bool isStraight(const IfcCurve* curve)
	{
		for (int ii = 0; ii < RecursionGuard::MAX_DEPTH; ++ii)
		{
			const IfcTrimmedCurve* trimmedCurve = fastDynamicCast<const IfcTrimmedCurve>(curve);
			if (!trimmedCurve)
			{
				break;
			}
			curve = trimmedCurve->m_BasisCurve.get();
		}
		return !curve || curve->classID() == IFCLINE;
	}
}

void CurveConverter::CurveSegment::reverseOrientation()
{
	std::reverse(m_points.begin(), m_points.end());
	arcStartAngle += arcOpeningAngle;
	arcOpeningAngle = -arcOpeningAngle;
}

CurveConverter::CurveConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<PlacementConverter>& placement_converter, const shared_ptr<PointConverter>& pc, const shared_ptr<SplineConverter>& sc)
	: m_geom_settings(gs), m_placement_converter(placement_converter), m_point_converter(pc), m_spline_converter(sc)
{
}

CurveConverter::~CurveConverter() = default;

void CurveConverter::convertIfcCurve(const shared_ptr<IfcCurve>& curve, std::vector<CurveSegment>& segments, bool senseAgreement)
{
	addCurve(curve, nullptr, senseAgreement, segments);
}

std::vector<vec3> CurveConverter::getCurvePoints(const shared_ptr<IfcCurve>& curve)
{
	std::vector<CurveSegment> segments;
	addCurve(curve, nullptr, true, segments);
	return joinPoints(segments);
}

std::vector<vec3> CurveConverter::getCurvePoints(const shared_ptr<IfcCurve>& curve, double beginParameter, double endParameter)
{
	Trim trim;
	trim.m_begin.m_parameter = beginParameter;
	trim.m_end.m_parameter = endParameter;
	std::vector<CurveSegment> segments;
	addCurve(curve, &trim, true, segments);
	return joinPoints(segments);
}

std::vector<vec2> CurveConverter::getCurvePoints2D(const shared_ptr<IfcCurve>& curve)
{
	std::vector<CurveSegment> segments;
	addCurve(curve, nullptr, true, segments);
	return joinPoints2D(segments);
}

std::vector<vec2> CurveConverter::getHalfSpaceBoundary2D(const shared_ptr<IfcCurve>& curve, bool& isCorrected)
{
	std::vector<CurveSegment> segments;
	addCurve(curve, nullptr, true, segments);
	isCorrected = false;
	const auto isArc = [](const CurveSegment& segment) { return segment.m_type == CurveSegment::CURVE_TYPE_ARC && segment.arcOrCircleRadius > 0; };
	if (std::any_of(segments.begin(), segments.end(), isArc) && getMaxGap(segments) > MIN_GAP_OF_WRONG_UNIT)
	{
		const double scale = m_point_converter->getUnitConverter()->getLengthInMeterFactor() / METER_PER_FOOT;
		std::vector<CurveSegment> correctedSegments = segments;
		for (CurveSegment& segment : correctedSegments)
		{
			// an arc is only moved, because its radius is right
			const vec3 offset = segment.arcOrCircleCenter * (scale - 1.0);
			for (vec3& point : segment.m_points)
			{
				point = isArc(segment) ? point + offset : point * scale;
			}
		}
		if (getMaxGap(correctedSegments) < MAX_CONNECTION_DISTANCE)
		{
			segments.clear();
			for (CurveSegment& segment : correctedSegments)
			{
				// The boundary often follows a curved wall, but its arc is divided into several parts. As one arc, it gets the same points as the wall. Otherwise thin parts of the wall would remain
				if (!segments.empty() && isArc(segment) && isArc(segments.back()) && segment.arcOpeningAngle * segments.back().arcOpeningAngle > 0 && std::abs(segment.arcOrCircleRadius - segments.back().arcOrCircleRadius) < MAX_CONNECTION_DISTANCE
					&& isConnected(segment.arcOrCircleCenter * scale, segments.back().arcOrCircleCenter * scale) && std::abs(segment.arcOpeningAngle + segments.back().arcOpeningAngle) < TWO_PI)
				{
					CurveSegment& arc = segments.back();
					const vec3 center = arc.arcOrCircleCenter * scale;
					const vec3 axisX = (arc.m_points.front() - center).normalized();
					const Conic circle{ center, axisX, cross(arc.arcOrCircleAxis, axisX), arc.arcOrCircleRadius, arc.arcOrCircleRadius };
					arc.arcOpeningAngle += segment.arcOpeningAngle;
					const int numPoints = getNumArcPoints(arc.arcOrCircleRadius, arc.arcOpeningAngle);
					arc.m_points.resize(1);
					for (int ii = 1; ii + 1 < numPoints; ++ii)
					{
						arc.m_points.push_back(circle.getPoint(arc.arcOpeningAngle * ii / (numPoints - 1)));
					}
					arc.m_points.push_back(segment.m_points.back());
					continue;
				}
				segments.push_back(std::move(segment));
			}
			isCorrected = true;
		}
	}
	return joinPoints2D(segments);
}

std::vector<std::vector<vec2> > CurveConverter::getBoundaries2D(const shared_ptr<IfcCurve>& outerCurve, const std::vector<shared_ptr<IfcCurve> >& innerCurves)
{
	std::vector<CurveSegment> outerSegments;
	addCurve(outerCurve, nullptr, true, outerSegments);
	std::vector<std::vector<vec2> > boundaries(1);
	for (const shared_ptr<IfcCurve>& innerCurve : innerCurves)
	{
		std::vector<CurveSegment> innerSegments;
		addCurve(innerCurve, nullptr, true, innerSegments);
		equalizeConcentricArcs(outerSegments, innerSegments);
		boundaries.push_back(joinPoints2D(innerSegments));
	}
	boundaries.front() = joinPoints2D(outerSegments);
	return boundaries;
}

void CurveConverter::addCurve(const shared_ptr<IfcCurve>& curve, const Trim* trim, bool sense, std::vector<CurveSegment>& segments)
{
	// ENTITY IfcCurve ABSTRACT SUPERTYPE OF (ONEOF(IfcBoundedCurve, IfcConic, IfcLine, IfcOffsetCurve, IfcPcurve, IfcPolynomialCurve, IfcSpiral, IfcSurfaceCurve))
	if (!curve)
	{
		return;
	}
	const RecursionGuard recursionGuard("Curve contains itself");
	const GeomUtils::ConversionCounter conversionCounter(s_curveCounter, MAX_NESTED_CURVES, "Curve has too many nested segments");
	if (const IfcTrimmedCurve* trimmedCurve = fastDynamicCast<IfcTrimmedCurve>(curve.get()))
	{
		// If the trimmed curve is trimmed again, only the outer trimming is used
		Trim ownTrim;
		if (!trim && getTrim(*trimmedCurve, ownTrim))
		{
			trim = &ownTrim;
			if (!sense)
			{
				std::swap(ownTrim.m_begin, ownTrim.m_end);
			}
		}
		addCurve(trimmedCurve->m_BasisCurve, trim, sense == isTrue(trimmedCurve->m_SenseAgreement), segments);
		return;
	}
	if (const IfcPolyline* polyline = fastDynamicCast<IfcPolyline>(curve.get()))
	{
		addPolyline(*polyline, trim, sense, segments);
		return;
	}
	if (const IfcLine* line = fastDynamicCast<IfcLine>(curve.get()))
	{
		addLine(*line, trim, sense, segments);
		return;
	}
	if (const IfcConic* conic = fastDynamicCast<IfcConic>(curve.get()))
	{
		addConic(*conic, trim, sense, segments);
		return;
	}
	if (IfcBSplineCurve* splineCurve = fastDynamicCast<IfcBSplineCurve>(curve.get()))
	{
		addBSplineCurve(*splineCurve, trim, sense, segments);
		return;
	}
	if (const IfcSurfaceCurve* surfaceCurve = fastDynamicCast<IfcSurfaceCurve>(curve.get()))
	{
		addCurve(surfaceCurve->m_Curve3D, trim, sense, segments);
		return;
	}

	// Curves with several segments
	std::vector<CurveSegment> newSegments;
	if (IfcIndexedPolyCurve* indexedPolyCurve = fastDynamicCast<IfcIndexedPolyCurve>(curve.get()))
	{
		addIndexedPolyCurve(*indexedPolyCurve, newSegments);
		equalizeConcentricArcs(newSegments, newSegments);
	}
	else if (const IfcCompositeCurve* compositeCurve = fastDynamicCast<IfcCompositeCurve>(curve.get()))
	{
		if (AlignmentCurve::isAlignment(*compositeCurve))
		{
			addAlignment(curve, newSegments);
		}
		else
		{
			addCompositeCurve(*compositeCurve, newSegments);
			equalizeConcentricArcs(newSegments, newSegments);
		}
	}
	else if (const IfcOffsetCurveByDistances* offsetCurveByDistances = fastDynamicCast<IfcOffsetCurveByDistances>(curve.get()))
	{
		addOffsetCurveByDistances(*offsetCurveByDistances, newSegments);
	}
	else if (const IfcOffsetCurve* offsetCurve = fastDynamicCast<IfcOffsetCurve>(curve.get()))
	{
		addOffsetCurve(*offsetCurve, newSegments);
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, curve.get());
	}

	if (trim && !newSegments.empty())
	{
		if (trim->m_begin.m_hasPoint && trim->m_end.m_hasPoint)
		{
			const std::vector<vec3> points = joinPoints(newSegments);
			if (points.size() > 1)
			{
				segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
				segments.back().m_points = getPolylinePart(points, trim->m_begin.m_point, trim->m_end.m_point, sense);
			}
			return;
		}
		messageCallback("Trimming with parameters is not supported for this curve, the complete curve is used", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, curve.get());
	}
	if (!sense)
	{
		reverse(newSegments);
	}
	std::move(newSegments.begin(), newSegments.end(), std::back_inserter(segments));
}

void CurveConverter::addPolyline(const IfcPolyline& polyline, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const
{
	std::vector<vec3> points;
	m_point_converter->convertIfcCartesianPointVector(polyline.m_Points, points);
	if (points.empty())
	{
		return;
	}
	if (trim && points.size() > 1)
	{
		const double begin = trim->m_begin.m_isPoint ? getPolylineParameter(points, trim->m_begin.m_point) : trim->m_begin.m_parameter;
		const double end = trim->m_end.m_isPoint ? getPolylineParameter(points, trim->m_end.m_point) : trim->m_end.m_parameter;
		points = getPolylinePart(points, begin, end, sense);
	}
	else if (!sense)
	{
		reverse(points);
	}
	segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
	segments.back().m_points.swap(points);
}

void CurveConverter::addLine(const IfcLine& line, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const
{
	// parametrization: point = origin + parameter * direction
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	vec3 origin;
	vec3 direction = VECTOR(1, 0, 0);
	if (!line.m_Dir || !PointConverter::convertIfcCartesianPoint(line.m_Pnt, origin, lengthFactor))
	{
		return;
	}
	PointConverter::convertIfcDirection(line.m_Dir->m_Orientation, direction);
	direction *= getLength(line.m_Dir->m_Magnitude, lengthFactor);

	const auto getPoint = [&](const TrimPosition& position) { return position.m_isPoint ? position.m_point : origin + direction * position.m_parameter; };
	CurveSegment segment(CurveSegment::CURVE_TYPE_LINE);
	if (trim)
	{
		segment.m_points = { getPoint(trim->m_begin), getPoint(trim->m_end) };
	}
	else
	{
		segment.m_points = { origin, origin + direction };
		if (!sense)
		{
			segment.reverseOrientation();
		}
	}
	segments.push_back(std::move(segment));
}

int CurveConverter::getNumArcPoints(double radius, double openingAngle) const
{
	const double distanceToChord = radius * (1.0 - std::cos(std::min(std::abs(openingAngle) * 0.5, M_PI)));
	if (distanceToChord < MAX_CONNECTION_DISTANCE)
	{
		return 2;
	}

	// The angle between the points is not larger than in a complete circle. The small number avoids an additional segment because of rounding errors
	const double numSegments = std::ceil(m_geom_settings->getNumVerticesPerCircleWithRadius(radius) * std::abs(openingAngle) / TWO_PI - 0.01);
	return std::max({ static_cast<int>(numSegments) + 1, m_geom_settings->getMinNumVerticesPerArc(), 2 });
}

void CurveConverter::addConic(const IfcConic& ifcConic, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const
{
	// ENTITY IfcConic ABSTRACT SUPERTYPE OF(ONEOF(IfcCircle, IfcEllipse))
	const shared_ptr<UnitConverter>& unitConverter = m_point_converter->getUnitConverter();
	const double lengthFactor = unitConverter->getLengthInMeterFactor();
	const carve::math::Matrix position = m_placement_converter->getMatrix(ifcConic.m_Position);
	Conic conic;
	conic.m_center = VECTOR(position._41, position._42, position._43);
	conic.m_axisX = VECTOR(position._11, position._12, position._13);
	conic.m_axisY = VECTOR(position._21, position._22, position._23);
	if (const IfcCircle* circle = fastDynamicCast<const IfcCircle>(&ifcConic))
	{
		conic.m_radiusX = conic.m_radiusY = getLength(circle->m_Radius, lengthFactor);
	}
	else if (const IfcEllipse* ellipse = fastDynamicCast<const IfcEllipse>(&ifcConic))
	{
		conic.m_radiusX = getLength(ellipse->m_SemiAxis1, lengthFactor);
		conic.m_radiusY = getLength(ellipse->m_SemiAxis2, lengthFactor);
	}

	CurveSegment segment(CurveSegment::CURVE_TYPE_CIRCLE);
	segment.arcOrCircleCenter = conic.m_center;
	segment.arcOrCircleAxis = VECTOR(position._31, position._32, position._33);
	segment.arcOpeningAngle = sense ? TWO_PI : -TWO_PI;
	if (!(conic.m_radiusX > 1000 * m_geom_settings->getEpsilonMergePoints()) || !(conic.m_radiusY > 0))
	{
		segment.m_points.push_back(conic.m_center);
		segments.push_back(std::move(segment));
		return;
	}

	const double radius = std::max(conic.m_radiusX, conic.m_radiusY);
	segment.arcOrCircleRadius = conic.m_radiusX == conic.m_radiusY ? radius : 0.0;
	const TrimPosition* trimPositions[2] = { trim ? &trim->m_begin : nullptr, trim ? &trim->m_end : nullptr };
	vec3 trimPoints[2];
	if (trim)
	{
		const double angleFactor = unitConverter->getAngleInRadiantFactor(std::max(std::abs(trim->m_begin.m_parameter), std::abs(trim->m_end.m_parameter)));
		double angles[2];
		for (int ii = 0; ii < 2; ++ii)
		{
			if (trimPositions[ii]->m_isPoint)
			{
				trimPoints[ii] = conic.m_radiusX == conic.m_radiusY ? getTrimPointOnCircle(trimPositions[ii]->m_point, conic, position) : trimPositions[ii]->m_point;
				angles[ii] = conic.getAngle(trimPoints[ii]);
			}
			else
			{
				angles[ii] = trimPositions[ii]->m_parameter * angleFactor;
			}
		}
		segment.arcStartAngle = angles[0];
		segment.arcOpeningAngle = getOpeningAngle(angles[0], angles[1], radius, sense);
		if (std::abs(segment.arcOpeningAngle) < TWO_PI)
		{
			segment.m_type = CurveSegment::CURVE_TYPE_ARC;
		}
	}

	const int numPoints = getNumArcPoints(radius, segment.arcOpeningAngle);
	segment.m_points.reserve(numPoints);
	for (int ii = 0; ii < numPoints; ++ii)
	{
		segment.m_points.push_back(conic.getPoint(segment.arcStartAngle + segment.arcOpeningAngle * ii / (numPoints - 1)));
	}

	// The trim points are usually not exactly on the circle, but they are equal to the end points of the connected curves
	vec3* endPoints[2] = { &segment.m_points.front(), &segment.m_points.back() };
	for (int ii = 0; ii < 2; ++ii)
	{
		if (trim && trimPositions[ii]->m_isPoint && (trimPoints[ii] - *endPoints[ii]).length() < 0.01 * radius)
		{
			*endPoints[ii] = trimPoints[ii];
		}
	}
	segments.push_back(std::move(segment));
}

void CurveConverter::addBSplineCurve(IfcBSplineCurve& curve, const Trim* trim, bool sense, std::vector<CurveSegment>& segments)
{
	CurveSegment segment(CurveSegment::CURVE_TYPE_NURBS);
	if (trim)
	{
		// The points have priority, also if the file prefers the parameters: they don't depend on the parametrization, which some applications change
		const TrimPosition& begin = sense ? trim->m_begin : trim->m_end;
		const TrimPosition& end = sense ? trim->m_end : trim->m_begin;
		if (!m_spline_converter->convertBSplineCurve(curve, segment.m_points, begin.m_hasPoint ? &begin.m_point : nullptr, end.m_hasPoint ? &end.m_point : nullptr, &begin.m_parameter, &end.m_parameter))
		{
			messageCallback("The parameters of the trimmed curve are not valid, the complete curve is used", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, &curve);
		}
	}
	else
	{
		m_spline_converter->convertBSplineCurve(curve, segment.m_points);
	}
	if (segment.m_points.empty())
	{
		return;
	}
	if (!sense)
	{
		segment.reverseOrientation();
	}
	segments.push_back(std::move(segment));
}

void CurveConverter::addAlignment(const shared_ptr<IfcCurve>& curve, std::vector<CurveSegment>& segments)
{
	if (const shared_ptr<const AlignmentCurve> alignmentCurve = getAlignmentCurve(curve))
	{
		segments.emplace_back(CurveSegment::CURVE_TYPE_ALIGNMENT);
		for (const double distance : alignmentCurve->getDistances(0, alignmentCurve->getLength()))
		{
			segments.back().m_points.push_back(alignmentCurve->getMatrix(distance) * VECTOR(0, 0, 0));
		}
	}
}

void CurveConverter::addCompositeCurve(const IfcCompositeCurve& curve, std::vector<CurveSegment>& segments)
{
	int numParts = 0;
	std::vector<CurveSegment> circle;
	for (const shared_ptr<IfcSegment>& ifcSegment : curve.m_Segments)
	{
		const IfcCompositeCurveSegment* compositeCurveSegment = fastDynamicCast<IfcCompositeCurveSegment>(ifcSegment.get());
		if (!compositeCurveSegment)
		{
			continue;
		}
		std::vector<CurveSegment> newSegments;
		addCurve(compositeCurveSegment->m_ParentCurve, nullptr, isTrue(compositeCurveSegment->m_SameSense), newSegments);

		if (newSegments.empty())
		{
			continue;
		}
		if (newSegments.front().m_type == CurveSegment::CURVE_TYPE_CIRCLE)
		{
			circle.swap(newSegments);
			continue;
		}
		if (++numParts > 1)
		{
			checkDirection(segments, newSegments, numParts == 2);
		}
		std::move(newSegments.begin(), newSegments.end(), std::back_inserter(segments));
	}

	// A complete circle can not be connected to other segments, so in this case it is an arc without length, where begin and end are equal
	if (!circle.empty() && !hasLength(segments))
	{
		segments.swap(circle);
	}
}

/// \brief addArc: arc from point0 to point2, with point1 between them
void CurveConverter::addArc(const vec3& point0, const vec3& point1, const vec3& point2, std::vector<CurveSegment>& segments) const
{
	const vec3 vector1 = point1 - point0;
	const vec3 vector2 = point2 - point0;
	const vec3 normal = cross(vector1, vector2);
	const double normalLength2 = normal.length2();
	if (!(normalLength2 > ANGLE_TOLERANCE * ANGLE_TOLERANCE * vector1.length2() * vector2.length2()))
	{
		segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
		segments.back().m_points = { point0, point1, point2 };
		return;
	}

	Conic circle;
	circle.m_center = point0 + (cross(normal, vector1) * vector2.length2() - cross(normal, vector2) * vector1.length2()) / (2.0 * normalLength2);
	circle.m_radiusX = circle.m_radiusY = (point0 - circle.m_center).length();
	circle.m_axisX = (point0 - circle.m_center) / circle.m_radiusX;
	const vec3 axisZ = normal.normalized();
	circle.m_axisY = cross(axisZ, circle.m_axisX);

	CurveSegment segment(CurveSegment::CURVE_TYPE_ARC);
	segment.arcOrCircleCenter = circle.m_center;
	segment.arcOrCircleAxis = axisZ;
	segment.arcOrCircleRadius = circle.m_radiusX;
	segment.arcOpeningAngle = getOpeningAngle(0, circle.getAngle(point2), circle.m_radiusX, true);
	const int numPoints = getNumArcPoints(circle.m_radiusX, segment.arcOpeningAngle);
	segment.m_points.reserve(numPoints);
	segment.m_points.push_back(point0);
	for (int ii = 1; ii + 1 < numPoints; ++ii)
	{
		segment.m_points.push_back(circle.getPoint(segment.arcOpeningAngle * ii / (numPoints - 1)));
	}
	segment.m_points.push_back(point2);
	segments.push_back(std::move(segment));
}

void CurveConverter::addIndexedPolyCurve(IfcIndexedPolyCurve& curve, std::vector<CurveSegment>& segments)
{
	std::vector<vec3> points;
	if (const IfcCartesianPointList2D* pointList2D = fastDynamicCast<IfcCartesianPointList2D>(curve.m_Points.get()))
	{
		m_point_converter->convertPointList(pointList2D->m_CoordList, points);
	}
	else if (const IfcCartesianPointList3D* pointList3D = fastDynamicCast<IfcCartesianPointList3D>(curve.m_Points.get()))
	{
		m_point_converter->convertPointList(pointList3D->m_CoordList, points);
	}
	if (points.empty())
	{
		return;
	}
	if (curve.m_Segments.empty())
	{
		segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
		segments.back().m_points.swap(points);
		return;
	}

	int lastIndex = 0;		// end of the previous segment
	for (const shared_ptr<IfcSegmentIndexSelect>& ifcSegment : curve.m_Segments)
	{
		// TYPE IfcSegmentIndexSelect = SELECT( IfcArcIndex, IfcLineIndex )
		const IfcLineIndex* lineIndex = fastDynamicCast<IfcLineIndex>(ifcSegment.get());
		const IfcArcIndex* arcIndex = fastDynamicCast<IfcArcIndex>(ifcSegment.get());
		if (!lineIndex && !arcIndex)
		{
			continue;
		}
		const std::vector<int>& indices = lineIndex ? lineIndex->m_vec : arcIndex->m_vec;
		const bool hasValidIndices = std::all_of(indices.begin(), indices.end(), [&](int index) { return index > 0 && static_cast<size_t>(index) <= points.size(); });
		if (!hasValidIndices || indices.size() < (lineIndex ? 2u : 3u))
		{
			messageCallback("Invalid segment index", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, &curve);
			continue;
		}

		if (arcIndex)
		{
			addArc(points[indices[0] - 1], points[indices[1] - 1], points[indices[2] - 1], segments);
		}
		else
		{
			// connected lines are combined into one segment
			if (indices.front() != lastIndex || segments.empty() || segments.back().m_type == CurveSegment::CURVE_TYPE_ARC)
			{
				segments.emplace_back(CurveSegment::CURVE_TYPE_LINE);
				segments.back().m_points.push_back(points[indices.front() - 1]);
			}
			for (size_t ii = 1; ii < indices.size(); ++ii)
			{
				segments.back().m_points.push_back(points[indices[ii] - 1]);
			}
			if (segments.back().m_points.size() > 2)
			{
				segments.back().m_type = CurveSegment::CURVE_TYPE_POLYLINE;
			}
		}
		lastIndex = indices.back();
	}
}

void CurveConverter::addOffsetCurve(const IfcOffsetCurve& curve, std::vector<CurveSegment>& segments)
{
	// ENTITY IfcOffsetCurve ABSTRACT SUPERTYPE OF (ONEOF(IfcOffsetCurve2D, IfcOffsetCurve3D, IfcOffsetCurveByDistances))
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	vec3 axis = VECTOR(0, 0, 1);
	double distance = 0;
	if (const IfcOffsetCurve2D* curve2D = fastDynamicCast<const IfcOffsetCurve2D>(&curve))
	{
		distance = getLength(curve2D->m_Distance, lengthFactor);
	}
	else if (const IfcOffsetCurve3D* curve3D = fastDynamicCast<const IfcOffsetCurve3D>(&curve))
	{
		distance = getLength(curve3D->m_Distance, lengthFactor);
		PointConverter::convertIfcDirection(curve3D->m_RefDirection, axis);
	}
	std::vector<vec3> points = getCurvePoints(curve.m_BasisCurve);
	GeomUtils::removeDuplicates(points, MAX_CONNECTION_DISTANCE);
	if (points.size() > 1)
	{
		segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
		segments.back().m_points = GeomUtils::getOffsetPolyline(points, axis, distance);
	}
}

/// \brief addOffsetCurveByDistances: the offsets are interpolated between the given positions. They are constant before the first and after the last position
void CurveConverter::addOffsetCurveByDistances(const IfcOffsetCurveByDistances& curve, std::vector<CurveSegment>& segments)
{
	const shared_ptr<const AlignmentCurve> alignmentCurve = getAlignmentCurve(curve.m_BasisCurve);
	if (!alignmentCurve || curve.m_OffsetValues.empty())
	{
		return;
	}
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	std::vector<double> distances;
	std::vector<vec3> offsets;
	for (const shared_ptr<IfcPointByDistanceExpression>& offsetValue : curve.m_OffsetValues)
	{
		distances.push_back(getLength(fastDynamicPointerCast<IfcLengthMeasure>(offsetValue->m_DistanceAlong), lengthFactor));
		offsets.push_back(VECTOR(getLength(offsetValue->m_OffsetLongitudinal, lengthFactor), getLength(offsetValue->m_OffsetLateral, lengthFactor), getLength(offsetValue->m_OffsetVertical, lengthFactor)));
	}
	distances.insert(distances.begin(), 0.0);
	offsets.insert(offsets.begin(), vec3(offsets.front()));
	distances.push_back(alignmentCurve->getLength());
	offsets.push_back(vec3(offsets.back()));

	segments.emplace_back(CurveSegment::CURVE_TYPE_POLYLINE);
	std::vector<vec3>& points = segments.back().m_points;
	for (size_t ii = 1; ii < distances.size(); ++ii)
	{
		const double length = distances[ii] - distances[ii - 1];
		if (length > 0)
		{
			std::vector<vec3> partPoints;
			for (const double distance : alignmentCurve->getDistances(distances[ii - 1], distances[ii]))
			{
				partPoints.push_back(alignmentCurve->getMatrix(distance) * (offsets[ii - 1] + (offsets[ii] - offsets[ii - 1]) * ((distance - distances[ii - 1]) / length)));
			}
			appendPoints(partPoints, points);
		}
	}
}

/// \brief getTrim: returns false if begin or end are not defined
bool CurveConverter::getTrim(const IfcTrimmedCurve& curve, Trim& trim) const
{
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	const bool isPointPreferred = curve.m_MasterRepresentation && curve.m_MasterRepresentation->m_enum == IfcTrimmingPreference::ENUM_CARTESIAN;
	const auto getPosition = [&](const std::vector<shared_ptr<IfcTrimmingSelect> >& trimmingSelects, TrimPosition& position)
	{
		// TYPE IfcTrimmingSelect = SELECT( IfcCartesianPoint, IfcParameterValue )
		bool hasPosition = false;
		for (const shared_ptr<IfcTrimmingSelect>& trimmingSelect : trimmingSelects)
		{
			const IfcParameterValue* parameter = fastDynamicCast<IfcParameterValue>(trimmingSelect.get());
			const bool isPoint = !parameter && PointConverter::convertIfcCartesianPoint(fastDynamicPointerCast<IfcCartesianPoint>(trimmingSelect), position.m_point, lengthFactor);
			if (parameter)
			{
				position.m_parameter = parameter->m_value;
			}
			position.m_hasPoint |= isPoint;
			if ((parameter || isPoint) && (!hasPosition || isPoint == isPointPreferred))
			{
				position.m_isPoint = isPoint;
				hasPosition = true;
			}
		}
		return hasPosition;
	};
	const bool hasBegin = getPosition(curve.m_Trim1, trim.m_begin);
	const bool hasEnd = getPosition(curve.m_Trim2, trim.m_end);
	return hasBegin && hasEnd;
}

void CurveConverter::convertIfcEdge(const shared_ptr<IfcEdge>& edge, std::vector<vec3>& points, bool isCompleteLoop)
{
	// ENTITY IfcEdge SUPERTYPE OF (ONEOF(IfcOrientedEdge, IfcEdgeCurve, IfcSubedge))
	if (!edge)
	{
		return;
	}
	if (const IfcOrientedEdge* orientedEdge = fastDynamicCast<IfcOrientedEdge>(edge.get()))
	{
		const RecursionGuard recursionGuard("Curve contains itself");
		const size_t numPointsBefore = points.size();
		convertIfcEdge(orientedEdge->m_EdgeElement, points, isCompleteLoop);
		if (!isTrue(orientedEdge->m_Orientation))
		{
			std::reverse(points.begin() + numPointsBefore, points.end());
		}
		return;
	}

	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	Trim vertices;
	vertices.m_begin.m_isPoint = PointConverter::convertIfcVertex(edge->m_EdgeStart, vertices.m_begin.m_point, lengthFactor);
	vertices.m_end.m_isPoint = PointConverter::convertIfcVertex(edge->m_EdgeEnd, vertices.m_end.m_point, lengthFactor);
	vertices.m_begin.m_hasPoint = vertices.m_begin.m_isPoint;
	vertices.m_end.m_hasPoint = vertices.m_end.m_isPoint;
	const bool hasVertices = vertices.m_begin.m_isPoint && vertices.m_end.m_isPoint;

	const IfcSubedge* subedge = fastDynamicCast<IfcSubedge>(edge.get());
	const IfcEdgeCurve* edgeCurve = fastDynamicCast<IfcEdgeCurve>(subedge ? subedge->m_ParentEdge.get() : edge.get());
	const shared_ptr<IfcCurve> curve = edgeCurve ? edgeCurve->m_EdgeGeometry : shared_ptr<IfcCurve>();
	// A closed edge has only one vertex. An edge between two vertices at the same position has no length, even if its curve is a circle, unless it is the only edge
	const bool isWithoutLength = hasVertices && !isCompleteLoop && edge->m_EdgeStart != edge->m_EdgeEnd && (vertices.m_begin.m_point - vertices.m_end.m_point).length() < m_geom_settings->getEpsilonMergePoints();
	if (isWithoutLength || (hasVertices && isStraight(curve.get())))
	{
		points.push_back(vertices.m_begin.m_point);
		points.push_back(vertices.m_end.m_point);
		return;
	}
	if (!curve)
	{
		return;
	}

	// A circle or a B-spline is trimmed by the vertices. All other curves have their own begin and end, which are usually equal to the vertices
	const bool sense = isTrue(edgeCurve->m_SameSense);
	const bool isTrimmed = hasVertices && (fastDynamicCast<IfcConic>(curve.get()) || fastDynamicCast<IfcBSplineCurve>(curve.get()));
	std::vector<CurveSegment> segments;
	addCurve(curve, isTrimmed ? &vertices : nullptr, sense, segments);
	std::vector<vec3> edgePoints = joinPoints(segments);
	if (hasVertices)
	{
		const bool isBetweenVertices = isTrimmed || edgePoints.size() < 2 || (isConnected(edgePoints.front(), vertices.m_begin.m_point) && isConnected(edgePoints.back(), vertices.m_end.m_point));
		if (!isBetweenVertices)
		{
			edgePoints = getPolylinePart(edgePoints, vertices.m_begin.m_point, vertices.m_end.m_point, true);
		}

		// The end points need to be equal to the end points of the adjacent edges
		edgePoints.resize(std::max(edgePoints.size(), size_t(2)));
		edgePoints.front() = vertices.m_begin.m_point;
		edgePoints.back() = vertices.m_end.m_point;
	}
	points.insert(points.end(), edgePoints.begin(), edgePoints.end());
}

void CurveConverter::convertIfcLoop(const shared_ptr<IfcLoop>& loop, std::vector<vec3>& points)
{
	// ENTITY IfcLoop SUPERTYPE OF (ONEOF(IfcEdgeLoop, IfcPolyLoop, IfcVertexLoop))
	const double eps = m_geom_settings->getEpsilonMergePoints();
	if (const IfcPolyLoop* polyLoop = fastDynamicCast<IfcPolyLoop>(loop.get()))
	{
		m_point_converter->convertIfcCartesianPointVectorSkipDuplicates(polyLoop->m_Polygon, points, eps);
	}
	else if (const IfcEdgeLoop* edgeLoop = fastDynamicCast<IfcEdgeLoop>(loop.get()))
	{
		int numEdges = 0;
		std::vector<vec3> edgePoints;
		for (const shared_ptr<IfcOrientedEdge>& orientedEdge : edgeLoop->m_EdgeList)
		{
			edgePoints.clear();
			convertIfcEdge(orientedEdge, edgePoints, edgeLoop->m_EdgeList.size() == 1);
			if (edgePoints.empty())
			{
				continue;
			}
			if (++numEdges > 1)
			{
				checkDirection(points, edgePoints, numEdges == 2);
			}
			appendPoints(edgePoints, points);
		}
		GeomUtils::removeDuplicates(points, eps);
	}
	else if (const IfcVertexLoop* vertexLoop = fastDynamicCast<IfcVertexLoop>(loop.get()))
	{
		vec3 point;
		if (PointConverter::convertIfcVertex(vertexLoop->m_LoopVertex, point, m_point_converter->getUnitConverter()->getLengthInMeterFactor()))
		{
			points.push_back(point);
		}
	}
	GeomUtils::unClosePolygon(points, eps);
}

shared_ptr<const AlignmentCurve> CurveConverter::getAlignmentCurve(const shared_ptr<IfcCurve>& curve)
{
	std::lock_guard<std::recursive_mutex> lock(m_mutex_alignment_curves);
	const auto it = m_alignment_curves.find(curve.get());
	if (it != m_alignment_curves.end())
	{
		return it->second;
	}
	shared_ptr<const AlignmentCurve> alignmentCurve;
	try
	{
		const RecursionGuard recursionGuard("Curve contains itself");
		alignmentCurve = std::make_shared<AlignmentCurve>(curve, *this);
	}
	catch (const BuildingException& exception)
	{
		messageCallback(exception.what(), StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, curve.get());
	}
	m_alignment_curves[curve.get()] = alignmentCurve;
	return alignmentCurve;
}

void CurveConverter::clearCache()
{
	m_alignment_curves.clear();
}
