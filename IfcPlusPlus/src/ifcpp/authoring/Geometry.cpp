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

#include "Geometry.h"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace ifcpp
{
Frame frameZX(const Vec3& origin, const Vec3& z_axis, const Vec3& x_hint)
{
	Frame f;
	f.o = origin;
	f.z = normalized(z_axis);
	f.y = normalized(cross(f.z, x_hint));
	f.x = cross(f.y, f.z);
	return f;
}

Frame frameZY(const Vec3& origin, const Vec3& z_axis, const Vec3& y_hint)
{
	Frame f;
	f.o = origin;
	f.z = normalized(z_axis);
	f.x = normalized(cross(y_hint, f.z));
	f.y = cross(f.z, f.x);
	return f;
}

// ---- polygons -----------------------------------------------------------------------------------------------------
double signedArea(const Polygon& p)
{
	double area = 0;
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Pt& a = p[i];
		const Pt& b = p[(i + 1) % p.size()];
		area += a.x * b.y - b.x * a.y;
	}
	return area / 2;
}

bool contains(const Polygon& p, double x, double y)
{
	bool inside = false;
	for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
	{
		if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x)
		{
			inside = !inside;
		}
	}
	return inside;
}

Polygon regularPolygon(double radius, int corners, double start_angle)
{
	Polygon p;
	for (int i = 0; i < corners; ++i)
	{
		const double angle = start_angle + 2 * PI * i / corners;
		p.push_back({ radius * std::cos(angle), radius * std::sin(angle) });
	}
	return p;
}

Polygon roundedRect(double x0, double y0, double x1, double y1, double radius, int segments)
{
	Polygon p;
	const Pt centres[4] = { { x1 - radius, y0 + radius }, { x1 - radius, y1 - radius }, { x0 + radius, y1 - radius }, { x0 + radius, y0 + radius } };
	for (int c = 0; c < 4; ++c)
	{
		for (int i = 0; i <= segments; ++i)
		{
			const double angle = PI / 2 * (c - 1 + static_cast<double>(i) / segments);
			p.push_back({ centres[c].x + radius * std::cos(angle), centres[c].y + radius * std::sin(angle) });
		}
	}
	return p;
}

Polygon offsetPolygon(const Polygon& p, const std::vector<double>& distances)
{
	const size_t n = p.size();
	Polygon result;
	auto line = [&](size_t i, Pt& origin, Pt& direction)
	{
		const Pt& a = p[i % n];
		const Pt& b = p[(i + 1) % n];
		const double l = std::hypot(b.x - a.x, b.y - a.y), d = distances.size() == 1 ? distances[0] : distances[i % n];
		direction = { (b.x - a.x) / l, (b.y - a.y) / l };
		origin = { a.x - direction.y * d, a.y + direction.x * d };
	};
	for (size_t i = 0; i < n; ++i)
	{
		Pt o0, d0, o1, d1;
		line(i + n - 1, o0, d0);
		line(i, o1, d1);
		const double det = d0.x * d1.y - d0.y * d1.x;
		if (std::abs(det) < 1e-9)
		{
			throw std::runtime_error("offsetPolygon: parallel edges");
		}
		const double t = ((o1.x - o0.x) * d1.y - (o1.y - o0.y) * d1.x) / det;
		result.push_back({ o0.x + d0.x * t, o0.y + d0.y * t });
	}
	return result;
}

std::vector<std::pair<double, double> > clipLine(const Polygon& p, bool along_x, double value)
{
	std::vector<double> cuts;
	for (size_t i = 0; i < p.size(); ++i)
	{
		Pt a = p[i], b = p[(i + 1) % p.size()];
		if (!along_x)
		{
			std::swap(a.x, a.y);
			std::swap(b.x, b.y);
		}
		if ((a.y > value) != (b.y > value))
		{
			cuts.push_back(a.x + (b.x - a.x) * (value - a.y) / (b.y - a.y));
		}
	}
	std::sort(cuts.begin(), cuts.end());
	std::vector<std::pair<double, double> > result;
	for (size_t i = 0; i + 1 < cuts.size(); i += 2)
	{
		if (cuts[i + 1] - cuts[i] > 1)
		{
			result.emplace_back(cuts[i], cuts[i + 1]);
		}
	}
	return result;
}

std::vector<Polygon> convexPieces(Polygon p)
{
	auto turn = [](const Pt& a, const Pt& b, const Pt& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
	if (signedArea(p) < 0)
	{
		std::reverse(p.begin(), p.end());
	}
	bool convex = true;
	for (size_t i = 0; i < p.size() && convex; ++i)
	{
		convex = turn(p[i], p[(i + 1) % p.size()], p[(i + 2) % p.size()]) > -1e-6;
	}
	if (convex)
	{
		return { p };
	}
	std::vector<Polygon> triangles;
	while (p.size() > 3)
	{
		bool found = false;
		for (size_t i = 0; i < p.size() && !found; ++i)
		{
			const size_t ia = (i + p.size() - 1) % p.size(), ic = (i + 1) % p.size();
			const Pt a = p[ia], b = p[i], c = p[ic];
			if (turn(a, b, c) <= 1e-9)
			{
				continue;
			}
			bool ear = true;
			for (size_t j = 0; j < p.size() && ear; ++j)
			{
				if (j != ia && j != i && j != ic)
				{
					ear = !(turn(a, b, p[j]) > 1e-9 && turn(b, c, p[j]) > 1e-9 && turn(c, a, p[j]) > 1e-9);
				}
			}
			if (ear)
			{
				triangles.push_back({ a, b, c });
				p.erase(p.begin() + i);
				found = true;
			}
		}
		if (!found)
		{
			break;
		}
	}
	if (p.size() == 3)
	{
		triangles.push_back(p);
	}
	return triangles;
}

std::vector<Region> rectRegion(const std::vector<Rect>& add, const std::vector<Rect>& subtract)
{
	if (add.empty())
	{
		return {};
	}
	std::vector<double> xs, ys;
	for (const std::vector<Rect>* list : { &add, &subtract })
	{
		for (const Rect& r : *list)
		{
			xs.insert(xs.end(), { r.x0, r.x1 });
			ys.insert(ys.end(), { r.y0, r.y1 });
		}
	}
	auto unique = [](std::vector<double>& v)
	{
		std::sort(v.begin(), v.end());
		v.erase(std::unique(v.begin(), v.end(), [](double a, double b) { return std::abs(a - b) < 0.5; }), v.end());
	};
	unique(xs);
	unique(ys);
	const int nx = static_cast<int>(xs.size()) - 1, ny = static_cast<int>(ys.size()) - 1;
	auto filled = [&](int i, int j)
	{
		if (i < 0 || j < 0 || i >= nx || j >= ny)
		{
			return false;
		}
		const double x = (xs[i] + xs[i + 1]) / 2, y = (ys[j] + ys[j + 1]) / 2;
		auto hit = [&](const Rect& r) { return r.contains(x, y); };
		return std::any_of(add.begin(), add.end(), hit) && std::none_of(subtract.begin(), subtract.end(), hit);
	};
	std::vector<std::vector<char> > cells(nx, std::vector<char>(ny));
	for (int i = 0; i < nx; ++i)
	{
		for (int j = 0; j < ny; ++j)
		{
			cells[i][j] = filled(i, j);
		}
	}
	auto cell = [&](int i, int j) { return i >= 0 && j >= 0 && i < nx && j < ny && cells[i][j]; };

	// directed edges with the area on their left side, from grid point to grid point
	using Node = std::pair<int, int>;
	std::map<Node, std::vector<Node> > edges;
	for (int i = 0; i < nx; ++i)
	{
		for (int j = 0; j < ny; ++j)
		{
			if (!cell(i, j))
			{
				continue;
			}
			if (!cell(i, j - 1)) { edges[{ i, j }].push_back({ i + 1, j }); }
			if (!cell(i + 1, j)) { edges[{ i + 1, j }].push_back({ i + 1, j + 1 }); }
			if (!cell(i, j + 1)) { edges[{ i + 1, j + 1 }].push_back({ i, j + 1 }); }
			if (!cell(i - 1, j)) { edges[{ i, j + 1 }].push_back({ i, j }); }
		}
	}
	std::vector<Region> regions;
	std::vector<Polygon> holes;
	while (!edges.empty())
	{
		const Node start = edges.begin()->first;
		Node current = start;
		Node direction = { 0, 0 };
		std::vector<Node> loop;
		do
		{
			std::vector<Node>& out = edges[current];
			size_t best = 0;
			if (out.size() > 1)
			{
				// two areas touch at this point: turn left, so that they stay separate
				for (size_t k = 0; k < out.size(); ++k)
				{
					const Node d = { out[k].first - current.first, out[k].second - current.second };
					if (direction.first * d.second - direction.second * d.first > 0)
					{
						best = k;
					}
				}
			}
			const Node next = out[best];
			out.erase(out.begin() + best);
			if (out.empty())
			{
				edges.erase(current);
			}
			direction = { next.first - current.first, next.second - current.second };
			loop.push_back(current);
			current = next;
		} while (current != start);
		Polygon polygon;
		for (size_t k = 0; k < loop.size(); ++k)
		{
			const Node& a = loop[(k + loop.size() - 1) % loop.size()];
			const Node& b = loop[k];
			const Node& c = loop[(k + 1) % loop.size()];
			if ((a.first == b.first) != (b.first == c.first))	// only the corners
			{
				polygon.push_back({ xs[b.first], ys[b.second] });
			}
		}
		if (signedArea(polygon) > 0)
		{
			regions.push_back({ polygon, {} });
		}
		else
		{
			holes.push_back(polygon);
		}
	}
	for (const Polygon& hole : holes)
	{
		for (Region& region : regions)
		{
			// a point next to the first corner of the hole, inside the filled area
			const Pt& p = hole[0];
			bool inside = false;
			for (double dx : { -0.7, 0.7 })
			{
				for (double dy : { -0.7, 0.7 })
				{
					inside = inside || (contains(region.outline, p.x + dx, p.y + dy) && !contains(hole, p.x + dx, p.y + dy));
				}
			}
			if (inside && std::abs(signedArea(hole)) < signedArea(region.outline))
			{
				region.voids.push_back(hole);
				break;
			}
		}
	}
	return regions;
}

// ---- meshes -------------------------------------------------------------------------------------------------------
void Mesh::append(const Mesh& other)
{
	const int offset = static_cast<int>(points.size());
	points.insert(points.end(), other.points.begin(), other.points.end());
	for (const std::array<int, 3>& t : other.triangles)
	{
		triangles.push_back({ t[0] + offset, t[1] + offset, t[2] + offset });
	}
	closed = closed && other.closed;
}

void Mesh::transform(const std::function<Vec3(const Vec3&)>& f)
{
	for (Vec3& p : points)
	{
		p = f(p);
	}
}

Mesh loft(const std::vector<std::vector<Vec3> >& rings)
{
	Mesh mesh;
	std::vector<std::vector<int> > index;
	for (const std::vector<Vec3>& ring : rings)
	{
		std::vector<int> ids;
		for (const Vec3& p : ring)
		{
			ids.push_back(static_cast<int>(mesh.points.size()));
			mesh.points.push_back(p);
		}
		index.push_back(ids);
	}
	auto triangle = [&](int a, int b, int c)
	{
		if (a != b && b != c && c != a)
		{
			mesh.triangles.push_back({ a, b, c });
		}
	};
	for (size_t r = 0; r + 1 < index.size(); ++r)
	{
		const std::vector<int>& lower = index[r];
		const std::vector<int>& upper = index[r + 1];
		if (lower.size() == 1 && upper.size() > 1)
		{
			for (size_t i = 0; i < upper.size(); ++i)
			{
				triangle(lower[0], upper[(i + 1) % upper.size()], upper[i]);
			}
			continue;
		}
		if (upper.size() == 1)
		{
			for (size_t i = 0; i < lower.size(); ++i)
			{
				triangle(lower[i], lower[(i + 1) % lower.size()], upper[0]);
			}
			continue;
		}
		for (size_t i = 0; i < lower.size(); ++i)
		{
			const size_t j = (i + 1) % lower.size();
			triangle(lower[i], lower[j], upper[j]);
			triangle(lower[i], upper[j], upper[i]);
		}
	}
	// flat ends: a fan from the centre
	for (int end = 0; end < 2; ++end)
	{
		const std::vector<int>& ring = end == 0 ? index.front() : index.back();
		if (ring.size() < 3)
		{
			continue;
		}
		Vec3 centre;
		for (int i : ring)
		{
			centre = centre + mesh.points[i] * (1.0 / ring.size());
		}
		const int c = static_cast<int>(mesh.points.size());
		mesh.points.push_back(centre);
		for (size_t i = 0; i < ring.size(); ++i)
		{
			const size_t j = (i + 1) % ring.size();
			if (end == 0)
			{
				triangle(c, ring[j], ring[i]);
			}
			else
			{
				triangle(c, ring[i], ring[j]);
			}
		}
	}
	return mesh;
}

Mesh taperedTube(const std::vector<Vec3>& path, const std::vector<double>& radii, int corners)
{
	std::vector<std::vector<Vec3> > rings;
	Vec3 hint = { 1, 0, 0 };
	for (size_t i = 0; i < path.size(); ++i)
	{
		const Vec3 direction = normalized(path[std::min(i + 1, path.size() - 1)] - path[i == 0 ? 0 : i - 1]);
		if (i == 0 && std::abs(direction.x) > 0.8)
		{
			hint = { 0, 1, 0 };
		}
		const Frame f = frameZX(path[i], direction, hint);
		hint = f.x;		// the rings follow each other without a twist
		std::vector<Vec3> ring;
		for (const Pt& p : regularPolygon(radii[i], corners))
		{
			ring.push_back(f.point({ p.x, p.y, 0 }));
		}
		rings.push_back(ring);
	}
	return loft(rings);
}

Mesh cushion(double dx, double dy, double dz, double exponent, int around, int rings)
{
	auto power = [&](double v) { return (v < 0 ? -1 : 1) * std::pow(std::abs(v), 2 / exponent); };
	std::vector<std::vector<Vec3> > all;
	all.push_back({ { 0, 0, -dz / 2 } });
	for (int r = 1; r < rings; ++r)
	{
		const double phi = -PI / 2 + PI * r / rings;
		std::vector<Vec3> ring;
		for (int i = 0; i < around; ++i)
		{
			const double theta = 2 * PI * i / around;
			ring.push_back({ dx / 2 * power(std::cos(phi)) * power(std::cos(theta)), dy / 2 * power(std::cos(phi)) * power(std::sin(theta)), dz / 2 * power(std::sin(phi)) });
		}
		all.push_back(ring);
	}
	all.push_back({ { 0, 0, dz / 2 } });
	return loft(all);
}

Mesh turned(const std::vector<Pt>& radius_height, int corners)
{
	std::vector<std::vector<Vec3> > rings;
	for (const Pt& p : radius_height)
	{
		if (p.x < 0.01)
		{
			rings.push_back({ { 0, 0, p.y } });
			continue;
		}
		std::vector<Vec3> ring;
		for (const Pt& q : regularPolygon(p.x, corners))
		{
			ring.push_back({ q.x, q.y, p.y });
		}
		rings.push_back(ring);
	}
	return loft(rings);
}
}
