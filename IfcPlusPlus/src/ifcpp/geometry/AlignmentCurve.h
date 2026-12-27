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
#include "IncludeCarveHeaders.h"

class CurveConverter;

namespace IFC4X3
{
	class IfcCompositeCurve;
	class IfcCurve;
	class IfcPlacement;
	class IfcSegment;
}

/// \brief AlignmentCurve: position and directions at a distance from the start of a curve. It is used for linear placements, for sectioned solids, and to compute the points of alignment
/// curves: IfcCompositeCurve with segments of the type IfcCurveSegment (horizontal alignment), IfcGradientCurve (with heights), and IfcSegmentedReferenceCurve (with cant). The distance is
/// measured in the horizontal plane. All other curves are replaced by their points, and the distance is the length in space. On circles and arcs, it is the length of the arc, not of the lines.
class IFCQUERY_EXPORT AlignmentCurve
{
public:
	/// Throws a BuildingException if the curve has no valid geometry
	AlignmentCurve(const shared_ptr<IFC4X3::IfcCurve>& curve, CurveConverter& curveConverter);

	/// Returns true if the segments of the curve are of the type IfcCurveSegment
	static bool isAlignment(const IFC4X3::IfcCompositeCurve& curve);

	double getLength() const { return m_length; }

	/// Coordinate system at a distance from the start: the x-axis is the direction of the curve, the y-axis points to the left, and the z-axis upwards.
	/// Before the start and after the end of the curve, it is continued by a straight line
	carve::math::Matrix getMatrix(double distance) const;

	/// Same as getMatrix, for a cross section of a solid. If the curve has a bend at this position, the coordinate system is stretched, so that the solid has the same thickness before and after the bend
	carve::math::Matrix getSectionMatrix(double distance) const;

	/// Returns begin, end (which must not be lower than begin), and all distances in between that are necessary to replace the curve by straight lines. The positions on the curve don't depend on begin and end,
	/// so solids that are adjacent to each other have the same approximation
	std::vector<double> getDistances(double begin, double end) const;

private:
	/// Plane curve, given by its curvature, which is a polynomial of the length along the curve with optional cosine and sine terms. An IfcPolynomialCurve is given by polynomials for x and y
	/// of a parameter that is not the length
	struct PlaneCurve
	{
		double m_curvature[8] = {};		// coefficients for length^0, length^1, ...
		double m_cosineTerm = 0;		// factor for cos(pi * length / m_termLength)
		double m_sineTerm = 0;			// factor for sin(2 * pi * length / m_termLength)
		double m_termLength = 1;
		std::vector<double> m_polynomialX;
		std::vector<double> m_polynomialY;
		bool m_isParameterLength = false;	// the parameter of the polynomials is used as the length

		double getPolynomialSpeed(double parameter) const;
		double getPolynomialLength(double parameter) const;
		double getPolynomialParameter(double length) const;
		double getCurvature(double length) const;
		double getAngle(double length) const;
		vec2 getTangent(double length) const;
		vec2 getVector(double begin, double end) const;
	};

	/// Part of a plane curve, moved to its position. The coordinates are x and y in the horizontal alignment, or distance and height in the vertical alignment and in the cant
	struct Segment
	{
		double m_beginDistance = 0;		// distances from the start of the alignment
		double m_endDistance = 0;
		vec2 m_beginPoint = carve::geom::VECTOR(0, 0);
		vec2 m_rotation = carve::geom::VECTOR(1, 0);	// cosine and sine of the angle between the parent curve and the segment
		double m_parentBegin = 0;		// length on the parent curve at the begin
		double m_parentLength = 0;		// negative if the direction is opposite to the parent curve
		PlaneCurve m_parent;
		double m_endHeight = 0;			// only for cant
		double m_beginTilt = 0;			// only for cant: rotation around the direction of the curve
		double m_endTilt = 0;

		/// \param length: distance from the begin, measured along the segment
		vec2 getPoint(double length) const;
		vec2 getTangent(double length) const;
		double getMaxCurvature() const;
	};

	static std::vector<Segment> createSegments(const std::vector<shared_ptr<IFC4X3::IfcSegment> >& ifcSegments, const CurveConverter& curveConverter);
	static PlaneCurve createParentCurve(const IFC4X3::IfcCurve& curve, double segmentLength, double lengthFactor);
	static void removeShortSegments(std::vector<Segment>& segments);
	static bool isValidCurve(const Segment& segment, const shared_ptr<IFC4X3::IfcPlacement>& endPlacement, bool isVertical, double lengthFactor);
	static bool replaceInvalidCurves(const std::vector<shared_ptr<IFC4X3::IfcSegment> >& ifcSegments, const shared_ptr<IFC4X3::IfcPlacement>& endPoint, bool isVertical, double lengthFactor, std::vector<Segment>& segments);
	void setCantValues(const std::vector<shared_ptr<IFC4X3::IfcSegment> >& ifcSegments, const shared_ptr<IFC4X3::IfcPlacement>& endPoint, double lengthFactor);
	void addDistances(const std::vector<Segment>& segments, int numVerticesPerCircle);
	void addPoints(const std::vector<vec3>& points, double arcLength);
	void getPolylinePosition(double distance, vec3& position, vec3& direction, vec3& bend) const;
	carve::math::Matrix getMatrix(double distance, vec3& bend) const;
	double getHeight(double distance, double& slope) const;

	std::vector<Segment> m_horizontal;		// if it is empty, the curve is given by m_points
	std::vector<Segment> m_vertical;
	std::vector<Segment> m_cant;
	std::vector<vec3> m_points;
	std::vector<double> m_pointDistances;	// distance from the start for each item of m_points
	std::vector<double> m_lineScales;		// length of the line from the previous point, divided by the difference of the distances. It is lower than 1 on arcs
	std::vector<double> m_distances;		// all positions that are necessary to replace the curve by straight lines
	double m_length = 0;
};
