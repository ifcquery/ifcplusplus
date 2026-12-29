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

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include "ifcpp/model/GlobalDefines.h"

namespace ifcpp
{

// Vectors, placements, polygons and meshes. All lengths are in mm, z is up

constexpr double PI = 3.14159265358979323846;

// ---- vectors and placements ---------------------------------------------------------------------------------------
struct Vec3
{
	double x = 0, y = 0, z = 0;
};
inline Vec3 operator+(const Vec3& a, const Vec3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3 operator*(const Vec3& a, double f) { return { a.x * f, a.y * f, a.z * f }; }
inline Vec3 operator-(const Vec3& a) { return { -a.x, -a.y, -a.z }; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline double length(const Vec3& a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalized(const Vec3& a) { const double l = length(a); return { a.x / l, a.y / l, a.z / l }; }

// Coordinate system with its origin and its three axes, given in the coordinates of its parent
struct Frame
{
	Vec3 o;
	Vec3 x = { 1, 0, 0 }, y = { 0, 1, 0 }, z = { 0, 0, 1 };

	Vec3 point(const Vec3& p) const { return o + x * p.x + y * p.y + z * p.z; }
	Vec3 direction(const Vec3& d) const { return x * d.x + y * d.y + z * d.z; }
	Frame operator*(const Frame& child) const { return { point(child.o), direction(child.x), direction(child.y), direction(child.z) }; }
	Frame inverse() const
	{
		Frame f;
		f.x = { x.x, y.x, z.x };
		f.y = { x.y, y.y, z.y };
		f.z = { x.z, y.z, z.z };
		f.o = -f.direction(o);
		return f;
	}
	// the same directions, the origin moved within this frame
	Frame at(double dx, double dy, double dz) const { return { point({ dx, dy, dz }), x, y, z }; }
	// turned around the own z axis, angle in degrees
	Frame turned(double degrees) const
	{
		const double c = std::cos(degrees * PI / 180), s = std::sin(degrees * PI / 180);
		return { o, x * c + y * s, y * c - x * s, z };
	}
};
struct Bounds
{
	Vec3 lo = { 1e30, 1e30, 1e30 }, hi = { -1e30, -1e30, -1e30 };
	void add(const Vec3& p)
	{
		lo = { std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z) };
		hi = { std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z) };
	}
};
inline Frame frameAt(double x, double y, double z) { return { { x, y, z } }; }
inline Frame frameAt(const Vec3& origin) { return { origin }; }
// z axis as given, x axis as close to x_hint as possible
IFCQUERY_EXPORT Frame frameZX(const Vec3& origin, const Vec3& z_axis, const Vec3& x_hint);
// z axis as given, y axis as close to y_hint as possible. For members: z is the axis of the member, y the direction of the web
IFCQUERY_EXPORT Frame frameZY(const Vec3& origin, const Vec3& z_axis, const Vec3& y_hint);

// ---- polygons -----------------------------------------------------------------------------------------------------
struct Pt
{
	double x = 0, y = 0;
};
using Polygon = std::vector<Pt>;
inline Polygon rect(double x0, double y0, double x1, double y1) { return { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } }; }
IFCQUERY_EXPORT double signedArea(const Polygon& p);
IFCQUERY_EXPORT bool contains(const Polygon& p, double x, double y);
IFCQUERY_EXPORT Polygon regularPolygon(double radius, int corners, double start_angle = 0);
IFCQUERY_EXPORT Polygon roundedRect(double x0, double y0, double x1, double y1, double radius, int segments = 4);
// Moves each edge of a polygon (counter clockwise) inwards. 'distances' has one value, or one value for each edge
IFCQUERY_EXPORT Polygon offsetPolygon(const Polygon& p, const std::vector<double>& distances);
// Parts of the line x = value (along_x = false) or y = value (along_x = true) that lie inside the polygon
IFCQUERY_EXPORT std::vector<std::pair<double, double> > clipLine(const Polygon& p, bool along_x, double value);
IFCQUERY_EXPORT std::vector<Polygon> convexPieces(Polygon p);

struct Rect
{
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	bool overlaps(const Rect& o, double tolerance = 1) const { return x0 < o.x1 - tolerance && o.x0 < x1 - tolerance && y0 < o.y1 - tolerance && o.y0 < y1 - tolerance; }
	bool contains(double x, double y) const { return x > x0 && x < x1 && y > y0 && y < y1; }
};

struct Region
{
	Polygon outline;
	std::vector<Polygon> voids;
};
// Union of the first rectangles minus the second ones, as polygons with voids
IFCQUERY_EXPORT std::vector<Region> rectRegion(const std::vector<Rect>& add, const std::vector<Rect>& subtract);

// ---- meshes -------------------------------------------------------------------------------------------------------
struct IFCQUERY_EXPORT Mesh
{
	std::vector<Vec3> points;
	std::vector<std::array<int, 3> > triangles;
	bool closed = true;
	bool exact = false;	// false: the points are written in steps of 0.1 mm, which keeps the file small. true: in steps of 0.001 mm, for a mesh that lies on other parts

	void append(const Mesh& other);
	void transform(const std::function<Vec3(const Vec3&)>& f);
	void scale(double fx, double fy, double fz) { transform([&](const Vec3& p) { return Vec3{ p.x * fx, p.y * fy, p.z * fz }; }); }
	void place(const Frame& f) { transform([&](const Vec3& p) { return f.point(p); }); }
};
using MeshPtr = std::shared_ptr<const Mesh>;

// Closed surface through rings with the same number of points, flat or pointed at both ends. The rings run counter clockwise when seen from the end
IFCQUERY_EXPORT Mesh loft(const std::vector<std::vector<Vec3> >& rings);
// Tube with changing radius along a path
IFCQUERY_EXPORT Mesh taperedTube(const std::vector<Vec3>& path, const std::vector<double>& radii, int corners);
// Box with rounded edges, centred at the origin. 'exponent': 2 is an ellipsoid, higher values come closer to a box
IFCQUERY_EXPORT Mesh cushion(double dx, double dy, double dz, double exponent, int around = 20, int rings = 10);
// Turned shape: radius and height, from the bottom to the top
IFCQUERY_EXPORT Mesh turned(const std::vector<Pt>& radius_height, int corners = 20);
}
