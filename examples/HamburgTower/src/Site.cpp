// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Fabrication.h"
#include "Pavilion.h"

#include <set>
#include <tuple>

// The terrace between the tower and the restaurant with its two steps, and the top of the landfill hill: ramp, paths, landscape steps, and the yard for deliveries in front of the basement

namespace
{
	// edge of the terrace towards the landscape, from the southern tip of the restaurant to the entrance of the tower. The terrace is on the left side
	const std::vector<Pt> EDGE = { { -8290, -19930 }, { -5540, -19520 }, { -3530, -19130 }, { -1710, -18670 }, { -100, -18150 }, { 1300, -17570 }, { 2490, -16930 }, { 3480, -16240 }, { 4270, -15490 }, { 4930, -14700 }, { 5500, -13890 }, { 5960, -13090 }, { 6330, -12290 }, { 6590, -11490 }, { 6760, -10680 }, { 6830, -9880 },
		{ 6810, -9060 }, { 6720, -8250 }, { 6580, -7520 }, { 6400, -6850 }, { 6190, -6260 }, { 5930, -5740 }, { 5640, -5290 }, { 5320, -4900 }, { 4950, -4580 }, { 4550, -4290 }, { 4140, -4040 }, { 3720, -3820 }, { 3310, -3650 }, { 2900, -3520 }, { 2490, -3430 }, { 2070, -3370 }, { 1655, -3350 } };
	constexpr double PLANK = 45, JOIST = 160, BEAM = 200;		// heights of the layers of the terrace
	constexpr double PAD_TOP = -550;
	constexpr double SHELL_UNDERSIDE = -305;

	// both edges of the ramp and the paths, with the levels
	const std::vector<Vec3> RAMP_LEFT = { { -16990, 5, 0 }, { -16780, 960, -60 }, { -16540, 2050, -128 }, { -16340, 2840, -178 }, { -15810, 4770, -300 }, { -15020, 7100, -450 }, { -14120, 9390, -600 } };
	const std::vector<Vec3> RAMP_RIGHT = { { -14785, 5, 0 }, { -14650, 780, -60 }, { -14410, 1660, -128 }, { -14200, 2320, -178 }, { -13850, 3800, -300 }, { -12200, 5440, -450 }, { -10700, 6780, -600 } };
	constexpr double PATH = -1500;		// level of the paths
	const std::vector<Pt> LOOP_INSIDE = { { -14120, 9390 }, { -13260, 11580 }, { -13030, 13890 }, { -14410, 16290 }, { -16750, 17360 }, { -20190, 17360 }, { -24890, 15930 }, { -28190, 13380 }, { -30690, 9980 }, { -32090, 6280 }, { -32890, 480 }, { -32890, -4920 }, { -31490, -9820 }, { -29590, -13920 }, { -27190, -17120 }, { -24660, -19650 }, { -20090, -22970 }, { -16390, -25110 }, { -13940, -26170 }, { -12410, -26800 } };
	const std::vector<Pt> LOOP_OUTSIDE = { { -12530, 8170 }, { -11640, 9710 }, { -11270, 11800 }, { -11550, 14390 }, { -12770, 16550 }, { -14670, 18050 }, { -17240, 18930 }, { -20970, 18870 }, { -25580, 17270 }, { -29410, 14250 }, { -32880, 9050 }, { -34310, 2630 }, { -34210, -4920 }, { -32490, -11350 }, { -29190, -17140 }, { -24870, -21460 }, { -18530, -25780 }, { -13180, -28190 } };
	const std::vector<Pt> SOUTH_INSIDE = { { -11230, -24670 }, { -5690, -26670 }, { 960, -27990 }, { 6860, -28570 }, { 11760, -28570 }, { 20210, -28020 }, { 24410, -27020 }, { 29220, -24620 }, { 34010, -19020 }, { 38010, -9620 }, { 39840, -2020 }, { 41610, 11180 }, { 43000, 21000 }, { 43900, 28000 } };
	const std::vector<Pt> SOUTH_OUTSIDE = { { -13180, -28190 }, { -7870, -29630 }, { 1210, -31510 }, { 11010, -31980 }, { 21900, -31060 }, { 29220, -28770 }, { 35310, -22940 }, { 39840, -14430 }, { 43290, -2020 }, { 45240, 11180 }, { 46600, 21000 }, { 47500, 28000 } };
	const std::vector<Pt> NORTH_INSIDE = { { -12410, 8080 }, { -5270, 13910 }, { -1190, 18980 }, { 1610, 25780 }, { -990, 31980 }, { -8610, 36380 }, { -21190, 39780 }, { -38790, 40780 }, { -52790, 38580 }, { -66990, 32580 } };
	const std::vector<Pt> NORTH_OUTSIDE = { { -10700, 6780 }, { -3420, 13380 }, { 1270, 19210 }, { 3650, 25160 }, { 2910, 30870 }, { -1000, 35460 }, { -9790, 39490 }, { -20390, 41910 }, { -31780, 43080 }, { -45010, 42500 }, { -56250, 39900 }, { -66840, 35310 } };
	// ramp to the yard, from the path down to the basement
	const std::vector<Pt> DELIVERY_EAST = { { -11230, -24670 }, { -13500, -23380 }, { -15660, -21900 }, { -17690, -20250 }, { -19590, -18450 } };
	const std::vector<Pt> DELIVERY_WEST = { { -12410, -26800 }, { -14880, -25440 }, { -17210, -23840 }, { -19360, -22000 }, { -21310, -19970 } };
	constexpr double YARD = BASEMENT - 20;

	struct LandscapeStep
	{
		double level;
		std::vector<Pt> line;
	};
	const std::vector<LandscapeStep> STEPS = {
		{ -660, { { -6540, -23160 }, { -2830, -22580 }, { 490, -21870 }, { 3290, -21070 }, { 6060, -20020 }, { 7970, -18990 }, { 9470, -17880 }, { 11010, -16240 }, { 12030, -14760 }, { 13230, -12260 }, { 13890, -10340 }, { 14240, -8860 }, { 14610, -6720 }, { 14790, -4900 } } },
		{ -810, { { -2830, -24290 }, { 590, -23600 }, { 3110, -22970 }, { 6070, -22030 }, { 8070, -21200 }, { 10680, -19820 }, { 12210, -18700 }, { 13800, -17240 }, { 14770, -16140 }, { 15570, -15060 }, { 16250, -13960 }, { 17100, -12280 }, { 17640, -10840 }, { 18020, -9510 } } },
		{ -960, { { -370, -25380 }, { 3250, -24620 }, { 7780, -23400 }, { 10830, -22270 }, { 13040, -21160 }, { 15580, -19300 }, { 17250, -17660 }, { 18950, -15710 }, { 19950, -14350 }, { 21050, -12520 } } },
		{ -1110, { { 2680, -26600 }, { 5280, -26110 }, { 8550, -25420 }, { 11770, -24630 }, { 13700, -24050 }, { 15600, -23340 }, { 17040, -22640 }, { 18060, -21930 }, { 20460, -19820 }, { 22340, -17740 }, { 24230, -15310 } } },
		{ -1260, { { 9540, -27010 }, { 11460, -26730 }, { 14560, -26040 }, { 16740, -25500 }, { 18270, -25050 }, { 19870, -24410 }, { 21720, -23390 }, { 23650, -22030 }, { 25190, -20680 }, { 26330, -19530 }, { 27530, -18150 } } } };

	// the part of the hill that the model shows
	bool onHill(const Pt& p) { return std::pow(std::abs(p.x + 12000) / 58000, 2.6) + std::pow(std::abs(p.y - 6000) / 44000, 2.6) < 1; }

	Polygon closed(std::vector<Pt> side, const std::vector<Pt>& other)
	{
		side.insert(side.end(), other.rbegin(), other.rend());
		return side;
	}
	std::vector<Pt> reversed(std::vector<Pt> line)
	{
		std::reverse(line.begin(), line.end());
		return line;
	}
	std::vector<Pt> flat(const std::vector<Vec3>& line)
	{
		std::vector<Pt> result;
		for (const Vec3& p : line) { result.push_back({ p.x, p.y }); }
		return result;
	}
	// the line without its first part
	std::vector<Pt> without(const std::vector<Pt>& line, double distance)
	{
		const double l = std::hypot(line[1].x - line[0].x, line[1].y - line[0].y);
		std::vector<Pt> result = line;
		result[0] = mix(line[0], line[1], distance / l);
		return result;
	}
	// the part of a convex or concave polygon between two values of x
	Polygon clipped(const Polygon& p, double x0, double x1)
	{
		Polygon result = p;
		for (const auto& [limit, sign] : { std::pair<double, double>{ x0, 1 }, { x1, -1 } })
		{
			Polygon next;
			for (size_t i = 0; i < result.size(); ++i)
			{
				const Pt &a = result[i], &b = result[(i + 1) % result.size()];
				const double da = (a.x - limit) * sign, db = (b.x - limit) * sign;
				if (da >= 0) { next.push_back(a); }
				if (da * db < 0) { next.push_back(mix(a, b, da / (da - db))); }
			}
			result = next;
		}
		return result;
	}

	// below the tip of the restaurant, from the foundation wall to the steps
	std::vector<Pt> plinth() { return { shellPoint(267.6, 1650), shellPoint(270, 1400), shellPoint(273, 1100), shellPoint(275.4, 800), { -7960, -19800 } }; }

	class Site
	{
	public:
		explicit Site(Tower& tower) : t(tower), a(tower.a) {}
		void build()
		{
			terrace();
			steps();
			yard();
			paths();
			landscape();
			equipment();
		}

	private:
		void terrace();
		void steps();
		void yard();
		void concreteWall(const std::string& name, const std::string& description, const std::vector<Pt>& line, double thickness, const std::function<double(double)>& top, const std::function<double(double)>& bottom);		// levels from the start to the end of the line, 0 to 1
		void paths();
		void landscape();
		void equipment();

		Polygon deck(double inset) const;
		double level(const Pt& p) const;			// of the meadow
		void levels(const std::vector<Pt>& line, double from, double to);
		std::vector<Pt> yardWall() const;			// retaining wall beside the ramp to the yard
		static double yardWallTop(double part) { return part < 0.45 ? -330 : mix(-330, -1400, (part - 0.45) / 0.55); }

		Tower& t;
		Author& a;
		std::vector<std::vector<Vec3> > known;		// lines where the level is given
		std::vector<Polygon> no_grass;
	};

	// The deck with the landing below the start of the stair, moved to the inside
	Polygon Site::deck(double inset) const
	{
		Polygon p = offsetLine(EDGE, inset);
		p.back().x = 1655 - inset;
		for (double degrees = -60; degrees >= -180; degrees -= 7.5)
		{
			p.push_back({ (3290 + inset) * std::cos(degrees * PI / 180), (3290 + inset) * std::sin(degrees * PI / 180) });
		}
		p.push_back({ -3240 - inset, 640 - inset });
		for (const Pt& q : { Pt{ -13960, 2780 - inset }, Pt{ -14150, 2320 }, Pt{ -14390, 1660 }, Pt{ -14630, 780 }, Pt{ -14770, -inset } })
		{
			p.push_back({ q.x + inset, q.y });
		}
		const std::vector<Pt> edge = offsetLine(terraceEdge(), -8 - inset);
		for (size_t i = edge.size(); i-- > 0;)
		{
			if (edge[i].y < -inset - 20) { p.push_back(edge[i]); }
			else if (i > 0 && edge[i - 1].y < -inset - 20) { p.push_back({ edge[i].x, -inset }); }
		}
		return uncrossed(p);
	}

	void Site::terrace()
	{
		// boards from the west to the east as in the drawings, in pieces of up to 4.8 m with shifted joints
		int row = 0;
		Polygon tip = offsetLine(shellOutline(), -60);
		tip.erase(std::find_if(tip.begin(), tip.end(), [](const Pt& p) { return p.y > -17500; }), tip.end());
		tip.push_back({ tip.back().x - 1500, tip.back().y });
		tip.push_back({ tip.front().x - 1500, tip.front().y - 500 });
		for (const Polygon& board : boards(deck(0), { tip }, 0, 182, 8))
		{
			++row;
			for (double x = -19200 - (row % 2) * 2400; x < 7000; x += 4800)
			{
				const Polygon piece = clipped(board, x + 1.5, x + 4798.5);
				if (piece.size() < 3 || std::abs(signedArea(piece)) < 5000)
				{
					continue;
				}
				PartDef* part = a.part(Kind::FLOORING, "Board of the terrace", "Larch, grooved", "Larch", (row * 3 + static_cast<int>(x / 2400)) % 5 == 2 ? "larch dark" : "larch", { a.extrude(a.polygon(piece), Frame(), PLANK) });
				part->width = PLANK;
				a.place(part, frameAt(0, 0, -PLANK), t.level[0]);
			}
		}
		auto swapped = [](const Polygon& p) { Polygon q; for (size_t i = p.size(); i-- > 0;) { q.push_back({ p[i].y, p[i].x }); } return q; };
		auto range = [](const Polygon& p) { Pt r = { 1e30, -1e30 }; for (const Pt& q : p) { r = { std::min(r.x, q.x), std::max(r.y, q.x) }; } return r; };
		// in pieces of up to 6.3 m with joints on these supports. The timber leads along x or along y
		auto timber = [&](const std::string& name, const std::string& description, const Polygon& whole, bool along_y, double height, double top, const std::vector<double>& supports)
		{
			const Polygon p = along_y ? swapped(whole) : whole;
			const Pt ends = range(p);
			for (double from = ends.x; from < ends.y - 1;)
			{
				double to = ends.y;
				if (to - from > 6300)
				{
					for (double x : supports) { if (x > from + 1000 && x < ends.y - 300 && (x - from <= 6300 || to == ends.y)) { to = x; } }
				}
				const Polygon piece = clipped(p, from + (from > ends.x ? 1.5 : 0), to - (to < ends.y ? 1.5 : 0));
				PartDef* part = a.part(Kind::MEMBER, name, description, "Larch", "batten", { a.extrude(a.polygon(along_y ? swapped(piece) : piece), Frame(), height) });
				part->length = to - from;
				a.place(part, frameAt(0, 0, top - height), t.level[0]);
				from = to;
			}
		};
		const std::vector<Polygon> beams = boards(deck(60), {}, 0, 120, 2080);
		for (const Polygon& joist : boards(deck(40), {}, 90, 80, 520))
		{
			const double x = (joist[0].x + joist[2].x) / 2;
			std::vector<double> supports;
			for (const Polygon& beam : beams) { if (range(beam).x < x - 40 && range(beam).y > x + 40) { supports.push_back((beam[0].y + beam[2].y) / 2); } }
			timber("Joist of the terrace", "80 x 160 mm", joist, true, JOIST, -PLANK, supports);
		}
		// posts with a plate at both ends
		constexpr double POST_PLATE = 10, POST_HEIGHT = -PLANK - JOIST - BEAM - PAD_TOP;
		Workpiece post(t, "Post of the terrace", "TP");
		const int steel = post.add(a.member(Kind::COLUMN, "Post of the terrace", "SHS100x5", POST_HEIGHT - 2 * POST_PLATE, "S355", "galvanised"), frameAt(0, 0, POST_PLATE));
		PartDef* plate = a.plate(Kind::BASE_PLATE, "Plate of a post", rect(-108, -60, 108, 60), POST_PLATE, "S355", "steel plate", { { -80, 0, 14 }, { 80, 0, 14 } });
		for (const Frame& end : { frameAt(0, 0, 0), Frame{ { 0, 0, POST_HEIGHT }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } } })
		{
			post.weld("terrace post", steel, post.add(plate, end), Frame(), std::vector<Mesh>{ prismBead(hollowPath(100, 100, 5).points, Frame(), end.at(0, 0, POST_PLATE), post.leg("terrace post")) }, 400);
		}
		PartDef* screw = a.part(Kind::BOLT, "M12x90 8.8", "Coach screw", "8.8", "bolt", { a.extrude(a.polygon(regularPolygon(18 / std::sqrt(3.0), 6)), frameAt(0, 0, POST_PLATE + 2.5), 7.5), a.extrude(a.ring(24, 13), frameAt(0, 0, POST_PLATE), 2.5), a.extrude(a.circle(12), frameAt(0, 0, POST_PLATE - 80), 82.5) });
		screw->diameter = 12;
		screw->length = 90;
		screw->clash = Clash::NONE;
		std::vector<Polygon> pads;
		for (const Polygon& beam : beams)
		{
			std::vector<double> supports;
			const double y = (beam[0].y + beam[2].y) / 2, low = -PLANK - JOIST - BEAM;
			double from = range(beam).x + 400, to = range(beam).y - 400;
			auto at_edge = [&](double x) { return distanceTo(EDGE, x, y) < 500 || distanceTo(terraceEdge(), x, y) < 500; };
			while (from < to && at_edge(from)) { from += 20; }
			while (from < to && at_edge(to)) { to -= 20; }
			const int spans = std::max(1, static_cast<int>(std::ceil((to - from) / 2400)));
			for (int i = 0; i <= spans; ++i)
			{
				const Pt p = { mix(from, to, i / static_cast<double>(spans)), y };
				const double r = std::hypot(p.x, p.y);
				// not in the slab below the open stair
				if ((p.y > -520 && (p.y + 520 > std::tan(LANDING * PI / 180) * std::abs(p.x) || p.x < -13600)) || r < 3900)
				{
					continue;
				}
				const double height = r < FOUNDATION_RADIUS + 360 ? PAD_TOP - FOUNDATION_TOP - 3 : 800;		// near the tower they stand on its foundation
				a.place(a.part(Kind::PAD_FOOTING, "Footing of the terrace", "0.50 x 0.50 m", "C30/37", "concrete", { a.box(-250, -250, 0, 250, 250, height) }), frameAt(p.x, p.y, PAD_TOP - height), t.foundation);
				supports.push_back(p.x);
				pads.push_back(rect(p.x - 255, p.y - 255, p.x + 255, p.y + 255));
				const Frame foot = frameAt(p.x, p.y, PAD_TOP);
				post.place(foot, t.foundation);
				for (double x : { -80.0, 80.0 })
				{
					a.place(a.anchor(12, "8.8", 150, 0, POST_PLATE), foot.at(x, 0, 0), t.foundation);
					a.place(screw, Frame{ { p.x + x, p.y, low }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } }, t.level[0]);
				}
			}
			timber("Beam of the terrace", "120 x 200 mm", beam, false, BEAM, -PLANK - JOIST, supports);
		}
		a.place(a.part(Kind::SUBBASE, "Gravel below the terrace", "0.10 m", "Gravel", "soil", { a.extrude(a.polygon(deck(120), pads), Frame(), 100) }), frameAt(0, 0, -750), a.siteContainer());
	}

	void Site::concreteWall(const std::string& name, const std::string& description, const std::vector<Pt>& line, double thickness, const std::function<double(double)>& top, const std::function<double(double)>& bottom)
	{
		std::vector<std::vector<Vec3> > high, low;
		for (double side : { thickness / 2, -thickness / 2 })
		{
			const std::vector<Pt> edge = offsetLine(line, side);
			high.emplace_back();
			low.emplace_back();
			for (size_t i = 0; i < edge.size(); ++i)
			{
				const double part = i / (edge.size() - 1.0);
				high.back().push_back({ edge[i].x, edge[i].y, top(part) });
				low.back().push_back({ edge[i].x, edge[i].y, bottom(part) });
			}
		}
		PartDef* part = a.part(Kind::BASEMENT_WALL, name, description, "C30/37", "concrete slab", { a.mesh(between(high, low)) });
		part->length = lineLength(line);
		part->width = thickness;
		part->height = top(0.5) - bottom(0.5);
		a.place(part, Frame(), a.siteContainer());
		no_grass.push_back(closed(offsetLine(line, thickness / 2 + 12), offsetLine(line, -thickness / 2 - 12)));
	}

	void Site::steps()
	{
		// two steps with treads and risers of larch on stepped bearers
		const double rise = 150;
		auto ring = [&](const std::vector<Pt>& line, double from, double to, double low, double high, const std::string& name)
		{
			const std::vector<Pt> p = offsetLine(line, -from), q = offsetLine(line, -to);
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				const double gap = 1.5 / std::hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
				PartDef* part = a.part(Kind::FLOORING, name, "Larch", "Larch", i % 5 == 3 ? "larch dark" : "larch", { a.extrude(a.polygon({ mix(p[i], p[i + 1], gap), mix(p[i], p[i + 1], 1 - gap), mix(q[i], q[i + 1], 1 - gap), mix(q[i], q[i + 1], gap) }), Frame(), high - low) });
				part->width = std::min(high - low, to - from);
				a.place(part, frameAt(0, 0, low), t.level[0]);
			}
		};
		const std::vector<Pt> first = without(EDGE, 400), second = without(EDGE, 900);
		ring(first, 2, 22, -rise - PLANK, 0, "Riser of the terrace");
		std::vector<Pt> start = { first[0], second[0] };
		ring(start, 2, 22, -500, -rise - PLANK - 2, "Riser of the terrace");
		ring(first, 24, 270, -rise - PLANK, -rise, "Step of the terrace");
		ring(second, 228, 250, -2 * rise - PLANK, -rise - PLANK, "Riser of the terrace");
		ring(second, 252, 500, -2 * rise - PLANK, -2 * rise, "Step of the terrace");
		ring(second, 468, 490, -500, -2 * rise - PLANK, "Riser of the terrace");
		PartDef* bearer = a.part(Kind::MEMBER, "Bearer of the steps", "60 mm thick", "Larch", "batten", { a.extrude(a.polygon({ { 26, -498 }, { 464, -498 }, { 464, -2 * rise - PLANK - 2 }, { 226, -2 * rise - PLANK - 2 }, { 226, -rise - PLANK - 2 }, { 26, -rise - PLANK - 2 } }), frameAt(0, 0, -30), 60) });
		bearer->length = 438;
		const std::vector<Pt> places = divided(second, 26);
		for (size_t i = 0; i < places.size(); ++i)
		{
			Pt p = places[i];
			if (i == 0) { p = mix(places[0], places[1], 0.12); }
			if (i + 1 == places.size()) { p = mix(places[i], places[i - 1], 0.12); }
			const Pt &before = places[i > 0 ? i - 1 : 0], &after = places[std::min(i + 1, places.size() - 1)];
			const Vec3 d = normalized(Vec3{ after.x - before.x, after.y - before.y, 0 }), out = { d.y, -d.x, 0 };
			a.place(bearer, Frame{ { p.x, p.y, 0 }, out, { 0, 0, 1 }, cross(out, { 0, 0, 1 }) }, t.level[0]);
		}
		// closes the space below the terrace at the tip of the restaurant
		concreteWall("Plinth", "Below the tip of the restaurant", plinth(), 120, [](double) { return SHELL_UNDERSIDE; }, [](double part) { return part < 0.7 ? -1000 : -640; });
		std::vector<Pt> below = second;
		below.pop_back();
		PartDef* footing = a.part(Kind::STRIP_FOOTING, "Footing of the steps", "Below the bearers", "C30/37", "concrete", { a.extrude(a.polygon(closed(offsetLine(below, -30), offsetLine(below, -470))), Frame(), 400) });
		footing->length = lineLength(below);
		footing->width = 440;
		footing->height = 400;
		a.place(footing, frameAt(0, 0, -900), t.foundation);

		// the meadow meets the second step in the height of a further one
		const std::vector<Pt> outside = offsetLine(second, -500);
		levels(outside, -3 * rise, -3 * rise);
		Polygon hole = offsetLine(second, -540);
		for (const Pt& p : { Pt{ 0, 0 }, Pt{ -3300, 700 }, Pt{ -13980, 2800 }, Pt{ -14250, 2700 }, Pt{ -14600, 1660 }, Pt{ -14900, 0 }, Pt{ -17000, 0 } }) { hole.push_back(p); }
		for (size_t i = terraceEdge().size(); i-- > 0;)
		{
			if (terraceEdge()[i].y < 0) { hole.push_back(terraceEdge()[i]); }
		}
		no_grass.push_back(hole);

		// ramp from the paths to the terrace
		std::vector<std::vector<Vec3> > upper = { RAMP_LEFT, RAMP_RIGHT }, lower = upper;
		for (std::vector<Vec3>& line : lower) { for (Vec3& p : line) { p.z -= 200; } }
		a.place(a.part(t.ramp, "Ramp to the terrace", "Rises by 6 %", "C30/37", "concrete light", { a.mesh(between(upper, lower)) }), Frame(), a.siteContainer());
		no_grass.push_back(closed(flat(RAMP_LEFT), flat(RAMP_RIGHT)));
		levels(flat(RAMP_LEFT), -40, -640);
		levels(flat(RAMP_RIGHT), -40, -640);
	}

	std::vector<Pt> Site::yardWall() const
	{
		std::vector<Pt> line = { { -21330, -9720 }, { -20900, -12500 }, { -20350, -15600 }, { -19950, -17800 } };
		const std::vector<Pt> beside = offsetLine(DELIVERY_EAST, -190);
		line.insert(line.end(), beside.rbegin(), beside.rend());
		return divided(line, 30);
	}

	void Site::yard()
	{
		// surface of the yard, from the bank in the west to the retaining wall below the lounge
		Polygon outline = { { -30700, -460 }, { -29490, -7410 }, { -27750, -11520 }, { -24850, -15980 }, { -21310, -19970 }, { -19590, -18450 } };
		const std::vector<Pt> beside = yardWall();
		for (const Pt& p : reversed(offsetLine(beside, -145)))
		{
			if (p.y > -18200 && p.y < -9800) { outline.push_back(p); }
		}
		const std::vector<Pt> wall = offsetLine(kitchenWall(2), -WALL / 2 - 20);
		for (const Pt& p : reversed(wall)) { if (p.x < -21650) { outline.push_back(p); } }
		for (int i = 14; i >= 0; --i)
		{
			outline.push_back(shellPoint(mix(181.35, 220.4, i / 14.0), 775));
		}
		a.place(a.part(Kind::PAVING, "Delivery yard", "Concrete surface", "C30/37", "concrete light", { a.extrude(a.polygon(outline), Frame(), 180) }), frameAt(0, 0, YARD - 180), a.siteContainer());
		no_grass.push_back(outline);
		no_grass.push_back(closed(beside, offsetLine(beside, -280)));
		no_grass.push_back({ { -25600, -13100 }, { -25600, -12600 }, { -21700, -9300 }, { -21100, -9300 }, { -21000, -11000 }, { -24500, -14000 } });
		no_grass.push_back(rect(-25900, -13000, -25000, -12200));
		levels({ outline[0], outline[1], outline[2], outline[3], outline[4] }, YARD + 40, YARD + 40);

		// ramp for deliveries
		std::vector<std::vector<Vec3> > upper(2);
		for (const std::vector<Pt>* side : { &DELIVERY_EAST, &DELIVERY_WEST })
		{
			for (size_t i = 0; i < side->size(); ++i)
			{
				upper[side == &DELIVERY_EAST ? 0 : 1].push_back({ (*side)[i].x, (*side)[i].y, mix(PATH, YARD, i / 4.0) });
			}
		}
		std::vector<std::vector<Vec3> > lower = upper;
		for (std::vector<Vec3>& line : lower) { for (Vec3& p : line) { p.z -= 180; } }
		a.place(a.part(t.ramp, "Ramp to the delivery yard", "Leads from the path to the basement", "C30/37", "concrete light", { a.mesh(between(upper, lower)) }), Frame(), a.siteContainer());
		no_grass.push_back(closed(DELIVERY_EAST, DELIVERY_WEST));
		levels(DELIVERY_WEST, PATH - 20, YARD + 40);

		// retaining walls at both ends
		concreteWall("Retaining wall", "Beside the delivery yard and its ramp", beside, 250, yardWallTop, [](double part) { return part < 0.45 ? YARD - 400 : mix(YARD - 400, PATH - 500, (part - 0.45) / 0.55); });
		for (const Pt& p : offsetLine(beside, 350))
		{
			if (shellDepth(p) < 1000) { levels({ p, { p.x + 10, p.y } }, std::min(GROUND, GROUND - 800 * (p.x + 20000) / 8800), std::min(GROUND, GROUND - 800 * (p.x + 20000) / 8800)); }
		}
		concreteWall("Retaining wall", "North of the delivery yard", divided({ { -30060, -350 }, { -32500, -350 } }, 6), 200, [](double part) { return mix(SHELL_UNDERSIDE, -1380, part); }, [](double) { return BASEMENT + 2; });
		levels({ { -30300, 0 }, { -32500, 0 } }, -640, -1450);

		// railing on the wall beside the ramp, outside of the shell
		std::vector<Pt> line;
		for (const Pt& p : divided(beside, 60))
		{
			if (shellDepth(p) < -250) { line.push_back(p); }
		}
		line = divided(line, 11);
		std::vector<Vec3> corners;
		for (size_t i = line.size(); i-- > 0;)
		{
			const double part = 1 - lineLength(std::vector<Pt>(line.begin() + i, line.end())) / lineLength(beside);
			corners.push_back({ line[i].x, line[i].y, yardWallTop(part) });
		}
		const Element railing = a.group(Kind::RAILING, "Railing of the delivery ramp", "Posts of flat steel, handrail and wires of stainless steel", Frame(), a.siteContainer(), { { "Pset_RailingCommon", "Height", Property::LENGTH, RAILING } });
		railingOnConcrete(t, corners, 150, railing);
	}

	void Site::paths()
	{
		// the first 14 m go down from the end of the ramp
		auto path = [&](const std::string& name, const std::vector<Pt>& inside, const std::vector<Pt>& outside, double start)
		{
			std::vector<std::vector<Vec3> > upper, lower;
			for (const std::vector<Pt>* side : { &inside, &outside })
			{
				// to the edge of the hill
				std::vector<Pt> fine = divided(*side, 2000);
				fine.erase(std::find_if(fine.begin(), fine.end(), [](const Pt& p) { return !onHill(p); }), fine.end());
				const int parts = static_cast<int>(std::ceil(lineLength(inside) / 1000));
				const std::vector<Pt> line = divided(fine, parts);
				const double step = lineLength(fine) / parts;
				upper.emplace_back();
				known.emplace_back();
				for (int i = 0; i <= parts; ++i)
				{
					const double z = mix(start, PATH, std::min(1.0, i * step / 14000));
					upper.back().push_back({ line[i].x, line[i].y, z });
					known.back().push_back({ line[i].x, line[i].y, z - 20 });
				}
				lower.push_back(upper.back());
				for (Vec3& p : lower.back()) { p.z -= 250; }
			}
			a.place(a.part(Kind::PAVING, name, "Water-bound surface on gravel", "Water-bound surface", "path", { a.mesh(between(upper, lower)) }), Frame(), a.siteContainer());
			no_grass.push_back(closed(offsetLine(flat(upper[0]), -60), offsetLine(flat(upper[1]), 60)));
		};
		path("Path around the restaurant", LOOP_INSIDE, LOOP_OUTSIDE, -600);
		path("Path in the south", SOUTH_INSIDE, SOUTH_OUTSIDE, PATH);
		path("Path in the north", NORTH_INSIDE, NORTH_OUTSIDE, -600);
	}

	void Site::levels(const std::vector<Pt>& line, double from, double to)
	{
		const int parts = std::max(1, static_cast<int>(lineLength(line) / 1000));
		const std::vector<Pt> points = divided(line, parts);
		known.emplace_back();
		for (int i = 0; i <= parts; ++i)
		{
			known.back().push_back({ points[i].x, points[i].y, mix(from, to, i / static_cast<double>(parts)) });
		}
	}

	// Distance from a line and the level at its nearest point
	std::pair<double, double> nearestLevel(const std::vector<Vec3>& line, const Pt& p)
	{
		std::pair<double, double> result = { 1e30, 0 };
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const Vec3 &a = line[i], d = line[i + 1] - a;
			const double at = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / std::max(1e-6, d.x * d.x + d.y * d.y), 0.0, 1.0);
			result = std::min(result, { std::hypot(a.x + d.x * at - p.x, a.y + d.y * at - p.y), a.z + d.z * at });
		}
		return result;
	}

	// Mean of the levels of the nearest lines
	double Site::level(const Pt& p) const
	{
		std::vector<std::pair<double, double> > nearest;
		for (const std::vector<Vec3>& line : known) { nearest.push_back(nearestLevel(line, p)); }
		std::sort(nearest.begin(), nearest.end());
		// between two lines the slope is even
		const double limit = std::max(5000.0, 1.5 * nearest[2].first);
		double sum = 0, weights = 0;
		for (const auto& [distance, z] : nearest)
		{
			const double w = std::max(0.0, 1 / std::max(1.0, distance) - 1 / limit);
			sum += w * z;
			weights += w;
		}
		return sum / weights;
	}

	void Site::landscape()
	{
		// curved steps in the meadow south east of the terrace
		for (const LandscapeStep& s : STEPS)
		{
			const std::vector<Pt> line = divided(smoothLine(s.line, 4), std::max(2, static_cast<int>(lineLength(s.line) / 1000))), other = offsetLine(line, -80);
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				a.place(a.part(Kind::KERB, "Landscape step", "Concrete, 80 mm wide", "C30/37", "concrete light", { a.extrude(a.polygon({ line[i], other[i], other[i + 1], line[i + 1] }), Frame(), 300) }), frameAt(0, 0, s.level - 300), a.siteContainer());
			}
			levels(offsetLine(line, -40), s.level - 50, s.level - 50);
		}
		// around the tower and the restaurant
		std::vector<Pt> hull, nose, north;
		for (double angle = LANDING; angle < 170; angle += FACET)
		{
			const Vec3 p = onCircle(angle, hullFoot(angle).x + 60);
			hull.push_back({ p.x, p.y });
		}
		levels(hull, GROUND - 20, GROUND - 20);
		hull.push_back({ 3400, -1500 });
		hull.push_back({ 1600, -2900 });
		hull.push_back({ -3000, 0 });
		no_grass.push_back(hull);
		for (double azimuth = 237; azimuth < 266; azimuth += 2)
		{
			nose.push_back(shellPoint(azimuth, 1540));
		}
		for (const Pt& p : offsetLine(plinth(), -75)) { nose.push_back(p); }
		levels({ shellPoint(241, 0), shellPoint(255, 0), shellPoint(270, 0) }, GROUND, GROUND);
		// the restaurant, without the strip below the nose
		Polygon restaurant = terraceEdge();
		for (const Pt& p : shellOutline())
		{
			if (shellAzimuth(p) < 179.5 && p.y > 200) { north.push_back(p); }
		}
		levels(north, GROUND, GROUND);
		const std::vector<Pt> below = offsetLine(north, 40);
		for (size_t i = 0; i < north.size(); ++i)
		{
			if (shellDepth(north[i]) > 2200) { restaurant.push_back(north[i].y < 2000 ? north[i] : below[i]); }
		}
		restaurant.push_back({ restaurant.back().x, -240 });
		restaurant.push_back({ -30050, -240 });
		for (double azimuth = 182; azimuth < 221; azimuth += 3)
		{
			restaurant.push_back(shellPoint(azimuth, 500));
		}
		restaurant.push_back(shellPoint(221, 500));
		restaurant.push_back({ -25330, -12780 });
		for (const Pt& p : offsetLine(kitchenWall(2), -WALL / 2 - 60)) { restaurant.push_back(p); }
		restaurant.push_back({ -20770, -12480 });
		restaurant.push_back({ -20220, -15580 });
		restaurant.insert(restaurant.end(), nose.begin(), nose.end());
		no_grass.push_back(restaurant);
		no_grass.push_back(rect(-21800, -10400, -21200, -9400));

		// edge of the hill
		std::vector<Pt> border;
		for (int i = 0; i < 120; ++i)
		{
			const double c = std::cos(i * PI / 60), s = std::sin(i * PI / 60);
			double r = 0;
			while (onHill({ -12000 + c * r, 6000 + s * r })) { r += 20; }
			border.push_back({ -12000 + c * r, 6000 + s * r });
		}
		std::vector<Vec3> edge;
		for (const Pt& p : border)
		{
			// falls by 1 : 6 from the nearest path
			std::pair<double, double> nearest = { 1e30, 0 };
			for (const std::vector<Vec3>& line : known) { nearest = std::min(nearest, nearestLevel(line, p)); }
			edge.push_back({ p.x, p.y, std::max(-2600.0, nearest.second - nearest.first / 6) });
		}

		edge.push_back(edge.front());
		known.push_back(edge);

		// meadow in strips from the west to the east. A strip ends at each corner of an outline, so that all parts of a strip have four sides
		std::vector<double> rows;
		for (double y = -38000; y <= 50000; y += y < 0 && y >= -27000 ? 250 : 500) { rows.push_back(y); }
		std::vector<Polygon> outlines = no_grass;
		outlines.push_back(border);
		for (const Polygon& p : outlines)
		{
			for (size_t i = 0; i < p.size(); ++i)
			{
				const Pt &before = p[(i + p.size() - 1) % p.size()], &after = p[(i + 1) % p.size()];
				const Vec3 u = { before.x - p[i].x, before.y - p[i].y, 0 }, v = { after.x - p[i].x, after.y - p[i].y, 0 };
				if (u.y * v.y >= 0 || dot(u, v) > -0.7 * length(u) * length(v)) { rows.push_back(p[i].y); }
			}
		}
		// and where two outlines cross each other
		for (size_t m = 0; m < outlines.size(); ++m)
		{
			for (size_t n = m + 1; n < outlines.size(); ++n)
			{
				const Polygon &p = outlines[m], &q = outlines[n];
				for (size_t i = 0; i < p.size(); ++i)
				{
					const Pt u = { p[(i + 1) % p.size()].x - p[i].x, p[(i + 1) % p.size()].y - p[i].y };
					for (size_t k = 0; k < q.size(); ++k)
					{
						const Pt v = { q[(k + 1) % q.size()].x - q[k].x, q[(k + 1) % q.size()].y - q[k].y }, w = { q[k].x - p[i].x, q[k].y - p[i].y };
						const double d = u.x * v.y - u.y * v.x, s = (w.x * v.y - w.y * v.x) / d, t = (w.x * u.y - w.y * u.x) / d;
						if (std::abs(d) > 1 && s >= 0 && s <= 1 && t >= 0 && t <= 1) { rows.push_back(p[i].y + u.y * s); }
					}
				}
			}
		}
		std::sort(rows.begin(), rows.end());
		// rows with less than 4 mm between them become one: the strip below ends at the first one, and the strip above begins at the last one
		std::vector<double> last;
		size_t number = 0;
		for (double y : rows)
		{
			if (number > 0 && y - rows[number - 1] < 4)
			{
				last.back() = y;
				continue;
			}
			rows[number++] = y;
			last.push_back(y);
		}
		rows.resize(number);
		struct Piece
		{
			size_t row;		// the piece reaches from this row to the next one
			double a0, a1, b0, b1;		// ends in both rows
		};
		std::vector<Piece> pieces;
		std::vector<std::vector<double> > xs(rows.size());		// points in each row. The strips on both sides use the same ones, so the meadow is one connected surface
		auto corner = [&](size_t row, double x)
		{
			const auto known_corner = std::find_if(xs[row].begin(), xs[row].end(), [&](double other) { return std::abs(other - x) < 5; });
			return known_corner != xs[row].end() ? *known_corner : xs[row].emplace_back(x);
		};
		for (size_t row = 0; row + 1 < rows.size(); ++row)
		{
			const double margin = std::min(1., (rows[row + 1] - last[row]) / 2);
			const std::vector<std::pair<double, double> > ends[2] = { spansAt(border, no_grass, last[row] + margin), spansAt(border, no_grass, rows[row + 1] - margin) };
			for (size_t i = 0; i < ends[0].size(); ++i)
			{
				for (size_t k = 0; k < ends[1].size(); ++k)
				{
					const auto [a0, a1] = ends[0][i];
					const auto [b0, b1] = ends[1][k];
					if (ends[0].size() == ends[1].size() ? i != k : std::min(a1, b1) - std::max(a0, b0) < 5)
					{
						continue;
					}
					pieces.push_back({ row, corner(row, a0), corner(row, a1), corner(row + 1, b0), corner(row + 1, b1) });
				}
			}
		}
		for (const Piece& p : pieces)
		{
			for (const auto& [row, from, to] : { std::tuple(p.row, p.a0, p.a1), std::tuple(p.row + 1, p.b0, p.b1) })
			{
				const double step = rows[row] > -27100 && rows[row] < 100 ? 500 : 2000;
				for (double x = std::ceil((from + 50) / step) * step; x < to - 50; x += x < -9000 ? step : 2000)
				{
					if (std::none_of(xs[row].begin(), xs[row].end(), [&](double other) { return std::abs(other - x) < 50; })) { xs[row].push_back(x); }
				}
			}
		}
		Mesh meadow;
		std::vector<int> first;
		for (size_t row = 0; row < rows.size(); ++row)
		{
			std::sort(xs[row].begin(), xs[row].end());
			first.push_back(static_cast<int>(meadow.points.size()));
			for (double x : xs[row]) { meadow.points.push_back({ x, rows[row], level({ x, rows[row] }) }); }
		}
		auto index = [&](size_t row, double x) { return first[row] + static_cast<int>(std::lower_bound(xs[row].begin(), xs[row].end(), x) - xs[row].begin()); };
		std::set<std::pair<int, int> > outline;		// edges with a triangle on one side only
		auto triangle = [&](int u, int v, int w)
		{
			meadow.triangles.push_back({ u, v, w });
			for (const auto& [p, q] : { std::pair(u, v), std::pair(v, w), std::pair(w, u) })
			{
				if (!outline.erase({ q, p })) { outline.insert({ p, q }); }
			}
		};
		for (const Piece& p : pieces)
		{
			int i = index(p.row, p.a0), k = index(p.row + 1, p.b0);
			const int last_i = index(p.row, p.a1), last_k = index(p.row + 1, p.b1);
			while (i < last_i || k < last_k)
			{
				// the shorter diagonal
				if (k == last_k || (i < last_i && length(meadow.points[i + 1] - meadow.points[k]) < length(meadow.points[k + 1] - meadow.points[i])))
				{
					triangle(i, i + 1, k);
					++i;
				}
				else
				{
					triangle(i, k + 1, k);
					++k;
				}
			}
		}
		// 200 mm thick
		const int half = static_cast<int>(meadow.points.size());
		for (int i = 0; i < half; ++i) { meadow.points.push_back(meadow.points[i] - Vec3{ 0, 0, 200 }); }
		for (size_t i = 0, count = meadow.triangles.size(); i < count; ++i)
		{
			const auto [u, v, w] = meadow.triangles[i];
			meadow.triangles.push_back({ u + half, w + half, v + half });
		}
		for (const auto& [u, v] : outline)
		{
			meadow.triangles.push_back({ v, u, u + half });
			meadow.triangles.push_back({ v, u + half, v + half });
		}
		a.place(a.part(Kind::GRASS, "Meadow", "On the cover of the landfill", "Landfill cover", "meadow", { a.mesh(meadow) }), Frame(), a.siteContainer());
		// cut through the hill at the edge of the model
		std::vector<std::vector<Vec3> > rings;
		for (size_t i = 0; i < border.size(); ++i)
		{
			const Pt &p = border[i], q = mix(p, Pt{ -12000, 6000 }, 0.02);
			rings.push_back({ { p.x, p.y, level(p) - 200 }, { p.x, p.y, -5000 }, { q.x, q.y, -5000 }, { q.x, q.y, level(q) - 200 } });
		}
		a.place(a.part(Kind::SOIL, "Landfill hill", "Edge of the part that is shown", "Landfill cover", "soil", { a.mesh(sweepClosed(rings)) }), Frame(), a.siteContainer());
	}

	void Site::equipment()
	{
		PartDef* light = a.part(Kind::SITE_LIGHT, "Path light", "Bollard with an LED ring", "Aluminium", "anthracite", { a.cylinder({ 0, 0, -300 }, { 0, 0, 820 }, 130), a.cylinder({ 0, 0, 820 }, { 0, 0, 900 }, 116, "led"), a.cylinder({ 0, 0, 900 }, { 0, 0, 940 }, 130) });
		light->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 12 });
		for (const std::vector<Pt>* side : { &LOOP_OUTSIDE, &SOUTH_OUTSIDE, &NORTH_OUTSIDE })
		{
			const std::vector<Pt> line = offsetLine(divided(*side, static_cast<int>(lineLength(*side) / 8000)), -350);
			for (size_t i = 1; i + 1 < line.size(); ++i)
			{
				if (onHill({ line[i].x * 1.01, line[i].y * 1.01 }))
				{
					a.assign(t.lighting, a.place(light, frameAt(line[i].x, line[i].y, std::round(level(line[i]))), a.siteContainer()));
				}
			}
		}
		// benches with the view to the city
		PartDef* bench = a.part(Kind::BENCH, "Bench", "Larch on concrete", "Larch", "larch", { a.box(-900, -240, 410, 900, -90, 450), a.box(-900, -75, 410, 900, 75, 450), a.box(-900, 90, 410, 900, 240, 450), a.box(-700, -200, -200, -560, 200, 410, "concrete light"), a.box(560, -200, -200, 700, 200, 410, "concrete light") });
		for (const auto& [x, y, degrees] : std::vector<Vec3>{ { -36300, -1000, 90 }, { -33800, -13200, 118 }, { -24200, 20300, 18 }, { 8000, -33400, 180 }, { 18000, -33000, 185 }, { 40800, -17500, 240 }, { 5500, 27500, 270 }, { -14000, 42900, 10 } })
		{
			const Pt p = { x, y };
			a.place(bench, frameAt(p.x, p.y, std::round(level(p))).turned(degrees), a.siteContainer());
		}
	}
}

void buildSite(Tower& t) { Site(t).build(); }
