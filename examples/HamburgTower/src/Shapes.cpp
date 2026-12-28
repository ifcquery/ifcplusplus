// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Shapes.h"

#include <stdexcept>

namespace
{
	// triangles of a polygon as indices of its points
	std::vector<std::array<int, 3> > triangulate(const Polygon& p)
	{
		std::vector<int> left(p.size());
		for (size_t i = 0; i < p.size(); ++i)
		{
			left[i] = static_cast<int>(i);
		}
		if (signedArea(p) < 0)
		{
			std::reverse(left.begin(), left.end());
		}
		auto turn = [&](int a, int b, int c) { return (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x); };
		std::vector<std::array<int, 3> > triangles;
		while (left.size() > 3)
		{
			// the best ear is the one with the largest smallest height, so that flat triangles are avoided
			size_t best = left.size();
			double best_quality = -1;
			for (size_t i = 0; i < left.size(); ++i)
			{
				const int a = left[(i + left.size() - 1) % left.size()], b = left[i], c = left[(i + 1) % left.size()];
				const double area = turn(a, b, c);
				if (area < 0)
				{
					continue;
				}
				const bool ear = std::none_of(left.begin(), left.end(), [&](int j) { return j != a && j != b && j != c && turn(a, b, j) >= 0 && turn(b, c, j) >= 0 && turn(c, a, j) >= 0; });
				const double longest = std::max({ std::hypot(p[a].x - p[b].x, p[a].y - p[b].y), std::hypot(p[b].x - p[c].x, p[b].y - p[c].y), std::hypot(p[c].x - p[a].x, p[c].y - p[a].y) });
				if (ear && area / longest > best_quality)
				{
					best_quality = area / longest;
					best = i;
				}
			}
			if (best == left.size())
			{
				throw std::runtime_error("triangulate: the outline crosses itself");
			}
			triangles.push_back({ left[(best + left.size() - 1) % left.size()], left[best], left[(best + 1) % left.size()] });
			left.erase(left.begin() + best);
		}
		triangles.push_back({ left[0], left[1], left[2] });
		return triangles;
	}

	void turnOutside(Mesh& mesh)
	{
		double volume = 0;
		for (const std::array<int, 3>& t : mesh.triangles)
		{
			volume += dot(mesh.points[t[0]], cross(mesh.points[t[1]], mesh.points[t[2]]));
		}
		if (volume < 0)
		{
			for (std::array<int, 3>& t : mesh.triangles)
			{
				std::swap(t[1], t[2]);
			}
		}
	}

	Mesh rows(const std::vector<std::vector<Vec3> >& rings, bool closed)
	{
		Mesh mesh;
		const int n = static_cast<int>(rings.front().size()), count = static_cast<int>(rings.size());
		for (const std::vector<Vec3>& ring : rings)
		{
			mesh.points.insert(mesh.points.end(), ring.begin(), ring.end());
		}
		for (int i = 0; i + (closed ? 0 : 1) < count; ++i)
		{
			for (int j = 0; j < n; ++j)
			{
				const int a = i * n + j, b = i * n + (j + 1) % n, c = (i + 1) % count * n + (j + 1) % n, d = (i + 1) % count * n + j;
				mesh.triangles.push_back({ a, b, c });
				mesh.triangles.push_back({ a, c, d });
			}
		}
		return mesh;
	}
}

Mesh sweep(const std::vector<std::vector<Vec3> >& rings, const Polygon& first, const Polygon& last)
{
	Mesh mesh = rows(rings, false);
	const int n = static_cast<int>(first.size()), end = static_cast<int>(rings.size() - 1) * n;
	// the ends run against the sides: with a counter clockwise section the first one needs the other direction
	const bool ccw = signedArea(first) > 0;
	for (const std::array<int, 3>& t : triangulate(first))
	{
		mesh.triangles.push_back(ccw ? std::array<int, 3>{ t[0], t[2], t[1] } : t);
	}
	for (const std::array<int, 3>& t : triangulate(last))
	{
		mesh.triangles.push_back(ccw ? std::array<int, 3>{ end + t[0], end + t[1], end + t[2] } : std::array<int, 3>{ end + t[0], end + t[2], end + t[1] });
	}
	turnOutside(mesh);
	return mesh;
}

Mesh sweepClosed(const std::vector<std::vector<Vec3> >& rings)
{
	Mesh mesh = rows(rings, true);
	turnOutside(mesh);
	return mesh;
}

Mesh between(const std::vector<std::vector<Vec3> >& upper, const std::vector<std::vector<Vec3> >& lower)
{
	Mesh mesh;
	const int m = static_cast<int>(upper.size()), n = static_cast<int>(upper.front().size()), half = m * n;
	for (const auto* grid : { &upper, &lower })
	{
		for (const std::vector<Vec3>& row : *grid)
		{
			mesh.points.insert(mesh.points.end(), row.begin(), row.end());
		}
	}
	auto quad = [&](int a, int b, int c, int d)
	{
		mesh.triangles.push_back({ a, b, c });
		mesh.triangles.push_back({ a, c, d });
	};
	for (int i = 0; i + 1 < m; ++i)
	{
		for (int j = 0; j + 1 < n; ++j)
		{
			const int a = i * n + j;
			quad(a, a + 1, a + n + 1, a + n);
			// the same diagonal on both sides
			mesh.triangles.push_back({ half + a, half + a + n + 1, half + a + 1 });
			mesh.triangles.push_back({ half + a, half + a + n, half + a + n + 1 });
		}
	}
	for (int j = 0; j + 1 < n; ++j)
	{
		const int end = (m - 1) * n;
		quad(j + 1, j, half + j, half + j + 1);
		quad(end + j, end + j + 1, half + end + j + 1, half + end + j);
	}
	for (int i = 0; i + 1 < m; ++i)
	{
		const int a = i * n, b = a + n - 1;
		quad(a, a + n, half + a + n, half + a);
		quad(b + n, b, half + b, half + b + n);
	}
	turnOutside(mesh);
	return mesh;
}

Mesh sheet(const std::vector<std::vector<Vec3> >& points, double thickness)
{
	std::vector<std::vector<Vec3> > other = points;
	const size_t m = points.size(), n = points.front().size();
	for (size_t i = 0; i < m; ++i)
	{
		for (size_t j = 0; j < n; ++j)
		{
			const Vec3 u = points[std::min(i + 1, m - 1)][j] - points[i > 0 ? i - 1 : 0][j], v = points[i][std::min(j + 1, n - 1)] - points[i][j > 0 ? j - 1 : 0];
			other[i][j] = points[i][j] - normalized(cross(u, v)) * thickness;
		}
	}
	return between(points, other);
}

std::vector<std::pair<double, double> > spansAt(const Polygon& area, const std::vector<Polygon>& holes, double y)
{
	std::vector<std::pair<double, double> > spans = clipLine(area, true, y);
	for (const Polygon& hole : holes)
	{
		for (const auto& [a, b] : clipLine(hole, true, y))
		{
			std::vector<std::pair<double, double> > rest;
			for (const auto& [from, to] : spans)
			{
				if (b <= from || a >= to)
				{
					rest.emplace_back(from, to);
					continue;
				}
				if (a > from) { rest.emplace_back(from, a); }
				if (b < to) { rest.emplace_back(b, to); }
			}
			spans = rest;
		}
	}
	return spans;
}

std::vector<Polygon> boards(const Polygon& area, const std::vector<Polygon>& holes, double degrees, double width, double gap)
{
	const double c = std::cos(degrees * PI / 180), s = std::sin(degrees * PI / 180);
	auto turned = [&](Polygon p)
	{
		for (Pt& q : p)
		{
			q = { q.x * c + q.y * s, q.y * c - q.x * s };
		}
		return p;
	};
	const Polygon outline = turned(area);
	std::vector<Polygon> voids;
	for (const Polygon& h : holes)
	{
		voids.push_back(turned(h));
	}
	double y0 = 1e30, y1 = -1e30;
	for (const Pt& p : outline)
	{
		y0 = std::min(y0, p.y);
		y1 = std::max(y1, p.y);
	}
	std::vector<Pt> corners = outline;
	for (const Polygon& v : voids)
	{
		corners.insert(corners.end(), v.begin(), v.end());
	}
	std::vector<Polygon> result;
	for (double y = y0 + gap; y < y1 - width / 3; y += width + gap)
	{
		const double top = std::min(y + width, y1 - 2);
		const std::vector<std::pair<double, double> > lower = spansAt(outline, voids, y + 0.5), upper = spansAt(outline, voids, top - 0.5);
		for (const auto& [a0, a1] : lower)
		{
			for (const auto& [b0, b1] : upper)
			{
				if (std::min(a1, b1) - std::max(a0, b0) < 40)
				{
					continue;
				}
				// where a board meets a hole or a branch, both edges have different lengths: then it ends with a right angle
				const bool square = lower.size() != upper.size();
				double l0 = square ? std::max(a0, b0) : a0, l1 = square ? std::min(a1, b1) : a1, u0 = square ? l0 : b0, u1 = square ? l1 : b1;
				// corners of the area between both edges
				for (const Pt& corner : corners)
				{
					for (double at : { corner.y - 0.5, corner.y + 0.5 })
					{
						if (at <= y || at >= top)
						{
							continue;
						}
						const double t = (at - y) / (top - y), left = mix(l0, u0, t), right = mix(l1, u1, t);
						for (const auto& [from, to] : spansAt(outline, voids, at))
						{
							if (from < right && to > left && std::min(to, right) - std::max(from, left) > (right - left) / 2)
							{
								const double begin = std::max(0.0, from - left), end = std::max(0.0, right - to);
								l0 += begin;
								u0 += begin;
								l1 -= end;
								u1 -= end;
							}
						}
					}
				}
				if (std::min(l1 - l0, u1 - u0) < 10)
				{
					continue;
				}
				Polygon board = { { l0, y }, { l1, y }, { u1, top }, { u0, top } };
				for (Pt& q : board)
				{
					q = { q.x * c - q.y * s, q.x * s + q.y * c };
				}
				result.push_back(board);
			}
		}
	}
	return result;
}

Polygon uncrossed(Polygon p)
{
	auto area = [](const Polygon& q)
	{
		double sum = 0;
		for (size_t i = 0; i < q.size(); ++i) { const Pt &a = q[i], &b = q[(i + 1) % q.size()]; sum += a.x * b.y - b.x * a.y; }
		return std::abs(sum);
	};
	for (size_t i = 0; i < p.size(); ++i)
	{
		for (size_t k = i + 2; k < p.size(); ++k)
		{
			const Pt a = p[i], b = p[i + 1], c = p[k], d = p[(k + 1) % p.size()];
			const double cross = (b.x - a.x) * (d.y - c.y) - (b.y - a.y) * (d.x - c.x);
			const double s = ((c.x - a.x) * (d.y - c.y) - (c.y - a.y) * (d.x - c.x)) / cross, t = ((c.x - a.x) * (b.y - a.y) - (c.y - a.y) * (b.x - a.x)) / cross;
			if (std::abs(cross) < 1e-9 || s <= 0 || s >= 1 || t <= 0 || t >= 1)
			{
				continue;
			}
			const Pt crossing = mix(a, b, s);
			Polygon loop(p.begin() + i + 1, p.begin() + k + 1), rest(p.begin(), p.begin() + i + 1);
			loop.push_back(crossing);
			rest.push_back(crossing);
			rest.insert(rest.end(), p.begin() + k + 1, p.end());
			return uncrossed(area(loop) > area(rest) ? loop : rest);
		}
	}
	return p;
}

std::vector<Pt> smoothLine(const std::vector<Pt>& p, int steps, bool closed)
{
	std::vector<Pt> result;
	const int n = static_cast<int>(p.size());
	auto at = [&](int i) { return closed ? p[(i + n) % n] : p[std::clamp(i, 0, n - 1)]; };
	for (int i = 0; i < (closed ? n : n - 1); ++i)
	{
		const Pt a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
		for (int k = 0; k < steps; ++k)
		{
			const double s = k / static_cast<double>(steps), s2 = s * s, s3 = s2 * s;
			auto f = [&](double u, double v, double w, double x) { return 0.5 * (2 * v + (w - u) * s + (2 * u - 5 * v + 4 * w - x) * s2 + (3 * v - u - 3 * w + x) * s3); };
			result.push_back({ f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y) });
		}
	}
	if (!closed)
	{
		result.push_back(p.back());
	}
	return result;
}

double lineLength(const std::vector<Pt>& line)
{
	double l = 0;
	for (size_t i = 1; i < line.size(); ++i)
	{
		l += std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
	}
	return l;
}

std::vector<Pt> divided(const std::vector<Pt>& line, int parts)
{
	std::vector<Pt> result = { line.front() };
	const double step = lineLength(line) / parts;
	double done = 0;
	for (size_t i = 1; i < line.size(); ++i)
	{
		const double l = std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
		while (static_cast<int>(result.size()) < parts && result.size() * step <= done + l)
		{
			const double t = (result.size() * step - done) / l;
			result.push_back({ mix(line[i - 1].x, line[i].x, t), mix(line[i - 1].y, line[i].y, t) });
		}
		done += l;
	}
	result.push_back(line.back());
	return result;
}

std::vector<Pt> offsetLine(const std::vector<Pt>& line, double distance)
{
	std::vector<Pt> result;
	for (size_t i = 0; i < line.size(); ++i)
	{
		const Pt &a = line[i > 0 ? i - 1 : 0], &b = line[std::min(i + 1, line.size() - 1)];
		const double l = std::hypot(b.x - a.x, b.y - a.y);
		result.push_back({ line[i].x - (b.y - a.y) / l * distance, line[i].y + (b.x - a.x) / l * distance });
	}
	return result;
}

double distanceTo(const std::vector<Pt>& line, double x, double y)
{
	double best = 1e30;
	for (size_t i = 1; i < line.size(); ++i)
	{
		const Pt &a = line[i - 1], &b = line[i];
		const double dx = b.x - a.x, dy = b.y - a.y, t = std::clamp(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
		best = std::min(best, std::hypot(a.x + dx * t - x, a.y + dy * t - y));
	}
	return best;
}

double interpolate(const std::vector<Pt>& t, double x)
{
	if (x <= t.front().x) { return t.front().y; }
	if (x >= t.back().x) { return t.back().y; }
	const size_t n = t.size();
	size_t i = 0;
	while (x > t[i + 1].x)
	{
		++i;
	}
	auto secant = [&](size_t k) { return (t[k + 1].y - t[k].y) / (t[k + 1].x - t[k].x); };
	auto slope = [&](size_t k)
	{
		if (k == 0 || k == n - 1) { return k == 0 ? secant(0) : 0.0; }
		const double a = secant(k - 1), b = secant(k);
		return a * b <= 0 ? 0 : 2 * a * b / (a + b);
	};
	const double h = t[i + 1].x - t[i].x, s = (x - t[i].x) / h, s2 = s * s, s3 = s2 * s;
	return t[i].y * (2 * s3 - 3 * s2 + 1) + slope(i) * h * (s3 - 2 * s2 + s) + t[i + 1].y * (3 * s2 - 2 * s3) + slope(i + 1) * h * (s3 - s2);
}
