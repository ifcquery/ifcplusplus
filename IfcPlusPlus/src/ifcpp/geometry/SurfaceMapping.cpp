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

#include "BoxTree.h"
#include "GeometrySettings.h"
#include "SurfaceMapping.h"

namespace
{
	constexpr double MAX_RELATIVE_DISTANCE = 0.1;	// points with a greater distance (relative to the size of the surface) are not on the surface
	constexpr double MIN_RELATIVE_RADIUS = 1e-4;	// points that are closer to the axis are poles
	constexpr double MIN_ANGLE = 1e-3;				// surfaces with a lower angle between their tangents are not curved
	constexpr int MAX_SPLINE_DEGREE = 15;
	constexpr size_t MIN_SAMPLES_FOR_ESTIMATE = 1000;	// in smaller tables, it is faster to search for the closest samples

	/// Linear interpolation in a table with increasing values
	double interpolate(const std::vector<double>& from, const std::vector<double>& to, double value)
	{
		size_t index = std::upper_bound(from.begin(), from.end(), value) - from.begin();
		index = std::min(std::max(index, size_t(1)), from.size() - 1);
		const double interval = from[index] - from[index - 1];
		return interval > 0 ? to[index - 1] + (value - from[index - 1]) / interval * (to[index] - to[index - 1]) : to[index - 1];
	}

	double getAngleBetween(const vec3& a, const vec3& b)
	{
		return std::atan2(cross(a, b).length(), dot(a, b));
	}

	vec3 getPerpendicularAxis(const vec3& axis)
	{
		vec3 other = carve::geom::VECTOR(1, 0, 0);
		if (std::abs(axis.x) > 0.8)
		{
			other = carve::geom::VECTOR(0, 1, 0);
		}
		return cross(axis, other).normalized();
	}

	/// \brief Polyline: the parameter is the length from the first point
	class Polyline
	{
	public:
		explicit Polyline(const std::vector<vec2>& points)
		{
			for (const vec2& point : points)
			{
				const double length = m_points.empty() ? 0.0 : (point - m_points.back()).length();
				if (m_points.empty() || length > 1e-9)
				{
					m_parameters.push_back(m_points.empty() ? 0.0 : m_parameters.back() + length);
					m_points.push_back(point);
				}
			}
			m_isClosed = m_points.size() > 3 && (m_points.back() - m_points.front()).length() < 1e-6 * m_parameters.back();
		}

		bool isValid() const { return m_points.size() > 1; }
		const std::vector<vec2>& getPoints() const { return m_points; }
		double getLength() const { return m_parameters.back(); }

		/// Returns the parameter of the closest point. The first and last line are continued if the polyline is not closed
		double getParameter(const vec2& point, double& distance) const
		{
			size_t closest = 0;
			double minDistance2 = std::numeric_limits<double>::max();
			for (size_t ii = 0; ii + 1 < m_points.size(); ++ii)
			{
				const vec2 line = m_points[ii + 1] - m_points[ii];
				const double position = std::min(std::max(dot(point - m_points[ii], line) / line.length2(), 0.0), 1.0);
				const double distance2 = (point - m_points[ii] - line * position).length2();
				if (distance2 < minDistance2)
				{
					minDistance2 = distance2;
					closest = ii;
				}
			}
			const vec2 line = m_points[closest + 1] - m_points[closest];
			double position = dot(point - m_points[closest], line) / line.length2();
			if (closest > 0 || m_isClosed)
			{
				position = std::max(position, 0.0);
			}
			if (closest + 2 < m_points.size() || m_isClosed)
			{
				position = std::min(position, 1.0);
			}
			distance = (point - m_points[closest] - line * position).length();
			return m_parameters[closest] + position * line.length();
		}

		vec2 getPoint(double parameter) const
		{
			if (m_isClosed)
			{
				parameter -= getLength() * std::floor(parameter / getLength());
			}
			size_t index = std::upper_bound(m_parameters.begin(), m_parameters.end(), parameter) - m_parameters.begin();
			index = std::min(std::max(index, size_t(1)), m_points.size() - 1);
			const double position = (parameter - m_parameters[index - 1]) / (m_parameters[index] - m_parameters[index - 1]);
			return m_points[index - 1] + (m_points[index] - m_points[index - 1]) * position;
		}

		void getDirection(SurfaceMapping::Direction& direction) const
		{
			direction.period = m_isClosed ? getLength() : 0.0;
			double angle = 0;
			for (size_t ii = 0; ii < m_points.size(); ++ii)
			{
				direction.parameters.push_back(m_parameters[ii]);
				direction.angles.push_back(angle);
				const bool isLast = ii + 1 == m_points.size();
				if (ii > 0 && (!isLast || m_isClosed))
				{
					const vec2 before = m_points[ii] - m_points[ii - 1];
					const vec2 after = isLast ? m_points[1] - m_points[0] : m_points[ii + 1] - m_points[ii];
					angle += std::abs(std::atan2(cross(before, after), dot(before, after)));
					direction.parameters.push_back(m_parameters[ii]);
					direction.angles.push_back(angle);
				}
			}
		}

	private:
		std::vector<vec2> m_points;
		std::vector<double> m_parameters;
		bool m_isClosed = false;
	};

	/// \brief RevolvedSurface: the first parameter is the angle around the axis, the second one is the position on the profile. Profile points: x is the distance to the axis, y is the position on the axis
	class RevolvedSurface : public SurfaceMapping
	{
	public:
		RevolvedSurface(const vec3& location, const vec3& axis, const Polyline& profile)
			: m_location(location), m_axisX(getPerpendicularAxis(axis)), m_axisY(cross(axis, m_axisX)), m_axisZ(axis), m_profile(profile)
		{
			for (const vec2& point : m_profile.getPoints())
			{
				m_radius = std::max(m_radius, point.x);
			}
			m_directions[0].period = 2.0 * M_PI * m_radius;
			m_directions[0].parameters = { 0.0, m_directions[0].period };
			m_directions[0].angles = { 0.0, 2.0 * M_PI };
			m_profile.getDirection(m_directions[1]);
		}

		double getRadius() const { return m_radius; }

		bool getParameters(const vec3& point, vec2& parameters) const override
		{
			const vec3 offset = point - m_location;
			const double x = dot(offset, m_axisX);
			const double y = dot(offset, m_axisY);
			const double radius = std::sqrt(x * x + y * y);
			double distance = 0;
			parameters.y = m_profile.getParameter(carve::geom::VECTOR(radius, dot(offset, m_axisZ)), distance);
			parameters.x = radius > MIN_RELATIVE_RADIUS * m_radius ? std::atan2(y, x) * m_radius : std::numeric_limits<double>::quiet_NaN();
			return distance < MAX_RELATIVE_DISTANCE * m_radius;
		}

		vec3 getPoint(const vec2& parameters) const override
		{
			const vec2 point = m_profile.getPoint(parameters.y);
			const double angle = parameters.x / m_radius;
			return m_location + m_axisX * (point.x * std::cos(angle)) + m_axisY * (point.x * std::sin(angle)) + m_axisZ * point.y;
		}

		std::vector<double> getPoles(int axis) const override
		{
			std::vector<double> poles;
			if (axis == 1 && m_profile.getPoints().front().x < MIN_RELATIVE_RADIUS * m_radius)
			{
				poles.push_back(0.0);
			}
			if (axis == 1 && m_profile.getPoints().back().x < MIN_RELATIVE_RADIUS * m_radius)
			{
				poles.push_back(m_profile.getLength());
			}
			return poles;
		}

		std::unique_ptr<SurfaceMapping> createTurned(const vec3& axisDirection) const override
		{
			if (getPoles(1).size() != 2 || !(axisDirection.length2() > 0) || getAngleBetween(axisDirection, m_axisZ) < MIN_ANGLE)
			{
				return nullptr;
			}
			const double center = 0.5 * (m_profile.getPoints().front().y + m_profile.getPoints().back().y);
			const double radius = 0.5 * std::abs(m_profile.getPoints().front().y - m_profile.getPoints().back().y);
			std::vector<vec2> profile;
			for (const vec2& point : m_profile.getPoints())
			{
				profile.push_back(carve::geom::VECTOR(point.x, point.y - center));
				if (std::abs(profile.back().length() - radius) > 1e-4 * radius)
				{
					return nullptr;
				}
			}
			std::unique_ptr<RevolvedSurface> turned = std::make_unique<RevolvedSurface>(m_location + m_axisZ * center, axisDirection.normalized(), Polyline(profile));
			turned->m_directions[0] = m_directions[0];
			turned->m_directions[1] = m_directions[1];
			return turned;
		}

	private:
		vec3 m_location;
		vec3 m_axisX;
		vec3 m_axisY;
		vec3 m_axisZ;
		Polyline m_profile;
		double m_radius = 0;	// greatest distance to the axis
	};

	/// \brief ExtrudedSurface: the first parameter is the position on the profile, the second one is the position in the direction of the extrusion
	class ExtrudedSurface : public SurfaceMapping
	{
	public:
		ExtrudedSurface(const vec3& axisX, const vec3& axisY, const vec3& direction, const Polyline& profile) : m_axisX(axisX), m_axisY(axisY), m_direction(direction), m_profile(profile)
		{
			m_profile.getDirection(m_directions[0]);
			m_directions[1].parameters = { 0.0, 1.0 };
			m_directions[1].angles = { 0.0, 0.0 };
		}

		bool getParameters(const vec3& point, vec2& parameters) const override
		{
			double distance = 0;
			parameters.x = m_profile.getParameter(carve::geom::VECTOR(dot(point, m_axisX), dot(point, m_axisY)), distance);
			parameters.y = dot(point, m_direction);
			return distance < MAX_RELATIVE_DISTANCE * m_profile.getLength();
		}

		vec3 getPoint(const vec2& parameters) const override
		{
			const vec2 point = m_profile.getPoint(parameters.x);
			return m_axisX * point.x + m_axisY * point.y + m_direction * parameters.y;
		}

	private:
		vec3 m_axisX;
		vec3 m_axisY;
		vec3 m_direction;
		Polyline m_profile;
	};

	/// \brief SplineBasis: basis functions of a B-spline in one direction
	class SplineBasis
	{
	public:
		struct Values
		{
			int firstPoint;							// degree + 1 points have an influence
			double values[MAX_SPLINE_DEGREE + 1];
			double derivatives[MAX_SPLINE_DEGREE + 1];
		};

		SplineBasis(int degree, int numPoints, const std::vector<double>& knots) : m_degree(degree), m_numPoints(numPoints), m_knots(knots) {}

		double getBegin() const { return m_knots[m_degree]; }
		double getEnd() const { return m_knots[m_numPoints]; }
		double getRange() const { return getEnd() - getBegin(); }

		void compute(double parameter, Values& result) const
		{
			int span = static_cast<int>(std::upper_bound(m_knots.begin() + m_degree + 1, m_knots.begin() + m_numPoints, parameter) - m_knots.begin()) - 1;
			while (span > m_degree && m_knots[span] == m_knots[span + 1])
			{
				--span;
			}
			result.firstPoint = span - m_degree;

			double lower[MAX_SPLINE_DEGREE + 1] = {};	// values with the next lower degree
			double left[MAX_SPLINE_DEGREE + 1];
			double right[MAX_SPLINE_DEGREE + 1];
			result.values[0] = 1.0;
			for (int degree = 1; degree <= m_degree; ++degree)
			{
				std::copy(result.values, result.values + degree, lower);
				left[degree] = parameter - m_knots[span + 1 - degree];
				right[degree] = m_knots[span + degree] - parameter;
				double saved = 0;
				for (int ii = 0; ii < degree; ++ii)
				{
					const double value = lower[ii] / (right[ii + 1] + left[degree - ii]);
					result.values[ii] = saved + right[ii + 1] * value;
					saved = left[degree - ii] * value;
				}
				result.values[degree] = saved;
			}
			for (int ii = 0; ii <= m_degree; ++ii)
			{
				double derivative = 0;
				if (ii > 0)
				{
					derivative += lower[ii - 1] / (m_knots[span + ii] - m_knots[span - m_degree + ii]);
				}
				if (ii < m_degree)
				{
					derivative -= lower[ii] / (m_knots[span + ii + 1] - m_knots[span - m_degree + ii + 1]);
				}
				result.derivatives[ii] = m_degree * derivative;
			}
		}

		/// Parameters at the begin and end of each polynomial, and between them
		std::vector<double> getSamples() const
		{
			std::vector<double> spans(m_knots.begin() + m_degree, m_knots.begin() + m_numPoints + 1);
			spans.erase(std::unique(spans.begin(), spans.end()), spans.end());
			const int numSpans = static_cast<int>(spans.size()) - 1;
			const int numIntervals = m_degree > 1 ? std::max(2, 16 / numSpans) : 1;
			std::vector<double> samples;
			for (int ii = 0; ii < numSpans; ++ii)
			{
				for (int jj = 0; jj < numIntervals; ++jj)
				{
					samples.push_back(spans[ii] + (spans[ii + 1] - spans[ii]) * jj / numIntervals);
				}
			}
			samples.push_back(spans.back());
			return samples;
		}

		int getDegree() const { return m_degree; }

	private:
		int m_degree;
		int m_numPoints;
		std::vector<double> m_knots;
	};

	/// Point multiplied with its weight
	struct WeightedPoint
	{
		vec3 point;
		double weight = 0;

		void add(const WeightedPoint& other, double factor)
		{
			point += other.point * factor;
			weight += other.weight * factor;
		}
	};

	/// \brief CurvedSplineSurface: the parameters are the average lengths of the curves in both directions
	class CurvedSplineSurface : public SurfaceMapping
	{
	public:
		explicit CurvedSplineSurface(const SplineSurface& spline)
			: m_basis{ { spline.degrees[0], spline.numPoints[0], spline.knots[0] }, { spline.degrees[1], spline.numPoints[1], spline.knots[1] } }, m_rowSize(spline.numPoints[1])
		{
			m_points.resize(spline.points.size());
			for (size_t ii = 0; ii < m_points.size(); ++ii)
			{
				m_points[ii].weight = spline.weights.empty() ? 1.0 : spline.weights[ii];
				m_points[ii].point = spline.points[ii] * m_points[ii].weight;
			}
			computeSamplePoints();
			initDirection(0, m_samples[1].size(), m_samples[1].size(), 1);
			initDirection(1, 1, m_samples[0].size(), m_samples[1].size());
			if (m_directions[0].getTotalAngle() < m_directions[1].getTotalAngle())
			{
				// the first parameter is the one with the greater curvature
				std::swap(m_directions[0], m_directions[1]);
				std::swap(m_axes[0], m_axes[1]);
				m_isMirrored = true;
			}
		}

		bool isValid() const { return m_lengths[0].back() > 1e-9 && m_lengths[1].back() > 1e-9; }

		bool getParameters(const vec3& point, vec2& parameters) const override
		{
			double position[2] = { 0, 0 };
			vec3 derivatives[2];
			bool isFound = false;
			if (m_samplePoints.size() > MIN_SAMPLES_FOR_ESTIMATE && !std::isnan(parameters.x) && !std::isnan(parameters.y))
			{
				getPosition(parameters, position);
				isFound = improvePosition(point, position, derivatives) < 1e-6 * m_size;
			}
			double distance = 0;
			if (!isFound)
			{
				findClosestLine(point, position);
				distance = improvePosition(point, position, derivatives);
				if (distance > 1e-6 * m_size)
				{
					// The position along a thin bent rod is right, but the point can be on the other side of the cross section
					double otherPosition[2] = { position[0], position[1] };
					vec3 otherDerivatives[2];
					findClosestSample(point, m_axes[0], otherPosition);
					const double otherDistance = improvePosition(point, otherPosition, otherDerivatives);
					if (otherDistance < distance)
					{
						distance = otherDistance;
						std::copy(otherPosition, otherPosition + 2, position);
						std::copy(otherDerivatives, otherDerivatives + 2, derivatives);
					}
				}
			}
			for (int ii = 0; ii < 2; ++ii)
			{
				const int axis = m_axes[ii];
				const bool isDefined = derivatives[axis].length() * m_basis[axis].getRange() > 1e-6 * m_size;
				parameters[ii] = isDefined ? interpolate(m_samples[axis], m_lengths[axis], position[axis]) : std::numeric_limits<double>::quiet_NaN();
			}
			return distance < MAX_RELATIVE_DISTANCE * m_size;
		}

		vec3 getPoint(const vec2& parameters) const override
		{
			double position[2];
			getPosition(parameters, position);
			vec3 derivatives[2];
			return computePoint(position[0], position[1], derivatives);
		}

		std::vector<double> getPoles(int axis) const override
		{
			// a border is a pole if all of its points are at the same position
			const int splineAxis = m_axes[axis];
			const size_t numRows = m_samples[splineAxis].size();
			const size_t rowSize = m_samples[1 - splineAxis].size();
			const size_t rowOffset = splineAxis == 0 ? rowSize : 1;
			const size_t pointOffset = splineAxis == 0 ? 1 : numRows;
			std::vector<double> poles;
			for (const size_t row : { size_t(0), numRows - 1 })
			{
				const vec3* points = &m_samplePoints[row * rowOffset];
				bool isPole = true;
				for (size_t ii = 1; ii < rowSize; ++ii)
				{
					isPole = isPole && (points[ii * pointOffset] - points[0]).length() < 1e-6 * m_size;
				}
				if (isPole)
				{
					poles.push_back(m_lengths[splineAxis][row]);
				}
			}
			return poles;
		}

	private:
		/// Converts the parameters of this class to the ones of the B-spline
		void getPosition(const vec2& parameters, double* position) const
		{
			for (int ii = 0; ii < 2; ++ii)
			{
				const int axis = m_axes[ii];
				const double period = m_directions[ii].period;
				const double length = period > 0 ? parameters[ii] - period * std::floor(parameters[ii] / period) : parameters[ii];
				position[axis] = std::min(std::max(interpolate(m_lengths[axis], m_samples[axis], length), m_basis[axis].getBegin()), m_basis[axis].getEnd());
			}
		}

		/// Finds the closest line between two samples
		void findClosestLine(const vec3& point, double* position) const
		{
			const int lineAxis = m_axes[1];
			const size_t lineOffset = lineAxis == 1 ? 1 : m_samples[1].size();
			double minDistance2 = std::numeric_limits<double>::max();
			for (size_t ii = 0; ii < m_samplePoints.size(); ++ii)
			{
				const size_t sample[2] = { ii / m_samples[1].size(), ii % m_samples[1].size() };
				if (sample[lineAxis] + 1 == m_samples[lineAxis].size())
				{
					continue;
				}
				const vec3 line = m_samplePoints[ii + lineOffset] - m_samplePoints[ii];
				const vec3 pointOffset = point - m_samplePoints[ii];
				const double linePosition = std::min(std::max(dot(pointOffset, line) / std::max(line.length2(), 1e-30), 0.0), 1.0);
				const double distance2 = (pointOffset - line * linePosition).length2();
				if (distance2 < minDistance2)
				{
					minDistance2 = distance2;
					position[0] = m_samples[0][sample[0]];
					position[1] = m_samples[1][sample[1]];
					position[lineAxis] += linePosition * (m_samples[lineAxis][sample[lineAxis] + 1] - position[lineAxis]);
				}
			}
		}

		/// Finds the closest sample on the curve in the direction of the axis through the position
		void findClosestSample(const vec3& point, int axis, double* position) const
		{
			double samplePosition[2] = { position[0], position[1] };
			double minDistance2 = std::numeric_limits<double>::max();
			for (const double sample : m_samples[axis])
			{
				samplePosition[axis] = sample;
				vec3 derivatives[2];
				const double distance2 = (point - computePoint(samplePosition[0], samplePosition[1], derivatives)).length2();
				if (distance2 < minDistance2)
				{
					minDistance2 = distance2;
					position[axis] = sample;
				}
			}
		}

		/// Moves the position to the closest point in its neighborhood (Newton's method), and returns the distance. Steps are reduced if they don't lead to a closer point
		double improvePosition(const vec3& point, double* position, vec3* derivatives) const
		{
			vec3 offset = point - computePoint(position[0], position[1], derivatives);
			double stepFactor = 1.0;
			for (int iteration = 0; iteration < 30; ++iteration)
			{
				const double xx = derivatives[0].length2();
				const double yy = derivatives[1].length2();
				const double xy = dot(derivatives[0], derivatives[1]);
				const double determinant = xx * yy - xy * xy;
				const double offsetX = dot(offset, derivatives[0]);
				const double offsetY = dot(offset, derivatives[1]);
				double step[2];
				if (determinant > 1e-12 * xx * yy)
				{
					step[0] = (offsetX * yy - offsetY * xy) / determinant;
					step[1] = (offsetY * xx - offsetX * xy) / determinant;
				}
				else
				{
					step[0] = xx > 0 ? offsetX / xx : 0.0;
					step[1] = xx > 0 || yy == 0 ? 0.0 : offsetY / yy;
				}
				limitStep(position, offset, derivatives, step);
				double next[2];
				double change = 0;
				for (int axis = 0; axis < 2; ++axis)
				{
					next[axis] = position[axis] + stepFactor * step[axis];
					change = std::max(change, stepFactor * std::abs(step[axis]) / m_basis[axis].getRange());
				}
				vec3 nextDerivatives[2];
				const vec3 nextOffset = point - computePoint(next[0], next[1], nextDerivatives);
				const bool isCloser = nextOffset.length2() < offset.length2();
				if (isCloser)
				{
					std::copy(next, next + 2, position);
					std::copy(nextDerivatives, nextDerivatives + 2, derivatives);
					offset = nextOffset;
				}
				stepFactor = isCloser ? 1.0 : 0.25 * stepFactor;
				if (change < 1e-6)
				{
					break;
				}
			}
			return offset.length();
		}

		/// If the step leaves the surface, it is replaced by the step to the best point on the border (of the plane that is defined by the derivatives)
		void limitStep(const double* position, const vec3& offset, const vec3* derivatives, double* step) const
		{
			const double minStep[2] = { m_basis[0].getBegin() - position[0], m_basis[1].getBegin() - position[1] };
			const double maxStep[2] = { m_basis[0].getEnd() - position[0], m_basis[1].getEnd() - position[1] };
			if (step[0] >= minStep[0] && step[0] <= maxStep[0] && step[1] >= minStep[1] && step[1] <= maxStep[1])
			{
				return;
			}
			double minDistance2 = std::numeric_limits<double>::max();
			for (int axis = 0; axis < 2; ++axis)
			{
				const int other = 1 - axis;
				for (const double border : { minStep[axis], maxStep[axis] })
				{
					const vec3 remaining = offset - derivatives[axis] * border;
					const double length2 = derivatives[other].length2();
					const double otherStep = std::min(std::max(length2 > 0 ? dot(remaining, derivatives[other]) / length2 : 0.0, minStep[other]), maxStep[other]);
					const double distance2 = (remaining - derivatives[other] * otherStep).length2();
					if (distance2 < minDistance2)
					{
						minDistance2 = distance2;
						step[axis] = border;
						step[other] = otherStep;
					}
				}
			}
		}

		void computeSamplePoints()
		{
			m_samples[0] = m_basis[0].getSamples();
			m_samples[1] = m_basis[1].getSamples();
			std::vector<SplineBasis::Values> valuesY(m_samples[1].size());
			for (size_t ii = 0; ii < valuesY.size(); ++ii)
			{
				m_basis[1].compute(m_samples[1][ii], valuesY[ii]);
			}
			AxisAlignedBox box;
			m_samplePoints.reserve(m_samples[0].size() * m_samples[1].size());
			std::vector<WeightedPoint> curve;		// control points of the curve with a constant x
			for (const double x : m_samples[0])
			{
				SplineBasis::Values valuesX;
				m_basis[0].compute(x, valuesX);
				curve.assign(m_rowSize, WeightedPoint());
				for (int ii = 0; ii <= m_basis[0].getDegree(); ++ii)
				{
					for (int jj = 0; jj < m_rowSize; ++jj)
					{
						curve[jj].add(m_points[static_cast<size_t>(valuesX.firstPoint + ii) * m_rowSize + jj], valuesX.values[ii]);
					}
				}
				for (const SplineBasis::Values& values : valuesY)
				{
					WeightedPoint point;
					for (int jj = 0; jj <= m_basis[1].getDegree(); ++jj)
					{
						point.add(curve[values.firstPoint + jj], values.values[jj]);
					}
					m_samplePoints.push_back(point.point / point.weight);
					box.extend(m_samplePoints.back());
				}
			}
			m_size = box.diagonal();
		}

		vec3 computePoint(double x, double y, vec3* derivatives) const
		{
			SplineBasis::Values valuesX;
			SplineBasis::Values valuesY;
			m_basis[0].compute(x, valuesX);
			m_basis[1].compute(y, valuesY);
			WeightedPoint sum;
			WeightedPoint derivativeX;
			WeightedPoint derivativeY;
			for (int ii = 0; ii <= m_basis[0].getDegree(); ++ii)
			{
				const WeightedPoint* points = &m_points[static_cast<size_t>(valuesX.firstPoint + ii) * m_rowSize + valuesY.firstPoint];
				WeightedPoint rowSum;
				WeightedPoint rowDerivative;
				for (int jj = 0; jj <= m_basis[1].getDegree(); ++jj)
				{
					rowSum.add(points[jj], valuesY.values[jj]);
					rowDerivative.add(points[jj], valuesY.derivatives[jj]);
				}
				sum.add(rowSum, valuesX.values[ii]);
				derivativeX.add(rowSum, valuesX.derivatives[ii]);
				derivativeY.add(rowDerivative, valuesX.values[ii]);
			}
			const vec3 point = sum.point / sum.weight;
			derivatives[0] = (derivativeX.point - point * derivativeX.weight) / sum.weight;
			derivatives[1] = (derivativeY.point - point * derivativeY.weight) / sum.weight;
			return point;
		}

		/// \param offset: difference between the indices of adjacent samples in this direction
		/// \param numRows, rowOffset: number of rows in this direction, and the difference between the indices of their first samples
		void initDirection(int axis, size_t offset, size_t numRows, size_t rowOffset)
		{
			const size_t numSamples = m_samples[axis].size();
			std::vector<double> lengths(numSamples, 0.0);		// from the previous sample
			std::vector<double> angles(numSamples, 0.0);		// between the lines to the previous and to the next sample
			double seamAngle = 0;								// between the last and the first line
			double maxDistance = 0;								// between begin and end
			for (size_t row = 0; row < numRows; ++row)
			{
				const vec3* points = &m_samplePoints[row * rowOffset];
				for (size_t ii = 1; ii < numSamples; ++ii)
				{
					const vec3 line = points[ii * offset] - points[(ii - 1) * offset];
					const double length = line.length();
					lengths[ii] += length / static_cast<double>(numRows);
					if (ii + 1 < numSamples)
					{
						// close to a pole, the lines have no direction
						const vec3 nextLine = points[(ii + 1) * offset] - points[ii * offset];
						if (std::min(length, nextLine.length()) > 1e-6 * m_size)
						{
							angles[ii] = std::max(angles[ii], getAngleBetween(line, nextLine));
						}
					}
				}
				const size_t last = numSamples - 1;
				const vec3 firstLine = points[offset] - points[0];
				const vec3 lastLine = points[last * offset] - points[(last - 1) * offset];
				if (std::min(firstLine.length(), lastLine.length()) > 1e-6 * m_size)
				{
					seamAngle = std::max(seamAngle, getAngleBetween(lastLine, firstLine));
				}
				maxDistance = std::max(maxDistance, (points[last * offset] - points[0]).length());
			}

			Direction& direction = m_directions[axis];
			const bool isPolyline = m_basis[axis].getDegree() == 1;
			const bool isClosed = maxDistance < 1e-6 * m_size;
			angles.front() = isClosed && !isPolyline ? seamAngle : 0.0;
			angles.back() = isClosed ? seamAngle : 0.0;
			double length = 0;
			double angle = 0;
			for (size_t ii = 0; ii < numSamples; ++ii)
			{
				length += lengths[ii];
				angle += 0.5 * angles[ii];
				m_lengths[axis].push_back(length);
				if (isPolyline && ii > 0 && (ii + 1 < numSamples || isClosed))
				{
					direction.parameters.push_back(length);
					direction.angles.push_back(angle - 0.5 * angles[ii]);
					direction.parameters.push_back(length);
					direction.angles.push_back(angle + 0.5 * angles[ii]);
				}
				else
				{
					direction.parameters.push_back(length);
					direction.angles.push_back(angle);
				}
				angle += 0.5 * angles[ii];
			}
			direction.period = isClosed ? length : 0.0;
		}

		SplineBasis m_basis[2];
		int m_axes[2] = { 0, 1 };				// direction of the B-spline for each parameter
		int m_rowSize;
		std::vector<WeightedPoint> m_points;
		std::vector<double> m_samples[2];		// parameters of the B-spline
		std::vector<double> m_lengths[2];		// and the parameters of this class
		std::vector<vec3> m_samplePoints;
		double m_size = 0;
	};

	bool isValid(const SurfaceMapping::SplineSurface& spline)
	{
		for (int axis = 0; axis < 2; ++axis)
		{
			const int degree = spline.degrees[axis];
			const int numPoints = spline.numPoints[axis];
			const std::vector<double>& knots = spline.knots[axis];
			if (degree < 1 || degree > MAX_SPLINE_DEGREE || numPoints <= degree || knots.size() != static_cast<size_t>(numPoints) + degree + 1
				|| !std::is_sorted(knots.begin(), knots.end()) || !(knots[degree] < knots[numPoints]))
			{
				return false;
			}
		}
		const size_t numPoints = static_cast<size_t>(spline.numPoints[0]) * spline.numPoints[1];
		return spline.points.size() == numPoints && (spline.weights.empty() || (spline.weights.size() == numPoints && *std::min_element(spline.weights.begin(), spline.weights.end()) > 0));
	}
}

double SurfaceMapping::Direction::getAngle(double parameter) const
{
	const double numPeriods = period > 0 ? std::floor((parameter - parameters.front()) / period) : 0.0;
	return numPeriods * getTotalAngle() + interpolate(parameters, angles, parameter - numPeriods * period);
}

double SurfaceMapping::Direction::getParameter(double angle) const
{
	const double numPeriods = period > 0 ? std::floor((angle - angles.front()) / getTotalAngle()) : 0.0;
	return numPeriods * period + interpolate(angles, parameters, angle - numPeriods * getTotalAngle());
}

double SurfaceMapping::Direction::getAverageRadius() const
{
	return (parameters.back() - parameters.front()) / std::max(getTotalAngle(), MIN_ANGLE);
}

SurfaceMapping::~SurfaceMapping() = default;

void SurfaceMapping::setResolution(const GeometrySettings& settings)
{
	for (Direction& direction : m_directions)
	{
		direction.maxAngle = 2.0 * M_PI / settings.getNumVerticesPerCircleWithRadius(direction.getAverageRadius());
		direction.minNumIntervals = std::max(settings.getMinNumVerticesPerArc() - 1, 1);
	}
}

std::unique_ptr<SurfaceMapping> SurfaceMapping::createRevolution(const vec3& axisLocation, const vec3& axisDirection, const std::vector<vec3>& profile)
{
	const vec3 axis = axisDirection.normalized();
	std::vector<vec2> points;
	for (const vec3& point : profile)
	{
		const vec3 offset = point - axisLocation;
		points.push_back(carve::geom::VECTOR(cross(axis, offset).length(), dot(axis, offset)));
	}
	const Polyline polyline(points);
	if (!polyline.isValid())
	{
		return nullptr;
	}
	std::unique_ptr<RevolvedSurface> surface = std::make_unique<RevolvedSurface>(axisLocation, axis, polyline);
	return surface->getRadius() > 1e-9 ? std::move(surface) : nullptr;
}

std::unique_ptr<SurfaceMapping> SurfaceMapping::createExtrusion(const vec3& direction, const std::vector<vec3>& profile)
{
	const vec3 axisZ = direction.normalized();
	const vec3 axisX = getPerpendicularAxis(axisZ);
	const vec3 axisY = cross(axisZ, axisX);
	std::vector<vec2> points;
	for (const vec3& point : profile)
	{
		points.push_back(carve::geom::VECTOR(dot(point, axisX), dot(point, axisY)));
	}
	const Polyline polyline(points);
	if (!polyline.isValid())
	{
		return nullptr;
	}
	std::unique_ptr<SurfaceMapping> surface = std::make_unique<ExtrudedSurface>(axisX, axisY, axisZ, polyline);
	return surface->getDirection(0).getTotalAngle() > MIN_ANGLE ? std::move(surface) : nullptr;
}

std::unique_ptr<SurfaceMapping> SurfaceMapping::createSpline(const SplineSurface& spline)
{
	if (!isValid(spline))
	{
		return nullptr;
	}
	std::unique_ptr<CurvedSplineSurface> surface = std::make_unique<CurvedSplineSurface>(spline);
	return surface->isValid() && surface->getDirection(0).getTotalAngle() > MIN_ANGLE ? std::move(surface) : nullptr;
}
