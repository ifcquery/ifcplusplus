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

#include <mutex>
#include <unordered_map>
#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include "IncludeCarveHeaders.h"

class AlignmentCurve;
class PlacementConverter;
class PointConverter;
class SplineConverter;

namespace IFC4X3
{
	class IfcBSplineCurve;
	class IfcCompositeCurve;
	class IfcConic;
	class IfcCurve;
	class IfcEdge;
	class IfcIndexedPolyCurve;
	class IfcLine;
	class IfcLoop;
	class IfcOffsetCurve;
	class IfcOffsetCurveByDistances;
	class IfcPolyline;
	class IfcTrimmedCurve;
}

/// \brief CurveConverter: converts curves, edges and loops into points. All functions can be called by several threads at the same time, except clearCache
class IFCQUERY_EXPORT CurveConverter : public StatusCallback
{
public:
	struct CurveSegment
	{
		enum CurveType
		{
			CURVE_TYPE_LINE, CURVE_TYPE_POLYLINE, CURVE_TYPE_ARC, CURVE_TYPE_CIRCLE, CURVE_TYPE_NURBS, CURVE_TYPE_ALIGNMENT
		};
		explicit CurveSegment(CurveType type) : m_type(type) {}
		void reverseOrientation();

		CurveType m_type;
		std::vector<vec3> m_points;
		vec3 arcOrCircleCenter;			// only in case of arc and circle
		vec3 arcOrCircleAxis;
		double arcOrCircleRadius = 0;	// 0 in case of an ellipse
		double arcStartAngle = 0;
		double arcOpeningAngle = 0;		// positive: counter clockwise around the axis
	};

	CurveConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<PlacementConverter>& placement_converter, const shared_ptr<PointConverter>& pc, const shared_ptr<SplineConverter>& sc);
	~CurveConverter() override;

	const shared_ptr<GeometrySettings>& getGeomSettings() const { return m_geom_settings; }
	const shared_ptr<PlacementConverter>& getPlacementConverter() const { return m_placement_converter; }
	const shared_ptr<PointConverter>& getPointConverter() const { return m_point_converter; }
	const shared_ptr<SplineConverter>& getSplineConverter() const { return m_spline_converter; }

	/// Adds the segments of a curve, in the order of the curve
	/// \param senseAgreement: if it is false, the result begins at the end of the curve
	void convertIfcCurve(const shared_ptr<IFC4X3::IfcCurve>& curve, std::vector<CurveSegment>& segments, bool senseAgreement = true);

	/// Returns the points of all segments. The connection of two segments is only one point
	std::vector<vec3> getCurvePoints(const shared_ptr<IFC4X3::IfcCurve>& curve);

	/// Returns the points between two parameters, same as for an IfcTrimmedCurve. The parameters are angles in case of a circle or ellipse, a multiple of the direction vector in case of a line, and the number of lines in case of a polyline
	std::vector<vec3> getCurvePoints(const shared_ptr<IFC4X3::IfcCurve>& curve, double beginParameter, double endParameter);

	/// Same as getCurvePoints, for curves in the xy plane, for example the boundary of a profile
	std::vector<vec2> getCurvePoints2D(const shared_ptr<IFC4X3::IfcCurve>& curve);

	/// Same as getCurvePoints2D, for the boundary of an IfcPolygonalBoundedHalfSpace. Some versions of Revit convert the points of boundaries with arcs from feet to the length unit of the file twice, but the
	/// radius only once, so that the arcs are up to some kilometers away from the other segments. This is corrected if it closes the boundary
	/// \param isCorrected: true if the points were converted twice
	std::vector<vec2> getHalfSpaceBoundary2D(const shared_ptr<IFC4X3::IfcCurve>& curve, bool& isCorrected);

	/// Returns the points of the outer boundary of a profile, and then of each inner boundary. Arcs with the same center get the same number of points
	std::vector<std::vector<vec2> > getBoundaries2D(const shared_ptr<IFC4X3::IfcCurve>& outerCurve, const std::vector<shared_ptr<IFC4X3::IfcCurve> >& innerCurves);

	/// Adds the points from the start to the end of an edge
	/// \param isCompleteLoop: true if the edge is the only one of its loop, so that it begins and ends at the same position
	void convertIfcEdge(const shared_ptr<IFC4X3::IfcEdge>& edge, std::vector<vec3>& points, bool isCompleteLoop = false);

	/// Adds the points of a loop. The first point is not repeated at the end
	void convertIfcLoop(const shared_ptr<IFC4X3::IfcLoop>& loop, std::vector<vec3>& points);

	/// Number of points that replace an arc, including both end points
	int getNumArcPoints(double radius, double openingAngle) const;

	/// Returns an object that computes positions on the curve, or nullptr if the curve is not valid. It is stored until clearCache is called, because usually many objects are placed on the same curve
	shared_ptr<const AlignmentCurve> getAlignmentCurve(const shared_ptr<IFC4X3::IfcCurve>& curve);
	void clearCache();

private:
	/// Position on a curve: a point or a parameter
	struct TrimPosition
	{
		bool m_isPoint = false;		// the point is used, otherwise the parameter
		bool m_hasPoint = false;	// for curves where a parameter can't be used, or only if there is no point
		vec3 m_point;
		double m_parameter = 0;
	};

	/// Part of a curve. It goes from m_begin to m_end, also if this is opposite to the direction of the curve
	struct Trim
	{
		TrimPosition m_begin;
		TrimPosition m_end;
	};

	/// Adds a curve or a part of it
	/// \param trim: nullptr for the complete curve
	/// \param sense: true if the result has the same direction as the curve
	void addCurve(const shared_ptr<IFC4X3::IfcCurve>& curve, const Trim* trim, bool sense, std::vector<CurveSegment>& segments);
	void addBSplineCurve(IFC4X3::IfcBSplineCurve& curve, const Trim* trim, bool sense, std::vector<CurveSegment>& segments);
	void addConic(const IFC4X3::IfcConic& conic, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const;
	void addLine(const IFC4X3::IfcLine& line, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const;
	void addPolyline(const IFC4X3::IfcPolyline& polyline, const Trim* trim, bool sense, std::vector<CurveSegment>& segments) const;

	// Curves that consist of other curves
	void addAlignment(const shared_ptr<IFC4X3::IfcCurve>& curve, std::vector<CurveSegment>& segments);
	void addCompositeCurve(const IFC4X3::IfcCompositeCurve& curve, std::vector<CurveSegment>& segments);
	void addIndexedPolyCurve(IFC4X3::IfcIndexedPolyCurve& curve, std::vector<CurveSegment>& segments);
	void addOffsetCurve(const IFC4X3::IfcOffsetCurve& curve, std::vector<CurveSegment>& segments);
	void addOffsetCurveByDistances(const IFC4X3::IfcOffsetCurveByDistances& curve, std::vector<CurveSegment>& segments);

	void addArc(const vec3& point0, const vec3& point1, const vec3& point2, std::vector<CurveSegment>& segments) const;
	bool getTrim(const IFC4X3::IfcTrimmedCurve& curve, Trim& trim) const;

	shared_ptr<GeometrySettings>	m_geom_settings;
	shared_ptr<PlacementConverter>	m_placement_converter;
	shared_ptr<PointConverter>		m_point_converter;
	shared_ptr<SplineConverter>		m_spline_converter;

	std::unordered_map<const IFC4X3::IfcCurve*, shared_ptr<const AlignmentCurve> > m_alignment_curves;
	std::recursive_mutex			m_mutex_alignment_curves;	// an alignment can be defined by another one
};
