// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Pavilion.h"

// The restaurant: basement and floor of reinforced concrete, 11 steel columns, ribs of welded I sections, and an insulated shell with a smooth skin of stainless steel outside and larch boards inside

namespace
{
	const std::vector<Pt> OUTER_TOP = { { 0, 510 }, { 165, 1230 }, { 360, 1560 }, { 675, 1870 }, { 1290, 2280 }, { 1670, 2470 }, { 3160, 3030 }, { 4030, 3280 }, { 5130, 3550 }, { 5800, 3690 }, { 8880, 4230 }, { 10870, 4510 }, { 13360, 4800 }, { 13920, 4860 } };
	const std::vector<Pt> OUTER_LOW = { { 0, 510 }, { 20, 240 }, { 50, 130 }, { 100, 40 }, { 250, -110 }, { 450, -220 }, { 700, -280 }, { LIP, -300 } };
	const std::vector<Pt> INNER_TOP = { { 500, 620 }, { 545, 850 }, { 655, 1090 }, { 830, 1340 }, { 1050, 1590 }, { 1390, 1840 }, { 1850, 2080 }, { 2420, 2310 }, { 5870, 3210 }, { 8880, 3710 }, { 10870, 3980 }, { 13740, 4320 } };
	const std::vector<Pt> INNER_LOW = { { 500, 620 }, { 520, 410 }, { 555, 320 }, { 610, 230 }, { 670, 160 }, { 760, 110 }, { 970, 30 }, { LIP, 26 }, { 1230, 0 } };
	constexpr double TIP = 1600;		// the southern tip of the shell is made in one piece up to this depth

	// layers of the shell, as parts of its thickness of 0.5 m
	constexpr double INSULATION_TOP = 0.08, INSULATION_LOW = 0.33, STEEL_TOP = 0.36, STEEL_LOW = 0.88, BOARDS_TOP = 0.91;

	// the first five carry ribs that point to the axis of the shell, the others carry three straight beams
	const std::vector<Pt> COLUMNS = { { -17950, -390 }, { -18030, -3090 }, { -17680, -6320 }, { -16590, -10750 }, { -13440, -16450 }, { -17490, 2110 }, { -16590, 4620 }, { -15480, 8020 }, { -17700, 11890 }, { -22920, 9920 }, { -27090, 5600 } };
	constexpr double FIRST_RIB = 183.78, RIB_STEP = 9.46, STRIP = RIB_STEP / 3;
	constexpr int RIBS = 10;

	constexpr double SLAB_TOP = -100, SLAB_LOW = -300;
	constexpr double RAFT_THICKNESS = 370;
	constexpr double FOOTING = -1400;
	// stairs to the basement, between the wall of the kitchen and the shell. They meet below the middle
	constexpr double STAIR_INNER = 18600, STAIR_OUTER = 19595, OPENING_INNER = 18585, OPENING_OUTER = SHELL_RADIUS - LIP - 10;
	constexpr int BASEMENT_RISERS = 15;
	struct BasementStair
	{
		double top, bottom;		// azimuth
	};
	const std::vector<BasementStair> STAIRS = { { 186.2, 198.55 }, { 216.06, 203.71 } };
	constexpr double FACADE = SHELL_RADIUS - 925;		// outer face of the glass of the basement

	Vec3 inShell(double azimuth, double depth, double z)
	{
		const Pt p = shellPoint(azimuth, depth);
		return { p.x, p.y, z };
	}

	// Part of a line, both ends as distances along it
	Pt along(const std::vector<Pt>& line, double at)
	{
		for (size_t i = 1; i < line.size(); ++i)
		{
			const double l = std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
			if (at <= l || i + 1 == line.size())
			{
				return mix(line[i - 1], line[i], at / l);
			}
			at -= l;
		}
		return line.back();
	}

	// The part of a line where the depth is larger than a limit
	std::vector<Pt> deeper(const std::vector<Pt>& line, double limit_first, double limit_last)
	{
		std::vector<Pt> result;
		size_t first = 0, last = line.size() - 1;
		while (shellDepth(line[first]) < limit_first) { ++first; }
		while (shellDepth(line[last]) < limit_last) { --last; }
		auto crossing = [](Pt inside, Pt outside, double limit)
		{
			for (int i = 0; i < 40; ++i)
			{
				const Pt middle = mix(inside, outside, 0.5);
				(shellDepth(middle) < limit ? outside : inside) = middle;
			}
			return inside;
		};
		if (first > 0) { result.push_back(crossing(line[first], line[first - 1], limit_first)); }
		result.insert(result.end(), line.begin() + first, line.begin() + last + 1);
		if (last + 1 < line.size()) { result.push_back(crossing(line[last], line[last + 1], limit_last)); }
		return result;
	}

	// Smallest and largest depth where a line is crossed in this direction
	Pt crossings(const std::vector<Pt>& line, double azimuth)
	{
		const Pt d = { std::cos(azimuth * PI / 180), std::sin(azimuth * PI / 180) };
		Pt result = { 1e30, -1e30 };
		for (size_t i = 1; i < line.size(); ++i)
		{
			const Pt a = { line[i - 1].x - SHELL_CENTRE.x, line[i - 1].y - SHELL_CENTRE.y }, b = { line[i].x - SHELL_CENTRE.x, line[i].y - SHELL_CENTRE.y };
			const double sa = d.x * a.y - d.y * a.x, sb = d.x * b.y - d.y * b.x;
			if (sa * sb > 0 || sa == sb)
			{
				continue;
			}
			const Pt p = mix(a, b, sa / (sa - sb));
			const double r = p.x * d.x + p.y * d.y;
			if (r > 0)
			{
				result = { std::min(result.x, SHELL_RADIUS - r), std::max(result.y, SHELL_RADIUS - r) };
			}
		}
		return result;
	}

	// A branch of the profile up to a depth, from the nose
	std::vector<Pt> branch(const std::vector<Pt>& table, double depth)
	{
		std::vector<Pt> result;
		for (const Pt& p : table)
		{
			if (p.x < depth - 1) { result.push_back(p); }
		}
		result.push_back({ depth, interpolate(table, depth) });
		return result;
	}
	std::vector<Pt> joined(std::vector<Pt> a, const std::vector<Pt>& b, size_t skip = 0)
	{
		a.insert(a.end(), b.begin() + skip, b.end());
		return a;
	}
	std::vector<Pt> reversed(std::vector<Pt> a)
	{
		std::reverse(a.begin(), a.end());
		return a;
	}
	// The profile of the outer or the inner side, from the floor around the nose up to a depth
	std::vector<Pt> profile(bool inner, double floor_depth, double depth)
	{
		return joined(reversed(branch(inner ? INNER_LOW : OUTER_LOW, floor_depth)), branch(inner ? INNER_TOP : OUTER_TOP, depth), 1);
	}

	// The solid tips of the shell stay behind its skin
	constexpr double BEHIND_SKIN = 36, BEHIND_EDGE = 45;
	const std::vector<Pt>& core(bool top)
	{
		static const std::vector<std::vector<Pt> > sides = []
		{
			const std::vector<Pt> line = offsetLine(divided(profile(false, LIP, 4000), 90), -BEHIND_SKIN);
			const auto nose = std::min_element(line.begin(), line.end(), [](const Pt& p, const Pt& q) { return p.x < q.x; });
			return std::vector<std::vector<Pt> >{ reversed({ line.begin(), nose + 1 }), { nose, line.end() } };
		}();
		return sides[top];
	}
	std::vector<Pt> coreProfile(double depth) { return joined(reversed(branch(core(false), depth)), branch(core(true), depth), 1); }

	class Pavilion
	{
	public:
		explicit Pavilion(Tower& tower) : t(tower), a(tower.a) {}
		void build()
		{
			foundation();
			basement();
			floor();
			walls();
			stairs();
			steel();
			shell();
			tips();
			facade();
			spaces();
		}

	private:
		using Level = std::function<double(const Pt&)>;
		struct Gap
		{
			double at, width, height;		// along the wall
		};
		// Section through a layer of the shell, from the floor to a depth. First the points on the upper side, then those on the lower side
		static Polygon section(double upper, double lower, double end, int parts);
		static std::vector<Vec3> turned(const Polygon& section, double azimuth, double aside = 0);
		// between two directions
		Body strip(double from, double to, double upper, double lower, double end_from, double end_to, int parts, const std::string& style = "");
		Body roofStrip(double from, double to, double upper, double lower, const Pt& range_from, const Pt& range_to, int parts, const std::string& style = "");
		Body layerBoard(const Polygon& board, double upper, double lower, const std::string& style = "");
		// along a line in the plan. 'from' and 'to' are distances to its left side
		Body layerSweep(const std::vector<Pt>& line, double from, double to, double upper, double lower, size_t first = 0, size_t last = 0);		// from the first to the last point, 0: the whole line
		std::vector<Body> welded(const std::vector<Pt>& line);			// I section 260 x 150 that follows the roof
		PartDef* wall(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Pt>& line, double thickness, double bottom, const Level& top, const std::vector<Gap>& gaps, int storey);
		void door(const std::vector<Pt>& line, const Gap& gap, double level, int storey, const std::string& name);

		void foundation();
		void basement();
		void floor();
		void walls();
		void stairs();
		void steel();
		void shell();
		void tips();
		void facade();
		void spaces();

		std::vector<Pt> slabEdge(double behind_skin = 30) const;
		std::vector<Pt> insideOfFloor(double depth) const;		// along the nose, from the north to the south, around the stairs

		Tower& t;
		Author& a;
	};

	Polygon Pavilion::section(double upper, double lower, double end, int parts)
	{
		constexpr int AROUND = 13;
		static const std::vector<Pt> outer = divided(profile(false, LIP, NOSE), AROUND), inner = divided(profile(true, LIP, NOSE), AROUND);
		std::vector<std::pair<Pt, Pt> > pairs;
		for (int i = 0; i <= AROUND; ++i)
		{
			pairs.emplace_back(outer[i], inner[i]);
		}
		for (int i = 1; i <= parts; ++i)
		{
			const double depth = mix(NOSE, end, i / static_cast<double>(parts));
			pairs.push_back({ { depth, shellLevel(depth, 0) }, { depth, shellLevel(depth, 1) } });
		}
		Polygon p;
		for (size_t i = 0; i < pairs.size(); ++i)
		{
			p.push_back(mix(pairs[i].first, pairs[i].second, upper));
		}
		for (size_t i = pairs.size(); i-- > 0;)
		{
			p.push_back(mix(pairs[i].first, pairs[i].second, lower));
		}
		return p;
	}

	std::vector<Vec3> Pavilion::turned(const Polygon& section, double azimuth, double aside)
	{
		const Vec3 side = Vec3{ -std::sin(azimuth * PI / 180), std::cos(azimuth * PI / 180), 0 } * aside;
		std::vector<Vec3> ring;
		for (const Pt& p : section)
		{
			ring.push_back(inShell(azimuth, p.x, p.y) + side);
		}
		return ring;
	}

	Body Pavilion::strip(double from, double to, double upper, double lower, double end_from, double end_to, int parts, const std::string& style)
	{
		const Polygon p = section(upper, lower, end_from, parts), q = section(upper, lower, end_to, parts);
		return a.mesh(sweep({ turned(p, from), turned(q, to) }, p, q), style);
	}

	Body Pavilion::roofStrip(double from, double to, double upper, double lower, const Pt& range_from, const Pt& range_to, int parts, const std::string& style)
	{
		auto ring = [&](const Pt& range)
		{
			Polygon p;
			for (int side : { 0, 1 })
			{
				for (int i = 0; i <= parts; ++i)
				{
					const double depth = mix(range.x, range.y, (side == 0 ? i : parts - i) / static_cast<double>(parts));
					p.push_back({ depth, shellLevel(depth, side == 0 ? upper : lower) });
				}
			}
			return p;
		};
		const Polygon p = ring(range_from), q = ring(range_to);
		return a.mesh(sweep({ turned(p, from), turned(q, to) }, p, q), style);
	}

	Body Pavilion::layerBoard(const Polygon& board, double upper, double lower, const std::string& style)
	{
		const int parts = std::max(1, static_cast<int>(std::ceil(std::hypot(board[1].x - board[0].x, board[1].y - board[0].y) / 450)));
		std::vector<std::vector<Vec3> > rings;
		std::vector<Polygon> ends;
		for (int i = 0; i <= parts; ++i)
		{
			const Pt p = mix(board[0], board[1], i / static_cast<double>(parts)), q = mix(board[3], board[2], i / static_cast<double>(parts));
			rings.push_back({ { p.x, p.y, shellLevel(p, lower) }, { q.x, q.y, shellLevel(q, lower) }, { q.x, q.y, shellLevel(q, upper) }, { p.x, p.y, shellLevel(p, upper) } });
			const double w = std::hypot(q.x - p.x, q.y - p.y);
			ends.push_back({ { 0, rings.back()[0].z }, { w, rings.back()[1].z }, { w, rings.back()[2].z }, { 0, rings.back()[3].z } });
		}
		return a.mesh(sweep(rings, ends.front(), ends.back()), style);
	}

	Body Pavilion::layerSweep(const std::vector<Pt>& line, double from, double to, double upper, double lower, size_t begin, size_t end)
	{
		const std::vector<Pt> first = offsetLine(line, from), second = offsetLine(line, to);
		std::vector<std::vector<Vec3> > rings;
		std::vector<Polygon> ends;
		for (size_t i = begin; i <= (end > 0 ? end : line.size() - 1); ++i)
		{
			const Pt &p = first[i], &q = second[i];
			rings.push_back({ { p.x, p.y, shellLevel(p, lower) }, { q.x, q.y, shellLevel(q, lower) }, { q.x, q.y, shellLevel(q, upper) }, { p.x, p.y, shellLevel(p, upper) } });
			ends.push_back({ { from, rings.back()[0].z }, { to, rings.back()[1].z }, { to, rings.back()[2].z }, { from, rings.back()[3].z } });
		}
		return a.mesh(sweep(rings, ends.front(), ends.back()));
	}

	std::vector<Body> Pavilion::welded(const std::vector<Pt>& line)
	{
		return { layerSweep(line, -75, 75, STEEL_TOP, STEEL_TOP + 0.025), layerSweep(line, -5, 5, STEEL_TOP + 0.025, STEEL_LOW - 0.025), layerSweep(line, -75, 75, STEEL_LOW - 0.025, STEEL_LOW) };
	}

	PartDef* Pavilion::wall(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Pt>& line, double thickness, double bottom, const Level& top, const std::vector<Gap>& gaps, int storey)
	{
		const double total = lineLength(line);
		auto body = [&](double from, double to, double low)
		{
			const int parts = std::max(1, static_cast<int>(std::ceil((to - from) / 600)));
			std::vector<std::vector<Vec3> > rings;
			std::vector<Polygon> ends;
			for (int i = 0; i <= parts; ++i)
			{
				const double s = mix(from, to, i / static_cast<double>(parts));
				const Pt p = along(line, s), before = along(line, std::max(0.0, s - 1)), after = along(line, std::min(total, s + 1));
				const double l = std::hypot(after.x - before.x, after.y - before.y);
				const Pt normal = { -(after.y - before.y) / l * thickness / 2, (after.x - before.x) / l * thickness / 2 }, left = { p.x + normal.x, p.y + normal.y }, right = { p.x - normal.x, p.y - normal.y };
				rings.push_back({ { right.x, right.y, low }, { left.x, left.y, low }, { left.x, left.y, top(left) }, { right.x, right.y, top(right) } });
				ends.push_back({ { 0, low }, { thickness, low }, { thickness, top(left) }, { 0, top(right) } });
			}
			return a.mesh(sweep(rings, ends.front(), ends.back()));
		};
		std::vector<Body> bodies;
		double done = 0;
		for (const Gap& gap : gaps)
		{
			if (gap.at > done)
			{
				bodies.push_back(body(done, gap.at, bottom));
			}
			bodies.push_back(body(gap.at, gap.at + gap.width, bottom + gap.height));
			done = gap.at + gap.width;
		}
		bodies.push_back(body(done, total, bottom));
		PartDef* part = a.part(kind, name, description, material, style, bodies);
		part->length = total;
		part->width = thickness;
		part->height = top(along(line, total / 2)) - bottom;
		a.place(part, Frame(), storey);
		return part;
	}

	void Pavilion::door(const std::vector<Pt>& line, const Gap& gap, double level, int storey, const std::string& name)
	{
		// steel frame, leaf and handles
		const double w = gap.width - 6, h = gap.height - 5, depth = WALL / 2 + 8;
		PartDef* part = a.part(Kind::DOOR, "Door " + std::to_string(static_cast<int>(std::round(gap.width / 10))) + "/" + std::to_string(static_cast<int>(std::round(gap.height / 10))), "Steel frame, leaf with laminate", "Wood", "partition", {
			a.box(-w / 2, -depth, 0, -w / 2 + 45, depth, h, "anthracite"), a.box(w / 2 - 45, -depth, 0, w / 2, depth, h, "anthracite"), a.box(-w / 2 + 45, -depth, h - 45, w / 2 - 45, depth, h, "anthracite"),
			a.box(-w / 2 + 48, -depth, 8, w / 2 - 48, -depth + 42, h - 48), a.cylinder({ w / 2 - 110, -depth - 50, 1050 }, { w / 2 - 240, -depth - 50, 1050 }, 20, "stainless"), a.cylinder({ w / 2 - 110, -depth, 1050 }, { w / 2 - 110, -depth - 50, 1050 }, 20, "stainless") });
		part->width = gap.width;
		part->height = gap.height;
		part->operation = "SINGLE_SWING_LEFT";
		const Pt p = along(line, gap.at), q = along(line, gap.at + gap.width), m = mix(p, q, 0.5);
		a.place(part, frameZX({ m.x, m.y, level }, { 0, 0, 1 }, normalized(Vec3{ q.x - p.x, q.y - p.y, 0 })), storey, name);
	}

	std::vector<Pt> Pavilion::slabEdge(double behind_skin) const
	{
		std::vector<Pt> edge = offsetLine(terraceEdge(), 12);
		for (const Pt& p : offsetLine(shellOutline(), behind_skin))
		{
			// from the end of the terrace on it is below the edge of the roof, behind the edge of the floor
			if (shellAzimuth(p) < 179.5 && p.y > 200)
			{
				edge.push_back(p);
			}
		}
		return deeper(edge, LIP + 10, LIP + 10);
	}

	std::vector<Pt> Pavilion::insideOfFloor(double depth) const
	{
		std::vector<Pt> line;
		const double south = shellAzimuth(slabEdge().front()), north = shellAzimuth(slabEdge().back());
		auto arc = [&](double from, double to, double radius)
		{
			const int parts = std::max(1, static_cast<int>(std::ceil((to - from) / STRIP)));
			for (int i = 0; i <= parts; ++i)
			{
				line.push_back(shellPoint(mix(from, to, i / static_cast<double>(parts)), SHELL_RADIUS - radius));
			}
		};
		const double outside = SHELL_RADIUS - depth;
		arc(north + 0.02, STAIRS[0].top, outside);
		arc(STAIRS[0].top, STAIRS[0].bottom + 0.1, OPENING_INNER);
		arc(STAIRS[0].bottom + 0.1, STAIRS[1].bottom - 0.1, outside);
		arc(STAIRS[1].bottom - 0.1, STAIRS[1].top, OPENING_INNER);
		arc(STAIRS[1].top, south - 0.02, outside);
		return line;
	}

	void Pavilion::foundation()
	{
		// strip footing along the edge, with the wall below the floor and the columns
		std::vector<Pt> edge = slabEdge(0);
		std::vector<Pt> line = divided(deeper(edge, 2300, 2300), 48);
		const Level footing_top = [](const Pt&) { return FOOTING; }, below_floor = [](const Pt&) { return SLAB_LOW; };
		wall(Kind::STRIP_FOOTING, "Strip footing", "Below the edge of the restaurant and the columns", "C30/37", "concrete", offsetLine(line, 750), 1500, FOOTING - 350, footing_top, {}, t.basement);
		wall(Kind::BASEMENT_WALL, "Foundation wall", "Below the edge of the restaurant, dark, so that the floor seems to float", "C30/37", "floor tower", offsetLine(line, 250), 250, FOOTING, below_floor, {}, t.basement);
		// also below the nose in the south
		auto arc = [](double from, double to)
		{
			std::vector<Pt> p;
			for (int i = 0; i <= 16; ++i) { p.push_back(shellPoint(mix(from, to, i / 16.0), 1750)); }
			return p;
		};
		wall(Kind::STRIP_FOOTING, "Strip footing", "Below the southern edge of the restaurant", "C30/37", "concrete", arc(240.6, 256), 600, FOOTING - 350, footing_top, {}, t.basement);
		wall(Kind::BASEMENT_WALL, "Foundation wall", "Below the southern edge of the restaurant", "C30/37", "concrete slab", arc(239.7, 267), 250, FOOTING, below_floor, {}, t.basement);
		// piers below the inner part of the floor
		PartDef* pad = a.part(Kind::PAD_FOOTING, "Pad footing", "1.1 x 1.1 m", "C30/37", "concrete", { a.box(-550, -550, 0, 550, 550, 350) });
		PartDef* pier = a.part(Kind::CONCRETE_COLUMN, "Pier", "Below the floor of the restaurant", "C30/37", "concrete slab", { a.box(-150, -150, 0, 150, 150, SLAB_LOW - FOOTING) });
		pier->length = SLAB_LOW - FOOTING;
		for (const Pt& p : { Pt{ -25600, 2300 }, Pt{ -21600, 2300 }, Pt{ -24300, 5900 }, Pt{ -20300, 5900 }, Pt{ -19900, 9000 }, Pt{ -20200, -2500 }, Pt{ -20100, -6500 }, Pt{ -19000, -10200 }, Pt{ -18300, -13900 }, Pt{ -15700, -16500 } })
		{
			a.place(pad, frameAt(p.x, p.y, FOOTING - 350), t.basement);
			a.place(pier, frameAt(p.x, p.y, FOOTING), t.basement);
		}
	}

	void Pavilion::basement()
	{
		// raft
		Polygon outline;
		for (int i = 0; i <= 14; ++i)
		{
			outline.push_back(shellPoint(mix(181.05, 220.15, i / 14.0), SHELL_RADIUS - FACADE - 130));
		}
		for (const Pt& p : offsetLine(kitchenWall(2), -WALL / 2 - 5)) { outline.push_back(p); }
		for (const Pt& p : reversed(offsetLine(kitchenWall(3), WALL / 2 + 5))) { outline.push_back({ p.x, std::min(p.y, -225.0) }); }
		a.place(a.part(Kind::RAFT, "Basement slab", "Reinforced concrete with screed", "C30/37", "screed", { a.extrude(a.polygon(outline), frameAt(0, 0, BASEMENT - RAFT_THICKNESS), RAFT_THICKNESS) }), Frame(), t.basement);

		// walls
		const Level below_floor = [](const Pt&) { return SLAB_LOW; };
		auto concrete = [&](const std::string& description, const std::vector<Pt>& line, const std::vector<Gap>& gaps) { wall(Kind::BASEMENT_WALL, "Basement wall", description, "C30/37", "partition", line, WALL, BASEMENT, below_floor, gaps, t.basement); };
		const Gap entrance = { (201.95 - 181.73) * PI / 180 * WEST_WALL - 505, 1010, 2135 };		// opposite of the stairs
		const Gap delivery = { 1500, 1260, 2135 };
		concrete("Towards the ground in the north", { { -30040, -375 }, { -22075, -375 } }, {});
		concrete("Between the stairs and the rooms", kitchenWall(1), { entrance });
		concrete("Towards the delivery yard", kitchenWall(2), { delivery });
		concrete("Towards the ground in the east", kitchenWall(3), {});
		door(kitchenWall(1), entrance, BASEMENT, t.basement, "Door to the toilets");
		door(kitchenWall(2), delivery, BASEMENT, t.basement, "Door to the delivery yard");
		// rooms
		auto light = [&](const std::vector<Pt>& line, const std::vector<Gap>& gaps)
		{
			wall(Kind::PARTITION, "Partition", "Light wall of the basement", "Gypsum board", "partition", line, 100, BASEMENT, [](const Pt&) { return SLAB_LOW - 2; }, gaps, t.basement);
			for (const Gap& gap : gaps)
			{
				door(line, gap, BASEMENT, t.basement, "Door");
			}
		};
		light({ { -27660, -6100 }, { -23700, -6100 } }, { { 500, 885, 2135 }, { 2300, 885, 2135 } });		// corridor, north side
		light({ { -27080, -7500 }, { -22020, -7500 } }, { { 1400, 1010, 2135 } });							// corridor, south side
		light({ { -28540, -2600 }, { -22480, -2600 } }, { { 5000, 885, 2135 } });							// technical room
		light({ { -25900, -2660 }, { -25900, -6040 } }, {});
		light({ { -23750, -2660 }, { -23750, -6040 } }, {});

		// glass between the posts that carry the shell
		PartDef* foot = a.plate(Kind::BASE_PLATE, "Foot of the facade post", rect(-75, -39, 75, 39), 12, "S355", "steel plate");
		const double height = SLAB_LOW - 26 - BASEMENT, first = 182.0, last = 220.0;
		const int panes = 12;
		for (int i = 0; i <= panes; ++i)
		{
			const double azimuth = mix(first, last, i / static_cast<double>(panes));
			const Pt p = shellPoint(azimuth, SHELL_RADIUS - FACADE + 72);
			const Frame f = frameZX({ p.x, p.y, BASEMENT }, { 0, 0, 1 }, { -std::sin(azimuth * PI / 180), std::cos(azimuth * PI / 180), 0 });
			a.place(foot, f, t.basement);
			a.place(a.member(Kind::COLUMN, "Post below the shell", "SHS80x5", height - 12, "S355", "steel light"), f.at(0, 0, 12), t.basement);
			if (i < panes)
			{
				const Pt q0 = shellPoint(azimuth, SHELL_RADIUS - FACADE), q1 = shellPoint(mix(first, last, (i + 1.0) / panes), SHELL_RADIUS - FACADE);
				const double w = std::hypot(q1.x - q0.x, q1.y - q0.y) - 8;
				PartDef* pane = a.part(Kind::GLASS_PANEL, "Pane of the basement", "Insulating glass, green, in an aluminium frame", "Insulating glass unit", "glass green", { a.box(20, 0, 20, w - 20, 28, height - 20), a.box(0, 0, 0, 20, 28, height, "anthracite"), a.box(w - 20, 0, 0, w, 28, height, "anthracite"), a.box(20, 0, 0, w - 20, 28, 20, "anthracite"), a.box(20, 0, height - 20, w - 20, 28, height, "anthracite") });
				pane->width = 28;
				pane->length = height;
				const Vec3 d = normalized(Vec3{ q1.x - q0.x, q1.y - q0.y, 0 });
				a.place(pane, frameZX(Vec3{ q0.x, q0.y, BASEMENT } + d * 4, { 0, 0, 1 }, d), t.basement);
			}
		}
		// end of the stair hall
		wall(Kind::BASEMENT_WALL, "Basement wall", "End of the stair hall", "C30/37", "partition", { { kitchenWall(2).front().x - 75, kitchenWall(2).front().y - 60 }, { -25270, -12555 } }, WALL, BASEMENT, below_floor, {}, t.basement);
	}

	void Pavilion::floor()
	{
		const Polygon lift = { { -24650, -10080 }, { -25380, -10700 }, { -24480, -11720 }, { -23760, -11140 } };		// goods lift
		const std::vector<Pt> edge = slabEdge();
		Polygon slab = joined(edge, insideOfFloor(LIP + 10));
		PartDef* part = a.part(Kind::SLAB, "Floor of the restaurant", "Reinforced concrete", "C30/37", "concrete slab", { a.extrude(a.polygon(slab, { lift }), frameAt(0, 0, SLAB_LOW), SLAB_TOP - SLAB_LOW) });
		a.place(part, Frame(), t.ground);
		// the edge of the floor in the north continues the skin of the shell
		const std::vector<Pt>& outline = shellOutline();
		const std::vector<Pt> front = deeper({ std::find_if(outline.begin(), outline.end(), [](const Pt& p) { return p.y > 200; }), outline.end() }, LIP + 2, LIP + 2);
		const std::vector<Pt> back = offsetLine(front, 20);
		std::vector<std::vector<Vec3> > rings;
		for (size_t i = 0; i < front.size(); ++i)
		{
			const Pt &p = front[i], &q = back[i];
			const double top = shellRoom(shellDepth(p)).x;
			rings.push_back({ { p.x, p.y, SLAB_LOW }, { q.x, q.y, SLAB_LOW }, { q.x, q.y, top }, { p.x, p.y, top } });
		}
		PartDef* band = a.part(Kind::COPING, "Edge of the floor", "Polished stainless steel, continues the skin of the shell", "Sheet cladding 1.4401", "shell", { a.mesh(sweep(rings, rect(0, SLAB_LOW, 20, 0), rect(0, SLAB_LOW, 20, 0))) });
		band->length = lineLength(front);
		band->width = 20;
		a.place(band, Frame(), t.ground);

		std::vector<Vec3> holes;
		for (const Pt& p : COLUMNS)
		{
			holes.push_back({ p.x, p.y, 206 });
		}
		Polygon kitchen;
		for (const Pt& p : { Pt{ -28880, -300 }, Pt{ -22075, -300 } }) { kitchen.push_back(p); }
		for (const Pt& p : kitchenWall(3)) { kitchen.push_back(p); }
		for (const Pt& p : reversed(kitchenWall(2))) { kitchen.push_back(p); }
		const std::vector<Pt> west = reversed(kitchenWall(1));
		kitchen.insert(kitchen.end(), west.begin() + 1, west.end());
		const std::vector<Pt> outside = deeper(offsetLine(glassLine(), -47), LIP + 10, LIP + 10), inside = insideOfFloor(LIP + 10);
		auto finish = [&](const std::string& description, const std::string& material, const std::string& style, const Polygon& p, const std::vector<Polygon>& voids, const std::vector<Vec3>& columns, double z0, double z1)
		{
			PartDef* f = a.part(Kind::FLOORING, "Floor finish", description, material, style, { a.extrude(a.polygon(p, voids, columns), frameAt(0, 0, z0), z1 - z0) });
			f->width = z1 - z0;
			a.place(f, Frame(), t.ground);
		};
		const Polygon room = uncrossed(joined(offsetLine(outside, 1), inside));
		finish("Screed on insulation", "C30/37", "screed", room, { lift }, holes, SLAB_TOP, -20);
		finish("Oak boards", "Oak", "oak floor", room, { kitchen }, holes, -20, 0);
		finish("Tiles", "Ceramic", "tile", kitchen, { lift }, {}, -20, 0);
		finish("Threshold of concrete outside of the glass", "C30/37", "concrete light", joined(deeper(edge, LIP + 60, LIP + 60), reversed(deeper(offsetLine(outside, -1), LIP + 60, LIP + 60))), {}, {}, SLAB_TOP, 0);
	}

	void Pavilion::walls()
	{
		const Level below_shell = [](const Pt& p) { return shellLevel(p, 1) - 14; };
		auto kitchen = [&](const std::string& description, const std::vector<Pt>& line, const std::vector<Gap>& gaps)
		{
			wall(Kind::WALL, "Kitchen wall", description, "Gypsum board", "partition", line, WALL, 0, below_shell, gaps, t.ground);
			for (const Gap& gap : gaps)
			{
				if (gap.height > 2000)
				{
					door(line, gap, 0, t.ground, "Kitchen door");
				}
			}
		};
		kitchen("Towards the restaurant", kitchenWall(0), { { 4760, 1010, 2135 }, { 7470, 1020, 2135 } });
		kitchen("Towards the stairs", kitchenWall(1), {});
		kitchen("Towards the lounge", kitchenWall(2), { { 2150, 1010, 2135 } });
		kitchen("Towards the bar", kitchenWall(3), {});

		// goods lift between the basement and the kitchen
		for (const auto& [z0, z1, storey] : std::vector<std::tuple<double, double, int> >{ { BASEMENT, SLAB_LOW - 2, t.basement }, { 0, 2060, t.ground } })
		{
			const Level top = [z1 = z1](const Pt&) { return z1; };
			wall(Kind::PARTITION, "Wall of the goods lift", "Shaft wall", "Gypsum board", "partition", { { -25345, -10504 }, { -24590, -9860 } }, 120, z0, top, { { 40, 900, 1950 } }, storey);
			wall(Kind::PARTITION, "Wall of the goods lift", "Shaft wall", "Gypsum board", "partition", { { -24545, -9900 }, { -23560, -11080 } }, 120, z0, top, {}, storey);
		}
		PartDef* lid = a.part(Kind::CEILING, "Cover of the goods lift", "Sheet metal", "S235", "partition", { a.extrude(a.polygon({ { -24600, -9790 }, { -25400, -10480 }, { -24500, -11690 }, { -23560, -10990 } }), Frame(), 40) });
		lid->width = 40;
		a.place(lid, frameAt(0, 0, 2062), t.ground);
		PartDef* car = a.part(Kind::LIFT, "Goods lift", "500 kg, between the basement and the kitchen", "Equipment", "kitchen steel", { a.box(-440, -540, 0, 440, 540, 50), a.box(-440, -540, 1950, 440, 540, 2000), a.box(-440, -540, 50, -410, 540, 1950), a.box(410, -540, 50, 440, 540, 1950), a.box(-410, 510, 50, 410, 540, 1950) });
		a.assign(t.lifts, a.place(car, frameZX({ -24560, -10900, 20 }, { 0, 0, 1 }, { 0.76, 0.65, 0 }), t.ground));

		// glass at both ends of the stair hall, where the shell is too low. Beside it there is an open passage along the wall
		for (const auto& [from, to] : std::vector<std::pair<Pt, Pt> >{ { { -29930, -375 }, { -30390, -375 } }, { { -25160, -12380 }, { -25600, -12710 } } })
		{
			const double l = std::hypot(to.x - from.x, to.y - from.y);
			Polygon p;
			for (int side : { 0, 1 })
			{
				for (int i = 0; i <= 6; ++i)
				{
					const double at = (side == 0 ? i : 6 - i) / 6.0;
					const Pt room = shellRoom(shellDepth(mix(from, to, at)));
					p.push_back({ at * l, side == 0 ? std::max(4.0, room.x + 25) : room.y - 40 });
				}
			}
			PartDef* glass = a.part(Kind::GLASS_PARTITION, "Glass screen", "End of the stair hall, beside the passage", "Laminated glass", "glass door", { a.extrude(a.polygon(p), frameAt(0, 0, -6), 12) });
			glass->width = 12;
			glass->length = l;
			glass->height = 1500;
			const Vec3 d = normalized(Vec3{ to.x - from.x, to.y - from.y, 0 });
			a.place(glass, Frame{ { from.x, from.y, 0 }, d, { 0, 0, 1 }, cross(d, { 0, 0, 1 }) }, t.ground);
		}
	}

	void Pavilion::stairs()
	{
		const double riser = -BASEMENT / BASEMENT_RISERS;
		for (const BasementStair& stair : STAIRS)
		{
			const double step = (stair.bottom - stair.top) / (BASEMENT_RISERS - 1);
			std::vector<Body> bodies;
			auto sector = [&](double from, double to, double r0, double r1) { return Polygon{ shellPoint(from, SHELL_RADIUS - r0), shellPoint(from, SHELL_RADIUS - r1), shellPoint(to, SHELL_RADIUS - r1), shellPoint(to, SHELL_RADIUS - r0) }; };
			for (int i = 1; i < BASEMENT_RISERS; ++i)
			{
				bodies.push_back(a.extrude(a.polygon(sector(stair.top + (i - 1) * step, stair.top + (i + 0.08) * step, STAIR_INNER + 11, STAIR_OUTER - 11)), frameAt(0, 0, -i * riser - 45), 45));
			}
			for (double r : { STAIR_INNER, STAIR_OUTER - 10 })
			{
				std::vector<std::vector<Vec3> > rings;
				for (int i = 0; i < BASEMENT_RISERS; ++i)
				{
					const double z = -(i + 0.5) * riser;
					std::vector<Vec3> ring;
					for (const Pt& p : rect(r, std::max(z - 230, BASEMENT + 5), r + 10, std::max(z + 40, BASEMENT + 60)))
					{
						ring.push_back(inShell(stair.top + i * step, SHELL_RADIUS - p.x, p.y));
					}
					rings.push_back(ring);
				}
				bodies.push_back(a.mesh(sweep(rings, rect(0, 0, 10, 270), rect(0, 0, 10, 270)), "anthracite"));
			}
			PartDef* flight = a.part(Kind::STAIR_FLIGHT, "Flight to the basement", "Oak treads between steel plates, 15 risers", "Oak", "oak furniture", bodies);
			flight->risers = BASEMENT_RISERS;
			flight->riser = riser;
			flight->tread = std::round(std::abs(step) * PI / 180 * (STAIR_INNER + STAIR_OUTER) / 2);
			flight->length = flight->tread * (BASEMENT_RISERS - 1);
			const Element group = a.group(Kind::MAIN_STAIR, "Stair to the basement", "Curved stair along the kitchen wall", Frame(), t.basement);
			a.place(flight, Frame(), group);

			// handrail on brackets at the wall, and a railing at the end of the opening
			std::vector<Vec3> path;
			std::vector<Body> rail;
			for (int i = 0; i < BASEMENT_RISERS; ++i)
			{
				path.push_back(inShell(stair.top + i * step, SHELL_RADIUS - STAIR_INNER - 55, -(i + 0.5) * riser + 950));
				if (i % 4 == 1)
				{
					rail.push_back(a.cylinder(path.back() + Vec3{ 0, 0, -24 }, inShell(stair.top + i * step, SHELL_RADIUS - STAIR_INNER + 14, path.back().z - 24), 12, "stainless"));
				}
			}
			rail.push_back(a.tube(path, 21, "stainless", 18));
			PartDef* handrail = a.part(Kind::HANDRAIL, "Handrail", "Stainless steel", "1.4401", "stainless", rail);
			handrail->length = 4700;
			a.place(handrail, Frame(), t.basement);
			const double end = stair.bottom + (step > 0 ? 0.32 : -0.32), length_of_end = OPENING_OUTER - 40 - STAIR_INNER;
			std::vector<Body> guard;
			for (double x : { 40.0, length_of_end / 2, length_of_end - 40 })
			{
				guard.push_back(a.box(x - 6, -20, 0, x + 6, 20, 1050));
			}
			guard.push_back(a.box(0, -25, 1050, length_of_end, 25, 1062));
			for (double z = 150; z < 1000; z += 120)
			{
				guard.push_back(a.cylinder({ 34, 0, z }, { length_of_end - 34, 0, z }, 8));
			}
			PartDef* railing = a.part(Kind::RAILING, "Railing of the stair opening", "Flat steel with horizontal bars", "1.4401", "stainless", guard);
			railing->length = length_of_end;
			railing->height = 1062;
			const Vec3 base = inShell(end, SHELL_RADIUS - STAIR_INNER, 0);
			a.place(railing, frameZX(base, { 0, 0, 1 }, inShell(end, 0, 0) - base), t.ground);
		}
	}

	void Pavilion::steel()
	{
		// ribs that begin at the floor and follow the nose
		const std::vector<Pt> limit = offsetLine(shellOutline(), 178);
		std::vector<double> ends;
		for (int i = 0; i < RIBS; ++i)
		{
			const double azimuth = FIRST_RIB + i * RIB_STEP, half = 0.6, end = std::min(crossings(limit, azimuth - half).y, crossings(limit, azimuth + half).y);		// at both edges of the flange
			ends.push_back(end);
			const int parts = static_cast<int>(std::ceil((end - NOSE) / 600));
			auto layer = [&](double half, double upper, double lower)
			{
				const Polygon p = section(upper, lower, end, parts);
				return a.mesh(sweep({ turned(p, azimuth, -half), turned(p, azimuth, half) }, p, p));
			};
			PartDef* rib = a.part(Kind::BEAM, "Rib of the shell", "Welded I section 260 x 150 mm that is bent around the nose", "S355", "steel light", { layer(75, STEEL_TOP, STEEL_TOP + 0.025), layer(5, STEEL_TOP + 0.025, STEEL_LOW - 0.025), layer(75, STEEL_LOW - 0.025, STEEL_LOW) });
			rib->length = std::round(end + 3300);
			a.place(rib, Frame(), t.ground);
		}
		// straight beams over two columns each in the northern part
		std::vector<std::pair<Pt, Pt> > lines = { { shellPoint(FIRST_RIB, NOSE), shellPoint(FIRST_RIB, ends[0]) } };
		for (const auto& [west, east] : std::vector<std::pair<Pt, Pt> >{ { COLUMNS[10], COLUMNS[5] }, { COLUMNS[9], COLUMNS[6] }, { COLUMNS[8], COLUMNS[7] } })
		{
			auto extended = [&](const Pt& p, const Pt& from)
			{
				const double l = std::hypot(p.x - from.x, p.y - from.y);
				double more = 0;
				while (distanceTo(shellOutline(), p.x + (p.x - from.x) / l * more, p.y + (p.y - from.y) / l * more) > 215)
				{
					more += 5;
				}
				return Pt{ p.x + (p.x - from.x) / l * more, p.y + (p.y - from.y) / l * more };
			};
			lines.emplace_back(extended(west, east), extended(east, west));
			const std::vector<Pt> line = { lines.back().first, lines.back().second };
			PartDef* beam = a.part(Kind::BEAM, "Roof beam", "Welded I section 260 x 150 mm that follows the roof", "S355", "steel light", welded(divided(line, static_cast<int>(std::ceil(lineLength(line) / 600)))));
			beam->length = lineLength(line);
			a.place(beam, Frame(), t.ground);
		}
		// edge beam
		const std::vector<Pt> edge = divided(offsetLine(deeper(shellOutline(), TIP + 340, NOSE + 150), 110), 96);
		for (size_t i = 0; i < 12; ++i)
		{
			const size_t k = i * 8;
			PartDef* beam = a.part(Kind::EDGE_BEAM, "Edge beam", "Welded I section that joins the ends of the ribs", "S355", "steel light", { layerSweep(edge, -48, 48, STEEL_TOP + 0.015, STEEL_TOP + 0.035, k, k + 8), layerSweep(edge, -4, 4, STEEL_TOP + 0.035, STEEL_LOW - 0.02, k, k + 8), layerSweep(edge, -48, 48, STEEL_LOW - 0.02, STEEL_LOW, k, k + 8) });
			beam->length = lineLength(edge) / 12;
			a.place(beam, Frame(), t.ground);
		}
		// purlins between the ribs, and between the beams
		auto purlin = [&](const Vec3& p, const Vec3& q, const Vec3& up, const Vec3& beam_p, const Vec3& beam_q)
		{
			const Vec3 d = normalized(q - p);
			auto gap = [&](const Vec3& beam) { const double c = std::abs(dot(normalized(beam), d)); return 9 + (32 * c + 6) / std::sqrt(1 - c * c); };
			a.place(a.member(Kind::PURLIN, "Purlin of the shell", "RHS100x60x4", length(q - p) - gap(beam_p) - gap(beam_q), "S355", "steel light"), frameZY(p + d * gap(beam_p), d, up), t.ground);
		};
		for (int i = 0; i + 1 < RIBS; ++i)
		{
			const double from = FIRST_RIB + i * RIB_STEP, to = from + RIB_STEP;
			const Polygon p = section(0.56, 0.60, NOSE, 0);
			for (int k : { 4, 8, 13 })
			{
				const Pt q = p[k], before = p[std::max(0, k - 1)], after = p[std::min(13, k + 1)];
				const Pt normal = { before.y - after.y, after.x - before.x };		// in the section
				purlin(inShell(from, q.x, q.y), inShell(to, q.x, q.y), inShell((from + to) / 2, normal.x, normal.y) - inShell((from + to) / 2, 0, 0), inShell(from, 0, 0) - inShell(from, 1, 0), inShell(to, 0, 0) - inShell(to, 1, 0));
			}
			for (double depth = NOSE + 2000; depth < std::min(ends[i], ends[i + 1]) - 250; depth += 2000)
			{
				const double z = shellLevel(depth, 0.56), slope = (shellLevel(depth + 10, 0.56) - z) / 10;
				purlin(inShell(from, depth, z), inShell(to, depth, z), inShell((from + to) / 2, -slope, 1) - inShell((from + to) / 2, 0, 0), inShell(from, 0, 0) - inShell(from, 1, 0), inShell(to, 0, 0) - inShell(to, 1, 0));
			}
		}
		auto direction = [](const std::pair<Pt, Pt>& line) { return Vec3{ line.second.x - line.first.x, line.second.y - line.first.y, 0 }; };
		for (size_t i = 0; i + 1 < lines.size(); ++i)
		{
			for (double at : { 0.06, 0.29, 0.52, 0.75, 0.97 })
			{
				const Pt p = mix(lines[i].first, lines[i].second, at), q = mix(lines[i + 1].first, lines[i + 1].second, at);
				purlin({ p.x, p.y, shellLevel(p, 0.56) }, { q.x, q.y, shellLevel(q, 0.56) }, { 0, 0, 1 }, direction(lines[i]), direction(lines[i + 1]));
			}
		}
		// columns, the upper end is cut parallel to the roof
		PartDef* foot = a.plate(Kind::BASE_PLATE, "Foot of the column", regularPolygon(101, 24), 15, "S355", "steel plate");
		for (const Pt& p : COLUMNS)
		{
			const double depth = shellDepth(p), slope = (shellLevel(depth + 50, STEEL_LOW) - shellLevel(depth - 50, STEEL_LOW)) / 100, base = SLAB_TOP + 15, top = shellLevel(depth, STEEL_LOW) - 12 - base;
			const Frame f = frameZX({ p.x, p.y, base }, { 0, 0, 1 }, { SHELL_CENTRE.x - p.x, SHELL_CENTRE.y - p.y, 0 });
			Body tube = a.extrude(a.ring(200, 180), Frame(), top + 60);
			tube.cuts = { { { 0, 0, top }, normalized(Vec3{ -slope, 0, 1 }) } };
			PartDef* column = a.part(Kind::COLUMN, "Column of the restaurant", "CHS 200 x 10", "S355", "white", { tube });
			column->length = std::round(top);
			a.place(column, f, t.ground);
			a.place(foot, f.at(0, 0, -15), t.ground);
			PartDef* stub = a.member(Kind::COLUMN, "Column below the floor", "CHS200x10", SLAB_LOW - FOOTING, "S355", "steel light");
			a.place(stub, frameAt(p.x, p.y, FOOTING), t.basement);
		}
	}

	void Pavilion::shell()
	{
		const std::vector<Pt> limit = offsetLine(shellOutline(), 52);
		const double corner = shellAzimuth(shellOutline().back()), south = shellAzimuth(deeper(shellOutline(), TIP, NOSE).front());
		std::vector<double> around = { corner };
		for (double azimuth = FIRST_RIB; azimuth < south - 0.5; azimuth += STRIP)
		{
			around.push_back(azimuth);
		}
		around.push_back(south);
		auto covering = [&](Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double width, const std::vector<Body>& bodies)
		{
			PartDef* part = a.part(kind, name, description, material, style, bodies);
			part->width = width;
			a.place(part, Frame(), t.ground);
		};
		covering(Kind::ROOFING, "Skin of the shell", "Polished sheets of stainless steel on a substructure, the joints are welded and ground", "Sheet cladding 1.4401", "shell", 20, { a.mesh(shellSkin(20)) });
		const std::string insulation_text = "Mineral wool, 130 mm";
		for (size_t i = 0; i + 1 < around.size(); ++i)
		{
			// from the floor around the nose up to the terrace
			const double from = around[i], to = around[i + 1], end0 = crossings(limit, from + 0.001).y, end1 = crossings(limit, to).y;
			const int parts = static_cast<int>(std::ceil((std::max(end0, end1) - NOSE) / 600));
			covering(Kind::INSULATION, "Insulation of the shell", insulation_text, "Mineral wool", "insulation", 130, { strip(from, to, INSULATION_TOP, INSULATION_LOW, end0, end1, parts) });
			covering(Kind::CEILING, "Lining of the nose", "Bent boards of larch", "Larch", "larch", 45, { strip(from, to, BOARDS_TOP, 1, NOSE, NOSE, 0) });
		}
		// the northern part of the roof
		double north = 1e30;
		for (const Pt& p : limit)
		{
			north = std::min(north, shellAzimuth(p));
		}
		std::vector<double> directions = { corner - 0.001 };
		while (directions.back() - STRIP > north + 4)
		{
			directions.push_back(directions.back() - STRIP);
		}
		for (double more : { 3.4, 2.0, 1.0, 0.4, 0.08 })
		{
			directions.push_back(north + more);
		}
		for (size_t i = 0; i + 1 < directions.size(); ++i)
		{
			auto range = [&](double azimuth)
			{
				const Pt c = crossings(limit, azimuth);
				return Pt{ std::max(NOSE, i == 0 && azimuth > corner - 0.01 ? NOSE : c.x), c.y };
			};
			const double from = directions[i], to = directions[i + 1];
			const Pt r0 = range(from), r1 = range(to);
			const int parts = static_cast<int>(std::ceil(std::max(r0.y - r0.x, r1.y - r1.x) / 600));
			covering(Kind::INSULATION, "Insulation of the shell", insulation_text, "Mineral wool", "insulation", 130, { roofStrip(from, to, INSULATION_TOP, INSULATION_LOW, r0, r1, parts) });
		}
		// boards below the roof, in the same direction as those of the terrace
		Polygon area = deeper(offsetLine(shellOutline(), 40), NOSE + 5, NOSE + 5);
		const double first = shellAzimuth(area.front()), last = shellAzimuth(area.back());
		for (double azimuth = last + 0.2; azimuth < first - 0.1; azimuth += STRIP / 2)
		{
			area.push_back(shellPoint(azimuth, NOSE + 5));
		}
		std::vector<Polygon> holes;
		for (const Pt& p : COLUMNS)
		{
			holes.push_back(rect(p.x - 115, p.y - 115, p.x + 115, p.y + 115));
		}
		for (const Polygon& board : boards(area, holes, 0, 190, 10))
		{
			covering(Kind::CEILING, "Ceiling board", "Larch, below the ribs", "Larch", "larch", 45, { layerBoard(board, BOARDS_TOP, 1) });
		}
	}

	void Pavilion::tips()
	{
		// both ends of the shell become so thin that they are made in one piece below the skin
		auto ringAt = [&](const Pt& p, const Polygon& section) { return turned(section, shellAzimuth(p)); };
		auto place = [&](const std::string& name, const std::vector<Body>& bodies)
		{
			PartDef* part = a.part(t.shell, name, "Laminated wood below the skin", "Wood", "larch", bodies);
			a.place(part, Frame(), t.ground);
		};
		const std::vector<Pt>& outline = shellOutline();
		auto sweepAt = [&](const std::vector<double>& depths, bool south, const std::function<Polygon(double)>& section)
		{
			std::vector<std::vector<Vec3> > rings;
			std::vector<Polygon> sections;
			for (double depth : depths)
			{
				const Pt p = south ? deeper(outline, depth, 0).front() : deeper(outline, 0, depth).back();
				sections.push_back(section(depth));
				rings.push_back(ringAt(p, sections.back()));
			}
			return a.mesh(sweep(rings, sections.front(), sections.back()));
		};
		// in the south the nose side remains
		const Body thin = sweepAt({ 130, 180, 250, 320, 400, 480, 560 }, true, [](double edge)
		{
			const double depth = edge - BEHIND_EDGE;
			Polygon p = joined(divided(coreProfile(depth), 26), divided({ { depth, interpolate(core(true), depth) }, { depth, interpolate(core(false), depth) } }, 3), 1);
			p.pop_back();		// it is the first point again
			return p;
		});
		const Body open = sweepAt({ 561, 640, 720, 800, 900, 1000, 1140, 1290, 1440, TIP }, true, [](double edge)
		{
			const double depth = edge - BEHIND_EDGE;
			// the nose has the same points in all sections, so that the surface is smooth
			auto piece = [](const std::vector<Pt>& table, double from, double to, int parts)
			{
				std::vector<Pt> p;
				for (int i = 0; i <= parts; ++i) { const double d = mix(from, to, i / static_cast<double>(parts)); p.push_back({ d, interpolate(table, d) }); }
				return p;
			};
			static const std::vector<Pt> nose = divided(coreProfile(500), 20);
			const double low = std::min(depth, LIP);
			const Polygon outer = joined(joined(piece(core(false), low, 500, 5), nose, 1), piece(core(true), 500, depth, 8), 1);
			const Polygon inner = joined(piece(INNER_TOP, depth, 500, 12), piece(INNER_LOW, 500, low, 8), 1);
			return joined(outer, inner);
		});
		place("Southern tip of the shell", { thin, open });
		// in the north west the side of the roof remains, and a lip at the floor
		auto front = [](double depth) { return divided({ { depth, interpolate(core(true), depth) }, { depth, interpolate(core(false), depth) } }, 3); };
		const Body around = sweepAt({ 30, 150, 300, 450 }, false, [&](double edge)
		{
			const double depth = edge + BEHIND_EDGE;
			std::vector<Pt> top, low;
			for (int i = 0; i <= 6; ++i)
			{
				const double d = mix(NOSE - 14, depth, i / 6.0), e = mix(depth, LIP, i / 6.0);
				top.push_back({ d, interpolate(core(true), d) });
				low.push_back({ e, interpolate(core(false), e) });
			}
			return joined(joined(joined(top, front(depth), 1), low, 1), divided(profile(true, LIP, NOSE - 14), 14));
		});
		const Body top = sweepAt({ 456, 700, 1000, 1250, 1420 }, false, [](double edge)
		{
			const double depth = edge + BEHIND_EDGE;
			Polygon p;
			for (int i = 0; i <= 6; ++i) { const double d = mix(depth, NOSE - 14, i / 6.0); p.push_back({ d, interpolate(core(true), d) }); }
			for (int i = 6; i >= 0; --i) { const double d = mix(depth, NOSE - 14, i / 6.0); p.push_back({ d, interpolate(INNER_TOP, d) }); }
			return p;
		});
		const Body lip = sweepAt({ 456, 600, 750, 920 }, false, [](double edge)
		{
			const double depth = edge + BEHIND_EDGE;
			Polygon p;
			for (int i = 0; i <= 5; ++i) { const double d = mix(depth, LIP, i / 5.0); p.push_back({ d, interpolate(core(false), d) }); }
			for (int i = 5; i >= 0; --i) { const double d = mix(depth, LIP, i / 5.0); p.push_back({ d, interpolate(INNER_LOW, d) }); }
			return p;
		});
		place("North western tip of the shell", { around, top, lip });
	}

	void Pavilion::facade()
	{
		const std::vector<Pt>& glass = glassLine();
		const int number = static_cast<int>(std::round(lineLength(glass) / 1150));
		const std::vector<Pt> joints = divided(glass, number);
		// double doors to the terrace, each one replaces two panes
		std::vector<int> doors;
		for (const Pt& target : { Pt{ -17550, -4000 }, Pt{ -13400, -15500 } })
		{
			int best = 0;
			for (int i = 0; i + 2 < static_cast<int>(joints.size()); ++i)
			{
				if (std::hypot(joints[i + 1].x - target.x, joints[i + 1].y - target.y) < std::hypot(joints[best + 1].x - target.x, joints[best + 1].y - target.y)) { best = i; }
			}
			doors.push_back(best);
		}
		const double door_height = 2300;
		// clear green glass towards the terrace. In the north the panes are printed in strips of different brightness
		const std::string strips = "pwgpwpgwpgpwgp";
		const size_t north = std::max_element(joints.begin(), joints.end(), [](const Pt& p, const Pt& q) { return p.x + p.y < q.x + q.y; }) - joints.begin();
		for (int i = 0; i < number; ++i)
		{
			const Pt p = joints[i], q = joints[i + 1];
			const double w = std::hypot(q.x - p.x, q.y - p.y);
			const Vec3 d = normalized(Vec3{ q.x - p.x, q.y - p.y, 0 });
			const Frame f = Frame{ { p.x, p.y, 0 }, d, { 0, 0, 1 }, cross(d, { 0, 0, 1 }) };		// z points outwards
			const bool door = std::any_of(doors.begin(), doors.end(), [&](int first) { return i == first || i == first + 1; }), left = std::find(doors.begin(), doors.end(), i) != doors.end();
			const bool on_floor = std::min(shellDepth(p), shellDepth(q)) > 1240;
			// where the facade turns to the inside the frames get shorter
			auto turn = [&](int joint)
			{
				if (joint == 0 || joint == number) { return 0.0; }
				const Pt &before = joints[joint - 1], &at = joints[joint], &after = joints[joint + 1];
				return std::max(0.0, std::atan2((at.x - before.x) * (after.y - at.y) - (at.y - before.y) * (after.x - at.x), (at.x - before.x) * (after.x - at.x) + (at.y - before.y) * (after.y - at.y)));
			};
			const double x0 = 4 + 42 * std::tan(turn(i) / 2), x1 = w - 4 - 42 * std::tan(turn(i + 1) / 2);
			Polygon outline;
			for (int side : { 0, 1 })
			{
				for (int k = 0; k <= 8; ++k)
				{
					const double x = mix(x0, x1, (side == 0 ? k : 8 - k) / 8.0);
					const Pt at = mix(p, q, x / w);
					const double depth = shellDepth(at), behind = shellDepth({ at.x - d.y * 40, at.y + d.x * 40 });		// the roof is lower at the inner face
					outline.push_back({ x, side == 0 ? (door ? door_height + 30 : on_floor ? 42 : shellRoom(depth).x + 40) : shellLevel(std::min(depth - 15, behind), 1.12) });
				}
			}
			const char strip = i <= static_cast<int>(north) ? 'g' : strips[(i - north - 1) % strips.size()];
			PartDef* pane = a.part(Kind::GLASS_PANEL, "Pane of the facade", strip == 'g' ? "Insulating glass, green, joints of silicone" : strip == 'p' ? "Insulating glass, green, with a light print, joints of silicone" : "Insulating glass, green, with a white print, joints of silicone", "Insulating glass unit", strip == 'g' ? "glass green" : strip == 'p' ? "glass pale" : "glass white", { a.extrude(a.polygon(outline), frameAt(0, 0, -34), 28) });
			pane->width = 28;
			a.place(pane, f, t.ground);
			if (door)
			{
				if (left)
				{
					const double width = 2 * w - 12;
					auto leaf = [&](double x0, double x1, double handle) { return std::vector<Body>{ a.box(x0 + 60, 90, -32, x1 - 60, door_height - 60, -8), a.box(x0, 8, -40, x0 + 60, door_height, 0, "stainless"), a.box(x1 - 60, 8, -40, x1, door_height, 0, "stainless"), a.box(x0 + 60, 8, -40, x1 - 60, 90, 0, "stainless"), a.box(x0 + 60, door_height - 60, -40, x1 - 60, door_height, 0, "stainless"), a.cylinder({ handle, 800, 40 }, { handle, 1500, 40 }, 25, "stainless") }; };
					std::vector<Body> bodies = leaf(6, w - 3, w - 35), second = leaf(w + 3, 2 * w - 6, w + 35);
					bodies.insert(bodies.end(), second.begin(), second.end());
					PartDef* part = a.part(Kind::ENTRANCE_DOOR, "Door to the terrace", "Two leaves of insulating glass", "Insulating glass unit", "glass door", bodies);
					part->width = width;
					part->height = door_height;
					part->operation = "DOUBLE_DOOR_SINGLE_SWING";
					const Vec3 along_both = normalized(Vec3{ joints[i + 2].x - p.x, joints[i + 2].y - p.y, 0 });
					a.place(part, Frame{ { p.x, p.y, 0 }, along_both, { 0, 0, 1 }, cross(along_both, { 0, 0, 1 }) }, t.ground);
				}
				PartDef* transom = a.part(Kind::TRANSOM, "Transom", "Above the door", "1.4401", "stainless", { a.box(x0, door_height + 4, -40, x1, door_height + 28, 0) });
				transom->length = w - 10;
				a.place(transom, f, t.ground);
			}
			else if (on_floor)
			{
				PartDef* rail = a.part(Kind::TRANSOM, "Bottom rail", "Stainless steel", "1.4401", "stainless", { a.box(x0, 0, -40, x1, 40, 0) });
				rail->length = w - 6;
				a.place(rail, f, t.ground);
			}
		}
		const std::vector<Pt> top = deeper(glass, 850, 760);
		const int pieces = 16;
		const std::vector<Pt> fine = divided(top, pieces * 8);
		for (int i = 0; i < pieces; ++i)
		{
			PartDef* rail = a.part(Kind::TRANSOM, "Top rail", "Stainless steel, below the ceiling", "1.4401", "stainless", { layerSweep(fine, 0, 40, 1.04, 1.10, i * 8, i * 8 + 8) });
			rail->length = lineLength(fine) / pieces;
			a.place(rail, Frame(), t.ground);
		}
		// fins of glass behind the joints
		const std::vector<Pt> inside = offsetLine(joints, 52), further = offsetLine(joints, 232);
		for (size_t i = 0; i < joints.size(); ++i)
		{
			const bool in_door = std::any_of(doors.begin(), doors.end(), [&](int first) { return static_cast<int>(i) == first + 1; });
			if (shellDepth(further[i]) < 1300 || in_door)
			{
				continue;
			}
			const double h = std::floor((std::min(shellLevel(inside[i], 1), shellLevel(further[i], 1)) - 14) / 10) * 10;
			const Pt m = mix(inside[i], further[i], 0.5);
			PartDef* fin = a.part(Kind::MULLION, "Glass fin", "Laminated glass 180 x 30 mm that stiffens the facade", "Laminated glass", "glass fin", { a.box(-15, -90, 0, 15, 90, h) });
			fin->length = h;
			a.place(fin, frameZY({ m.x, m.y, 0 }, { 0, 0, 1 }, { further[i].x - inside[i].x, further[i].y - inside[i].y, 0 }), t.ground);
		}
	}

	void Pavilion::spaces()
	{
		// areas between the walls and the glass
		auto space = [&](int storey, const std::string& number, const std::string& name, int persons, bool visitors, const Polygon& outline, double z, double height)
		{
			SpaceInfo info = { number, name, name };
			info.persons = persons;
			info.publicArea = visitors;
			a.addSpace(storey, info, { outline, {} }, z, height);
		};
		const std::vector<Pt> glass = deeper(offsetLine(glassLine(), 60), 1300, 1300);
		Polygon restaurant, lounge;
		for (const Pt& p : glass)
		{
			(p.y > -290 ? restaurant : lounge).push_back(p);
		}
		restaurant.insert(restaurant.begin(), { -17700, -290 });
		restaurant.push_back({ -29200, -290 });
		space(t.ground, "0.02", "Restaurant", 90, true, restaurant, 0, 2000);
		lounge.push_back({ -17700, -310 });
		lounge.push_back({ -19650, -310 });
		lounge.push_back({ -19650, -460 });
		for (const Pt& p : offsetLine(kitchenWall(3), 85)) { lounge.push_back({ p.x, std::min(p.y, -460.0) }); }
		for (const Pt& p : reversed(offsetLine(kitchenWall(2), -85))) { lounge.push_back(p); }
		for (double azimuth = 222; azimuth < 270; azimuth += 4)
		{
			lounge.push_back(shellPoint(azimuth, 1300));
		}
		space(t.ground, "0.03", "Bar and lounge", 80, true, lounge, 0, 1800);
		Polygon kitchen = { { -28700, -460 }, { -22300, -460 } };
		for (const Pt& p : offsetLine(kitchenWall(3), -85)) { if (p.y < -470) { kitchen.push_back(p); } }
		for (const Pt& p : { Pt{ -23600, -11050 }, Pt{ -24600, -9750 }, Pt{ -25500, -10500 } }) { kitchen.push_back(p); }
		const std::vector<Pt> west = reversed(offsetLine(kitchenWall(1), 85));
		for (const Pt& p : west) { if (p.y > -10400 && p.y < -470) { kitchen.push_back(p); } }
		space(t.ground, "0.04", "Kitchen", 8, false, kitchen, 0, 2100);
		Polygon hall;
		for (int i = 0; i <= 12; ++i) { hall.push_back(shellPoint(mix(181.6, 219.4, i / 12.0), SHELL_RADIUS - 19590)); }
		for (int i = 12; i >= 0; --i) { hall.push_back(shellPoint(mix(181.6, 219.4, i / 12.0), SHELL_RADIUS - 18600)); }
		space(t.basement, "-1.01", "Stair hall", 0, true, hall, BASEMENT, 2400);
		space(t.basement, "-1.02", "Corridor", 0, true, { { -27600, -7440 }, { -22250, -7440 }, { -22440, -2670 }, { -23690, -2670 }, { -23690, -6160 }, { -28000, -6160 } }, BASEMENT, 2400);
		space(t.basement, "-1.03", "Toilets for women", 0, true, { { -28150, -6040 }, { -25960, -6040 }, { -25960, -2660 }, { -28670, -2660 } }, BASEMENT, 2400);
		space(t.basement, "-1.04", "Toilets for men", 0, true, { { -25840, -6040 }, { -23810, -6040 }, { -23810, -2660 }, { -25840, -2660 } }, BASEMENT, 2400);
		space(t.basement, "-1.05", "Technical room", 0, false, { { -28700, -2540 }, { -22430, -2540 }, { -22250, -460 }, { -28780, -460 } }, BASEMENT, 2400);
		space(t.basement, "-1.06", "Storage", 0, false, { { -27400, -7560 }, { -22030, -7560 }, { -21520, -9400 }, { -23550, -11000 }, { -24600, -9750 }, { -25550, -10550 }, { -26550, -9150 } }, BASEMENT, 2400);
	}
}

double shellDepth(const Pt& p) { return SHELL_RADIUS - std::hypot(p.x - SHELL_CENTRE.x, p.y - SHELL_CENTRE.y); }

double shellAzimuth(const Pt& p)
{
	const double angle = std::atan2(p.y - SHELL_CENTRE.y, p.x - SHELL_CENTRE.x) * 180 / PI;
	return angle < 0 ? angle + 360 : angle;
}

Pt shellPoint(double azimuth, double depth)
{
	return { SHELL_CENTRE.x + (SHELL_RADIUS - depth) * std::cos(azimuth * PI / 180), SHELL_CENTRE.y + (SHELL_RADIUS - depth) * std::sin(azimuth * PI / 180) };
}

double shellLevel(double depth, double layer) { return mix(interpolate(OUTER_TOP, depth), interpolate(INNER_TOP, depth), layer); }

Pt shellRoom(double depth) { return { interpolate(INNER_LOW, depth), interpolate(INNER_TOP, depth) }; }

std::vector<Pt> shellProfile() { return profile(false, LIP, OUTER_TOP.back().x); }

const std::vector<Pt>& shellOutline()
{
	static const std::vector<Pt> line = smoothLine({ { -7700, -20350 }, { -8260, -19900 }, { -8800, -19460 }, { -9730, -18660 }, { -10360, -18100 }, { -12420, -16040 }, { -13600, -14600 }, { -15080, -12110 }, { -15790, -10330 }, { -16370, -8490 }, { -16810, -6610 },
		{ -17110, -4690 }, { -17250, -3060 }, { -17280, -1390 }, { -17160, 240 }, { -16880, 1840 }, { -16480, 3300 }, { -16030, 4760 }, { -15510, 6210 }, { -14940, 7660 }, { -14550, 8950 }, { -14490, 9630 }, { -14560, 10300 }, { -14760, 10930 }, { -15080, 11500 },
		{ -16000, 12410 }, { -16840, 12840 }, { -17760, 12990 }, { -18690, 12920 }, { -19600, 12690 }, { -21350, 11920 }, { -23030, 10870 }, { -25100, 9160 }, { -25690, 8550 }, { -26840, 7190 }, { -27810, 5840 }, { -28830, 4210 }, { -29520, 2950 }, { -30250, 1470 },
		{ -30570, 750 }, { -31010, -240 } }, 4);
	return line;
}

const std::vector<Pt>& glassLine()
{
	static const std::vector<Pt> line = smoothLine({ { -8930, -19850 }, { -9710, -19260 }, { -10310, -18800 }, { -11350, -17790 }, { -12690, -16330 }, { -14020, -14670 }, { -14650, -13700 }, { -15210, -12650 }, { -15880, -11100 }, { -16280, -10010 }, { -16580, -9060 },
		{ -17050, -7090 }, { -17480, -4600 }, { -17610, -3280 }, { -17660, -1820 }, { -17630, -710 }, { -17520, 530 }, { -17320, 1720 }, { -17030, 2850 }, { -16650, 3920 }, { -16280, 4890 }, { -15740, 6360 }, { -15260, 7860 }, { -15050, 8640 }, { -14890, 9570 },
		{ -14930, 10270 }, { -15150, 10840 }, { -15600, 11460 }, { -16200, 12000 }, { -16920, 12410 }, { -18070, 12550 }, { -19530, 12220 }, { -20380, 11880 }, { -21550, 11290 }, { -22440, 10770 }, { -23430, 10080 }, { -24480, 9170 }, { -25510, 8080 }, { -26540, 6810 },
		{ -27550, 5360 }, { -28410, 3970 }, { -29360, 2260 }, { -29700, 1580 }, { -30370, 190 } }, 3);
	return line;
}

const std::vector<Pt>& terraceEdge()
{
	static const std::vector<Pt> line = smoothLine({ { -8290, -19930 }, { -9910, -18600 }, { -11050, -17460 }, { -12630, -15700 }, { -13840, -14060 }, { -14570, -12800 }, { -15340, -11120 }, { -16340, -7770 }, { -16990, -4220 }, { -17090, -1820 }, { -16990, 0 } }, 4);
	return line;
}

const std::vector<Pt>& kitchenWall(int side)
{
	static const std::vector<std::vector<Pt> > walls = []
	{
		std::vector<Pt> west;
		for (int i = 0; i <= 13; ++i)
		{
			west.push_back(shellPoint(mix(181.79, 220.35, i / 13.0), SHELL_RADIUS - WEST_WALL));
		}
		const Pt corner = west.back();
		west.back() = shellPoint(220.1, SHELL_RADIUS - WEST_WALL);
		return std::vector<std::vector<Pt> >{ { { -29000, -375 }, { -19700, -375 } }, west, { { corner.x - 35, corner.y - 28 }, { -21310, -9500 } },
			smoothLine({ { -22150, -464 }, { -22320, -2000 }, { -22400, -4000 }, { -22360, -5200 }, { -22200, -6400 }, { -21900, -7600 }, { -21460, -9440 } }, 3) };
	}();
	return walls[side];
}

void buildPavilion(Tower& t) { Pavilion(t).build(); }
