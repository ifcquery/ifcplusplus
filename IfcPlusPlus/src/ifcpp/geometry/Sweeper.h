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
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/model/UnitConverter.h>
#include "GeometryInputData.h"
#include "IncludeCarveHeaders.h"

/// \brief Sweeper: creates meshes by moving profiles along a direction, along a curve, or around an axis.
/// A profile is a list of closed loops in the xy plane, with any orientation. A loop inside of another loop is a hole, a loop inside of a hole is another area, and so on.
/// Each area creates one closed mesh set.
class IFCQUERY_EXPORT Sweeper : public StatusCallback
{
public:
	using ProfileLoops = std::vector<std::vector<vec2> >;

	shared_ptr<GeometrySettings>		m_geom_settings;
	shared_ptr<UnitConverter>			m_unit_converter;

	Sweeper(const shared_ptr<GeometrySettings>& settings, const shared_ptr<UnitConverter>& uc);
	virtual ~Sweeper();

	/// Moves a profile along a straight line
	void extrude(const ProfileLoops& profile, const vec3 extrusionVector, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);

	/// Moves a circle along a curve
	/// \param numVerticesPerCircle: number of points of the circle
	/// \param radiusInner: if the value is greater than 0, the result is a pipe
	void sweepDisk(const std::vector<vec3>& curvePoints, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, size_t numVerticesPerCircle, double radius, double radiusInner = -1);

	/// Moves a profile along a curve. The origin of the profile lies on the curve, and the normal vector of the profile is the direction of the curve
	/// \param referenceDirection: the x-axis of the profile has the direction of this vector, as far as it is perpendicular to the curve. If it is null, the profile begins with the x-axis opposite to the first bend
	void sweepArea(const std::vector<vec3>& curvePoints, const ProfileLoops& profile, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, const vec3* referenceDirection = nullptr);

	/// Rotates a profile around an axis that lies in the plane of the profile. A positive angle is counter clockwise, seen against the direction of the axis
	/// \param numVerticesPerCircle: number of sections for a full rotation. If it is 0, the number of the geometry settings is used
	/// \param endProfile: if it is given, the profile changes its shape during the rotation. It needs to have the same number of loops, otherwise it is ignored
	void revolve(const ProfileLoops& profile, const vec3& axisLocation, const vec3& axisDirection, double angle, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params, int numVerticesPerCircle = 0,
		const ProfileLoops* endProfile = nullptr);

	/// Creates a solid between profiles that have the same number of loops, for example a beam with different profiles at the begin and at the end.
	/// Returns false if the profiles don't match
	bool connectProfiles(const std::vector<ProfileLoops>& profiles, const std::vector<carve::math::Matrix>& placements, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);

	/// Same as connectProfiles, with the same profile at all placements. Outlines that touch or cross themselves are divided, as in the function extrude
	bool connectPlacements(const ProfileLoops& profile, const std::vector<carve::math::Matrix>& placements, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);

	/// Repeats points, so that all profiles have the same numbers of points. This is necessary for circles and roundings with different radii, or if only one of the profiles has roundings.
	/// Returns false if the profiles have different numbers of loops
	static bool matchProfiles(std::vector<ProfileLoops>& profiles);

	/// Returns a profile between two profiles with the same numbers of points
	/// \param ratio: 0 for the first profile, 1 for the second one
	static ProfileLoops interpolate(const ProfileLoops& first, const ProfileLoops& second, double ratio);

	/// Moves open or closed lines along a straight line. The result is a surface
	void extrudeSurface(const ProfileLoops& lines, bool areLinesClosed, const vec3& extrusionVector, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);

	/// Rotates open or closed lines around an axis. The result is a surface
	void revolveSurface(const ProfileLoops& lines, bool areLinesClosed, const vec3& axisLocation, const vec3& axisDirection, double angle, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);

private:
	/// Position of a profile. The axes are not perpendicular to each other if the profile is stretched at a bend
	struct Section
	{
		vec3 origin;
		vec3 xAxis;
		vec3 yAxis;
	};

	static std::vector<Section> getSections(const std::vector<carve::math::Matrix>& placements);
	static std::vector<Section> computeSections(const std::vector<vec3>& curvePoints, const vec3* referenceDirection, bool& isRing);
	static std::vector<Section> computeSections(const vec3& axisLocation, const vec3& axisDirection, double angle, int numVerticesPerCircle, bool& isRing);
	int getNumVerticesPerCircle(const ProfileLoops& loops, const vec3& axisLocation, const vec3& axisDirection) const;

	/// \param profiles: one profile for each section
	void addSolids(const std::vector<const ProfileLoops*>& profiles, const std::vector<Section>& sections, bool isRing, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);
	void addSurface(const ProfileLoops& lines, bool areLinesClosed, const std::vector<Section>& sections, bool isRing, shared_ptr<ItemShapeData>& itemData, const GeomProcessingParams& params);
};
