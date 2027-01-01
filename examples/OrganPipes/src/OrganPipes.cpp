#include "OrganPipes.h"

#include <algorithm>
#include <set>

namespace
{
	std::vector<double> heights(double (*of)(int))
	{
		std::vector<double> z;
		for (int level = B1; level < NUM_LEVELS; ++level) { z.push_back(of(level)); }
		return z;
	}

	double length(const Pt& a, const Pt& b) { return std::hypot(b.x - a.x, b.y - a.y); }
	bool same(const Pt& a, const Pt& b) { return length(a, b) < 5; }

	// distance from two shapes with a fillet between them
	double join(double a, double b)
	{
		return std::max(FILLET, std::min(a, b)) - std::hypot(std::max(FILLET - a, 0.0), std::max(FILLET - b, 0.0));
	}
	double pipesAt(int level, double x, double y)
	{
		double d = 1e6;
		for (int i = 0; i < NUM_PIPES; ++i) { if (exists(i, level)) { d = join(d, std::hypot(x - PIPES[i].x, y - PIPES[i].y) - PIPES[i].r); } }
		return d;
	}
	Pt gradient(int level, const Pt& p)
	{
		const double e = 1;
		return { (pipesAt(level, p.x + e, p.y) - pipesAt(level, p.x - e, p.y)) / (2 * e), (pipesAt(level, p.x, p.y + e) - pipesAt(level, p.x, p.y - e)) / (2 * e) };
	}
	Pt ontoOutline(int level, Pt p)
	{
		for (int i = 0; i < 8; ++i)
		{
			const double d = pipesAt(level, p.x, p.y);
			const Pt g = gradient(level, p);
			const double g2 = std::max(0.3, g.x * g.x + g.y * g.y);
			p = { p.x - d * g.x / g2, p.y - d * g.y / g2 };
		}
		return p;
	}

	// line of the flat end beside a block. A point is on the side of the block if the value is positive
	double beyond(const Neighbour& n, const Pt& p)
	{
		const double l = length(n.street, n.yard), side = n.street.y < 0 ? 1 : -1;		// the block is at +x
		return side * ((p.x - n.street.x) * (n.yard.y - n.street.y) - (p.y - n.street.y) * (n.yard.x - n.street.x)) / l + NEIGHBOUR_JOINT;
	}

	Polygon trace(int level)
	{
		// around the storey in small steps, from a post that all storeys have
		const Pt start = { PIPES[P0].x - PIPES[P0].r, PIPES[P0].y };
		std::vector<Pt> line = { start };
		const double step = 25;
		for (Pt p = start; line.size() < 20000;)
		{
			const Pt g = gradient(level, p);
			const double l = std::hypot(g.x, g.y);
			p = ontoOutline(level, { p.x - g.y / l * step, p.y + g.x / l * step });		// the building is on the left
			if (line.size() > 10 && length(p, start) < step * 0.9) { break; }
			line.push_back(p);
		}
		std::vector<double> at = { 0 };
		for (size_t i = 1; i < line.size(); ++i) { at.push_back(at.back() + length(line[i - 1], line[i])); }
		const double total = at.back() + length(line.back(), start);
		// posts at fixed angles of the pipes, and evenly in the curves between them
		struct Mark { double s; Pt p; };
		std::vector<Mark> marks;
		for (int i = 0; i < NUM_PIPES; ++i)
		{
			if (!exists(i, level)) { continue; }
			const Pipe& pipe = PIPES[i];
			const int n = static_cast<int>(std::lround(2 * PI * pipe.r / UNIT / 2)) * 2;		// even, so that there is one at 180 degrees
			for (int k = 0; k < n; ++k)
			{
				const double angle = 2 * PI * k / n;
				const Pt p = { pipe.x + pipe.r * std::cos(angle), pipe.y + pipe.r * std::sin(angle) };
				if (std::abs(pipesAt(level, p.x, p.y)) > 1) { continue; }
				size_t best = 0;
				for (size_t j = 0; j < line.size(); ++j) { if (length(line[j], p) < length(line[best], p)) { best = j; } }
				if (length(line[best], p) > 2 * step) { continue; }
				const Pt &a = line[best], &b = line[(best + 1) % line.size()];
				const double along = ((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / length(a, b);
				marks.push_back({ i == P0 && k == n / 2 ? 0 : at[best] + along, p });
			}
		}
		std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.s < b.s; });
		std::vector<Mark> posts;
		for (const Mark& m : marks) { if (posts.empty() || m.s - posts.back().s > 800) { posts.push_back(m); } }
		while (total - posts.back().s < 800) { posts.pop_back(); }
		Polygon result;
		for (size_t i = 0; i < posts.size(); ++i)
		{
			const double s0 = posts[i].s, s1 = i + 1 < posts.size() ? posts[i + 1].s : total;
			const Pt &from = posts[i].p, &to = posts[(i + 1) % posts.size()].p;
			int n = std::max(1, static_cast<int>(std::lround((s1 - s0) / UNIT)));
			if (n % 2 && pipesAt(level, (from.x + to.x) / 2, (from.y + to.y) / 2) > 60) { ++n; }		// between two pipes: with a post in the middle of the curve
			result.push_back(from);
			for (int k = 1; k < n; ++k)
			{
				const double s = s0 + (s1 - s0) * k / n;
				const size_t j = std::min<size_t>(std::upper_bound(at.begin(), at.end(), s) - at.begin(), line.size()) - 1;
				const Pt &a = line[j], &b = line[(j + 1) % line.size()];
				const double u = (s - at[j]) / length(a, b);
				result.push_back(ontoOutline(level, { a.x + u * (b.x - a.x), a.y + u * (b.y - a.y) }));
			}
		}
		// flat ends beside the existing blocks
		for (const Neighbour& b : NEIGHBOURS_AT)
		{
			if (!exists(b.pipe, level)) { continue; }
			const Pipe& pipe = PIPES[b.pipe];
			auto out = [&](const Pt& p) { return length(p, { pipe.x, pipe.y }) < pipe.r + 100 && beyond(b, p) > 0; };
			const size_t n = result.size();
			size_t first = 0;
			while (!(out(result[first]) && !out(result[(first + n - 1) % n]))) { ++first; }
			std::rotate(result.begin(), result.begin() + first, result.end());
			size_t count = 0;
			while (out(result[count])) { ++count; }
			// where the circle meets the line. The posts beside it are not closer than 900 mm
			const double distance = -beyond(b, { pipe.x, pipe.y }), half = std::sqrt(pipe.r * pipe.r - distance * distance), l = length(b.street, b.yard);
			const Pt u = { (b.yard.x - b.street.x) / l, (b.yard.y - b.street.y) / l };
			const double along = (pipe.x - b.street.x) * u.x + (pipe.y - b.street.y) * u.y, side = b.street.y < 0 ? 1 : -1;
			auto point = [&](double s) { return Pt{ b.street.x + u.x * s - side * u.y * NEIGHBOUR_JOINT, b.street.y + u.y * s + side * u.x * NEIGHBOUR_JOINT }; };
			const Pt p = point(along - half), q = point(along + half);
			const bool p_first = p.y < q.y;		// the outline goes towards +y at the end of +x
			result.erase(result.begin(), result.begin() + count);
			const Pt a = p_first ? p : q, c = p_first ? q : p;
			while (length(result.front(), c) < 900) { result.erase(result.begin()); }
			while (length(result.back(), a) < 900) { result.pop_back(); }
			result.insert(result.begin(), { a, c });
		}
		// the post in the west of the first pipe is always the first one
		size_t first = 0;
		while (!same(result[first], start)) { ++first; }
		std::rotate(result.begin(), result.begin() + first, result.end());
		static std::vector<Pt> known;		// so that all storeys have exactly the same posts
		for (Pt& p : result)
		{
			const auto post = std::find_if(known.begin(), known.end(), [&](const Pt& q) { return same(p, q); });
			if (post == known.end()) { p = { std::round(p.x * 10) / 10, std::round(p.y * 10) / 10 }; known.push_back(p); }
			else { p = *post; }
		}
		return result;
	}
}

bool atNeighbour(const Pt& a, const Pt& b)
{
	return std::any_of(std::begin(NEIGHBOURS_AT), std::end(NEIGHBOURS_AT), [&](const Neighbour& n) { return std::abs(beyond(n, a)) < 2 && std::abs(beyond(n, b)) < 2 && length(a, { PIPES[n.pipe].x, PIPES[n.pipe].y }) < PIPES[n.pipe].r + 50; });
}

double behind(const Polygon& p, double x, double y)
{
	double d = 1e9;
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Pt &u = p[i], &v = p[(i + 1) % p.size()];
		const double dx = v.x - u.x, dy = v.y - u.y, s = std::clamp(((x - u.x) * dx + (y - u.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
		d = std::min(d, std::hypot(x - u.x - s * dx, y - u.y - s * dy));
	}
	return contains(p, x, y) ? d : -d;
}

double distanceTo(int level, double x, double y)
{
	double d = pipesAt(level, x, y);
	for (const Neighbour& n : NEIGHBOURS_AT) { if (exists(n.pipe, level) && length({ x, y }, { PIPES[n.pipe].x, PIPES[n.pipe].y }) < PIPES[n.pipe].r + 100) { d = std::max(d, beyond(n, { x, y })); } }
	return d;
}

const Polygon& outline(int level)
{
	static std::map<int, Polygon> all;
	if (level > PLANT) { level = PLANT; }
	int last = level;		// all storeys with the same pipes have the same outline
	while (last < PLANT && std::none_of(std::begin(PIPES), std::end(PIPES), [&](const Pipe& p) { return p.storeys == last; })) { ++last; }
	Polygon& p = all[last];
	if (p.empty()) { p = trace(last); }
	return p;
}

std::pair<size_t, size_t> neck(int level, int a, int b)
{
	const Pipe &p = PIPES[a], &q = PIPES[b];
	const double d = std::hypot(q.x - p.x, q.y - p.y), s = (d * d + p.r * p.r - q.r * q.r) / (2 * d), h = std::sqrt(p.r * p.r - s * s);
	const Pt u = { (q.x - p.x) / d, (q.y - p.y) / d };
	auto nearest = [&](const Pt& c) { const Polygon& o = outline(level); size_t best = 0; for (size_t i = 0; i < o.size(); ++i) { if (length(o[i], c) < length(o[best], c)) { best = i; } } return best; };
	return { nearest({ p.x + u.x * s + u.y * h, p.y + u.y * s - u.x * h }), nearest({ p.x + u.x * s - u.y * h, p.y + u.y * s + u.x * h }) };
}

const std::vector<Terrace>& terraces()
{
	static const std::vector<Terrace> all = [] {
		std::vector<Terrace> result;
		for (int level = L2; level <= PLANT; ++level)
		{
			const Polygon &a = outline(level - 1), &b = outline(level);
			if (a.size() == b.size()) { continue; }
			auto shared = [&](const Pt& p) { for (size_t i = 0; i < b.size(); ++i) { if (same(p, b[i])) { return static_cast<int>(i); } } return -1; };
			// the first post is shared by all storeys
			for (size_t i = 1; i < a.size(); ++i)
			{
				if (shared(a[i]) >= 0) { continue; }
				size_t j = i;
				while (shared(a[j % a.size()]) < 0) { ++j; }
				Terrace t = { level, {}, {}, j - i + 1 };
				for (size_t k = i - 1; k <= j; ++k) { t.outline.push_back(a[k % a.size()]); }
				const int from = shared(a[i - 1]);
				int to = shared(a[j % a.size()]);
				if (to < from) { to += static_cast<int>(b.size()); }
				for (int k = to - 1; k > from; --k) { t.outline.push_back(b[k % b.size()]); }
				for (int k = 0; k < NUM_PIPES; ++k) { const Pt& m = t.outline[t.free_edges / 2]; if (PIPES[k].roof() == level && std::abs(length(m, { PIPES[k].x, PIPES[k].y }) - PIPES[k].r) < 20) { t.pipes.push_back(k); } }
				if (!t.pipes.empty()) { result.push_back(t); }
				i = j;
			}
		}
		return result;
	}();
	return all;
}

std::vector<Rect> coresAt(int level)
{
	std::vector<Rect> result;
	for (const CoreBlock& c : CORES) { if (level <= c.top) { result.insert(result.end(), c.rects.begin(), c.rects.end()); } }
	return result;
}

OrganPipes::OrganPipes(Author& author) : Building(author, heights(floorLevel), heights(slabTop))
{
	for (int level = B1; level < NUM_LEVELS; ++level)
	{
		glass[level] = level == B1 ? BASEMENT : outline(level);
		slab[level] = level == B1 ? BASEMENT : outline(std::max<int>(L1, level - 1));		// with the terraces
	}
	struct At { int pipe; double x, y; };
	const At places[] = { { P0, 35900, 22900 }, { P0, 29700, 22700 }, { P1, 24500, 22800 }, { P1, 24900, 25700 }, { P1, 28900, 27700 }, { P1, 31000, 25100 }, { P2, 23900, 9300 }, { P2, 29600, 6500 }, { P2, 30900, 8000 },
		{ P3, 36500, 8000 }, { P3, 40400, 8400 }, { P3, 41600, 13500 }, { P4, 41150, 19950 }, { P4, 39400, 23850 }, { N1, 20100, 6900 }, { S1, 20100, 27100 },
		{ N2, 11000, -1400 }, { N2, 15800, -1800 }, { N2, 11400, 3500 }, { N2, 15600, 3600 }, { N3, 5400, 600 }, { N3, 2000, 4000 }, { N3, 5400, 7400 },
		{ S2, 11000, 35400 }, { S2, 15800, 35800 }, { S2, 11400, 30500 }, { S2, 15600, 30400 }, { S3, 5400, 33400 }, { S3, 2000, 30000 }, { S3, 5400, 26600 },
		{ E1, 28700, -3300 }, { E1, 33450, -1150 }, { E1, 32550, 2400 }, { E2, 35000, -6900 }, { E2, 39900, -6400 }, { E2, 38400, -900 }, { E3, 40300, -10700 }, { E3, 46000, -10400 }, { E3, 46500, -4900 }, { E3, 40600, -3800 },
		{ F1, 28700, 38400 }, { F1, 33100, 33400 }, { F1, 32800, 36700 }, { F2, 36200, 37600 }, { F2, 36800, 31000 }, { F3, 42800, 36200 }, { F3, 42800, 29800 }, { F2, 39600, 34000 } };
	std::map<int, int> number;
	for (const At& c : places)
	{
		columns.push_back({ fmt("%s.%d", PIPES[c.pipe].name, ++number[c.pipe]), c.x, c.y, L1, PIPES[c.pipe].roof() });
		column_pipe.push_back(c.pipe);
	}
	// above the smaller cores, on their walls
	columns.push_back({ "P1.5", 25600, 28900, CORES[2].top + 1, PIPES[P1].roof() });
	columns.push_back({ "P2.4", 25600, 5100, CORES[1].top + 1, PIPES[P2].roof() });
	column_pipe.push_back(P1);
	column_pipe.push_back(P2);
	// entrances: the hall from the court and from the yard, the rooms at the ends of the arms, the shops at the streets
	facade_doors = { { L1, { 25230, 16250 } }, { L1, { 25230, 17750 } }, { L1, { 40700, 17600 } }, { L1, { 700, 3300 } }, { L1, { 700, 30700 } }, { L1, { 13000, 5700 } }, { L1, { 13000, 28300 } }, { L1, { 42000, -13100 } }, { L1, { 41000, 38500 } }, { L1, { 22500, -3400 } }, { L1, { 22500, 37400 } }, { L1, { 29500, -5000 } }, { L1, { 30000, 39800 } } };
	// one door to each terrace, in the glass of the storey beside it, away from columns and walls
	for (const Terrace& r : terraces())
	{
		double best = 0;
		Pt at;
		for (size_t i = r.free_edges; i < r.outline.size(); ++i)
		{
			const Pt &p = r.outline[i], &q = r.outline[(i + 1) % r.outline.size()], m = { (p.x + q.x) / 2, (p.y + q.y) / 2 };
			double room = std::min({ length(m, r.outline[r.free_edges]), length(m, r.outline[0]), 4000.0 });
			for (const Column& c : columns) { if (c.to > r.level && c.from <= r.level) { room = std::min(room, length(m, { c.x, c.y })); } }
			for (const Rect& c : coresAt(r.level)) { room = std::min(room, std::hypot(std::max({ c.x0 - m.x, m.x - c.x1, 0.0 }), std::max({ c.y0 - m.y, m.y - c.y1, 0.0 }))); }
			if (length(p, q) > 1480 && room > best) { best = room; at = m; }
		}
		if (best > 0) { facade_doors.push_back({ r.level, at }); }
	}
}

bool OrganPipes::isDoor(int level, const Pt& p, const Pt& q) const
{
	const Pt m = { (p.x + q.x) / 2, (p.y + q.y) / 2 };
	const Polygon& o = glass[level];
	for (const FacadeDoor& d : facade_doors)
	{
		if (d.level != level) { continue; }
		// the nearest unit that is wide enough
		double best = 1e9;
		Pt at;
		for (size_t i = 0; i < o.size(); ++i)
		{
			const Pt &u = o[i], &v = o[(i + 1) % o.size()], c = { (u.x + v.x) / 2, (u.y + v.y) / 2 };
			if (length(u, v) > 1480 && !atNeighbour(u, v) && length(c, d.at) < best) { best = length(c, d.at); at = c; }
		}
		if (length(at, m) < 1) { return true; }
	}
	return false;
}

Tube OrganPipes::columnSize(const Column& c, int level) const
{
	const int above = c.to - level;		// floors that it carries
	return above > 12 ? Tube{ 508, 16 } : above > 6 ? Tube{ 508, 10 } : Tube{ 406.4, 10 };
}

Pt fromMap(double east, double north)
{
	const double angle = MAP_POSITION.angle * PI / 180, dx = 1000 * (MAP_ORIGIN.x + east - MAP_POSITION.easting), dy = 1000 * (MAP_ORIGIN.y + north - MAP_POSITION.northing);
	return { dx * std::cos(angle) + dy * std::sin(angle), -dx * std::sin(angle) + dy * std::cos(angle) };
}
