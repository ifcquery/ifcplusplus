// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include <map>

#include "Pavilion.h"

// The skin of the restaurant: one smooth surface without joints. It begins at the floor, goes around the nose and over the roof, and turns down at the edge of the roof as a band with the full thickness of the shell.
// In the north west the nose is cut open, there the band goes around the opening like a C.

namespace
{
	constexpr double BAND_SPLIT = 500;		// up to this depth the band closes the whole end of the shell, then the room begins

	// Surface of triangles whose parts are joined at equal points
	struct Surface
	{
		std::vector<Vec3> points;
		std::vector<double> thickness;
		std::vector<std::array<int, 3> > triangles;
		std::map<std::array<long long, 3>, int> known;

		int add(const Vec3& p, double t)
		{
			const auto [entry, added] = known.emplace(std::array<long long, 3>{ std::llround(p.x * 20), std::llround(p.y * 20), std::llround(p.z * 20) }, static_cast<int>(points.size()));
			if (added)
			{
				points.push_back(p);
				thickness.push_back(t);
			}
			return entry->second;
		}
		// 'inside' gives for a point of the surface another one below it
		void grid(const std::vector<std::vector<Vec3> >& g, const std::vector<double>& t, const std::function<Vec3(const Vec3&)>& inside)
		{
			for (size_t i = 0; i + 1 < g.size(); ++i)
			{
				for (size_t j = 0; j + 1 < g[i].size(); ++j)
				{
					const int a = add(g[i][j], t[i]), b = add(g[i][j + 1], t[i]), c = add(g[i + 1][j + 1], t[i + 1]), d = add(g[i + 1][j], t[i + 1]);
					for (std::array<int, 3> f : { std::array<int, 3>{ a, b, c }, std::array<int, 3>{ a, c, d } })
					{
						if (f[0] == f[1] || f[1] == f[2] || f[2] == f[0]) { continue; }
						const Vec3 middle = (points[f[0]] + points[f[1]] + points[f[2]]) * (1 / 3.0);
						if (dot(normal(f), inside(middle) - middle) > 0) { std::swap(f[1], f[2]); }
						triangles.push_back(f);
					}
				}
			}
		}
		Vec3 normal(const std::array<int, 3>& f) const { return cross(points[f[1]] - points[f[0]], points[f[2]] - points[f[0]]); }

		// Closed mesh: the surface, the same one moved inwards, and the edges between them
		Mesh thick() const
		{
			Mesh mesh;
			mesh.points = points;
			std::vector<std::vector<Vec3> > normals(points.size());
			std::map<std::pair<int, int>, int> edges;
			for (const std::array<int, 3>& f : triangles)
			{
				for (int k = 0; k < 3; ++k)
				{
					normals[f[k]].push_back(normalized(normal(f)));
					++edges[{ f[k], f[(k + 1) % 3] }];
				}
			}
			for (size_t i = 0; i < points.size(); ++i)
			{
				// at a sharp edge the point has the same distance from both sides
				Vec3 move = { 0, 0, 0 };
				for (int round = 0; round < 60; ++round)
				{
					for (const Vec3& n : normals[i]) { move = move + n * ((-1 - dot(move, n)) * 0.7); }
				}
				const double l = length(move);
				Vec3 p = points[i] + move * (thickness[i] * std::min(1.0, 2 / l));
				if (shellDepth({ points[i].x, points[i].y }) < LIP + 1 && shellDepth({ p.x, p.y }) > LIP + 5)
				{
					// the skin ends in front of the floor
					const Pt q = shellPoint(shellAzimuth({ p.x, p.y }), LIP + 5);
					p = { q.x, q.y, p.z };
				}
				mesh.points.push_back(p);
			}
			const int n = static_cast<int>(points.size());
			for (const std::array<int, 3>& f : triangles)
			{
				mesh.triangles.push_back(f);
				mesh.triangles.push_back({ n + f[0], n + f[2], n + f[1] });
			}
			for (const auto& [edge, number] : edges)
			{
				const auto [u, v] = edge;
				if (edges.count({ v, u }) == 0)
				{
					mesh.triangles.push_back({ v, u, n + u });
					mesh.triangles.push_back({ v, n + u, n + v });
				}
			}
			return mesh;
		}
	};

	// Smooth curve through points with different distances
	std::vector<Pt> curve(const std::vector<Pt>& p, int steps)
	{
		auto distance = [&](size_t i) { return std::hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y); };
		auto secant = [&](size_t i) { const double l = distance(i); return Pt{ (p[i + 1].x - p[i].x) / l, (p[i + 1].y - p[i].y) / l }; };
		auto tangent = [&](size_t i) { return i == 0 ? secant(0) : i + 1 == p.size() ? secant(i - 1) : mix(secant(i - 1), secant(i), distance(i - 1) / (distance(i - 1) + distance(i))); };
		std::vector<Pt> result;
		for (size_t i = 0; i + 1 < p.size(); ++i)
		{
			const double l = distance(i);
			const Pt u = tangent(i), v = tangent(i + 1);
			for (int k = 0; k < steps; ++k)
			{
				const double s = k / static_cast<double>(steps), s2 = s * s, s3 = s2 * s, h0 = 2 * s3 - 3 * s2 + 1, h1 = (s3 - 2 * s2 + s) * l, h2 = 3 * s2 - 2 * s3, h3 = (s3 - s2) * l;
				result.push_back({ h0 * p[i].x + h1 * u.x + h2 * p[i + 1].x + h3 * v.x, h0 * p[i].y + h1 * u.y + h2 * p[i + 1].y + h3 * v.y });
			}
		}
		result.push_back(p.back());
		return result;
	}

	// Part of a line up to an x
	std::vector<Pt> upTo(const std::vector<Pt>& line, double x)
	{
		std::vector<Pt> result = { line.front() };
		for (size_t i = 1; i < line.size(); ++i)
		{
			if (line[i].x >= x)
			{
				result.push_back(mix(line[i - 1], line[i], std::clamp((x - line[i - 1].x) / std::max(1e-9, line[i].x - line[i - 1].x), 0.0, 1.0)));
				return result;
			}
			result.push_back(line[i]);
		}
		return result;
	}
	double levelAt(const std::vector<Pt>& line, double x) { return upTo(line, x).back().y; }

	// Points on a line that are closer to each other in the curves, and where the surface is steep
	std::vector<Pt> spread(const std::vector<Pt>& coarse, int parts, const std::vector<Pt>& top)
	{
		std::vector<Pt> line = { coarse.front() };
		for (size_t i = 1; i < coarse.size(); ++i)
		{
			const int pieces = static_cast<int>(std::ceil(std::hypot(coarse[i].x - coarse[i - 1].x, coarse[i].y - coarse[i - 1].y) / 10));
			for (int k = 1; k <= pieces; ++k) { line.push_back(mix(coarse[i - 1], coarse[i], k / static_cast<double>(pieces))); }
		}
		std::vector<double> sum = { 0 };
		for (size_t i = 1; i < line.size(); ++i)
		{
			const Pt u = { line[i].x - line[i - 1].x, line[i].y - line[i - 1].y }, v = i + 1 < line.size() ? Pt{ line[i + 1].x - line[i].x, line[i + 1].y - line[i].y } : u;
			const double depth = std::max(0.0, shellDepth(line[i])), before = std::max(0.0, shellDepth(line[i - 1])), rise = levelAt(top, depth) - levelAt(top, before);
			const Pt r0 = shellRoom(before), r1 = shellRoom(depth);
			sum.push_back(sum.back() + std::hypot(u.x, u.y) + 2 * std::abs(rise) + 2 * std::abs(r1.x - r0.x) + std::abs(r1.y - r0.y) + 1500 * std::abs(std::atan2(u.x * v.y - u.y * v.x, u.x * v.x + u.y * v.y)));
		}
		std::vector<Pt> result;
		size_t i = 1;
		for (int k = 0; k <= parts; ++k)
		{
			const double at = sum.back() * k / parts;
			while (i + 1 < line.size() && sum[i] < at) { ++i; }
			result.push_back(mix(line[i - 1], line[i], std::clamp((at - sum[i - 1]) / (sum[i] - sum[i - 1]), 0.0, 1.0)));
		}
		return result;
	}

	// First point of a line with this depth, the line begins outside
	Pt atDepth(const std::vector<Pt>& line, double depth)
	{
		size_t i = 1;
		while (i + 1 < line.size() && shellDepth(line[i]) < depth) { ++i; }
		Pt lower = line[i - 1], upper = line[i];
		for (int k = 0; k < 50; ++k) { const Pt m = mix(lower, upper, 0.5); (shellDepth(m) < depth ? lower : upper) = m; }
		return lower;
	}

	// Moves the closest point to the place where a line has this depth
	void snap(std::vector<Pt>& points, const std::vector<Pt>& line, double depth)
	{
		const Pt at = atDepth(line, depth);
		*std::min_element(points.begin() + 1, points.end() - 1, [&](const Pt& p, const Pt& q) { return std::hypot(p.x - at.x, p.y - at.y) < std::hypot(q.x - at.x, q.y - at.y); }) = at;
	}
}

Mesh shellSkin(double thickness)
{
	constexpr int AROUND = 20, TOP = 16;		// rows from the nose to the depth where the roof becomes flat, and from there to its edge
	// both branches of the outer side, from the nose
	const std::vector<Pt> profile = curve(shellProfile(), 12);
	const size_t nose = std::min_element(profile.begin(), profile.end(), [](const Pt& p, const Pt& q) { return p.x < q.x; }) - profile.begin();
	std::vector<Pt> low(profile.rend() - nose - 1, profile.rend()), top(profile.begin() + nose, profile.end());
	const Pt start = { 0, top.front().y };
	low.front() = top.front() = start;

	// Depths of the rows around the nose. They are close to each other where one of the surfaces is steep. Two of them are the ends of the band
	std::vector<double> rows, sum = { 0 };
	for (int i = 1; i <= static_cast<int>(NOSE); ++i)
	{
		auto change = [&](auto level) { return std::abs(level(i) - level(i - 1.0)); };
		sum.push_back(sum.back() + 1 + change([&](double d) { return levelAt(top, d); }) + change([&](double d) { return levelAt(low, std::min(d, LIP)); }) + change([](double d) { return shellRoom(d).x; }) + change([](double d) { return shellRoom(d).y; }));
	}
	for (int i = 0; i <= AROUND; ++i) { rows.push_back(static_cast<double>(std::lower_bound(sum.begin(), sum.end(), sum.back() * i / AROUND - 1e-6) - sum.begin())); }
	auto nearest = [&](double depth) { return std::min_element(rows.begin(), rows.end(), [&](double p, double q) { return std::abs(p - depth) < std::abs(q - depth); }); };
	*nearest(BAND_SPLIT) = BAND_SPLIT;
	const auto lip = nearest(LIP);
	*lip = LIP;
	const int LOW = static_cast<int>(lip - rows.begin());

	// outline: from the southern tip along the terrace to the direction of the other end, then around the north
	std::vector<Pt> outline = shellOutline();
	outline.front() = shellPoint(shellAzimuth(outline.front()), 0);
	outline.back() = shellPoint(shellAzimuth(outline.back()), 0);
	const double corner = shellAzimuth(outline.back());
	size_t split = 1;
	while (shellAzimuth(outline[split]) > corner) { ++split; }
	Pt a = outline[split - 1], b = outline[split];
	for (int i = 0; i < 50; ++i) { const Pt m = mix(a, b, 0.5); (shellAzimuth(m) > corner ? a : b) = m; }
	const size_t end = std::max_element(outline.begin(), outline.end(), [](const Pt& p, const Pt& q) { return 0.45 * p.x + 0.9 * p.y < 0.45 * q.x + 0.9 * q.y; }) - outline.begin();
	std::vector<Pt> terrace(outline.begin(), outline.begin() + split), east = { a }, west(outline.rbegin(), outline.rend() - end);
	terrace.push_back(a);
	east.insert(east.end(), outline.begin() + split, outline.begin() + end + 1);
	std::vector<Pt> south = spread(terrace, 90, top);
	for (double depth : { BAND_SPLIT, LIP }) { snap(south, terrace, depth); }
	// in the west every row around the nose ends at the edge
	std::vector<Pt> left = { west.front() };
	for (int i = 1; i <= AROUND; ++i) { left.push_back(atDepth(west, rows[i])); }
	std::vector<Pt> rest = { left.back() };
	std::copy_if(west.begin(), west.end(), std::back_inserter(rest), [](const Pt& p) { return shellDepth(p) > NOSE + 1; });
	for (const Pt& p : spread(rest, 44, top)) { if (p.x != left.back().x) { left.push_back(p); } }
	const std::vector<Pt> right = spread(east, static_cast<int>(left.size()) - 1, top);

	Surface surface;
	auto thin = [&](double width) { return thickness * std::clamp(width / 160, 0.1, 1.0); };		// the tips end in a point
	auto place = [](double azimuth, const Pt& p) { const Pt q = shellPoint(azimuth, p.x); return Vec3{ q.x, q.y, p.y }; };
	auto room = [&](const Vec3& p) { return place(shellAzimuth({ p.x, p.y }), { std::max(shellDepth({ p.x, p.y }), 650.0), 620 }); };
	// towards the tips several rows become one, so that no triangle is too narrow
	auto merged = [](int i, int number, double size) { const int remaining = std::clamp(static_cast<int>(size / 25), 1, number); return static_cast<int>(std::lround(std::lround(i * remaining / static_cast<double>(number)) * number / static_cast<double>(remaining))); };
	auto flat = [&](int i) { return std::pow(i / static_cast<double>(TOP), 1.5); };
	std::vector<std::vector<Vec3> > grid;
	std::vector<double> width;
	for (const Pt& p : south)
	{
		const double azimuth = shellAzimuth(p), depth = std::max(0.0, shellDepth(p)), curved = std::min(NOSE, depth / 2), lowest = std::min(LIP, depth);
		std::vector<Vec3> column;
		for (int i = LOW; i > 0; --i) { const double at = rows[merged(i, LOW, 2 * depth)] / LIP * lowest; column.push_back(place(azimuth, { at, levelAt(low, at) })); }
		for (int i = 0; i <= AROUND; ++i) { const double at = rows[merged(i, AROUND, 2 * depth)] / NOSE * curved; column.push_back(place(azimuth, { at, levelAt(top, at) })); }
		for (int i = 1; i <= TOP; ++i) { const double at = mix(curved, depth, flat(merged(i, TOP, depth))); column.push_back(place(azimuth, { at, levelAt(top, at) })); }
		grid.push_back(column);
		width.push_back(thin(depth));
	}
	surface.grid(grid, width, room);

	// roof of the northern part, in lines from its western to its eastern edge
	grid.clear();
	width.clear();
	for (int j = 0; j < static_cast<int>(left.size()); ++j)
	{
		std::vector<Vec3> column;
		auto roof = [&](const Pt& p) { column.push_back({ p.x, p.y, levelAt(top, std::max(0.0, shellDepth(p))) }); };
		const std::vector<Pt> line = divided({ left[j], right[j] }, 200);
		for (int i = 0; i < AROUND; ++i) { roof(i <= j ? left[j] : atDepth(line, rows[i])); }
		const Pt from = j >= AROUND ? left[j] : atDepth(line, NOSE);
		for (int i = 0; i <= TOP; ++i) { roof(mix(from, right[j], flat(merged(i, TOP, std::hypot(right[j].x - from.x, right[j].y - from.y) / 4)))); }
		grid.push_back(column);
		width.push_back(thickness);
	}
	surface.grid(grid, width, [](const Vec3& p) { return p - Vec3{ 0, 0, 100 }; });

	// its lower side, from the edge to the floor
	grid.clear();
	width.clear();
	for (int j = 0; j <= LOW; ++j)
	{
		std::vector<Vec3> column;
		for (int i = 0; i <= LOW; ++i) { column.push_back(place(shellAzimuth(left[j]), { rows[std::max(i, j)], levelAt(low, rows[std::max(i, j)]) })); }
		grid.push_back(column);
		width.push_back(thickness);
	}
	surface.grid(grid, width, [](const Vec3& p) { return p + Vec3{ 0, 0, 100 }; });

	// the band along the edge. Where the room begins it splits into the edge of the roof and the edge of the floor
	std::vector<Pt> edge = south;
	edge.insert(edge.end(), right.begin() + 1, right.end());
	edge.insert(edge.end(), left.rbegin() + 1, left.rend());
	const std::vector<Pt> behind = offsetLine(edge, 100);
	for (size_t i = 0; i + 1 < edge.size(); ++i)
	{
		std::vector<std::vector<Vec3> > upper, lower;
		width.clear();
		for (size_t k : { i, i + 1 })
		{
			const Pt& p = edge[k];
			const double depth = std::max(0.0, shellDepth(p)), closed = mix(start.y, shellRoom(BAND_SPLIT).x, depth / BAND_SPLIT);
			const bool open = depth > BAND_SPLIT + 0.01;
			upper.push_back({ { p.x, p.y, levelAt(top, depth) }, { p.x, p.y, open ? shellLevel(depth, 1) - 10 * std::clamp((depth - BAND_SPLIT) / 200, 0.0, 1.0) : closed } });
			lower.push_back({ { p.x, p.y, open ? shellRoom(depth).x : closed }, { p.x, p.y, levelAt(low, std::min(LIP, depth)) } });
			width.push_back(thin(depth));
		}
		auto inside = [&](const Vec3& p) { const Pt m = mix(edge[i], edge[i + 1], 0.5), n = mix(behind[i], behind[i + 1], 0.5); return p + Vec3{ n.x - m.x, n.y - m.y, 0 }; };
		surface.grid(upper, width, inside);
		if (std::max(shellDepth(edge[i]), shellDepth(edge[i + 1])) < LIP + 0.01) { surface.grid(lower, width, inside); }
	}
	return surface.thick();
}
