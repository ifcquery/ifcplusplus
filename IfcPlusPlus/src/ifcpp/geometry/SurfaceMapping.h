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

#include <memory>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

class GeometrySettings;

/// \brief SurfaceMapping: assigns two parameters to the points of a curved surface, so that the faces on this surface can be triangulated like plane polygons.
/// Both parameters are lengths. If the surface consists of straight lines, like a cylinder or a cone, the second parameter is the position on the line.
class IFCQUERY_EXPORT SurfaceMapping
{
public:
	/// \brief Direction: describes the curvature of the surface in the direction of one parameter
	struct IFCQUERY_EXPORT Direction
	{
		/// Angle between the tangents at the begin of the surface and at the given position
		double getAngle(double parameter) const;
		double getParameter(double angle) const;
		double getTotalAngle() const { return angles.back() - angles.front(); }		// of one period if the surface is closed
		double getAverageRadius() const;

		double period = 0;					// greater than 0 if the surface is closed in this direction
		double maxAngle = 0.5;				// resolution: maximum angle between adjacent points
		int minNumIntervals = 4;			// resolution: minimum number of intervals on an arc
		std::vector<double> parameters;		// at least two parameters in increasing order
		std::vector<double> angles;			// and the angles for them. At a sharp edge, a parameter exists twice with different angles
	};

	/// \brief SplineSurface: control points, all points with the same index in the first direction one after the other
	struct IFCQUERY_EXPORT SplineSurface
	{
		/// Returns false if the numbers of points, knots and weights don't fit together, or if the degree is not supported
		bool isValid() const;

		int degrees[2] = { 0, 0 };
		int numPoints[2] = { 0, 0 };
		std::vector<double> knots[2];
		std::vector<vec3> points;
		std::vector<double> weights;		// empty if the surface is not rational
	};

	virtual ~SurfaceMapping();

	/// Surface of revolution, also for cylinders, spheres and torus surfaces. All functions return null if the surface is not valid, or if it is not curved.
	/// \param profile: points of the line that is rotated around the axis. At both ends, the surface continues in the direction of the line
	static std::unique_ptr<SurfaceMapping> createRevolution(const vec3& axisLocation, const vec3& axisDirection, const std::vector<vec3>& profile);
	static std::unique_ptr<SurfaceMapping> createExtrusion(const vec3& direction, const std::vector<vec3>& profile);
	/// \param isCurvedOnly: if false, the function does not return null for a plane surface
	static std::unique_ptr<SurfaceMapping> createSpline(const SplineSurface& spline, bool isCurvedOnly = true);

	/// Returns false if the point is not on the surface. A parameter is NaN if it is not defined at this point, for example the angle of a point on the axis of a surface of revolution
	/// \param parameters: on input, an estimate like the parameters of an adjacent point makes the search faster
	virtual bool getParameters(const vec3& point, vec2& parameters) const = 0;
	virtual vec3 getPoint(const vec2& parameters) const = 0;

	/// Values of the given parameter where the surface is contracted to one point, in ascending order
	virtual std::vector<double> getPoles(int /*axis*/) const { return {}; }

	/// The parameters of a ball are not suitable for a face with a pole close to its boundary. If the surface is a ball, this function returns the same ball with another axis, otherwise null
	virtual std::unique_ptr<SurfaceMapping> createTurned(const vec3& /*axisDirection*/) const { return nullptr; }

	const Direction& getDirection(int index) const { return m_directions[index]; }

	/// Returns true if the parameters are a left-handed system when they are seen from the side of the surface normal
	bool isMirrored() const { return m_isMirrored; }

	/// Defines the number of points that represent the surface. It should be the same as for the curves of the boundary
	void setResolution(const GeometrySettings& settings);

	/// Returns true if the complete surface can be represented by straight lines in the direction of the second parameter
	bool isStraight() const { return m_directions[1].getTotalAngle() < 0.5 * m_directions[1].maxAngle; }

protected:
	Direction m_directions[2];
	bool m_isMirrored = false;
};
