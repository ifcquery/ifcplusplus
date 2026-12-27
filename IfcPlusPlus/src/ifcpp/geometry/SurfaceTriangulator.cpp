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

#include "SurfaceTriangulator.h"
#include "TriangleOptimizer.h"

namespace
{
	constexpr double MAX_RELATIVE_STEP = 0.45;		// between adjacent points of a loop on a closed surface (relative to its period), otherwise the direction is not clear
	constexpr double STRETCH_FACTOR = 1000.0;		// if a face is only curved in one direction, triangles should be narrow in this direction, and the length in the other direction is not relevant
	constexpr double MIN_LINE_DISTANCE = 0.7;		// between lines with inner points, relative to the average distance
	constexpr double MIN_POINT_DISTANCE = 0.35;		// between inner points and the boundary, relative to the distance between lines
	constexpr double MIN_ROD_ANGLE = 1.0;			// of the cross section of a thin bent rod. Otherwise the cross section can be represented by a line
	constexpr double MAX_ROD_SIZE = 10.0;			// of the cross section of a thin bent rod, relative to the tolerance in the other direction
	constexpr double MAX_AREA_ERROR = 1e-6;
	constexpr double TOLERANCE = 1e-6;				// for the comparison of parameters, relative to the size of the surface

	double cross2(const vec3& a, const vec3& b, const vec3& c)
	{
		return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
	}

	/// Moves a value by a multiple of the period to the range [begin, begin + period). Without a period, it stays the same
	double moveIntoPeriod(double value, double begin, double period)
	{
		return period > 0 ? value - period * std::floor((value - begin) / period) : value;
	}

	double getNumIntervals(const SurfaceMapping::Direction& direction, double angle)
	{
		return std::max(std::ceil(angle / direction.maxAngle - 0.01), static_cast<double>(direction.minNumIntervals));
	}

	/// Returns the number of the last line before the given parameter, and the position between this line and the next one as fraction
	double getLineNumber(const std::vector<double>& lines, double parameter)
	{
		const size_t next = std::min<size_t>(std::upper_bound(lines.begin() + 1, lines.end(), parameter) - lines.begin(), lines.size() - 1);
		return static_cast<double>(next - 1) + (parameter - lines[next - 1]) / (lines[next] - lines[next - 1]);
	}
}

void SurfaceTriangulator::Loop::move(int axis, double distance)
{
	for (Vertex& vertex : vertices)
	{
		vertex.parameters[axis] += distance;
	}
}

void SurfaceTriangulator::Loop::reverse()
{
	std::reverse(vertices.begin(), vertices.end());
	winding[0] = -winding[0];
	winding[1] = -winding[1];
}

double SurfaceTriangulator::Loop::getArea() const
{
	double area = 0;
	for (size_t ii = 2; ii < vertices.size(); ++ii)
	{
		area += 0.5 * cross(vertices[ii - 1].parameters - vertices[0].parameters, vertices[ii].parameters - vertices[0].parameters);
	}
	return area;
}

void SurfaceTriangulator::Loop::getBounds(vec2& minimum, vec2& maximum) const
{
	minimum = vertices[0].parameters;
	maximum = vertices[0].parameters;
	for (const Vertex& vertex : vertices)
	{
		for (int axis = 0; axis < 2; ++axis)
		{
			minimum[axis] = std::min(minimum[axis], vertex.parameters[axis]);
			maximum[axis] = std::max(maximum[axis], vertex.parameters[axis]);
		}
	}
}

size_t SurfaceTriangulator::Loop::getLowestVertex(int axis) const
{
	const auto isLower = [axis](const Vertex& a, const Vertex& b) { return a.parameters[axis] < b.parameters[axis]; };
	return std::min_element(vertices.begin(), vertices.end(), isLower) - vertices.begin();
}

SurfaceTriangulator::SurfaceTriangulator(const SurfaceMapping& surface, bool isCounterClockwise) : m_surface(surface), m_isCounterClockwise(isCounterClockwise != surface.isMirrored())
{
}

/// \brief getPoleAxis: returns the index of the undefined parameter, or -1 if both are defined
int SurfaceTriangulator::getPoleAxis(const Vertex& vertex)
{
	return std::isnan(vertex.parameters.x) ? 0 : std::isnan(vertex.parameters.y) ? 1 : -1;
}

bool SurfaceTriangulator::addLoop(const std::vector<vec3>& points, const uint32_t* indices, size_t numPoints)
{
	std::vector<Vertex> vertices(numPoints);
	size_t first = numPoints;
	for (size_t ii = 0; ii < numPoints; ++ii)
	{
		vertices[ii].index = static_cast<int>(indices[ii]);
		vertices[ii].parameters = vertices[ii > 0 ? ii - 1 : 0].parameters;
		if (!m_surface.getParameters(points[indices[ii]], vertices[ii].parameters))
		{
			return false;
		}
		if (first == numPoints && getPoleAxis(vertices[ii]) < 0)
		{
			first = ii;
		}
	}
	if (first == numPoints)
	{
		return false;
	}

	// On a closed surface, the parameters are continued beyond the period, so that adjacent points are close to each other.
	// A pole is represented by two points with the undefined parameter of the point before and after it
	Loop loop;
	loop.vertices.push_back(vertices[first]);
	std::vector<size_t> poles;		// first vertex after each pole
	int lastPoleAxis = -1;
	for (size_t ii = 1; ii <= numPoints; ++ii)
	{
		const Vertex previous = loop.vertices.back();
		Vertex vertex = vertices[(first + ii) % numPoints];
		const int poleAxis = getPoleAxis(vertex);
		for (int axis = 0; axis < 2; ++axis)
		{
			const double period = m_surface.getDirection(axis).period;
			double& parameter = vertex.parameters[axis];
			if (axis == poleAxis)
			{
				parameter = previous.parameters[axis];
			}
			else if (period > 0)
			{
				parameter -= period * std::round((parameter - previous.parameters[axis]) / period);
				if (std::abs(parameter - previous.parameters[axis]) > MAX_RELATIVE_STEP * period && axis != lastPoleAxis)
				{
					return false;
				}
			}
		}
		if (lastPoleAxis >= 0)
		{
			Vertex pole = previous;
			pole.parameters[lastPoleAxis] = vertex.parameters[lastPoleAxis];
			poles.push_back(loop.vertices.size());
			loop.vertices.push_back(pole);
		}
		lastPoleAxis = poleAxis;
		if (ii < numPoints)
		{
			loop.vertices.push_back(vertex);
			continue;
		}

		// the first point again
		for (int axis = 0; axis < 2; ++axis)
		{
			const double period = m_surface.getDirection(axis).period;
			const double distance = vertex.parameters[axis] - vertices[first].parameters[axis];
			loop.winding[axis] = period > 0 ? static_cast<int>(std::lround(distance / period)) : 0;
		}
	}
	for (int axis = 0; axis < 2; ++axis)
	{
		if (!poles.empty() && m_surface.getDirection(axis).period > 0)
		{
			connectAtPoles(loop, poles, axis);
		}
	}
	m_loops.push_back(std::move(loop));
	return true;
}

/// \brief connectAtPoles: at a pole, the loop can continue in both directions around the surface
void SurfaceTriangulator::connectAtPoles(Loop& loop, const std::vector<size_t>& poles, int axis) const
{
	const double period = m_surface.getDirection(axis).period;
	const auto moveVertices = [&](size_t begin, size_t end, double distance)
	{
		for (size_t ii = begin; ii < end; ++ii)
		{
			loop.vertices[ii].parameters[axis] += distance;
		}
	};
	moveVertices(poles.back(), loop.vertices.size(), -loop.winding[axis] * period);
	loop.winding[axis] = 0;
	if (poles.size() == 2)
	{
		// The face is between two lines from pole to pole. If they are on the wrong side of each other, the face is the other part of the surface. Both can also be the same line, then the face is the complete surface.
		// The area changes by the product of the distance between the poles and the period, if one of the lines is moved by one period
		const double height = loop.vertices[poles[1] - 1].parameters[1 - axis] - loop.vertices[poles[0]].parameters[1 - axis];
		const double sign = m_isCounterClockwise ? 1.0 : -1.0;
		const double change = sign * (axis == 0 ? height : -height) * period;
		if (sign * loop.getArea() < TOLERANCE * std::abs(change))
		{
			moveVertices(poles[0], poles[1], change > 0 ? period : -period);
		}
	}
}

/// \brief createOuterLoop: moves the outer boundary to the front
bool SurfaceTriangulator::createOuterLoop()
{
	const size_t numRings = std::stable_partition(m_loops.begin(), m_loops.end(), [](const Loop& loop) { return loop.isRing(); }) - m_loops.begin();
	if (numRings > 0)
	{
		return arrangeRings(numRings);
	}

	// the loop with the largest bounds is the outer boundary
	vec2 outerMinimum;
	vec2 outerMaximum;
	double maxSize = 0;
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		vec2 minimum;
		vec2 maximum;
		m_loops[ii].getBounds(minimum, maximum);
		const double size = (maximum.x - minimum.x) * (maximum.y - minimum.y);
		if (size > maxSize)
		{
			maxSize = size;
			outerMinimum = minimum;
			outerMaximum = maximum;
			std::swap(m_loops[0], m_loops[ii]);
		}
	}

	// on a surface without a border, the face can also be the part outside of the loop
	const double area = m_loops.empty() ? 0.0 : m_loops[0].getArea();
	const int closedAxis = getClosedAxis();
	if (closedAxis >= 0 && (m_loops.empty() || (m_isCounterClockwise ? -area : area) > TOLERANCE * maxSize))
	{
		return createCompleteBoundary(closedAxis);
	}
	if (maxSize <= 0)
	{
		return false;
	}
	initLines(outerMinimum, outerMaximum);
	return true;
}

/// \brief getClosedAxis: returns the index of a parameter that goes around the surface if the surface has no border, like a ball or a torus. Otherwise -1
int SurfaceTriangulator::getClosedAxis() const
{
	for (int axis = 0; axis < 2; ++axis)
	{
		if (m_surface.getDirection(axis).period > 0 && (m_surface.getDirection(1 - axis).period > 0 || m_surface.getPoles(1 - axis).size() == 2))
		{
			return axis;
		}
	}
	return -1;
}

/// \brief createCompleteBoundary: divides a surface without a border along a seam. All loops are holes
bool SurfaceTriangulator::createCompleteBoundary(int axis)
{
	const std::vector<double> poles = m_surface.getPoles(1 - axis);
	const int winding = m_isCounterClockwise == (axis == 0) ? 1 : -1;
	double position = 0;
	Loop rings[2];
	if (poles.size() == 2)
	{
		findGap(axis, position);
		rings[0] = createPole(axis, poles[0], winding);
		rings[1] = createPole(axis, poles[1], -winding);
		rings[1].move(axis, position);
	}
	else if (findGap(1 - axis, position))
	{
		rings[0] = createRing(axis, position, winding);
		rings[1] = rings[0];
		rings[1].move(1 - axis, m_surface.getDirection(1 - axis).period);
		rings[1].reverse();
	}
	else
	{
		return false;
	}
	m_loops.insert(m_loops.begin(), rings, rings + 2);
	return connectRings(axis);
}

/// \brief arrangeRings: m_loops begins with the loops that go around a closed surface. They are the lower and the upper border of the face, or the face ends at a pole
bool SurfaceTriangulator::arrangeRings(size_t numRings)
{
	const int axis = m_loops[0].winding[0] != 0 ? 0 : 1;
	const int otherAxis = 1 - axis;
	for (size_t ii = 0; ii < numRings; ++ii)
	{
		if (numRings > 2 || std::abs(m_loops[ii].winding[axis]) != 1 || m_loops[ii].winding[otherAxis] != 0)
		{
			return false;
		}
	}

	// the face is at the left side of its boundary
	bool isFirstLower = ((m_loops[0].winding[axis] > 0) == m_isCounterClockwise) == (axis == 0);
	vec2 minimum;
	vec2 maximum;
	m_loops[0].getBounds(minimum, maximum);
	if (numRings == 1)
	{
		const std::vector<double> poles = m_surface.getPoles(otherAxis);
		if (poles.empty())
		{
			return false;
		}
		const bool isPoleMissing = isFirstLower ? poles.back() <= maximum[otherAxis] : poles.front() >= minimum[otherAxis];
		isFirstLower = isFirstLower != isPoleMissing;
		m_loops.insert(m_loops.begin() + 1, createPole(axis, isFirstLower ? poles.back() : poles.front(), -m_loops[0].winding[axis]));
	}
	else
	{
		if (m_loops[0].winding[axis] == m_loops[1].winding[axis])
		{
			m_loops[1].reverse();
		}
		vec2 secondMinimum;
		vec2 secondMaximum;
		m_loops[1].getBounds(secondMinimum, secondMaximum);
		const double distance = 0.5 * (secondMinimum[otherAxis] + secondMaximum[otherAxis] - minimum[otherAxis] - maximum[otherAxis]);
		const double otherPeriod = m_surface.getDirection(otherAxis).period;
		if (otherPeriod > 0)
		{
			// on a torus, there is a face on both sides of the rings. If both rings are the same, the face is the complete torus
			const double tolerance = TOLERANCE * otherPeriod;
			m_loops[1].move(otherAxis, moveIntoPeriod(distance, isFirstLower ? tolerance : -otherPeriod - tolerance, otherPeriod) - distance);
		}
		else
		{
			isFirstLower = distance > 0;
		}
	}
	if (!isFirstLower)
	{
		std::swap(m_loops[0], m_loops[1]);
	}
	return connectRings(axis);
}

SurfaceTriangulator::Vertex SurfaceTriangulator::createVertex(const vec2& parameters)
{
	m_newPoints.push_back(m_surface.getPoint(parameters));
	return { parameters, -static_cast<int>(m_newPoints.size()) };
}

SurfaceTriangulator::Loop SurfaceTriangulator::createPole(int axis, double position, int winding)
{
	vec2 parameters;
	parameters[1 - axis] = position;
	Loop pole;
	pole.vertices.push_back(createVertex(parameters));
	pole.winding[axis] = winding;
	return pole;
}

/// \brief createRing: creates a line around the surface
SurfaceTriangulator::Loop SurfaceTriangulator::createRing(int axis, double position, int winding)
{
	const SurfaceMapping::Direction& direction = m_surface.getDirection(axis);
	const double angle = direction.getTotalAngle();
	const double numVertices = getNumIntervals(direction, angle);
	Loop ring;
	for (double ii = 0; ii < numVertices; ii += 1.0)
	{
		vec2 parameters;
		parameters[axis] = direction.getParameter(direction.angles.front() + angle * ii / numVertices);
		parameters[1 - axis] = position;
		ring.vertices.push_back(createVertex(parameters));
	}
	ring.winding[axis] = 1;
	if (winding < 0)
	{
		ring.reverse();
	}
	return ring;
}

/// \brief findGap: finds a line across a closed surface that does not touch a loop. Returns false if there is none
bool SurfaceTriangulator::findGap(int axis, double& position) const
{
	const double period = m_surface.getDirection(axis).period;
	double maxGap = 0;
	for (const Loop& loop : m_loops)
	{
		vec2 minimum;
		vec2 maximum;
		loop.getBounds(minimum, maximum);
		double gap = period;		// to the next loop
		for (const Loop& other : m_loops)
		{
			vec2 otherMinimum;
			vec2 otherMaximum;
			other.getBounds(otherMinimum, otherMaximum);
			const double distance = moveIntoPeriod(otherMinimum[axis] - maximum[axis], 0.0, period);
			const bool isOverlapping = distance + otherMaximum[axis] - otherMinimum[axis] > (1.0 + TOLERANCE) * period;
			gap = isOverlapping ? 0.0 : std::min(gap, distance);
		}
		if (gap > maxGap)
		{
			maxGap = gap;
			position = maximum[axis] + 0.5 * gap;
		}
	}
	return maxGap > 0 || m_loops.empty();
}

/// \brief connectRings: replaces the first two loops, the lower and the upper border of the face, by one loop. They are connected by a seam, that is used in both directions.
/// If a hole is in its way, the seam goes along one side of the hole in the first direction, and along the other side in the second direction
bool SurfaceTriangulator::connectRings(int axis)
{
	const int otherAxis = 1 - axis;
	const double period = m_surface.getDirection(axis).period;
	const double turn = m_loops[0].winding[axis] * period;
	vec2 minimum;
	vec2 maximum;
	vec2 upperMinimum;
	vec2 upperMaximum;
	m_loops[0].getBounds(minimum, maximum);
	m_loops[1].getBounds(upperMinimum, upperMaximum);
	for (size_t ii = 2; ii < m_loops.size(); ++ii)
	{
		// holes are between both rings, and their direction is opposite to the one of the outer loop
		Loop& hole = m_loops[ii];
		vec2 holeMinimum;
		vec2 holeMaximum;
		hole.getBounds(holeMinimum, holeMaximum);
		const double otherPeriod = m_surface.getDirection(otherAxis).period;
		hole.move(otherAxis, moveIntoPeriod(holeMinimum[otherAxis], minimum[otherAxis] - TOLERANCE * otherPeriod, otherPeriod) - holeMinimum[otherAxis]);
		if ((hole.getArea() > 0) == ((turn > 0) == (axis == 0)))
		{
			hole.reverse();
		}
	}

	minimum[axis] = 0;
	maximum[axis] = period;
	minimum[otherAxis] = std::min(minimum[otherAxis], upperMinimum[otherAxis]);
	maximum[otherAxis] = std::max(maximum[otherAxis], upperMaximum[otherAxis]);
	initLines(minimum, maximum);
	const std::vector<double> lines = getLines(otherAxis);

	// the seam goes from the upper to the lower ring
	std::vector<Vertex> seam;
	std::vector<Vertex> otherSide;
	size_t upperVertex = 0;
	size_t loopIndex = 0;
	size_t vertexIndex = 0;
	const bool isStraight = findStraightSeam(axis, upperVertex, vertexIndex);
	if (!isStraight)
	{
		upperVertex = m_loops[1].getLowestVertex(otherAxis);
	}
	std::vector<char> isUsed(m_loops.size(), 0);
	isUsed[1] = 1;
	Vertex begin = m_loops[1].vertices[upperVertex];
	do
	{
		if (!isStraight && !findVisibleVertex(axis, begin.parameters, isUsed, loopIndex, vertexIndex))
		{
			return false;
		}

		// both sides have the same points at the lines, otherwise the seam would be a straight line inside of the body
		const Loop& loop = m_loops[loopIndex];
		const Vertex end = loop.vertices[vertexIndex];
		const double beginLine = getLineNumber(lines, begin.parameters[otherAxis]);
		const double endLine = getLineNumber(lines, end.parameters[otherAxis]);
		for (size_t ii = lines.size() - 1; ii > 0; --ii)
		{
			if (beginLine - static_cast<double>(ii) > MIN_POINT_DISTANCE && static_cast<double>(ii) - endLine > MIN_POINT_DISTANCE)
			{
				const double position = (begin.parameters[otherAxis] - lines[ii]) / (begin.parameters[otherAxis] - end.parameters[otherAxis]);
				seam.push_back(createVertex(begin.parameters + (end.parameters - begin.parameters) * position));
				otherSide.push_back(seam.back());
			}
		}
		if (loopIndex > 0)
		{
			// continue at the lower end of the hole
			const size_t lowestVertex = loop.getLowestVertex(otherAxis);
			for (size_t ii = vertexIndex; ii != lowestVertex; ii = loop.getNext(ii))
			{
				seam.push_back(loop.vertices[ii]);
			}
			seam.push_back(loop.vertices[lowestVertex]);
			otherSide.push_back(end);
			for (size_t ii = loop.getPrevious(vertexIndex); ii != lowestVertex; ii = loop.getPrevious(ii))
			{
				otherSide.push_back(loop.vertices[ii]);
			}
			otherSide.push_back(loop.vertices[lowestVertex]);
			begin = loop.vertices[lowestVertex];
			isUsed[loopIndex] = 1;
		}
	} while (loopIndex > 0);

	// lower ring, seam, upper ring, seam
	Loop outer;
	const auto addRing = [&outer, axis](const Loop& ring, size_t first, double ringTurn)
	{
		const size_t size = ring.vertices.size();
		for (size_t ii = first; ii <= first + size; ++ii)
		{
			outer.vertices.push_back(ring.vertices[ii % size]);
			outer.vertices.back().parameters[axis] += ii < size ? 0.0 : ringTurn;
		}
	};
	addRing(m_loops[0], vertexIndex, turn);
	for (auto it = otherSide.rbegin(); it != otherSide.rend(); ++it)
	{
		outer.vertices.push_back(*it);
		outer.vertices.back().parameters[axis] += turn;
	}
	m_loops[1].move(axis, turn);
	addRing(m_loops[1], upperVertex, -turn);
	outer.vertices.insert(outer.vertices.end(), seam.begin(), seam.end());

	size_t numLoops = 1;
	for (size_t ii = 2; ii < m_loops.size(); ++ii)
	{
		if (!isUsed[ii])
		{
			m_loops[numLoops++] = std::move(m_loops[ii]);
		}
	}
	m_loops.resize(numLoops);
	m_loops[0] = std::move(outer);
	return true;
}

/// \brief findStraightSeam: finds the shortest line between both rings that does not cross a hole, and moves one of the rings, so that both ends of the line have nearly the same position
bool SurfaceTriangulator::findStraightSeam(int axis, size_t& upperVertex, size_t& lowerVertex)
{
	const double period = m_surface.getDirection(axis).period;
	Loop& lower = m_loops[0];
	Loop& upper = m_loops[1];
	std::vector<std::pair<double, double> > holes;
	for (size_t ii = 2; ii < m_loops.size(); ++ii)
	{
		vec2 minimum;
		vec2 maximum;
		m_loops[ii].getBounds(minimum, maximum);
		holes.emplace_back(minimum[axis], maximum[axis]);
	}

	// a pole can be reached at each position
	const bool isUpperPole = upper.isPole();
	const Loop& ring = isUpperPole ? lower : upper;
	const Loop& opposite = isUpperPole ? upper : lower;
	double minDistance = std::numeric_limits<double>::max();
	for (size_t ii = 0; ii < ring.vertices.size(); ++ii)
	{
		const double position = ring.vertices[ii].parameters[axis];
		size_t closest = 0;
		double closestDistance = opposite.isPole() ? 0.0 : period;
		for (size_t jj = 0; jj < opposite.vertices.size() && !opposite.isPole(); ++jj)
		{
			const double distance = moveIntoPeriod(opposite.vertices[jj].parameters[axis] - position, -0.5 * period, period);
			if (std::abs(distance) < std::abs(closestDistance))
			{
				closest = jj;
				closestDistance = distance;
			}
		}
		if (std::abs(closestDistance) > minDistance - TOLERANCE * period)
		{
			continue;
		}
		const double begin = std::min(position, position + closestDistance);
		const double end = std::max(position, position + closestDistance);
		const bool isCrossing = std::any_of(holes.begin(), holes.end(), [&](const std::pair<double, double>& hole)
		{
			return hole.first + period * std::ceil((begin - hole.second) / period) <= end;
		});
		if (!isCrossing)
		{
			minDistance = std::abs(closestDistance);
			upperVertex = isUpperPole ? closest : ii;
			lowerVertex = isUpperPole ? ii : closest;
		}
	}
	if (minDistance == std::numeric_limits<double>::max())
	{
		return false;
	}

	const double distance = lower.vertices[lowerVertex].parameters[axis] - upper.vertices[upperVertex].parameters[axis];
	if (isUpperPole)
	{
		upper.move(axis, distance);
	}
	else
	{
		lower.move(axis, lower.isPole() ? -distance : -period * std::round(distance / period));
	}
	return true;
}

/// \brief findVisibleVertex: finds a vertex of the lower ring or of a hole that is below the given point, so that the line between them does not cross any edge.
/// The loop of this vertex is moved by a multiple of the period to the position of the point
bool SurfaceTriangulator::findVisibleVertex(int axis, const vec2& point, const std::vector<char>& isUsed, size_t& loopIndex, size_t& vertexIndex)
{
	// find the first edge directly below the point, and the lower one of its vertices
	const int otherAxis = 1 - axis;
	const double period = m_surface.getDirection(axis).period;
	double edgePosition = -std::numeric_limits<double>::max();
	vec2 corner;
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		const Loop& loop = m_loops[ii];
		for (size_t jj = 0; jj < loop.vertices.size() && !isUsed[ii]; ++jj)
		{
			const size_t next = loop.getNext(jj);
			const vec2 begin = loop.vertices[jj].parameters;
			vec2 end = loop.vertices[next].parameters;
			end[axis] += next == 0 ? loop.winding[axis] * period : 0.0;
			const double offset = period * std::floor((point[axis] - std::min(begin[axis], end[axis])) / period);
			if (begin[axis] == end[axis] || std::max(begin[axis], end[axis]) + offset < point[axis])
			{
				continue;
			}
			const double position = begin[otherAxis] + (point[axis] - offset - begin[axis]) / (end[axis] - begin[axis]) * (end[otherAxis] - begin[otherAxis]);
			if (position <= point[otherAxis] && position > edgePosition)
			{
				edgePosition = position;
				loopIndex = ii;
				vertexIndex = begin[otherAxis] <= end[otherAxis] ? jj : next;
				corner = begin[otherAxis] <= end[otherAxis] ? begin : end;
				corner[axis] = loop.isPole() ? point[axis] : corner[axis] + offset;
			}
		}
	}
	if (edgePosition == -std::numeric_limits<double>::max())
	{
		return false;
	}

	// There can be other vertices in the triangle between the point, the edge and the corner. Then the one with the smallest angle to the vertical line is visible.
	// All loops with a vertex in this triangle end below the point, so the seam always comes closer to the lower ring
	const double side = corner[axis] < point[axis] ? -1.0 : 1.0;
	const double width = std::abs(corner[axis] - point[axis]);
	double minSlope = width / (point[otherAxis] - corner[otherAxis]);
	vec2 visible = corner;
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		const Loop& loop = m_loops[ii];
		for (size_t jj = 0; jj < loop.vertices.size() && !isUsed[ii] && !loop.isPole(); ++jj)
		{
			vec2 position = loop.vertices[jj].parameters;
			position[axis] = moveIntoPeriod(position[axis], std::min(point[axis], corner[axis]) - 1e-9 * period, period);
			const double distance = side * (position[axis] - point[axis]);
			const double height = point[otherAxis] - position[otherAxis];
			if (distance < 0 || distance > width || height <= 0 || position[otherAxis] < edgePosition + distance / width * (corner[otherAxis] - edgePosition))
			{
				continue;
			}
			const double slope = distance / height;
			if (slope < minSlope || (slope == minSlope && position[otherAxis] > visible[otherAxis]))
			{
				minSlope = slope;
				visible = position;
				loopIndex = ii;
				vertexIndex = jj;
			}
		}
	}
	m_loops[loopIndex].move(axis, visible[axis] - m_loops[loopIndex].vertices[vertexIndex].parameters[axis]);
	return true;
}

/// \brief moveIntoOuterLoop: on a closed surface, the parameters of two loops can have a difference of several periods. Returns false if the hole is not inside of the outer loop
bool SurfaceTriangulator::moveIntoOuterLoop(Loop& hole) const
{
	vec2 minimum;
	vec2 maximum;
	vec2 outerMinimum;
	vec2 outerMaximum;
	hole.getBounds(minimum, maximum);
	m_loops[0].getBounds(outerMinimum, outerMaximum);
	int numPositions[2] = { 1, 1 };
	for (int axis = 0; axis < 2; ++axis)
	{
		const double tolerance = TOLERANCE * (outerMaximum[axis] - outerMinimum[axis]);
		const double period = m_surface.getDirection(axis).period;
		const double offset = period > 0 ? period * std::ceil((outerMinimum[axis] - tolerance - minimum[axis]) / period) : 0.0;
		const double space = outerMaximum[axis] + tolerance - maximum[axis] - offset;
		if (minimum[axis] + offset < outerMinimum[axis] - tolerance || space < 0)
		{
			return false;
		}
		hole.move(axis, offset);
		numPositions[axis] += period > 0 ? static_cast<int>(space / period) : 0;
	}
	if (numPositions[0] == 1 && numPositions[1] == 1)
	{
		return true;
	}

	// the outer loop is wider than one period, for example if its seam goes around other holes
	size_t maxNumInside = 0;
	vec2 offset;
	for (int ii = 0; ii < numPositions[0]; ++ii)
	{
		for (int jj = 0; jj < numPositions[1]; ++jj)
		{
			const vec2 position = carve::geom::VECTOR(ii * m_surface.getDirection(0).period, jj * m_surface.getDirection(1).period);
			const size_t numInside = std::count_if(hole.vertices.begin(), hole.vertices.end(), [&](const Vertex& vertex) { return isInsideOuterLoop(vertex.parameters + position); });
			if (numInside > maxNumInside)
			{
				maxNumInside = numInside;
				offset = position;
			}
		}
	}
	hole.move(0, offset.x);
	hole.move(1, offset.y);
	return maxNumInside > 0;
}

bool SurfaceTriangulator::isInsideOuterLoop(const vec2& point) const
{
	const std::vector<Vertex>& vertices = m_loops[0].vertices;
	bool isInside = false;
	for (size_t ii = 0; ii < vertices.size(); ++ii)
	{
		const vec2& begin = vertices[ii].parameters;
		const vec2& end = vertices[m_loops[0].getNext(ii)].parameters;
		if ((begin.y > point.y) != (end.y > point.y) && point.x < begin.x + (point.y - begin.y) / (end.y - begin.y) * (end.x - begin.x))
		{
			isInside = !isInside;
		}
	}
	return isInside;
}

/// \brief isAreaComplete: the sum of the areas is greater than the area of the polygon if triangles overlap each other
bool SurfaceTriangulator::isAreaComplete(double area) const
{
	double triangleArea = 0;
	for (size_t ii = 0; ii < m_triangles.size(); ii += 3)
	{
		triangleArea += 0.5 * std::abs(cross2(m_points[m_triangles[ii]], m_points[m_triangles[ii + 1]], m_points[m_triangles[ii + 2]]));
	}
	return std::abs(triangleArea - area) <= MAX_AREA_ERROR * area;
}

bool SurfaceTriangulator::triangulate(PolygonTriangulator& polygonTriangulator)
{
	if (!createOuterLoop())
	{
		return false;
	}

	std::vector<vec2> polygon;
	std::vector<int> loopSizes;
	double totalArea = 0;
	for (size_t ii = 0; ii < m_loops.size(); ++ii)
	{
		Loop& loop = m_loops[ii];
		const double area = loop.getArea();
		if (ii == 0)
		{
			m_mirror = area < 0 ? -1.0 : 1.0;
		}
		else if (!moveIntoOuterLoop(loop))
		{
			return false;
		}
		else if (area * m_mirror > 0)
		{
			// holes are clockwise
			loop.reverse();
		}
		totalArea += ii == 0 ? std::abs(area) : -std::abs(area);
		for (const Vertex& vertex : loop.vertices)
		{
			polygon.push_back(carve::geom::VECTOR(m_mirror * vertex.parameters.x, vertex.parameters.y));
			m_points.push_back(carve::geom::VECTOR(m_mirror * vertex.parameters.x, vertex.parameters.y, 0.0));
			m_pointIndices.push_back(vertex.index);
		}
		loopSizes.push_back(static_cast<int>(loop.vertices.size()));
	}

	polygonTriangulator.triangulate(polygon, loopSizes, m_triangles);
	if (totalArea <= 0 || !isAreaComplete(totalArea))
	{
		return false;
	}
	if (m_hasLines[0] && m_hasLines[1])
	{
		return addInnerPoints() && isAreaComplete(totalArea);
	}
	flipEdges(m_distances[1] > m_distances[0] ? 1 : 0);
	return true;
}

void SurfaceTriangulator::flipEdges(int curvedAxis)
{
	std::vector<vec3> stretchedPoints(m_points);
	for (vec3& point : stretchedPoints)
	{
		point[curvedAxis] *= STRETCH_FACTOR;
	}
	TriangleOptimizer(stretchedPoints, m_triangles).flipEdges();
}

/// \brief initLines: computes the distances between lines with inner points, so that they give the same accuracy as the points of the boundary
void SurfaceTriangulator::initLines(const vec2& minimum, const vec2& maximum)
{
	double angles[2];
	double tolerance = 0;
	for (int axis = 0; axis < 2; ++axis)
	{
		const SurfaceMapping::Direction& direction = m_surface.getDirection(axis);
		const double angle = direction.getAngle(maximum[axis]) - direction.getAngle(minimum[axis]);
		const double numIntervals = getNumIntervals(direction, angle);
		angles[axis] = angle;
		m_distances[axis] = 0.125 * angle * (maximum[axis] - minimum[axis]);
		m_stepDistances[axis] = m_distances[axis] / (numIntervals * numIntervals);
		m_minNumSteps[axis] = MIN_LINE_DISTANCE;
		tolerance = std::max(tolerance, m_stepDistances[axis]);
	}
	for (int axis = 0; axis < 2; ++axis)
	{
		m_hasLines[axis] = m_distances[axis] > tolerance;
		const int otherAxis = 1 - axis;
		if (angles[axis] > MIN_ROD_ANGLE && m_distances[axis] < MAX_ROD_SIZE * m_stepDistances[otherAxis])
		{
			// The cross section of a thin bent rod is represented also if it is smaller than the tolerance, if the points on both sides of the rod are at the same positions.
			// There has to be a line at each of these positions, otherwise the distance between the points and the lines can be greater than the size of the rod
			const double numSteps = getOppositePointDistance(otherAxis, minimum[otherAxis], maximum[otherAxis]);
			if (numSteps >= 0)
			{
				m_hasLines[axis] = true;
				m_minNumSteps[otherAxis] = std::min(0.5 * numSteps, MIN_LINE_DISTANCE);
			}
		}
	}
}

/// \brief getNumSteps: returns the number of intervals that are necessary between two positions. The distance between the surface and a straight line is proportional to the angle and to the length
double SurfaceTriangulator::getNumSteps(int axis, double begin, double end) const
{
	const SurfaceMapping::Direction& direction = m_surface.getDirection(axis);
	return std::sqrt(std::max(0.125 * (direction.getAngle(end) - direction.getAngle(begin)) * (end - begin) / m_stepDistances[axis], 0.0));
}

/// \brief getOppositePointDistance: returns the smallest number of steps between the positions of the boundary points if there are at least two points at each position, otherwise -1
double SurfaceTriangulator::getOppositePointDistance(int axis, double begin, double end) const
{
	const double period = m_surface.getDirection(axis).period;
	std::vector<double> positions;
	for (const Loop& loop : m_loops)
	{
		for (size_t ii = 0; ii < loop.vertices.size() && !loop.isPole(); ++ii)
		{
			const double position = loop.vertices[ii].parameters[axis];
			positions.push_back(position < begin || position > end ? moveIntoPeriod(position, begin, period) : position);
		}
	}
	std::sort(positions.begin(), positions.end());

	const double tolerance = 0.1 * (end - begin) / static_cast<double>(positions.size());
	double minDistance = std::numeric_limits<double>::max();
	size_t numPoints = 1;		// at the same position
	for (size_t ii = 1; ii < positions.size(); ++ii)
	{
		if (positions[ii] - positions[ii - 1] <= tolerance)
		{
			++numPoints;
			continue;
		}
		if (numPoints < 2)
		{
			return -1;
		}
		numPoints = 1;
		minDistance = std::min(minDistance, getNumSteps(axis, positions[ii - 1], positions[ii]));
	}
	return numPoints < 2 ? -1 : minDistance;
}

/// \brief getLines: returns the positions of lines with inner points in ascending order, and the first and last position of the face. Most of the lines are at points of the boundary
std::vector<double> SurfaceTriangulator::getLines(int axis) const
{
	const SurfaceMapping::Direction& direction = m_surface.getDirection(axis);
	std::vector<double> positions;
	for (const Loop& loop : m_loops)
	{
		for (const Vertex& vertex : loop.vertices)
		{
			positions.push_back(vertex.parameters[axis]);
		}
	}
	std::sort(positions.begin(), positions.end());
	const double begin = positions.front();
	const double end = positions.back();
	if (!m_hasLines[axis])
	{
		return { begin, end };
	}
	std::vector<double> lines(1, begin);
	const double minDistance = 1e-3 * (end - begin);
	const auto isClose = [&](double a, double b) { return b - a < minDistance || getNumSteps(axis, a, b) < m_minNumSteps[axis]; };
	double last = begin;
	for (const double position : positions)
	{
		if (position < end && (isClose(last, position) || isClose(position, end)))
		{
			continue;
		}
		const double lastAngle = direction.getAngle(last);
		const double angle = direction.getAngle(position);
		const int numParts = static_cast<int>(std::lround(getNumSteps(axis, last, position)));
		for (int ii = 1; ii < numParts; ++ii)
		{
			const double line = direction.getParameter(lastAngle + (angle - lastAngle) * ii / numParts);
			if (line - last > minDistance && position - line > minDistance)
			{
				lines.push_back(line);
				last = line;
			}
		}
		if (position >= end)
		{
			break;
		}
		lines.push_back(position);
		last = position;
	}
	lines.push_back(end);
	return lines;
}

/// \brief addInnerPoints: adds the points of a grid, if they are inside of the polygon and not too close to its boundary
bool SurfaceTriangulator::addInnerPoints()
{
	// The distances between the lines can be very different in both directions, for example along a thin tube and around it. The shape of the triangles is better if distances are measured in lines
	const std::vector<double> lines[2] = { getLines(0), getLines(1) };
	const auto getScaled = [&lines](const vec2& point)
	{
		return carve::geom::VECTOR(getLineNumber(lines[0], point.x), getLineNumber(lines[1], point.y));
	};
	struct Edge
	{
		vec2 begin;
		vec2 end;
		vec2 scaledBegin;
		vec2 scaledLine;
	};
	std::vector<Edge> edges;
	std::vector<vec3> scaledPoints;
	for (const Loop& loop : m_loops)
	{
		for (size_t ii = 0; ii < loop.vertices.size(); ++ii)
		{
			Edge edge;
			edge.begin = loop.vertices[ii].parameters;
			edge.end = loop.vertices[loop.getNext(ii)].parameters;
			edge.scaledBegin = getScaled(edge.begin);
			edge.scaledLine = getScaled(edge.end) - edge.scaledBegin;
			edges.push_back(edge);
			scaledPoints.push_back(carve::geom::VECTOR(m_mirror * edge.scaledBegin.x, edge.scaledBegin.y, 0.0));
		}
	}
	TriangleOptimizer optimizer(m_points, m_triangles, scaledPoints);
	optimizer.flipEdges();
	std::vector<Edge> rowEdges;
	for (size_t row = 1; row + 1 < lines[1].size(); ++row)
	{
		// only the edges close to this row are relevant
		rowEdges.clear();
		for (const Edge& edge : edges)
		{
			const double begin = edge.scaledBegin.y - static_cast<double>(row);
			const double end = begin + edge.scaledLine.y;
			if (std::min(begin, end) < 0.5 && std::max(begin, end) > -0.5)
			{
				rowEdges.push_back(edge);
			}
		}
		for (size_t column = 1; column + 1 < lines[0].size(); ++column)
		{
			const double x = lines[0][column];
			const double y = lines[1][row];
			const vec2 point = carve::geom::VECTOR(x, y);
			const vec2 scaledPoint = carve::geom::VECTOR(static_cast<double>(column), static_cast<double>(row));
			bool isInside = false;
			bool isClose = false;
			for (const Edge& edge : rowEdges)
			{
				if ((edge.begin.y > y) != (edge.end.y > y) && x < edge.begin.x + (y - edge.begin.y) / (edge.end.y - edge.begin.y) * (edge.end.x - edge.begin.x))
				{
					isInside = !isInside;
				}
				const vec2 offset = scaledPoint - edge.scaledBegin;
				const double length2 = edge.scaledLine.length2();
				const double position = length2 > 0 ? std::min(std::max(dot(offset, edge.scaledLine) / length2, 0.0), 1.0) : 0.0;
				if ((offset - edge.scaledLine * position).length2() < MIN_POINT_DISTANCE * MIN_POINT_DISTANCE)
				{
					isClose = true;
					break;
				}
			}
			if (isInside && !isClose)
			{
				m_pointIndices.push_back(createVertex(point).index);
				m_points.push_back(carve::geom::VECTOR(m_mirror * x, y, 0.0));
				scaledPoints.push_back(carve::geom::VECTOR(m_mirror * scaledPoint.x, scaledPoint.y, 0.0));
				if (!optimizer.insertPoint(static_cast<int>(m_points.size()) - 1))
				{
					return false;
				}
			}
		}
	}
	return true;
}

void SurfaceTriangulator::addTriangles(PolyInputCache3D& mesh) const
{
	std::vector<uint32_t> newIndices;
	for (const vec3& point : m_newPoints)
	{
		newIndices.push_back(mesh.addPoint(point));
	}
	const auto getIndex = [&](int corner)
	{
		const int index = m_pointIndices[m_triangles[corner]];
		return index >= 0 ? static_cast<uint32_t>(index) : newIndices[-1 - index];
	};
	for (int ii = 0; ii < static_cast<int>(m_triangles.size()); ii += 3)
	{
		mesh.addFaceCheckIndexes(getIndex(ii), getIndex(ii + 1), getIndex(ii + 2));
	}
}
