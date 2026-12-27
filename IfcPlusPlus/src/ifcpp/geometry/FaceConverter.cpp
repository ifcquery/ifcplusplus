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

#include <ifcpp/model/BuildingException.h>
#include <ifcpp/model/BuildingObject.h>
#include <ifcpp/IFC4X3/Entities.h>

#include "FaceBuilder.h"
#include "FaceConverter.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "ProfileConverter.h"
#include "RecursionGuard.h"
#include "SplineConverter.h"

using namespace IFC4X3;

namespace
{
	constexpr int NUM_PROFILE_VERTICES_PER_CIRCLE = 128;	// for the profiles of curved surfaces
	constexpr double MIN_CURVE_ANGLE = 1e-3;				// a border with a lower angle is a straight line

	void addClosedPolyline(const std::vector<vec3>& points, shared_ptr<ItemShapeData>& item_data)
	{
		shared_ptr<carve::input::PolylineSetData> polyline = std::make_shared<carve::input::PolylineSetData>();
		polyline->beginPolyline();
		for (const vec3& point : points)
		{
			polyline->addPolylineIndex(static_cast<int>(polyline->addVertex(point)));
		}
		polyline->addPolylineIndex(0);
		item_data->m_polylines.push_back(polyline);
	}

	/// Circle or arc around the z-axis
	std::vector<vec3> getArcPoints(double radius, double startAngle, double deltaAngle, int numPoints, const carve::math::Matrix& position)
	{
		std::vector<vec3> points;
		for (int ii = 0; ii < numPoints; ++ii)
		{
			const double angle = startAngle + ii * deltaAngle;
			points.push_back(position * carve::geom::VECTOR(radius * cos(angle), radius * sin(angle), 0));
		}
		return points;
	}

	void addTransformed(const shared_ptr<ItemShapeData>& source, const carve::math::Matrix& matrix, double eps, shared_ptr<ItemShapeData>& target)
	{
		source->applyTransformToItem(matrix, eps, false);
		target->addItemData(source);
	}

	/// Greatest distance between the points and the surface
	double getMaxDistance(const SurfaceMapping& surface, const std::vector<vec3>& points)
	{
		double maxDistance = 0;
		for (const vec3& point : points)
		{
			vec2 parameters;
			surface.getParameters(point, parameters);
			parameters.x = std::isnan(parameters.x) ? 0.0 : parameters.x;
			parameters.y = std::isnan(parameters.y) ? 0.0 : parameters.y;
			maxDistance = std::max(maxDistance, (surface.getPoint(parameters) - point).length());
		}
		return maxDistance;
	}

	/// Positions of the points on the border of a surface, with the resolution of the surface. All corners of a polyline are included
	std::vector<double> getBorderPositions(const SurfaceMapping::Direction& direction)
	{
		const double begin = direction.parameters.front();
		const double end = direction.parameters.back();
		const double angle = direction.getTotalAngle();
		const int numIntervals = angle > MIN_CURVE_ANGLE ? std::max(static_cast<int>(std::ceil(angle / direction.maxAngle - 0.01)), direction.minNumIntervals) : 1;
		std::vector<double> candidates;
		for (int ii = 1; ii < numIntervals; ++ii)
		{
			candidates.push_back(direction.getParameter(direction.angles.front() + angle * ii / numIntervals));
		}
		for (size_t ii = 1; ii < direction.parameters.size(); ++ii)
		{
			if (direction.parameters[ii] == direction.parameters[ii - 1])
			{
				candidates.push_back(direction.parameters[ii]);
			}
		}
		std::sort(candidates.begin(), candidates.end());

		const double minDistance = 1e-4 * (end - begin);
		std::vector<double> positions(1, begin);
		for (const double position : candidates)
		{
			if (position - positions.back() > minDistance && end - position > minDistance)
			{
				positions.push_back(position);
			}
		}
		positions.push_back(end);
		return positions;
	}

	/// The border of a surface as loops, counter clockwise if they are seen from the side of the surface normal. A surface that is closed in one direction has one loop at each end that is not a pole
	std::vector<std::vector<vec3> > getBorderLoops(const SurfaceMapping& surface)
	{
		const std::vector<double> positions[2] = { getBorderPositions(surface.getDirection(0)), getBorderPositions(surface.getDirection(1)) };
		std::vector<std::vector<vec3> > loops;
		std::vector<vec3> loop;
		for (int side = 0; side < 4; ++side)
		{
			// lower side, right side, upper side, left side
			const int axis = side % 2;
			const std::vector<double>& line = positions[axis];
			vec2 parameters;
			parameters[1 - axis] = side == 0 || side == 3 ? positions[1 - axis].front() : positions[1 - axis].back();
			if (surface.getDirection(1 - axis).period > 0)
			{
				continue;	// both sides are connected
			}
			for (size_t ii = 0; ii + 1 < line.size(); ++ii)
			{
				parameters[axis] = side < 2 ? line[ii] : line[line.size() - 1 - ii];
				loop.push_back(surface.getPoint(parameters));
			}
			if (surface.getDirection(axis).period > 0)
			{
				loops.push_back(loop);
				loop.clear();
			}
		}
		if (!loop.empty())
		{
			loops.push_back(loop);
		}
		if (surface.isMirrored())
		{
			for (std::vector<vec3>& borderLoop : loops)
			{
				std::reverse(borderLoop.begin(), borderLoop.end());
			}
		}
		return loops;
	}
}

FaceConverter::FaceConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<UnitConverter>& uc, const shared_ptr<CurveConverter>& cc, const shared_ptr<Sweeper>& sw, const shared_ptr<ProfileCache>& profile_cache)
	: m_geom_settings(gs), m_unit_converter(uc), m_curve_converter(cc), m_sweeper(sw), m_profile_cache(profile_cache)
{
	const shared_ptr<GeometrySettings> settings = std::make_shared<GeometrySettings>();
	settings->setNumVerticesPerCircleGivenRadius([](double) { return NUM_PROFILE_VERTICES_PER_CIRCLE; });
	const shared_ptr<SplineConverter> splineConverter = std::make_shared<SplineConverter>(settings, cc->getPointConverter());
	m_surface_curve_converter = std::make_shared<CurveConverter>(settings, cc->getPlacementConverter(), cc->getPointConverter(), splineConverter);
}

FaceConverter::~FaceConverter() = default;

void FaceConverter::setMessageTarget(StatusCallback* other)
{
	StatusCallback::setMessageTarget(other);
	m_surface_curve_converter->setMessageTarget(other);
}

void FaceConverter::clearCache()
{
	m_surface_curve_converter->clearCache();
}

carve::math::Matrix FaceConverter::getPosition(const shared_ptr<IfcAxis2Placement3D>& placement) const
{
	return m_curve_converter->getPlacementConverter()->getMatrix(placement);
}

void FaceConverter::convertIfcSurface(const shared_ptr<IfcSurface>& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default)
{
	if (!surface)
	{
		return;
	}
	const RecursionGuard recursionGuard("Surface contains itself");
	switch (surface->classID())
	{
	case IFCPLANE:
	case IFCCYLINDRICALSURFACE:
		addUnlimitedSurface(*dynamic_pointer_cast<IfcElementarySurface>(surface), item_data, plane_span_default);
		break;
	case IFCCURVEBOUNDEDPLANE:
		convertCurveBoundedPlane(*dynamic_pointer_cast<IfcCurveBoundedPlane>(surface), item_data);
		break;
	case IFCCURVEBOUNDEDSURFACE:
		convertCurveBoundedSurface(*dynamic_pointer_cast<IfcCurveBoundedSurface>(surface), item_data, plane_span_default);
		break;
	case IFCRECTANGULARTRIMMEDSURFACE:
		convertRectangularTrimmedSurface(*dynamic_pointer_cast<IfcRectangularTrimmedSurface>(surface), item_data);
		break;
	case IFCSURFACEOFLINEAREXTRUSION:
	case IFCSURFACEOFREVOLUTION:
		convertSweptSurface(dynamic_pointer_cast<IfcSweptSurface>(surface), item_data);
		break;
	default:
		if (!convertUnboundedSurface(surface, item_data))
		{
			messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, surface.get());
		}
	}
}

/// \brief convertUnboundedSurface: converts a complete ball, torus or B-spline surface. Returns false if the surface is not supported or not valid
bool FaceConverter::convertUnboundedSurface(const shared_ptr<IfcSurface>& surface, shared_ptr<ItemShapeData>& item_data)
{
	std::unique_ptr<SurfaceMapping> mapping;
	if (const IfcBSplineSurface* spline = fastDynamicCast<IfcBSplineSurface>(surface.get()))
	{
		// it can be plane too
		bool isNotUsable = false;
		mapping = createSplineMapping(*spline, false, isNotUsable);
		if (mapping)
		{
			mapping->setResolution(*m_geom_settings);
		}
	}
	else
	{
		mapping = createSurfaceMapping(surface, {});
	}
	if (!mapping)
	{
		return false;
	}

	const GeomProcessingParams params(m_geom_settings, surface.get(), this);
	PolyInputCache3D mesh(params.epsMergePoints);
	FaceBuilder faceBuilder(mesh);
	if (!faceBuilder.createCompleteFace(*mapping))
	{
		// the surface has a border
		for (const std::vector<vec3>& loop : getBorderLoops(*mapping))
		{
			faceBuilder.addLoop(loop);
		}
		if (!faceBuilder.createFace(false, mapping.get()))
		{
			return false;
		}
	}
	item_data->addOpenPolyhedron(mesh.m_poly_data, params);
	return true;
}

/// \brief addUnlimitedSurface: a plane is represented by a big rectangle, a cylinder by a circle
void FaceConverter::addUnlimitedSurface(const IfcElementarySurface& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default) const
{
	const carve::math::Matrix position = getPosition(surface.m_Position);
	if (const IfcCylindricalSurface* cylinder = dynamic_cast<const IfcCylindricalSurface*>(&surface))
	{
		if (cylinder->m_Radius)
		{
			const double radius = cylinder->m_Radius->m_value * m_unit_converter->getLengthInMeterFactor();
			const int numPoints = m_geom_settings->getNumVerticesPerCircleWithRadius(radius);
			addClosedPolyline(getArcPoints(radius, 0, 2.0 * M_PI / numPoints, numPoints, position), item_data);
		}
		return;
	}
	const double span = plane_span_default > 0 ? plane_span_default : HALF_SPACE_BOX_SIZE * m_unit_converter->getCustomLengthFactor();
	addClosedPolyline({ position * carve::geom::VECTOR(span, span, 0), position * carve::geom::VECTOR(-span, span, 0), position * carve::geom::VECTOR(-span, -span, 0), position * carve::geom::VECTOR(span, -span, 0) }, item_data);
}

void FaceConverter::convertCurveBoundedPlane(const IfcCurveBoundedPlane& surface, shared_ptr<ItemShapeData>& item_data)
{
	const carve::math::Matrix position = surface.m_BasisSurface ? getPosition(surface.m_BasisSurface->m_Position) : carve::math::Matrix();
	std::vector<shared_ptr<IfcCurve> > boundaries(surface.m_InnerBoundaries);
	boundaries.push_back(surface.m_OuterBoundary);

	GeomProcessingParams params(m_geom_settings, surface.m_OuterBoundary.get(), this);
	PolyInputCache3D mesh(params.epsMergePoints);
	FaceBuilder faceBuilder(mesh);
	std::vector<vec3> loop;
	for (const shared_ptr<IfcCurve>& boundary : boundaries)
	{
		if (boundary)
		{
			loop = m_curve_converter->getCurvePoints(boundary);
			for (vec3& point : loop)
			{
				point = position * point;
			}
			faceBuilder.addLoop(loop);
		}
	}
	if (!faceBuilder.createFace())
	{
		messageCallback("IfcCurveBoundedPlane has no valid boundary", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	item_data->addOpenPolyhedron(mesh.m_poly_data, params);
}

void FaceConverter::convertCurveBoundedSurface(IfcCurveBoundedSurface& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default)
{
	std::vector<std::vector<vec3> > loops;
	for (const shared_ptr<IfcBoundaryCurve>& boundary : surface.m_Boundaries)
	{
		loops.push_back(m_curve_converter->getCurvePoints(boundary));
	}
	if (loops.empty())
	{
		convertIfcSurface(surface.m_BasisSurface, item_data, plane_span_default);
		return;
	}
	if (surface.m_ImplicitOuter && surface.m_ImplicitOuter->m_value)
	{
		messageCallback("The implicit outer boundary of IfcCurveBoundedSurface is not supported", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, &surface);
	}

	GeomProcessingParams params(m_geom_settings, &surface, this);
	PolyInputCache3D mesh(params.epsMergePoints);
	FaceBuilder faceBuilder(mesh);
	for (const std::vector<vec3>& loop : loops)
	{
		faceBuilder.addLoop(loop);
	}
	const std::unique_ptr<SurfaceMapping> mapping = createSurfaceMapping(surface.m_BasisSurface, loops[0]);
	if (!faceBuilder.createFace(false, mapping.get()))
	{
		messageCallback("IfcCurveBoundedSurface has no valid boundary", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, &surface);
		return;
	}
	item_data->addOpenPolyhedron(mesh.m_poly_data, params);
}

void FaceConverter::convertRectangularTrimmedSurface(IfcRectangularTrimmedSurface& surface, shared_ptr<ItemShapeData>& item_data)
{
	const shared_ptr<IfcElementarySurface> basisSurface = dynamic_pointer_cast<IfcElementarySurface>(surface.m_BasisSurface);
	const bool isPlane = basisSurface && basisSurface->classID() == IFCPLANE;
	const bool isCylinder = basisSurface && basisSurface->classID() == IFCCYLINDRICALSURFACE;
	if (!(isPlane || isCylinder) || !surface.m_U1 || !surface.m_U2 || !surface.m_V1 || !surface.m_V2)
	{
		messageCallback("The limits of IfcRectangularTrimmedSurface are only supported for planes and cylinders", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, &surface);
		convertIfcSurface(surface.m_BasisSurface, item_data);
		return;
	}

	// a line (plane) or an arc (cylinder) for the first parameter is moved along the direction of the second parameter
	const double lengthFactor = m_unit_converter->getLengthInMeterFactor();
	const double v1 = surface.m_V1->m_value * lengthFactor;
	const double v2 = surface.m_V2->m_value * lengthFactor;
	std::vector<vec2> line;
	vec3 direction = carve::geom::VECTOR(0, v2 - v1, 0);
	vec3 offset = carve::geom::VECTOR(0, v1, 0);
	if (isCylinder)
	{
		const shared_ptr<IfcPositiveLengthMeasure>& ifcRadius = dynamic_pointer_cast<IfcCylindricalSurface>(basisSurface)->m_Radius;
		const double radius = ifcRadius ? ifcRadius->m_value * lengthFactor : 0.0;
		const double angleFactor = m_unit_converter->getAngleInRadiantFactor(std::max(std::abs(surface.m_U1->m_value), std::abs(surface.m_U2->m_value)));
		double startAngle = surface.m_U1->m_value * angleFactor;
		double endAngle = surface.m_U2->m_value * angleFactor;
		if (surface.m_Usense && !surface.m_Usense->m_value)
		{
			// the surface goes from U1 to U2 in the negative direction
			std::swap(startAngle, endAngle);
		}
		double openingAngle = std::fmod(endAngle - startAngle, 2.0 * M_PI);
		if (openingAngle <= 1e-9)
		{
			openingAngle += 2.0 * M_PI;
		}
		const int numSegments = m_curve_converter->getNumArcPoints(radius, openingAngle) - 1;	// the same as for a curve, so that the points of adjacent edges are equal
		for (const vec3& point : getArcPoints(radius, startAngle, openingAngle / numSegments, numSegments + 1, carve::math::Matrix()))
		{
			line.push_back(carve::geom::VECTOR(point.x, point.y));
		}
		direction = carve::geom::VECTOR(0, 0, v2 - v1);
		offset = carve::geom::VECTOR(0, 0, v1);
	}
	else
	{
		line = { carve::geom::VECTOR(surface.m_U1->m_value * lengthFactor, 0), carve::geom::VECTOR(surface.m_U2->m_value * lengthFactor, 0) };
	}

	const GeomProcessingParams params(m_geom_settings, basisSurface.get(), this);
	shared_ptr<ItemShapeData> trimmedSurface = std::make_shared<ItemShapeData>();
	m_sweeper->extrudeSurface({ line }, false, direction, trimmedSurface, params);
	addTransformed(trimmedSurface, getPosition(basisSurface->m_Position) * carve::math::Matrix::TRANS(offset), params.epsMergePoints, item_data);
}

void FaceConverter::convertSweptSurface(const shared_ptr<IfcSweptSurface>& surface, shared_ptr<ItemShapeData>& item_data)
{
	const shared_ptr<const std::vector<Sweeper::ProfileLoops> > profile = m_profile_cache->getProfile(surface->m_SweptCurve);
	if (profile->empty())
	{
		messageCallback("Swept surface has no profile", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, surface.get());
		return;
	}
	const bool isClosed = surface->m_SweptCurve->classID() != IFCARBITRARYOPENPROFILEDEF;
	const GeomProcessingParams params(m_geom_settings, surface.get(), this);
	shared_ptr<ItemShapeData> sweptSurface = std::make_shared<ItemShapeData>();

	if (const shared_ptr<IfcSurfaceOfLinearExtrusion> extrusion = dynamic_pointer_cast<IfcSurfaceOfLinearExtrusion>(surface))
	{
		vec3 direction = carve::geom::VECTOR(0, 0, 1);
		if (extrusion->m_ExtrudedDirection)
		{
			PointConverter::convertIfcDirection(extrusion->m_ExtrudedDirection, direction);
		}
		const double depth = extrusion->m_Depth ? extrusion->m_Depth->m_value * m_unit_converter->getLengthInMeterFactor() : 1.0;
		for (const Sweeper::ProfileLoops& part : *profile)
		{
			m_sweeper->extrudeSurface(part, isClosed, direction * depth, sweptSurface, params);
		}
	}
	else if (const shared_ptr<IfcSurfaceOfRevolution> revolution = dynamic_pointer_cast<IfcSurfaceOfRevolution>(surface))
	{
		vec3 axisLocation;
		vec3 axisDirection;
		getAxis(*revolution, axisLocation, axisDirection);
		for (const Sweeper::ProfileLoops& part : *profile)
		{
			m_sweeper->revolveSurface(part, isClosed, axisLocation, axisDirection, 2.0 * M_PI, sweptSurface, params);
		}
	}
	addTransformed(sweptSurface, getPosition(surface->m_Position), params.epsMergePoints, item_data);
}

void FaceConverter::getAxis(const IfcSurfaceOfRevolution& surface, vec3& location, vec3& direction) const
{
	direction = carve::geom::VECTOR(0, 0, 1);
	if (!surface.m_AxisPosition)
	{
		return;
	}
	if (const shared_ptr<IfcCartesianPoint> point = dynamic_pointer_cast<IfcCartesianPoint>(surface.m_AxisPosition->m_Location))
	{
		PointConverter::convertIfcCartesianPoint(point, location, m_unit_converter->getLengthInMeterFactor());
	}
	if (surface.m_AxisPosition->m_Axis)
	{
		PointConverter::convertIfcDirection(surface.m_AxisPosition->m_Axis, direction);
	}
}

std::unique_ptr<SurfaceMapping> FaceConverter::createSurfaceMapping(const shared_ptr<IfcSurface>& surface, const std::vector<vec3>& boundary, bool* isNotUsable)
{
	if (!surface || surface->classID() == IFCPLANE)
	{
		return nullptr;
	}
	const double lengthFactor = m_unit_converter->getLengthInMeterFactor();
	const auto getLength = [lengthFactor](const shared_ptr<IfcPositiveLengthMeasure>& length) { return length ? length->m_value * lengthFactor : 0.0; };
	std::unique_ptr<SurfaceMapping> mapping;
	bool isInvalid = false;
	if (const IfcElementarySurface* elementarySurface = fastDynamicCast<IfcElementarySurface>(surface.get()))
	{
		// the profile is in the xz plane
		std::vector<vec3> profile;
		if (const IfcCylindricalSurface* cylinder = fastDynamicCast<const IfcCylindricalSurface>(elementarySurface))
		{
			const double radius = getLength(cylinder->m_Radius);
			profile = { carve::geom::VECTOR(radius, 0, 0), carve::geom::VECTOR(radius, 0, 1) };
		}
		else
		{
			double radius = 0;
			double distance = 0;	// between the axis and the center of the circle
			double angle = M_PI;
			if (const IfcSphericalSurface* sphere = fastDynamicCast<const IfcSphericalSurface>(elementarySurface))
			{
				radius = getLength(sphere->m_Radius);
			}
			else if (const IfcToroidalSurface* torus = fastDynamicCast<const IfcToroidalSurface>(elementarySurface))
			{
				radius = getLength(torus->m_MinorRadius);
				distance = getLength(torus->m_MajorRadius);
				angle = 2.0 * M_PI;
			}
			for (int ii = 0; ii <= NUM_PROFILE_VERTICES_PER_CIRCLE; ++ii)
			{
				const double pointAngle = angle * (static_cast<double>(ii) / NUM_PROFILE_VERTICES_PER_CIRCLE - 0.5);
				profile.push_back(carve::geom::VECTOR(distance + radius * cos(pointAngle), 0, radius * sin(pointAngle)));
			}
		}
		const carve::math::Matrix position = getPosition(elementarySurface->m_Position);
		for (vec3& point : profile)
		{
			point = position * point;
		}
		const vec3 location = position * carve::geom::VECTOR(0, 0, 0);
		mapping = SurfaceMapping::createRevolution(location, position * carve::geom::VECTOR(0, 0, 1) - location, profile);
		isInvalid = !mapping;
	}
	else if (const IfcSweptSurface* sweptSurface = fastDynamicCast<IfcSweptSurface>(surface.get()))
	{
		mapping = createSweptSurfaceMapping(*sweptSurface, boundary, isInvalid);
	}
	else if (const IfcBSplineSurface* spline = fastDynamicCast<IfcBSplineSurface>(surface.get()))
	{
		mapping = createSplineMapping(*spline, true, isInvalid);
	}
	else if (const IfcRectangularTrimmedSurface* trimmedSurface = fastDynamicCast<IfcRectangularTrimmedSurface>(surface.get()))
	{
		// the boundary is inside of the limits, so they are not relevant
		const RecursionGuard recursionGuard("Surface contains itself");
		return createSurfaceMapping(trimmedSurface->m_BasisSurface, boundary, isNotUsable);
	}
	else if (const IfcCurveBoundedSurface* boundedSurface = fastDynamicCast<IfcCurveBoundedSurface>(surface.get()))
	{
		const RecursionGuard recursionGuard("Surface contains itself");
		return createSurfaceMapping(boundedSurface->m_BasisSurface, boundary, isNotUsable);
	}
	else
	{
		isInvalid = surface->classID() != IFCCURVEBOUNDEDPLANE;
	}

	if (mapping)
	{
		mapping->setResolution(*m_geom_settings);
	}
	if (isInvalid && isNotUsable)
	{
		*isNotUsable = true;
	}
	return mapping;
}

std::unique_ptr<SurfaceMapping> FaceConverter::createSweptSurfaceMapping(const IfcSweptSurface& surface, const std::vector<vec3>& boundary, bool& isNotUsable)
{
	// The curve should be in the xy plane, but Revit writes curves with three coordinates
	std::vector<vec3> profile;
	const uint32_t profileClass = surface.m_SweptCurve ? surface.m_SweptCurve->classID() : 0;
	if (profileClass == IFCARBITRARYOPENPROFILEDEF)
	{
		profile = m_surface_curve_converter->getCurvePoints(dynamic_pointer_cast<IfcArbitraryOpenProfileDef>(surface.m_SweptCurve)->m_Curve);
	}
	else if (profileClass == IFCARBITRARYCLOSEDPROFILEDEF)
	{
		profile = m_surface_curve_converter->getCurvePoints(dynamic_pointer_cast<IfcArbitraryClosedProfileDef>(surface.m_SweptCurve)->m_OuterCurve);
	}
	else
	{
		std::vector<ProfileConverter::ProfileLoops> parts;
		ProfileConverter(m_surface_curve_converter).convertIfcProfileDef(surface.m_SweptCurve, parts);
		if (parts.size() != 1 || parts[0].size() != 1)
		{
			isNotUsable = true;
			return nullptr;
		}
		for (const vec2& point : parts[0][0])
		{
			profile.push_back(carve::geom::VECTOR(point.x, point.y, 0));
		}
		profile.push_back(vec3(profile.front()));
	}

	const auto createMapping = [&](const carve::math::Matrix& position) -> std::unique_ptr<SurfaceMapping>
	{
		std::vector<vec3> points;
		for (const vec3& point : profile)
		{
			points.push_back(position * point);
		}
		const vec3 origin = position * carve::geom::VECTOR(0, 0, 0);
		vec3 direction = carve::geom::VECTOR(0, 0, 1);
		if (const IfcSurfaceOfRevolution* revolution = fastDynamicCast<const IfcSurfaceOfRevolution>(&surface))
		{
			vec3 location;
			getAxis(*revolution, location, direction);
			return SurfaceMapping::createRevolution(position * location, position * direction - origin, points);
		}
		if (const IfcSurfaceOfLinearExtrusion* extrusion = fastDynamicCast<const IfcSurfaceOfLinearExtrusion>(&surface))
		{
			if (extrusion->m_ExtrudedDirection)
			{
				PointConverter::convertIfcDirection(extrusion->m_ExtrudedDirection, direction);
			}
			return SurfaceMapping::createExtrusion(position * direction - origin, points);
		}
		return nullptr;
	};
	const carve::math::Matrix position = getPosition(surface.m_Position);
	std::unique_ptr<SurfaceMapping> mapping = createMapping(position);
	// an extruded line is a valid surface, but it is not curved
	isNotUsable = !mapping && (profile.size() < 2 || surface.classID() != IFCSURFACEOFLINEAREXTRUSION);
	if (mapping && profile.front().length2() > 0 && (profile.front() - carve::geom::VECTOR(position._41, position._42, position._43)).length() < 1e-9)
	{
		// The profile curves of ruled faces from Revit are not relative to the position, it only contains the first point of the curve
		std::unique_ptr<SurfaceMapping> mappingWithoutPosition = createMapping(carve::math::Matrix());
		if (mappingWithoutPosition && getMaxDistance(*mappingWithoutPosition, boundary) < getMaxDistance(*mapping, boundary))
		{
			return mappingWithoutPosition;
		}
	}
	return mapping;
}

std::unique_ptr<SurfaceMapping> FaceConverter::createSplineMapping(const IfcBSplineSurface& surface, bool isCurvedOnly, bool& isNotUsable) const
{
	isNotUsable = true;
	SurfaceMapping::SplineSurface spline;
	if (!surface.m_UDegree || !surface.m_VDegree)
	{
		return nullptr;
	}
	spline.degrees[0] = surface.m_UDegree->m_value;
	spline.degrees[1] = surface.m_VDegree->m_value;
	m_curve_converter->getPointConverter()->convertIfcCartesianPointVector2D(surface.m_ControlPointsList, spline.points);
	const auto isDegreeValid = [&spline](int degree) { return degree > 0 && static_cast<size_t>(degree) < spline.points.size(); };
	if (!isDegreeValid(spline.degrees[0]) || !isDegreeValid(spline.degrees[1]))
	{
		return nullptr;		// getKnots would create a huge number of knots
	}
	if (const IfcBSplineSurfaceWithKnots* surfaceWithKnots = fastDynamicCast<const IfcBSplineSurfaceWithKnots>(&surface))
	{
		spline.knots[0] = SplineConverter::getKnots(surfaceWithKnots->m_UKnots, surfaceWithKnots->m_UMultiplicities, spline.points.size() + spline.degrees[0] + 1);
		spline.knots[1] = SplineConverter::getKnots(surfaceWithKnots->m_VKnots, surfaceWithKnots->m_VMultiplicities, spline.points.size() + spline.degrees[1] + 1);
	}
	for (int ii = 0; ii < 2; ++ii)
	{
		// Revit does not write one list for each row, but one list with all points
		spline.numPoints[ii] = static_cast<int>(spline.knots[ii].size()) - spline.degrees[ii] - 1;
	}
	if (const IfcRationalBSplineSurfaceWithKnots* rationalSurface = fastDynamicCast<const IfcRationalBSplineSurfaceWithKnots>(&surface))
	{
		for (const auto& weights : rationalSurface->m_WeightsData)
		{
			spline.weights.insert(spline.weights.end(), weights.begin(), weights.end());
		}
	}
	isNotUsable = !spline.isValid();
	return SurfaceMapping::createSpline(spline, isCurvedOnly);
}

/// \brief convertIfcFace: adds a face to the mesh. Returns false if it has no valid boundary
/// \param loop: temporary data. The memory is used again for the next face
/// \param isSurfaceNotUsable: set to true if the surface of the face is not supported or not valid
bool FaceConverter::convertIfcFace(const IfcFace& face, FaceBuilder& faceBuilder, std::vector<vec3>& loop, bool& isSurfaceNotUsable)
{
	const IfcFaceSurface* faceSurface = fastDynamicCast<const IfcFaceSurface>(&face);
	std::vector<vec3> surfacePoints;
	bool isComplete = faceSurface && !face.m_Bounds.empty();
	for (const shared_ptr<IfcFaceBound>& bound : face.m_Bounds)
	{
		if (bound && bound->m_Bound)
		{
			loop.clear();
			m_curve_converter->convertIfcLoop(bound->m_Bound, loop);
			if (bound->m_Orientation && !bound->m_Orientation->m_value)
			{
				std::reverse(loop.begin(), loop.end());
			}
			faceBuilder.addLoop(loop);
			if (faceSurface)
			{
				surfacePoints.insert(surfacePoints.end(), loop.begin(), loop.end());
				isComplete = isComplete && bound->m_Bound->classID() == IFCVERTEXLOOP;
			}
		}
	}
	if (!faceSurface)
	{
		return faceBuilder.createFace(false, nullptr, true, true);
	}

	const std::unique_ptr<SurfaceMapping> surface = createSurfaceMapping(faceSurface->m_FaceSurface, surfacePoints, &isSurfaceNotUsable);
	const bool isSameSense = !faceSurface->m_SameSense || faceSurface->m_SameSense->m_value;
	if (isComplete && surface)
	{
		// a single point is the boundary of a complete ball or torus
		return faceBuilder.createCompleteFace(*surface, isSameSense);
	}
	return faceBuilder.createFace(false, surface.get(), isSameSense, true);
}

void FaceConverter::convertIfcFaceList(const std::vector<shared_ptr<IfcFace> >& vec_faces, shared_ptr<ItemShapeData> item_data, ShellType st)
{
	GeomProcessingParams params(m_geom_settings, nullptr, this);
	PolyInputCache3D mesh(params.epsMergePoints);
	FaceBuilder faceBuilder(mesh);
	BuildingEntity* approximatedFace = nullptr;
	BuildingEntity* faceWithoutSurface = nullptr;
	std::vector<vec3> loop;
	for (const shared_ptr<IfcFace>& face : vec_faces)
	{
		if (!face)
		{
			continue;
		}
		params.ifc_entity = face.get();
		try
		{
			bool isSurfaceNotUsable = false;
			if (!convertIfcFace(*face, faceBuilder, loop, isSurfaceNotUsable))
			{
				messageCallback("Face has no valid boundary", StatusCallback::MESSAGE_TYPE_MINOR_WARNING, __FUNC__, params.ifc_entity);
			}
			else if (!faceBuilder.isOnSurface() && !approximatedFace)
			{
				approximatedFace = face.get();
			}
			if (isSurfaceNotUsable && !faceWithoutSurface)
			{
				faceWithoutSurface = face.get();
			}
		}
		catch (const std::exception& e)
		{
			// the other faces can be converted anyway
			faceBuilder.clear();
			messageCallback(e.what(), StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, params.ifc_entity);
		}
	}
	if (approximatedFace)
	{
		messageCallback("The boundary of at least one face is not on its surface. It is approximated by triangles between the points of the boundary", StatusCallback::MESSAGE_TYPE_MINOR_WARNING, __FUNC__, approximatedFace);
	}
	if (faceWithoutSurface)
	{
		messageCallback("The surface of at least one face is not supported or not valid. It is approximated by triangles between the points of the boundary", StatusCallback::MESSAGE_TYPE_MINOR_WARNING, __FUNC__, faceWithoutSurface);
	}

	switch (st)
	{
	case OPEN_SHELL:
		item_data->addOpenPolyhedron(mesh.m_poly_data, params);
		break;
	case CLOSED_SHELL:
		item_data->addClosedPolyhedron(mesh.m_poly_data, params);
		break;
	default:
		item_data->addOpenOrClosedPolyhedron(mesh.m_poly_data, params);
	}
}
