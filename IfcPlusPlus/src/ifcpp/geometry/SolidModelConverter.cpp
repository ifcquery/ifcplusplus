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
#include <limits>
#include <string>
#include <unordered_set>

#include <ifcpp/model/UnitConverter.h>
#include <ifcpp/IFC4X3/Entities.h>

#include "AlignmentCurve.h"
#include "CSG_Adapter.h"
#include "CurveConverter.h"
#include "FaceBuilder.h"
#include "FaceConverter.h"
#include "GeomUtils.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "ProfileCache.h"
#include "RecursionGuard.h"
#include "SolidModelConverter.h"
#include "StylesConverter.h"
#include "Sweeper.h"

using namespace IFC4X3;

namespace
{
	using carve::geom::VECTOR;
	using carve::math::Matrix;
	using MeshSet3 = carve::mesh::MeshSet<3>;

	const double MIN_POINT_DISTANCE = 1e-6;		// [m]
	const size_t MAX_NESTED_BOOLEAN_RESULTS = 10000;
	thread_local GeomUtils::ConversionCounter::State s_booleanCounter;

	// If the plane of a polygonal half space is nearly parallel to the axis of its boundary, the boundary is not projected to the plane
	const double MIN_COS_PRISM_PLANE = 1e-3;

	vec3 getAxis(const Matrix& matrix, int axis) { return VECTOR(matrix.m[axis][0], matrix.m[axis][1], matrix.m[axis][2]); }
	vec3 getTranslation(const Matrix& matrix) { return getAxis(matrix, 3); }
	vec3 rotate(const Matrix& matrix, const vec3& direction) { return getAxis(matrix, 0) * direction.x + getAxis(matrix, 1) * direction.y + getAxis(matrix, 2) * direction.z; }

	/// \brief reflect: mirrors a direction, so that the axis is the bisecting line between the original and the mirrored direction
	vec3 reflect(const vec3& direction, const vec3& axis) { return axis * (2.0 * dot(direction, axis)) - direction; }

	std::vector<vec2> getRectangle(double minX, double minY, double maxX, double maxY)
	{
		return { VECTOR(minX, minY), VECTOR(maxX, minY), VECTOR(maxX, maxY), VECTOR(minX, maxY) };
	}

	std::vector<vec2> getCircle(double radius, int numPoints)
	{
		std::vector<vec2> points;
		for (int ii = 0; ii < numPoints; ++ii)
		{
			const double angle = 2.0 * M_PI * ii / numPoints;
			points.push_back(VECTOR(radius * cos(angle), radius * sin(angle)));
		}
		return points;
	}

	/// \param base: points in the xy plane, counter clockwise
	shared_ptr<carve::input::PolyhedronData> createPyramid(const std::vector<vec2>& base, const vec3& apex)
	{
		shared_ptr<carve::input::PolyhedronData> mesh = std::make_shared<carve::input::PolyhedronData>();
		const int numPoints = static_cast<int>(base.size());
		std::vector<int> bottom;
		for (int ii = 0; ii < numPoints; ++ii)
		{
			mesh->addVertex(VECTOR(base[ii].x, base[ii].y, 0));
			mesh->addFace(ii, (ii + 1) % numPoints, numPoints);
			bottom.push_back(numPoints - 1 - ii);
		}
		mesh->addVertex(apex);
		mesh->addFace(bottom.begin(), bottom.end());
		return mesh;
	}

	std::vector<vec3> getCornerPoints(const carve::geom::aabb<3>& bbox)
	{
		std::vector<vec3> corners;
		for (int ii = 0; ii < 8; ++ii)
		{
			corners.push_back(bbox.pos + VECTOR(ii & 1 ? bbox.extent.x : -bbox.extent.x, ii & 2 ? bbox.extent.y : -bbox.extent.y, ii & 4 ? bbox.extent.z : -bbox.extent.z));
		}
		return corners;
	}

	/// \brief PointMap: adds the points of an indexed face set to a mesh when they are used the first time
	class PointMap
	{
	public:
		PointMap(const List2D<double>& coordinates, const std::vector<int>& pointNumbers, double lengthFactor, PolyInputCache3D& mesh)
			: m_coordinates(coordinates), m_pointNumbers(pointNumbers), m_lengthFactor(lengthFactor), m_mesh(mesh), m_meshIndices(coordinates.size(), NOT_USED)
		{
		}

		/// \param index: index of a point, beginning with 1. Returns false if there is no such point
		bool getMeshIndex(int index, uint32_t& meshIndex)
		{
			if (m_pointNumbers.size() > 0)
			{
				index = index > 0 && static_cast<size_t>(index) <= m_pointNumbers.size() ? m_pointNumbers[index - 1] : 0;
			}
			if (index < 1 || static_cast<size_t>(index) > m_meshIndices.size() || m_coordinates[index - 1].size() < 3)
			{
				++m_numInvalidIndices;
				return false;
			}
			uint32_t& storedIndex = m_meshIndices[index - 1];
			if (storedIndex == NOT_USED)
			{
				const auto point = m_coordinates[index - 1];
				storedIndex = m_mesh.addPoint(VECTOR(point[0] * m_lengthFactor, point[1] * m_lengthFactor, point[2] * m_lengthFactor));
			}
			meshIndex = storedIndex;
			return true;
		}

		template<typename Loop>
		void addLoop(const Loop& loop, FaceBuilder& faceBuilder)
		{
			m_loop.clear();
			for (const int index : loop)
			{
				uint32_t meshIndex = 0;
				if (getMeshIndex(index, meshIndex))
				{
					m_loop.push_back(meshIndex);
				}
			}
			faceBuilder.addLoop(m_loop.data(), m_loop.size());
		}

		size_t m_numInvalidIndices = 0;

	private:
		static constexpr uint32_t NOT_USED = 0xFFFFFFFF;
		const List2D<double>& m_coordinates;
		const std::vector<int>& m_pointNumbers;
		const double m_lengthFactor;
		PolyInputCache3D& m_mesh;
		std::vector<uint32_t> m_meshIndices;
		std::vector<uint32_t> m_loop;
	};

	/// \brief createTextureCorners: returns null if the texture coordinates are not valid
	/// \param triangleNumbers: number of each triangle of the mesh in the face set
	shared_ptr<std::vector<TextureCorner> > createTextureCorners(const IfcTriangulatedFaceSet& faceSet, const IfcIndexedTriangleTextureMap& textureMap, const std::vector<size_t>& triangleNumbers,
		const carve::input::PolyhedronData& mesh)
	{
		const List2D<double>& coordinates = textureMap.m_TexCoords->m_TexCoordsList;
		const List2D<int>& triangles = textureMap.m_TexCoordIndex.size() > 0 ? textureMap.m_TexCoordIndex : faceSet.m_CoordIndex;	// without own indices, each point has a texture coordinate
		const shared_ptr<std::vector<TextureCorner> > corners = std::make_shared<std::vector<TextureCorner> >();
		corners->reserve(triangleNumbers.size() * 3);
		for (size_t face = 0; face < triangleNumbers.size(); ++face)
		{
			for (size_t corner = 0; corner < 3; ++corner)
			{
				const size_t triangle = triangleNumbers[face];
				const int index = triangle < triangles.size() && triangles[triangle].size() > 2 ? triangles[triangle][corner] : 0;
				if (index < 1 || static_cast<size_t>(index) > coordinates.size() || coordinates[index - 1].size() < 2)
				{
					return nullptr;
				}
				const auto coordinate = coordinates[index - 1];
				if (!std::isfinite(coordinate[0]) || !std::isfinite(coordinate[1]))
				{
					return nullptr;
				}
				const int vertex = mesh.faceIndices[face * 4 + 1 + corner];		// the number of corners is stored before each triangle
				corners->push_back({ static_cast<uint32_t>(vertex), static_cast<float>(coordinate[0]), static_cast<float>(coordinate[1]) });
			}
		}
		return corners;
	}

	/// \brief addTextureCorners: replaces the styles that have a texture of the face set by a copy with the texture coordinates. The styles are also used by other items, so they are not changed
	void addTextureCorners(const IfcTriangulatedFaceSet& faceSet, const std::vector<size_t>& triangleNumbers, const carve::input::PolyhedronData& mesh, std::vector<shared_ptr<StyleData> >& styles)
	{
		for (const weak_ptr<IfcIndexedTextureMap>& textureMapWeak : faceSet.m_HasTextures_inverse)
		{
			const shared_ptr<IfcIndexedTriangleTextureMap> textureMap = dynamic_pointer_cast<IfcIndexedTriangleTextureMap>(textureMapWeak.lock());
			if (!textureMap || !textureMap->m_TexCoords)
			{
				continue;
			}
			shared_ptr<std::vector<TextureCorner> > corners;
			for (shared_ptr<StyleData>& style : styles)
			{
				if (!style->m_texture || std::find(textureMap->m_Maps.begin(), textureMap->m_Maps.end(), style->m_texture) == textureMap->m_Maps.end())
				{
					continue;
				}
				if (!corners)
				{
					corners = createTextureCorners(faceSet, *textureMap, triangleNumbers, mesh);
				}
				style = std::make_shared<StyleData>(*style);
				style->m_texture_corners = corners;
			}
		}
	}

	struct CurvePoint
	{
		vec3 point;
		vec3 directionBefore;
		vec3 directionAfter;
	};

	/// \brief getCurvePoints: points of all segments, with the directions of the curve before and after each point
	std::vector<CurvePoint> getCurvePoints(const std::vector<CurveConverter::CurveSegment>& segments)
	{
		std::vector<CurvePoint> curvePoints;
		for (const CurveConverter::CurveSegment& segment : segments)
		{
			std::vector<vec3> points(segment.m_points);
			GeomUtils::removeDuplicates(points, MIN_POINT_DISTANCE);
			const size_t numPoints = points.size();
			if (numPoints < 2)
			{
				continue;
			}
			const size_t begin = curvePoints.size();
			for (size_t ii = 0; ii < numPoints; ++ii)
			{
				const size_t before = ii > 0 ? ii - 1 : 0;
				const size_t after = std::min(ii, numPoints - 2);
				curvePoints.push_back({ points[ii], (points[before + 1] - points[before]).normalized(), (points[after + 1] - points[after]).normalized() });
			}

			if (numPoints > 2 && segment.m_type != CurveConverter::CurveSegment::CURVE_TYPE_LINE && segment.m_type != CurveConverter::CurveSegment::CURVE_TYPE_POLYLINE)
			{
				// tangents of the curve instead of the directions of the first and last line
				const CurvePoint& second = curvePoints[begin + 1];
				const CurvePoint& secondLast = curvePoints[curvePoints.size() - 2];
				curvePoints[begin].directionAfter = reflect((second.directionBefore + second.directionAfter).normalized(), second.directionBefore);
				curvePoints.back().directionBefore = reflect((secondLast.directionBefore + secondLast.directionAfter).normalized(), secondLast.directionAfter);
			}

			if (begin > 0 && (curvePoints[begin].point - curvePoints[begin - 1].point).length2() < MIN_POINT_DISTANCE * MIN_POINT_DISTANCE)
			{
				curvePoints[begin - 1].directionAfter = curvePoints[begin].directionAfter;
				curvePoints.erase(curvePoints.begin() + begin);
			}
		}
		return curvePoints;
	}

	/// \brief findClosestPoint: index of the first point with the lowest distance to the given point
	size_t findClosestPoint(const std::vector<CurvePoint>& curvePoints, size_t begin, const vec3& point)
	{
		size_t closest = begin;
		for (size_t ii = begin + 1; ii < curvePoints.size(); ++ii)
		{
			if ((curvePoints[ii].point - point).length() < (curvePoints[closest].point - point).length() - MIN_POINT_DISTANCE)
			{
				closest = ii;
			}
		}
		return closest;
	}

	/// \brief rotateTo: smallest rotation that turns one direction into another one, applied to a vector
	vec3 rotateTo(const vec3& vector, const vec3& from, const vec3& to)
	{
		const double cosAngle = dot(from, to);
		return cosAngle > -0.999 ? vector - (from + to) * (dot(from + to, vector) / (1.0 + cosAngle)) + to * (2.0 * dot(from, vector)) : vector;
	}

	Matrix createMatrix(const vec3 (&axes)[3], const vec3& origin)
	{
		return Matrix(axes[0].x, axes[1].x, axes[2].x, origin.x, axes[0].y, axes[1].y, axes[2].y, origin.y, axes[0].z, axes[1].z, axes[2].z, origin.z, 0, 0, 0, 1);
	}

	/// \brief getRotation: angle of the rotation between two positions
	/// \param axis: direction of the rotation axis, with the length 1
	double getRotation(const Matrix& first, const Matrix& second, vec3& axis)
	{
		axis = vec3();
		double cosAngle = -0.5;
		for (int ii = 0; ii < 3; ++ii)
		{
			axis += cross(getAxis(first, ii), getAxis(second, ii)) * 0.5;
			cosAngle += dot(getAxis(first, ii), getAxis(second, ii)) * 0.5;
		}
		const double sinAngle = axis.length();
		if (sinAngle < 1e-14)
		{
			return 0;
		}
		axis /= sinAngle;
		return std::atan2(sinAngle, cosAngle);
	}

	/// \brief interpolate: position between two positions, t = 0 is the first one, t = 1 the second one. The rotation angle and the movement are proportional to t
	Matrix interpolate(const Matrix& first, const Matrix& second, double t)
	{
		vec3 rotationAxis;
		const double angle = getRotation(first, second, rotationAxis) * t;
		vec3 axes[3];
		for (int ii = 0; ii < 3; ++ii)
		{
			const vec3 axis = getAxis(first, ii);
			axes[ii] = axis * cos(angle) + cross(rotationAxis, axis) * sin(angle) + rotationAxis * (dot(rotationAxis, axis) * (1.0 - cos(angle)));
		}
		return createMatrix(axes, getTranslation(first) * (1.0 - t) + getTranslation(second) * t);
	}

	MeshBoolean::Operation getOperation(const IfcBooleanOperator& booleanOperator)
	{
		switch (booleanOperator.m_enum)
		{
		case IfcBooleanOperator::ENUM_UNION: return MeshBoolean::Operation::UNION;
		case IfcBooleanOperator::ENUM_INTERSECTION: return MeshBoolean::Operation::INTERSECTION;
		default: return MeshBoolean::Operation::A_MINUS_B;
		}
	}
}

SolidModelConverter::SolidModelConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<PointConverter>& pc, const shared_ptr<CurveConverter>& cc, const shared_ptr<FaceConverter>& fc,
	const shared_ptr<ProfileCache>& pcache, const shared_ptr<Sweeper>& sw, const shared_ptr<StylesConverter>& styles_converter)
	: m_geom_settings(gs), m_point_converter(pc), m_curve_converter(cc), m_face_converter(fc), m_profile_cache(pcache), m_sweeper(sw), m_styles_converter(styles_converter)
{
}

SolidModelConverter::~SolidModelConverter() = default;

void SolidModelConverter::convertIfcSolidModel(const shared_ptr<IfcSolidModel>& solid_model, shared_ptr<ItemShapeData> item_data)
{
	if (const shared_ptr<IfcSweptAreaSolid> sweptAreaSolid = dynamic_pointer_cast<IfcSweptAreaSolid>(solid_model))
	{
		convertIfcSweptAreaSolid(sweptAreaSolid, item_data);
	}
	else if (const shared_ptr<IfcManifoldSolidBrep> brep = dynamic_pointer_cast<IfcManifoldSolidBrep>(solid_model))
	{
		convertIfcManifoldSolidBrep(brep, item_data);
	}
	else if (const shared_ptr<IfcSweptDiskSolid> sweptDiskSolid = dynamic_pointer_cast<IfcSweptDiskSolid>(solid_model))
	{
		convertIfcSweptDiskSolid(sweptDiskSolid, item_data);
	}
	else if (const shared_ptr<IfcSectionedSolidHorizontal> sectionedSolid = dynamic_pointer_cast<IfcSectionedSolidHorizontal>(solid_model))
	{
		convertIfcSectionedSolidHorizontal(sectionedSolid, item_data);
	}
	else if (const shared_ptr<IfcCsgSolid> csgSolid = dynamic_pointer_cast<IfcCsgSolid>(solid_model))
	{
		addOperandStyles(csgSolid->m_TreeRootExpression, *item_data);
		convertIfcBooleanOperand(csgSolid->m_TreeRootExpression, item_data, nullptr);
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, solid_model.get());
	}
}

void SolidModelConverter::convertIfcSweptAreaSolid(const shared_ptr<IfcSweptAreaSolid>& solid, shared_ptr<ItemShapeData>& item_data)
{
	const shared_ptr<const ProfileParts> profile = m_profile_cache->getProfile(solid->m_SweptArea);
	if (profile->empty())
	{
		messageCallback("SweptArea not valid", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, solid.get());
		return;
	}
	const GeomProcessingParams params(m_geom_settings, solid.get(), this);
	shared_ptr<ItemShapeData> solidData = std::make_shared<ItemShapeData>();

	if (const IfcExtrudedAreaSolid* extrusion = dynamic_cast<const IfcExtrudedAreaSolid*>(solid.get()))
	{
		extrudeProfile(*extrusion, *profile, solidData, params);
	}
	else if (const IfcRevolvedAreaSolid* revolution = dynamic_cast<const IfcRevolvedAreaSolid*>(solid.get()))
	{
		revolveProfile(*revolution, *profile, solidData, params);
	}
	else if (const IfcDirectrixCurveSweptAreaSolid* sweptArea = dynamic_cast<const IfcDirectrixCurveSweptAreaSolid*>(solid.get()))
	{
		vec3 direction;
		bool hasDirection = false;
		if (const IfcSurfaceCurveSweptAreaSolid* surfaceCurveSweptArea = dynamic_cast<const IfcSurfaceCurveSweptAreaSolid*>(sweptArea))
		{
			hasDirection = getReferenceDirection(surfaceCurveSweptArea->m_ReferenceSurface, direction);
			if (!hasDirection)
			{
				messageCallback("ReferenceSurface is not supported, the rotation of the profile is derived from the directrix", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, solid.get());
			}
		}
		else if (const IfcFixedReferenceSweptAreaSolid* fixedReferenceSweptArea = dynamic_cast<const IfcFixedReferenceSweptAreaSolid*>(sweptArea))
		{
			hasDirection = fixedReferenceSweptArea->m_FixedReference && PointConverter::convertIfcDirection(fixedReferenceSweptArea->m_FixedReference, direction);
		}
		const bool hasCant = sweptArea->classID() == IFCDIRECTRIXDERIVEDREFERENCESWEPTAREASOLID && sweptArea->m_Directrix && sweptArea->m_Directrix->classID() == IFCSEGMENTEDREFERENCECURVE;
		if (hasDirection && hasCant)
		{
			sweepProfileWithCant(*sweptArea, direction, *profile, solidData, params);
		}
		else
		{
			const std::vector<vec3> curvePoints = getDirectrixPoints(*sweptArea, params);
			for (const Sweeper::ProfileLoops& part : *profile)
			{
				m_sweeper->sweepArea(curvePoints, part, solidData, params, hasDirection ? &direction : nullptr);
			}
		}
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, solid.get());
		return;
	}

	solidData->applyTransformToItem(m_curve_converter->getPlacementConverter()->getMatrix(solid->m_Position), params.epsMergePoints, false);
	item_data->addItemData(solidData);
}

/// \brief getEndProfile: returns the profile at the end of a tapered solid, or nullptr if it doesn't match the profile at the begin
shared_ptr<const SolidModelConverter::ProfileParts> SolidModelConverter::getEndProfile(const shared_ptr<IfcProfileDef>& endProfile, const ProfileParts& profile, const GeomProcessingParams& params)
{
	const shared_ptr<const ProfileParts> result = m_profile_cache->getProfile(endProfile);
	if (result->size() == profile.size() && std::equal(profile.begin(), profile.end(), result->begin(), [](const Sweeper::ProfileLoops& first, const Sweeper::ProfileLoops& second) { return first.size() == second.size(); }))
	{
		return result;
	}
	messageCallback("SweptArea and EndSweptArea don't match, EndSweptArea is ignored", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
	return nullptr;
}

void SolidModelConverter::extrudeProfile(const IfcExtrudedAreaSolid& solid, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params)
{
	vec3 extrusionVector;
	if (!solid.m_Depth || !solid.m_ExtrudedDirection || !PointConverter::convertIfcDirection(solid.m_ExtrudedDirection, extrusionVector))
	{
		messageCallback("Invalid ExtrudedDirection or Depth", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}
	extrusionVector *= solid.m_Depth->m_value * m_point_converter->getUnitConverter()->getLengthInMeterFactor();

	const IfcExtrudedAreaSolidTapered* taperedSolid = dynamic_cast<const IfcExtrudedAreaSolidTapered*>(&solid);
	const shared_ptr<const ProfileParts> endProfile = taperedSolid ? getEndProfile(taperedSolid->m_EndSweptArea, profile, params) : nullptr;
	for (size_t ii = 0; ii < profile.size(); ++ii)
	{
		if (!endProfile || !m_sweeper->connectProfiles({ profile[ii], (*endProfile)[ii] }, { Matrix(), Matrix::TRANS(extrusionVector) }, item_data, params))
		{
			m_sweeper->extrude(profile[ii], extrusionVector, item_data, params);
		}
	}
}

void SolidModelConverter::revolveProfile(const IfcRevolvedAreaSolid& solid, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params)
{
	if (!solid.m_Angle)
	{
		messageCallback("Invalid Angle", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, params.ifc_entity);
		return;
	}
	const shared_ptr<UnitConverter>& unitConverter = m_point_converter->getUnitConverter();
	const double angle = solid.m_Angle->m_value * unitConverter->getAngleInRadiantFactor(solid.m_Angle->m_value);

	vec3 axisLocation;
	vec3 axisDirection = VECTOR(0, 0, 1);
	if (solid.m_Axis)
	{
		if (const shared_ptr<IfcCartesianPoint> location = dynamic_pointer_cast<IfcCartesianPoint>(solid.m_Axis->m_Location))
		{
			PointConverter::convertIfcCartesianPoint(location, axisLocation, unitConverter->getLengthInMeterFactor());
		}
		if (solid.m_Axis->m_Axis)
		{
			PointConverter::convertIfcDirection(solid.m_Axis->m_Axis, axisDirection);
		}
	}
	const IfcRevolvedAreaSolidTapered* taperedSolid = dynamic_cast<const IfcRevolvedAreaSolidTapered*>(&solid);
	const shared_ptr<const ProfileParts> endProfile = taperedSolid ? getEndProfile(taperedSolid->m_EndSweptArea, profile, params) : nullptr;
	for (size_t ii = 0; ii < profile.size(); ++ii)
	{
		m_sweeper->revolve(profile[ii], axisLocation, axisDirection, angle, item_data, params, 0, endProfile ? &(*endProfile)[ii] : nullptr);
	}
}

/// \brief sweepProfileWithCant: moves a profile along an alignment. The x-axis of the profile has the given direction, as far as it is perpendicular to the curve, and is rotated by the cant
void SolidModelConverter::sweepProfileWithCant(const IfcDirectrixCurveSweptAreaSolid& solid, const vec3& referenceDirection, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params)
{
	std::vector<Matrix> positions;
	if (const shared_ptr<const AlignmentCurve> curve = m_curve_converter->getAlignmentCurve(solid.m_Directrix))
	{
		for (const double distance : getDirectrixDistances(solid, *curve, params))
		{
			// coordinates of the reference direction in the coordinate system of the curve without cant
			const Matrix position = curve->getSectionMatrix(distance);
			const vec3 direction = getAxis(position, 0);
			const vec3 left = VECTOR(-direction.y, direction.x, 0).normalized();
			const vec2 xAxis = VECTOR(dot(referenceDirection, left), dot(referenceDirection, cross(direction, left))).normalized();
			positions.push_back(position * Matrix(0, 0, 1, 0, xAxis.x, -xAxis.y, 0, 0, xAxis.y, xAxis.x, 0, 0, 0, 0, 0, 1));
		}
	}
	for (const Sweeper::ProfileLoops& part : profile)
	{
		if (!m_sweeper->connectPlacements(part, positions, item_data, params))
		{
			messageCallback("Swept area: invalid directrix", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		}
	}
}

/// \brief getReferenceDirection: direction of the x-axis of a profile that is moved along a curve on the surface
bool SolidModelConverter::getReferenceDirection(const shared_ptr<IfcSurface>& referenceSurface, vec3& direction) const
{
	const shared_ptr<PlacementConverter>& placementConverter = m_curve_converter->getPlacementConverter();
	const shared_ptr<IfcCurveBoundedPlane> boundedPlane = dynamic_pointer_cast<IfcCurveBoundedPlane>(referenceSurface);
	if (const shared_ptr<IfcPlane> plane = boundedPlane ? boundedPlane->m_BasisSurface : dynamic_pointer_cast<IfcPlane>(referenceSurface))
	{
		direction = getAxis(placementConverter->getMatrix(plane->m_Position), 2);
		return true;
	}
	const shared_ptr<IfcSurfaceOfLinearExtrusion> extrusion = dynamic_pointer_cast<IfcSurfaceOfLinearExtrusion>(referenceSurface);
	if (extrusion && extrusion->m_ExtrudedDirection && PointConverter::convertIfcDirection(extrusion->m_ExtrudedDirection, direction))
	{
		// According to the specification, the x-axis is the normal vector of the surface. But Revit, the main source of such solids, exports profiles with the x-axis opposite to the
		// direction of the extrusion. With the normal vector, pipe bends from Revit would be rotated by 90 degrees compared to the adjacent pipes
		direction = rotate(placementConverter->getMatrix(extrusion->m_Position), direction) * -1.0;
		return true;
	}
	return false;
}

/// \brief getDirectrixDistances: positions between StartParam and EndParam that are necessary to replace the curve by straight lines. The parameters are only used if they are given as a length
std::vector<double> SolidModelConverter::getDirectrixDistances(const IfcDirectrixCurveSweptAreaSolid& solid, const AlignmentCurve& curve, const GeomProcessingParams& params)
{
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	const IfcLengthMeasure* startLength = dynamic_cast<const IfcLengthMeasure*>(solid.m_StartParam.get());
	const IfcLengthMeasure* endLength = dynamic_cast<const IfcLengthMeasure*>(solid.m_EndParam.get());
	const IfcParameterValue* startParameter = dynamic_cast<const IfcParameterValue*>(solid.m_StartParam.get());
	if ((startParameter && startParameter->m_value != 0) || dynamic_cast<const IfcParameterValue*>(solid.m_EndParam.get()))
	{
		messageCallback("StartParam and EndParam are only supported as a length for this directrix. Other values are ignored", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
	}
	const double begin = startLength ? std::max(startLength->m_value * lengthFactor, 0.0) : 0.0;
	const double end = endLength ? std::min(endLength->m_value * lengthFactor, curve.getLength()) : curve.getLength();
	return begin < end ? curve.getDistances(begin, end) : std::vector<double>();
}

std::vector<vec3> SolidModelConverter::getDirectrixPoints(const IfcDirectrixCurveSweptAreaSolid& solid, const GeomProcessingParams& params)
{
	if (!dynamic_cast<const IfcLengthMeasure*>(solid.m_StartParam.get()) && !dynamic_cast<const IfcLengthMeasure*>(solid.m_EndParam.get()))
	{
		return getDirectrixPoints(solid.m_Directrix, dynamic_cast<const IfcParameterValue*>(solid.m_StartParam.get()), dynamic_cast<const IfcParameterValue*>(solid.m_EndParam.get()), params);
	}

	std::vector<vec3> points;
	if (const shared_ptr<const AlignmentCurve> curve = m_curve_converter->getAlignmentCurve(solid.m_Directrix))
	{
		for (const double distance : getDirectrixDistances(solid, *curve, params))
		{
			points.push_back(getTranslation(curve->getMatrix(distance)));
		}
	}
	return points;
}

/// \brief getDirectrixPoints: the parameters of lines, circles and ellipses are used in the same way as in an IfcTrimmedCurve. All other curves are usually complete, and applications use different
/// parameters for the end: 1, the number of segments, the number of points, the sum of the parameter lengths of all segments, or the length of the curve. If the parameters don't match any of them,
/// they can only be a part of the curve. This is supported for polylines. In all other cases, the result is the complete curve, and a message is sent
std::vector<vec3> SolidModelConverter::getDirectrixPoints(const shared_ptr<IfcCurve>& directrix, const IfcParameterValue* startParam, const IfcParameterValue* endParam, const GeomProcessingParams& params)
{
	const double begin = startParam ? startParam->m_value : 0.0;
	const double end = endParam ? endParam->m_value : 0.0;
	if (endParam && (fastDynamicCast<IfcLine>(directrix.get()) || fastDynamicCast<IfcConic>(directrix.get())))
	{
		return m_curve_converter->getCurvePoints(directrix, begin, end);
	}
	const std::vector<vec3> points = m_curve_converter->getCurvePoints(directrix);
	const double range = end - begin;
	if (directrix && directrix->classID() == IFCPOLYLINE && begin > 0 && begin < end && end < static_cast<double>(points.size()) - 1.0 + 1e-6)
	{
		// The begin is not the begin of the polyline, so it is a part. The comparison with the possible ranges of the complete curve would find a single line, because 1 is one of them
		return m_curve_converter->getCurvePoints(directrix, begin, end);
	}
	if (points.empty() || (begin == 0.0 && (!endParam || std::abs(range - 1.0) < 1e-6)))
	{
		return points;
	}

	const shared_ptr<UnitConverter>& unitConverter = m_point_converter->getUnitConverter();
	std::vector<CurveConverter::CurveSegment> segments;
	m_curve_converter->convertIfcCurve(directrix, segments);
	double numLines = 0;
	double lineLength = 0;
	double angles = 0;
	double arcLength = 0;
	for (const CurveConverter::CurveSegment& segment : segments)
	{
		if (segment.m_type == CurveConverter::CurveSegment::CURVE_TYPE_ARC || segment.m_type == CurveConverter::CurveSegment::CURVE_TYPE_CIRCLE)
		{
			angles += std::abs(segment.arcOpeningAngle);
			arcLength += std::abs(segment.arcOpeningAngle) * (segment.m_points.front() - segment.arcOrCircleCenter).length();
			continue;
		}
		for (size_t ii = 1; ii < segment.m_points.size(); ++ii)
		{
			numLines += 1.0;
			lineLength += (segment.m_points[ii] - segment.m_points[ii - 1]).length();
		}
	}
	const double angleFactor = angles > 0 ? unitConverter->getAngleInRadiantFactor(range) : 1.0;
	const double lengthFactor = unitConverter->getLengthInMeterFactor();
	const double completeRanges[] = { static_cast<double>(segments.size()), numLines, numLines + 1.0, numLines + angles / angleFactor, (lineLength + arcLength) / lengthFactor,
		lineLength / lengthFactor + angles / angleFactor, lineLength / lengthFactor + angles };
	const bool isComplete = std::any_of(std::begin(completeRanges), std::end(completeRanges), [&](double completeRange)
	{
		// an arc can also go from 270 to 45 degree
		const double tolerance = 1e-3 * completeRange;
		return std::abs(range - completeRange) < tolerance || std::abs(range + 2.0 * M_PI / angleFactor - completeRange) < tolerance;
	});
	if (!isComplete)
	{
		if (directrix->classID() == IFCPOLYLINE && begin >= 0 && begin < end && end <= numLines)
		{
			return m_curve_converter->getCurvePoints(directrix, begin, end);
		}
		messageCallback("StartParam and EndParam are not supported, the complete curve is used", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
	}
	return points;
}

void SolidModelConverter::convertIfcSweptDiskSolid(const shared_ptr<IfcSweptDiskSolid>& solid, shared_ptr<ItemShapeData>& item_data)
{
	const GeomProcessingParams params(m_geom_settings, solid.get(), this);
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	const double radius = solid->m_Radius ? solid->m_Radius->m_value * lengthFactor : 0.0;
	const double innerRadius = solid->m_InnerRadius ? solid->m_InnerRadius->m_value * lengthFactor : -1.0;

	std::vector<vec3> curvePoints = getDirectrixPoints(solid->m_Directrix, solid->m_StartParam.get(), solid->m_EndParam.get(), params);
	const IfcSweptDiskSolidPolygonal* polygonalSolid = dynamic_cast<const IfcSweptDiskSolidPolygonal*>(solid.get());
	if (polygonalSolid && polygonalSolid->m_FilletRadius)
	{
		// in a closed curve, the begin is a corner, too
		const bool isClosed = curvePoints.size() > 3 && (curvePoints.front() - curvePoints.back()).length2() < MIN_POINT_DISTANCE * MIN_POINT_DISTANCE;
		if (isClosed)
		{
			curvePoints.pop_back();
		}
		const std::vector<double> radii(curvePoints.size(), polygonalSolid->m_FilletRadius->m_value * lengthFactor);
		curvePoints = GeomUtils::roundCorners(curvePoints, radii, isClosed, [this](double arcRadius, double openingAngle) { return m_curve_converter->getNumArcPoints(arcRadius, openingAngle); });
		if (isClosed)
		{
			curvePoints.push_back(vec3(curvePoints.front()));
		}
	}
	m_sweeper->sweepDisk(curvePoints, item_data, params, getNumVerticesOfDisk(*m_geom_settings, radius), radius, innerRadius);
}

int SolidModelConverter::getNumVerticesOfDisk(const GeometrySettings& settings, double radius)
{
	// models can have a huge number of reinforcing bars. With 16 points, the distance to the exact circle is less than 1 mm
	const int numVerticesPerCircle = settings.getNumVerticesPerCircleWithRadius(radius);
	return radius < 0.05 ? std::min(16, numVerticesPerCircle) : numVerticesPerCircle;
}

void SolidModelConverter::convertIfcManifoldSolidBrep(const shared_ptr<IfcManifoldSolidBrep>& brep, shared_ptr<ItemShapeData>& item_data)
{
	if (!brep->m_Outer)
	{
		messageCallback("Brep has no outer shell", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, brep.get());
		return;
	}
	shared_ptr<ItemShapeData> solidData = std::make_shared<ItemShapeData>();
	m_face_converter->convertIfcFaceList(brep->m_Outer->m_CfsFaces, solidData, FaceConverter::CLOSED_SHELL);

	std::vector<shared_ptr<IfcClosedShell> > voids;
	if (const shared_ptr<IfcFacetedBrepWithVoids> facetedBrep = dynamic_pointer_cast<IfcFacetedBrepWithVoids>(brep))
	{
		voids = facetedBrep->m_Voids;
	}
	else if (const shared_ptr<IfcAdvancedBrepWithVoids> advancedBrep = dynamic_pointer_cast<IfcAdvancedBrepWithVoids>(brep))
	{
		voids = advancedBrep->m_Voids;
	}
	if (voids.size() > 0)
	{
		ItemShapeData voidData;
		for (const shared_ptr<IfcClosedShell>& shell : voids)
		{
			if (shell)
			{
				shared_ptr<ItemShapeData> shellData = std::make_shared<ItemShapeData>();
				m_face_converter->convertIfcFaceList(shell->m_CfsFaces, shellData, FaceConverter::CLOSED_SHELL);
				voidData.addItemData(shellData);
			}
		}
		computeBoolean(*solidData, voidData, MeshBoolean::Operation::A_MINUS_B, GeomProcessingParams(m_geom_settings, brep.get(), this));
	}
	item_data->addItemData(solidData);
}

/// \brief addOperandStyles: adds the styles of an operand. They have a lower priority than the existing styles: the last style in the list is used
void SolidModelConverter::addOperandStyles(const shared_ptr<IfcBooleanOperand>& operand, ItemShapeData& item_data)
{
	if (operand && m_geom_settings->handleStyledItems())
	{
		std::vector<shared_ptr<StyleData> > styles;
		m_styles_converter->convertRepresentationStyle(operand, styles);
		item_data.m_styles.insert(item_data.m_styles.begin(), styles.begin(), styles.end());
	}
}

void SolidModelConverter::convertIfcBooleanResult(const shared_ptr<IfcBooleanResult>& bool_result, shared_ptr<ItemShapeData> item_data)
{
	const RecursionGuard recursionGuard("IfcBooleanResult contains itself, or has too many levels");
	const GeomUtils::ConversionCounter conversionCounter(s_booleanCounter, MAX_NESTED_BOOLEAN_RESULTS, "IfcBooleanResult has too many nested operations");

	// Find all operations, beginning with the last one. The first operand of an operation is the result of the operation before
	std::vector<shared_ptr<IfcBooleanResult> > results;
	std::unordered_set<const IfcBooleanResult*> visitedResults;
	shared_ptr<IfcBooleanOperand> firstOperand;
	for (shared_ptr<IfcBooleanResult> result = bool_result; result; result = dynamic_pointer_cast<IfcBooleanResult>(firstOperand))
	{
		if (!visitedResults.insert(result.get()).second)
		{
			throw BuildingException("IfcBooleanResult contains itself", __FUNC__);
		}
		if (result->m_Operator && result->m_SecondOperand)
		{
			results.push_back(result);
		}
		if (!result->m_Operator || !result->m_FirstOperand || !result->m_SecondOperand)
		{
			messageCallback("Invalid IfcBooleanOperator or IfcBooleanOperand", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, result.get());
		}
		firstOperand = result->m_FirstOperand;
		addOperandStyles(firstOperand, *item_data);
	}
	if (!firstOperand)
	{
		return;
	}

	shared_ptr<ItemShapeData> firstData = std::make_shared<ItemShapeData>();
	convertIfcBooleanOperand(firstOperand, firstData, nullptr);
	while (results.size() > 0)
	{
		// If a solid is clipped several times, or if several solids are added, the second operands are collected, so that the solid is processed only once
		const MeshBoolean::Operation operation = getOperation(*results.back()->m_Operator);
		const BuildingEntity* lastResult = nullptr;
		shared_ptr<ItemShapeData> secondData = std::make_shared<ItemShapeData>();
		do
		{
			convertIfcBooleanOperand(results.back()->m_SecondOperand, secondData, firstData);
			lastResult = results.back().get();
			results.pop_back();
		} while (operation != MeshBoolean::Operation::INTERSECTION && results.size() > 0 && getOperation(*results.back()->m_Operator) == operation);
		computeBoolean(*firstData, *secondData, operation, GeomProcessingParams(m_geom_settings, const_cast<BuildingEntity*>(lastResult), this));
	}
	item_data->m_styles.insert(item_data->m_styles.begin(), firstData->m_styles.begin(), firstData->m_styles.end());
	firstData->m_styles.clear();
	item_data->addItemData(firstData);
}

void SolidModelConverter::computeBoolean(ItemShapeData& firstOperand, const ItemShapeData& secondOperand, MeshBoolean::Operation operation, const GeomProcessingParams& params)
{
	std::vector<shared_ptr<MeshSet3> > secondMeshSets(secondOperand.m_meshsets);
	secondMeshSets.insert(secondMeshSets.end(), secondOperand.m_meshsets_open.begin(), secondOperand.m_meshsets_open.end());
	if (secondMeshSets.empty())
	{
		messageCallback("Boolean operation: second operand has no geometry", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		return;
	}

	if (operation == MeshBoolean::Operation::UNION)
	{
		// the result is one mesh set
		secondMeshSets.insert(secondMeshSets.begin(), firstOperand.m_meshsets_open.begin(), firstOperand.m_meshsets_open.end());
		secondMeshSets.insert(secondMeshSets.begin(), firstOperand.m_meshsets.begin(), firstOperand.m_meshsets.end());
		shared_ptr<MeshSet3> result = secondMeshSets[0];
		secondMeshSets.erase(secondMeshSets.begin());
		CSG_Adapter::computeCSG(result, secondMeshSets, operation, params);
		firstOperand.m_meshsets.clear();
		firstOperand.m_meshsets_open.clear();
		if (result)
		{
			(result->isClosed() ? firstOperand.m_meshsets : firstOperand.m_meshsets_open).push_back(result);
		}
		return;
	}

	if (operation == MeshBoolean::Operation::INTERSECTION && secondMeshSets.size() > 1)
	{
		// the second operand is the union of its parts
		const std::vector<shared_ptr<MeshSet3> > otherParts(secondMeshSets.begin() + 1, secondMeshSets.end());
		secondMeshSets.resize(1);
		CSG_Adapter::computeCSG(secondMeshSets[0], otherParts, MeshBoolean::Operation::UNION, params);
	}

	CSG_Adapter::computeCSG(firstOperand, secondMeshSets, operation, params);
}

void SolidModelConverter::convertIfcBooleanOperand(const shared_ptr<IfcBooleanOperand>& operand, shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& other_operand)
{
	if (const shared_ptr<IfcHalfSpaceSolid> halfSpace = dynamic_pointer_cast<IfcHalfSpaceSolid>(operand))
	{
		convertIfcHalfSpaceSolid(halfSpace, item_data, other_operand);
	}
	else if (const shared_ptr<IfcSolidModel> solidModel = dynamic_pointer_cast<IfcSolidModel>(operand))
	{
		convertIfcSolidModel(solidModel, item_data);
	}
	else if (const shared_ptr<IfcBooleanResult> booleanResult = dynamic_pointer_cast<IfcBooleanResult>(operand))
	{
		convertIfcBooleanResult(booleanResult, item_data);
	}
	else if (const shared_ptr<IfcCsgPrimitive3D> primitive = dynamic_pointer_cast<IfcCsgPrimitive3D>(operand))
	{
		convertIfcCsgPrimitive3D(primitive, item_data);
	}
	else if (const shared_ptr<IfcTessellatedFaceSet> faceSet = dynamic_pointer_cast<IfcTessellatedFaceSet>(operand))
	{
		convertTesselatedItem(faceSet, item_data);
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, operand.get());
	}
}

void SolidModelConverter::convertIfcCsgPrimitive3D(const shared_ptr<IfcCsgPrimitive3D>& csg_primitive, shared_ptr<ItemShapeData> item_data)
{
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	const auto getLength = [lengthFactor](const shared_ptr<IfcPositiveLengthMeasure>& measure) { return measure ? measure->m_value * lengthFactor : 0.0; };
	const GeomProcessingParams params(m_geom_settings, csg_primitive.get(), this);
	shared_ptr<ItemShapeData> primitiveData = std::make_shared<ItemShapeData>();

	if (const shared_ptr<IfcBlock> block = dynamic_pointer_cast<IfcBlock>(csg_primitive))
	{
		m_sweeper->extrude({ getRectangle(0, 0, getLength(block->m_XLength), getLength(block->m_YLength)) }, VECTOR(0, 0, getLength(block->m_ZLength)), primitiveData, params);
	}
	else if (const shared_ptr<IfcRightCircularCylinder> cylinder = dynamic_pointer_cast<IfcRightCircularCylinder>(csg_primitive))
	{
		const double radius = getLength(cylinder->m_Radius);
		m_sweeper->extrude({ getCircle(radius, m_geom_settings->getNumVerticesPerCircleWithRadius(radius)) }, VECTOR(0, 0, getLength(cylinder->m_Height)), primitiveData, params);
	}
	else if (const shared_ptr<IfcRightCircularCone> cone = dynamic_pointer_cast<IfcRightCircularCone>(csg_primitive))
	{
		const double radius = getLength(cone->m_BottomRadius);
		primitiveData->addClosedPolyhedron(createPyramid(getCircle(radius, m_geom_settings->getNumVerticesPerCircleWithRadius(radius)), VECTOR(0, 0, getLength(cone->m_Height))), params);
	}
	else if (const shared_ptr<IfcRectangularPyramid> pyramid = dynamic_pointer_cast<IfcRectangularPyramid>(csg_primitive))
	{
		const double lengthX = getLength(pyramid->m_XLength);
		const double lengthY = getLength(pyramid->m_YLength);
		primitiveData->addClosedPolyhedron(createPyramid(getRectangle(0, 0, lengthX, lengthY), VECTOR(0.5 * lengthX, 0.5 * lengthY, getLength(pyramid->m_Height))), params);
	}
	else if (const shared_ptr<IfcSphere> sphere = dynamic_pointer_cast<IfcSphere>(csg_primitive))
	{
		// rotate a half circle around the y-axis, then turn the poles to the z-axis
		const double radius = getLength(sphere->m_Radius);
		const int numVerticesPerCircle = m_geom_settings->getNumVerticesPerCircleWithRadius(radius);
		const int numSegments = std::max(3, numVerticesPerCircle / 2);
		std::vector<vec2> halfCircle;
		for (int ii = 0; ii <= numSegments; ++ii)
		{
			halfCircle.push_back(VECTOR(radius * sin(M_PI * ii / numSegments), radius * cos(M_PI * ii / numSegments)));
		}
		m_sweeper->revolve({ halfCircle }, vec3(), VECTOR(0, 1, 0), 2.0 * M_PI, primitiveData, params, numVerticesPerCircle);
		primitiveData->applyTransformToItem(Matrix(1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1), params.epsMergePoints, false);
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, csg_primitive.get());
		return;
	}

	primitiveData->applyTransformToItem(m_curve_converter->getPlacementConverter()->getMatrix(csg_primitive->m_Position), params.epsMergePoints, false);
	item_data->addItemData(primitiveData);
}

void SolidModelConverter::convertIfcHalfSpaceSolid(const shared_ptr<IfcHalfSpaceSolid>& half_space_solid, shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& other_operand)
{
	const shared_ptr<IfcPlane> basePlane = dynamic_pointer_cast<IfcPlane>(half_space_solid->m_BaseSurface);
	if (!basePlane)
	{
		messageCallback("Half space: only a plane is supported as base surface", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, half_space_solid.get());
		return;
	}
	const GeomProcessingParams params(m_geom_settings, half_space_solid.get(), this);
	const shared_ptr<PlacementConverter>& placementConverter = m_curve_converter->getPlacementConverter();
	const Matrix planePosition = placementConverter->getMatrix(basePlane->m_Position);
	const vec3 planeOrigin = getTranslation(planePosition);

	// If the agreement flag is true, the normal vector of the plane points away from the solid
	const bool agreement = !half_space_solid->m_AgreementFlag || half_space_solid->m_AgreementFlag->m_value;
	const vec3 solidDirection = getAxis(planePosition, 2) * (agreement ? -1.0 : 1.0);

	// The solid only needs to cover the other operand
	const double defaultSize = HALF_SPACE_BOX_SIZE * m_point_converter->getUnitConverter()->getCustomLengthFactor();
	carve::geom::aabb<3> bbox(planeOrigin, VECTOR(defaultSize, defaultSize, defaultSize));
	if (other_operand)
	{
		carve::geom::aabb<3> bboxOperand;
		std::unordered_set<ItemShapeData*> setVisited;
		other_operand->computeItemBoundingBox(bboxOperand, setVisited);
		if (!bboxOperand.isEmpty())
		{
			bbox = bboxOperand;
		}
	}
	const std::vector<vec3> corners = getCornerPoints(bbox);
	const double radius = bbox.extent.length();
	const double margin = 0.2 * radius;

	const auto createBox = [&]()
	{
		double depth = 0;
		for (const vec3& corner : corners)
		{
			depth = std::max(depth, dot(corner - planeOrigin, solidDirection));
		}
		const double x = dot(bbox.pos - planeOrigin, getAxis(planePosition, 0));
		const double y = dot(bbox.pos - planeOrigin, getAxis(planePosition, 1));
		const double size = radius + margin;
		shared_ptr<ItemShapeData> box = std::make_shared<ItemShapeData>();
		m_sweeper->extrude({ getRectangle(x - size, y - size, x + size, y + size) }, VECTOR(0, 0, agreement ? -depth - margin : depth + margin), box, params);
		box->applyTransformToItem(planePosition, params.epsMergePoints, false);
		return box;
	};

	const shared_ptr<IfcPolygonalBoundedHalfSpace> polygonalHalfSpace = dynamic_pointer_cast<IfcPolygonalBoundedHalfSpace>(half_space_solid);
	if (!polygonalHalfSpace)
	{
		// the enclosing box of an IfcBoxedHalfSpace is only a hint for the size
		item_data->addItemData(createBox());
		return;
	}

	// The boundary is extruded along the z-axis of its position
	bool isCorrected = false;
	std::vector<vec2> polygon = m_curve_converter->getHalfSpaceBoundary2D(polygonalHalfSpace->m_PolygonalBoundary, isCorrected);
	if (isCorrected)
	{
		messageCallback("The points of the boundary of the half space were converted from feet twice. This is corrected", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, half_space_solid.get());
	}
	GeomUtils::simplifyClosedPolygon(polygon, params.epsMergePoints);
	const Matrix prismPosition = placementConverter->getMatrix(polygonalHalfSpace->m_Position);
	const vec3 prismOrigin = getTranslation(prismPosition);
	const vec3 prismAxis = getAxis(prismPosition, 2);
	double minHeight = std::numeric_limits<double>::max();
	double maxHeight = std::numeric_limits<double>::lowest();
	for (const vec3& corner : corners)
	{
		const double height = dot(corner - prismOrigin, prismAxis);
		minHeight = std::min(minHeight, height);
		maxHeight = std::max(maxHeight, height);
	}

	shared_ptr<ItemShapeData> prism = std::make_shared<ItemShapeData>();
	const double cosAngle = dot(solidDirection, prismAxis);
	if (std::abs(cosAngle) < MIN_COS_PRISM_PLANE)
	{
		m_sweeper->connectPlacements({ polygon }, { Matrix::TRANS(VECTOR(0, 0, minHeight - margin)), Matrix::TRANS(VECTOR(0, 0, maxHeight + margin)) }, prism, params);
		prism->applyTransformToItem(prismPosition, params.epsMergePoints, false);
		computeBoolean(*prism, *createBox(), MeshBoolean::Operation::INTERSECTION, params);
	}
	else
	{
		// the prism begins at the plane, where z = height + slopeX*x + slopeY*y
		const double height = dot(solidDirection, planeOrigin - prismOrigin) / cosAngle;
		const double slopeX = -dot(solidDirection, getAxis(prismPosition, 0)) / cosAngle;
		const double slopeY = -dot(solidDirection, getAxis(prismPosition, 1)) / cosAngle;
		for (const vec2& point : polygon)
		{
			const double planeHeight = height + slopeX * point.x + slopeY * point.y;
			minHeight = std::min(minHeight, planeHeight);
			maxHeight = std::max(maxHeight, planeHeight);
		}
		const Matrix beginPosition(1, 0, 0, 0, 0, 1, 0, 0, slopeX, slopeY, 1, height, 0, 0, 0, 1);
		const Matrix endPosition = Matrix::TRANS(VECTOR(0, 0, cosAngle > 0 ? maxHeight + margin : minHeight - margin));
		m_sweeper->connectPlacements({ polygon }, { beginPosition, endPosition }, prism, params);
		prism->applyTransformToItem(prismPosition, params.epsMergePoints, false);
	}
	item_data->addItemData(prism);
}

void SolidModelConverter::convertTesselatedItem(const shared_ptr<IfcTessellatedItem>& tessellatedItem, shared_ptr<ItemShapeData>& item_data)
{
	const shared_ptr<IfcTessellatedFaceSet> faceSet = dynamic_pointer_cast<IfcTessellatedFaceSet>(tessellatedItem);
	if (!faceSet || !faceSet->m_Coordinates)
	{
		messageCallback("Tessellated item without coordinates", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, tessellatedItem.get());
		return;
	}
	const GeomProcessingParams params(m_geom_settings, faceSet.get(), this);
	const double lengthFactor = m_point_converter->getUnitConverter()->getLengthInMeterFactor();
	const List2D<double>& coordinates = faceSet->m_Coordinates->m_CoordList;
	PolyInputCache3D mesh(params.epsMergePoints);
	shared_ptr<IfcBoolean> isClosed;
	size_t numInvalidIndices = 0;

	if (const shared_ptr<IfcPolygonalFaceSet> polygonalFaceSet = dynamic_pointer_cast<IfcPolygonalFaceSet>(faceSet))
	{
		PointMap pointMap(coordinates, polygonalFaceSet->m_PnIndex, lengthFactor, mesh);
		FaceBuilder faceBuilder(mesh);
		for (const shared_ptr<IfcIndexedPolygonalFace>& face : polygonalFaceSet->m_Faces)
		{
			if (!face)
			{
				continue;
			}
			pointMap.addLoop(face->m_CoordIndex, faceBuilder);
			if (const IfcIndexedPolygonalFaceWithVoids* faceWithVoids = fastDynamicCast<IfcIndexedPolygonalFaceWithVoids>(face.get()))
			{
				for (const auto innerLoop : faceWithVoids->m_InnerCoordIndices)
				{
					pointMap.addLoop(innerLoop, faceBuilder);
				}
			}
			faceBuilder.createFace();
		}
		isClosed = polygonalFaceSet->m_Closed;
		numInvalidIndices = pointMap.m_numInvalidIndices;
	}
	else if (const shared_ptr<IfcTriangulatedFaceSet> triangulatedFaceSet = dynamic_pointer_cast<IfcTriangulatedFaceSet>(faceSet))
	{
		// triangles of a terrain model are holes if they have a negative flag
		const IfcTriangulatedIrregularNetwork* network = dynamic_cast<const IfcTriangulatedIrregularNetwork*>(triangulatedFaceSet.get());
		const List2D<int>& triangles = triangulatedFaceSet->m_CoordIndex;
		PointMap pointMap(coordinates, triangulatedFaceSet->m_PnIndex, lengthFactor, mesh);
		mesh.m_poly_data->reserveFaces(static_cast<int>(triangles.size()), 3);
		const bool hasTextures = !triangulatedFaceSet->m_HasTextures_inverse.empty();
		std::vector<size_t> triangleNumbers;	// only with textures
		for (size_t ii = 0; ii < triangles.size(); ++ii)
		{
			const auto triangle = triangles[ii];
			const bool isHole = network && ii < network->m_Flags.size() && network->m_Flags[ii] < 0;
			uint32_t indices[3];
			if (!isHole && triangle.size() > 2 && pointMap.getMeshIndex(triangle[0], indices[0]) && pointMap.getMeshIndex(triangle[1], indices[1]) && pointMap.getMeshIndex(triangle[2], indices[2]))
			{
				mesh.addFaceCheckIndexes(indices[0], indices[1], indices[2]);
				if (hasTextures)
				{
					triangleNumbers.resize(mesh.m_poly_data->faceCount, ii);	// a triangle without area was not added
				}
			}
		}
		if (hasTextures)
		{
			addTextureCorners(*triangulatedFaceSet, triangleNumbers, *mesh.m_poly_data, item_data->m_styles);
		}
		isClosed = triangulatedFaceSet->m_Closed;
		numInvalidIndices = pointMap.m_numInvalidIndices;
	}
	else
	{
		messageCallback("Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, tessellatedItem.get());
		return;
	}

	if (numInvalidIndices > 0)
	{
		messageCallback("Tessellated item has " + std::to_string(numInvalidIndices) + " invalid point indices", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, tessellatedItem.get());
	}
	if (isClosed && isClosed->m_value)
	{
		item_data->addClosedPolyhedron(mesh.m_poly_data, params);
	}
	else
	{
		item_data->addOpenOrClosedPolyhedron(mesh.m_poly_data, params);
	}
}

/// \brief getCrossSections: returns the profiles of a sectioned solid, with the same numbers of points in all cross sections. The first index of the result is the part of the profile, and the second
/// one the cross section. The result is empty if the profiles are not valid
std::vector<SolidModelConverter::ProfileParts> SolidModelConverter::getCrossSections(const std::vector<shared_ptr<IfcProfileDef> >& crossSections, size_t numSections, const GeomProcessingParams& params)
{
	std::vector<ProfileParts> parts;
	for (size_t ii = 0; ii < numSections; ++ii)
	{
		const shared_ptr<const ProfileParts> profile = m_profile_cache->getProfile(crossSections[ii]);
		if (profile->empty())
		{
			messageCallback("Sectioned solid: invalid cross section", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, params.ifc_entity);
			return {};
		}
		parts.resize(std::max(parts.size(), profile->size()));
		for (size_t jj = 0; jj < profile->size(); ++jj)
		{
			parts[jj].push_back((*profile)[jj]);
		}
	}
	for (ProfileParts& part : parts)
	{
		if (part.size() != numSections || !Sweeper::matchProfiles(part))
		{
			messageCallback("Sectioned solid: the cross sections have different numbers of boundaries", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, params.ifc_entity);
			return {};
		}
	}
	return parts;
}

void SolidModelConverter::convertIfcSectionedSolidHorizontal(const shared_ptr<IfcSectionedSolidHorizontal>& solid, shared_ptr<ItemShapeData>& item_data)
{
	const shared_ptr<const AlignmentCurve> curve = m_curve_converter->getAlignmentCurve(solid->m_Directrix);
	const size_t numSections = std::min(solid->m_CrossSections.size(), solid->m_CrossSectionPositions.size());
	if (!curve || numSections < 2)
	{
		messageCallback("IfcSectionedSolidHorizontal: invalid directrix or cross sections", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, solid.get());
		return;
	}
	const GeomProcessingParams params(m_geom_settings, solid.get(), this);
	const std::vector<ProfileParts> crossSections = getCrossSections(solid->m_CrossSections, numSections, params);

	// The normal vector of a profile is the direction of the curve, its x-axis points to the left, and its y-axis upwards
	const Matrix profileToCurve(0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1);
	const shared_ptr<PlacementConverter>& placementConverter = m_curve_converter->getPlacementConverter();
	std::vector<Matrix> positions;
	std::vector<double> sections;	// cross section at each position. The numbers between two cross sections are the ratio for the interpolation
	double previousDistance = 0;
	Matrix previousOffset;		// position of the previous profile in the coordinate system of the curve
	double radius = 0;			// of the profiles around the curve
	for (const ProfileParts& part : crossSections)
	{
		for (const Sweeper::ProfileLoops& loops : part)
		{
			for (const std::vector<vec2>& loop : loops)
			{
				for (const vec2& point : loop)
				{
					radius = std::max(radius, point.length());
				}
			}
		}
	}
	const double maxRotation = 2.0 * M_PI / m_geom_settings->getNumVerticesPerCircleWithRadius(radius);
	for (size_t ii = 0; ii < numSections; ++ii)
	{
		const Matrix position = placementConverter->getMatrix(solid->m_CrossSectionPositions[ii]) * profileToCurve;
		const double distance = placementConverter->getDistanceAlongCurve(solid->m_CrossSectionPositions[ii]);
		Matrix curvePositionInverse;
		GeomUtils::computeInverse(curve->getMatrix(distance), curvePositionInverse);
		const Matrix offset = curvePositionInverse * position;
		if (ii > 0)
		{
			if (distance < previousDistance)
			{
				messageCallback("IfcSectionedSolidHorizontal: invalid order of cross sections", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, solid.get());
				return;
			}

			// The solid follows the curve between the cross sections. If they are rotated around the curve, more positions can be necessary
			vec3 axis;
			const double maxLength = (distance - previousDistance) / std::max(1.0, std::ceil(getRotation(previousOffset, offset, axis) / maxRotation - 0.01));
			const std::vector<double> distances = curve->getDistances(previousDistance, distance);
			for (size_t jj = 1; jj < distances.size(); ++jj)
			{
				const double length = distances[jj] - distances[jj - 1];
				const int numSteps = length > maxLength ? static_cast<int>(std::ceil(length / maxLength - 0.01)) : 1;
				for (int step = 1; step <= numSteps; ++step)
				{
					const double stepDistance = step < numSteps ? distances[jj - 1] + length * step / numSteps : distances[jj];
					if (stepDistance < distance)
					{
						const double t = (stepDistance - previousDistance) / (distance - previousDistance);
						positions.push_back(curve->getSectionMatrix(stepDistance) * interpolate(previousOffset, offset, t));
						sections.push_back(ii - 1 + t);
					}
				}
			}
		}
		const bool isBetween = ii > 0 && ii + 1 < numSections;
		positions.push_back(isBetween ? curve->getSectionMatrix(distance) * offset : position);
		sections.push_back(static_cast<double>(ii));
		previousDistance = distance;
		previousOffset = offset;
	}
	connectCrossSections(crossSections, sections, positions, item_data, params);
}

/// \brief connectCrossSections: creates a solid for each part of the cross sections
/// \param sections: index of the cross section for each position. The profiles are interpolated between two cross sections
void SolidModelConverter::connectCrossSections(const std::vector<ProfileParts>& crossSections, const std::vector<double>& sections, const std::vector<Matrix>& positions, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params)
{
	for (const ProfileParts& part : crossSections)
	{
		std::vector<Sweeper::ProfileLoops> profiles;
		for (const double section : sections)
		{
			const size_t index = std::min(static_cast<size_t>(section), part.size() - 2);
			profiles.push_back(Sweeper::interpolate(part[index], part[index + 1], section - static_cast<double>(index)));
		}
		m_sweeper->connectProfiles(profiles, positions, item_data, params);
	}
}

void SolidModelConverter::convertIfcSectionedSpine(const shared_ptr<IfcSectionedSpine>& spine, shared_ptr<ItemShapeData> item_data)
{
	std::vector<CurveConverter::CurveSegment> segments;
	m_curve_converter->convertIfcCurve(spine->m_SpineCurve, segments, true);
	const std::vector<CurvePoint> curvePoints = getCurvePoints(segments);
	const size_t numSections = std::min(spine->m_CrossSections.size(), spine->m_CrossSectionPositions.size());
	if (curvePoints.empty() || numSections < 2)
	{
		messageCallback("IfcSectionedSpine: invalid curve or cross sections", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, spine.get());
		return;
	}
	const GeomProcessingParams params(m_geom_settings, spine.get(), this);
	const std::vector<ProfileParts> crossSections = getCrossSections(spine->m_CrossSections, numSections, params);

	std::vector<Matrix> positions;
	std::vector<double> sections;	// see connectCrossSections
	size_t curveIndex = 0;		// point of the curve at the current cross section
	for (size_t ii = 0; ii < numSections; ++ii)
	{
		const Matrix position = m_curve_converter->getPlacementConverter()->getMatrix(spine->m_CrossSectionPositions[ii]);
		const size_t nextCurveIndex = findClosestPoint(curvePoints, ii > 0 ? std::min(curveIndex + 1, curvePoints.size() - 1) : 0, getTranslation(position));

		if (ii > 0)
		{
			// The curve can have points between the two cross sections, for example on an arc. The section is rotated with the curve, and the profile is interpolated
			vec3 axes[3] = { getAxis(positions.back(), 0), getAxis(positions.back(), 1), getAxis(positions.back(), 2) };
			vec3 offset = getTranslation(positions.back()) - curvePoints[curveIndex].point;
			vec3 direction = curvePoints[curveIndex].directionAfter;
			for (size_t jj = curveIndex + 1; jj < nextCurveIndex; ++jj)
			{
				const CurvePoint& curvePoint = curvePoints[jj];
				const vec3 newDirection = (curvePoint.directionBefore + curvePoint.directionAfter).normalized();
				for (vec3* vector : { &axes[0], &axes[1], &axes[2], &offset })
				{
					*vector = rotateTo(*vector, direction, newDirection);
				}
				direction = newDirection;
				positions.push_back(createMatrix(axes, curvePoint.point + offset));
				sections.push_back(ii - 1 + static_cast<double>(jj - curveIndex) / (nextCurveIndex - curveIndex));
			}
		}
		positions.push_back(position);
		sections.push_back(static_cast<double>(ii));
		curveIndex = nextCurveIndex;
	}
	connectCrossSections(crossSections, sections, positions, item_data, params);
}
