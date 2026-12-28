// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include <functional>
#include <vector>
#include "ifcpp/authoring/Author.h"

using namespace ifcpp;

// Shapes that the authoring layer does not have: sections that are swept along the facets of the tower, sheets with a double curvature, and floors of boards

// Closed mesh from a cross section that can change along its way. All rings have the same number of points. Without ends, the last ring is joined with the first one.
// 'first' and 'last' are the cross sections at both ends in two dimensions, they decide how the ends are closed
Mesh sweep(const std::vector<std::vector<Vec3> >& rings, const Polygon& first, const Polygon& last);
Mesh sweepClosed(const std::vector<std::vector<Vec3> >& rings);
// Sheet through a grid of points, points[row][column]. The other side is moved by 'thickness' against the normal
Mesh sheet(const std::vector<std::vector<Vec3> >& points, double thickness);
// Solid between two grids with the same number of points
Mesh between(const std::vector<std::vector<Vec3> >& upper, const std::vector<std::vector<Vec3> >& lower);

// Parts of the line at y that are inside of an area
std::vector<std::pair<double, double> > spansAt(const Polygon& area, const std::vector<Polygon>& holes, double y);
// Boards that fill an area. 'degrees' is their direction
std::vector<Polygon> boards(const Polygon& area, const std::vector<Polygon>& holes, double degrees, double width, double gap);

// Without the small loops where the outline crosses itself
Polygon uncrossed(Polygon p);

// Points on a curve through the given points
std::vector<Pt> smoothLine(const std::vector<Pt>& points, int steps, bool closed = false);
// Points in equal distances on a line, both ends included
std::vector<Pt> divided(const std::vector<Pt>& line, int parts);
// The line moved to its left side
std::vector<Pt> offsetLine(const std::vector<Pt>& line, double distance);
double lineLength(const std::vector<Pt>& line);
double distanceTo(const std::vector<Pt>& line, double x, double y);
// Smooth interpolation in a table of x and y without overshooting
double interpolate(const std::vector<Pt>& table, double x);
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline Pt mix(const Pt& a, const Pt& b, double t) { return { mix(a.x, b.x, t), mix(a.y, b.y, t) }; }
inline Vec3 mix(const Vec3& a, const Vec3& b, double t) { return a + (b - a) * t; }
inline double smoothStep(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * (3 - 2 * t); }
