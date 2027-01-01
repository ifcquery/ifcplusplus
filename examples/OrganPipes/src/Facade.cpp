#include "Facade.h"

#include <algorithm>

const char* const ALUMINIUM = "Aluminium, natural anodised";

namespace
{
	double turnAngle(const Pt& a, const Pt& b, const Pt& c)
	{
		return std::atan2((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x), (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y));
	}

	class Facade
	{
	public:
		explicit Facade(OrganPipes& pipes) : t(pipes), a(pipes.a), random(21) {}
		void storey(int level);

	private:
		void unit(int level, const FacadeEdge& e, const Element& curtain);
		void post(const FacadeEdge& e, double z, double height, const Element& curtain);
		void fireWall(int level, const FacadeEdge& e);
		void band(int level, const FacadeEdge& e);
		void base(int level, const FacadeEdge& e);
		void fireStop(int level);
		Polygon mitred(const FacadeEdge& e, double d0, double d1, const Polygon* below = nullptr) const;

		OrganPipes& t;
		Author& a;
		Random random;
	};
}

std::vector<FacadeEdge> facadeEdges(const Polygon& p)
{
	std::vector<FacadeEdge> edges;
	const size_t n = p.size();
	for (size_t i = 0; i < n; ++i)
	{
		const Pt &before = p[(i + n - 1) % n], &u = p[i], &v = p[(i + 1) % n], &after = p[(i + 2) % n];
		const Vec3 d = normalized({ v.x - u.x, v.y - u.y, 0 });
		edges.push_back({ u, v, { { u.x, u.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, std::hypot(v.x - u.x, v.y - u.y), turnAngle(before, u, v), turnAngle(u, v, after), atNeighbour(u, v), atNeighbour(before, u), atNeighbour(v, after) });
	}
	return edges;
}

// Post behind the first corner of a unit, with the gasket in the joint
void Facade::post(const FacadeEdge& e, double z, double height, const Element& curtain)
{
	const double g = PANE * std::max(0.0, e.k0()) + JOINT - 1.5;
	auto side = [&](double depth) { return std::max(0.0, depth * e.k0()) + POST / 2; };
	Polygon profile = { { side(FRAME_0), FRAME_0 }, { side(FRAME_1), FRAME_1 } }, gasket = { e.bisector(8), { g, 8 }, { g, FRAME_0 }, e.bisector(FRAME_0), e.mirrored(g, FRAME_0), e.mirrored(g, 8) };
	if (e.k0() < 0) { profile.push_back(e.bisector(FRAME_1)); }
	profile.push_back(e.mirrored(side(FRAME_1), FRAME_1));
	profile.push_back(e.mirrored(side(FRAME_0), FRAME_0));
	profile.push_back(e.bisector(FRAME_0));
	if (e.fire0)
	{
		// beside a fire wall
		const double x = e.start(0, 0);
		profile = rect(x, FRAME_0, x + POST, FRAME_1);
		gasket = rect(x, 8, x + JOINT - 1.5, FRAME_0);
	}
	for (Polygon* p : { &profile, &gasket }) { for (Pt& q : *p) { q = { std::round(q.x * 10) / 10, std::round(q.y * 10) / 10 }; } }
	PartDef* part = a.part(Kind::MULLION, "Post", "aluminium profile with thermal break behind the joint of the glass", ALUMINIUM, "light frame", { a.extrude(a.polygon(withoutStraightCorners(profile)), Frame{}, height), a.extrude(a.polygon(withoutStraightCorners(gasket)), Frame{}, height, "black") });
	part->length = height;
	a.place(part, e.f.at(0, 0, z), curtain);
}

void Facade::unit(int level, const FacadeEdge& e, const Element& curtain)
{
	const bool ground = level == L1, parapet = level == ROOF;
	const double H = storeyHeight(level), bottom = ground ? 30 : JOINT, top = H - JOINT;
	const Frame f = e.f.at(0, 0, floorLevel(level));
	const bool door = t.isDoor(level, e.p, e.q);
	auto x0 = [&](double depth, double space) { return std::round((e.fire0 ? e.start(0, POST / 2 + space) : e.start(depth, space)) * 10) / 10; };
	auto x1 = [&](double depth, double space) { return std::round((e.fire1 ? e.end(0, POST / 2 + space) : e.end(depth, space)) * 10) / 10; };
	auto put = [&](PartDef* part, double thickness, double height, const Frame& at) { part->width = thickness; part->length = height; a.place(part, at, curtain); };
	if (e.fire1)
	{
		const double x = e.end(0, POST);
		PartDef* last = a.part(Kind::MULLION, "End post", "aluminium profile with thermal break beside the fire wall", ALUMINIUM, "light frame", { a.box(0, FRAME_0, 0, POST, FRAME_1, top - bottom), a.box(POST - JOINT + 1.5, 8, 0, POST, FRAME_0, top - bottom, "black") });
		put(last, POST, top - bottom, f.at(x, 0, bottom));
	}
	double z0 = bottom;
	if (door)
	{
		PartDef* leaf = entranceDoor(a);
		const double m0 = x0(150, POST / 2), m1 = x1(150, POST / 2), jamb = std::floor((m1 - m0 - leaf->width) / 2);
		a.place(leaf, f.at((m0 + m1) / 2, FRAME_0, 0), curtain);
		if (jamb > 1)
		{
			PartDef* strip = a.part(Kind::MULLION, "Door jamb", "aluminium profile between the post and the door", ALUMINIUM, "light frame", { a.box(0, 0, 0, jamb, 90, 2570) });
			for (double x : { m0, m1 - jamb }) { put(strip, jamb, 2570, f.at(x, FRAME_0 + 5, 0)); }
		}
		z0 = 2600 + JOINT;
	}
	const double g0 = e.fire0 ? e.start(0, JOINT) : x0(PANE, JOINT), g1 = e.fire1 ? e.end(0, JOINT) : x1(PANE, JOINT);
	PartDef* pane = a.part(Kind::GLASS_PANEL, parapet ? "Glass parapet" : "Triple glazing", parapet ? "2 x 12 mm laminated in front of a sheet" : ground ? "12 / 12 / 8 / 12 / 2 x 6 mm laminated, low iron, Ug 0.6, g 0.38" : "10 / 12 / 6 / 12 / 8 mm, low iron outside, Ug 0.6, g 0.30", "Insulating glass unit", ground ? "glass clear" : "glass facade", { a.box(0, 0, 0, g1 - g0, PANE, top - z0) });
	put(pane, PANE, top - z0, f.at(g0, 0, z0));
	t.glass_area += e.length * (door ? H : top - bottom) * 1e-6;
	t.facade_area += e.length * H * 1e-6;
	if (!parapet) { t.daylight[level] += (g1 - g0) * (H - SPANDREL - z0) * 1e-6; }

	const double w0 = x0(FRAME_1, POST / 2 + 0.5), w1 = x1(FRAME_1, POST / 2 + 0.5), w = w1 - w0;
	std::vector<double> transoms = { door ? 2608.0 + 25 : bottom + 32, H - JOINT - 32 };
	if (!parapet) { transoms.push_back(H - SPANDREL); }
	for (double z : transoms)
	{
		PartDef* part = a.part(Kind::TRANSOM, "Transom 50x150", "aluminium profile with thermal break", ALUMINIUM, "light frame", { a.extrude(a.hollow(FRAME_1 - FRAME_0, 50, 3, 0), Frame{ { 0, (FRAME_0 + FRAME_1) / 2, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, w) });
		put(part, 150, w, f.at(w0, 0, z));
	}
	// light sheet behind the glass in front of the floor
	const double s0 = parapet ? bottom + 60 : H - SPANDREL + 28, s1 = H - JOINT - 60;
	PartDef* box = a.part(Kind::SPANDREL, "Shadow box", "light aluminium sheet behind the glass, mineral wool 110 mm, steel back pan", "Aluminium", "shadow box", { a.box(0, 74, 0, w, 77, s1 - s0), a.box(0, 77, 0, w, 190, s1 - s0, "insulation"), a.box(0, 190, 0, w, 192, s1 - s0, "galvanised") });
	box->weight = w * (s1 - s0) * 1e-6 * 38;
	put(box, 118, s1 - s0, f.at(w0, 0, s0));
	if (ground || parapet || door) { return; }
	// some of the curtains are closed
	const double lowered = random.next();
	const int steps = random.below(6);
	const double b0 = x0(FRAME_1 + 100, POST / 2 + 5), b1 = x1(FRAME_1 + 100, POST / 2 + 5), drop = lowered < 0.08 ? 300 * (1 + steps) : 0;
	if (b1 - b0 < 400) { return; }
	std::vector<Body> blind = { a.box(0, 0, -80, b1 - b0, 80, 0, "light frame") };
	if (drop > 0) { blind.push_back(a.box(15, 38, -80 - drop, b1 - b0 - 15, 40, -80, "fabric sand")); blind.push_back(a.box(15, 32, -100 - drop, b1 - b0 - 15, 46, -80 - drop, "light frame")); }
	a.place(a.part(Kind::BLIND, "Roller blind", drop > 0 ? fmt("lowered by %.0f mm", drop) : "open", "Fabric", "fabric sand", blind), f.at(b0, FRAME_1 + 15, H - SPANDREL - 30), curtain);
}

// Fire wall against an existing block. The site is on the other side
void Facade::fireWall(int level, const FacadeEdge& e)
{
	const bool roof = PIPES[e.p.y < 0 ? E3 : F3].roof() == level + 1;
	const double z0 = -BUILD_UP + (level == L1 ? 0 : -PLATE / 2), z1 = roof ? storeyHeight(level) + 800 : storeyHeight(level) - BUILD_UP - PLATE / 2 - 10;
	auto space = [](double turn) { return 60 / std::sin(turn) + WALL_1 * std::abs(std::cos(turn) / std::sin(turn)); };
	const double x0 = space(e.turn0), x1 = e.length - space(e.turn1);
	PartDef* wall = a.part(Kind::WALL, "Fire wall 200", "reinforced concrete against the existing block, no openings", "C30/37", "concrete", { a.box(0, WALL_0, 0, x1 - x0, WALL_1, z1 - z0), a.box(0, -40, 0, x1 - x0, WALL_0, z1 - z0, "insulation") });
	wall->width = WALL_1 - WALL_0;
	wall->length = x1 - x0;
	wall->height = z1 - z0;
	wall->with({ "Pset_WallCommon", "FireRating", "REI 90-M" })->with({ "Pset_WallCommon", "IsExternal", true })->with({ "Reinforcement", "Ratio", "110 kg/m3" });
	a.place(wall, e.f.at(x0, 0, floorLevel(level) + z0), t.storey[level]);
}

// Strip along the wall with mitres. It ends in front of the frames of the storey below, where a wall begins at the edge of the slab
Polygon Facade::mitred(const FacadeEdge& e, double d0, double d1, const Polygon* below) const
{
	Polygon p = e.strip(d0, d1, 0.5);
	if (e.fire0) { p[0].x = p[3].x = e.start(0, 0); }
	if (e.fire1) { p[1].x = p[2].x = e.end(0, 0); }
	if (below)
	{
		// the longest part that is behind the frames of the storey below. In its concave corners they reach further
		auto free = [&](double x)
		{
			for (double depth : { d0, d1 })
			{
				const Vec3 v = e.f.point({ x, depth, 0 });
				if (behind(*below, v.x, v.y) < FRAME_1 + 8) { return false; }
				for (const Pt& c : *below) { if (std::hypot(c.x - v.x, c.y - v.y) < 300) { return false; } }
			}
			return true;
		};
		double from = 0, length = 0, begin = 0;
		for (double x = 0; x <= e.length + 10; x += 10)
		{
			if (x <= e.length && free(x)) { continue; }
			if (x - 10 - begin > length) { from = begin; length = x - 10 - begin; }
			begin = x + 10;
		}
		if (from > 0) { p[0].x = p[3].x = std::max({ from, p[0].x, p[3].x }); }
		if (from + length < e.length - 10) { p[1].x = p[2].x = std::min({ from + length, p[1].x, p[2].x }); }
	}
	for (Pt& q : p) { q = { std::round(q.x * 10) / 10, std::round(q.y * 10) / 10 }; }
	return p;
}

// Mineral wool between the edge of a slab and the facade
void Facade::fireStop(int level)
{
	for (const FacadeEdge& e : facadeEdges(t.slab[level]))
	{
		const double x = 260 / std::sin(std::min(e.turn0, e.turn1)) + WALL_1;
		PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", e.fire_wall ? "mineral wool between slab and fire wall, EI 120" : "mineral wool between slab and facade, EI 120", "Mineral wool", "insulation", { a.extrude(a.polygon(e.fire_wall ? rect(x, WALL_1 + 1, e.length - x, SLAB_EDGE - 1) : mitred(e, FRAME_1 + 4, SLAB_EDGE)), Frame{}, PLATE) });
		stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
		stop->width = PLATE;
		stop->length = e.length;
		a.place(stop, e.f.at(0, 0, slabTop(level) - PLATE), t.storey[level]);
	}
}

// Foam glass where the wall stands on the slab
void Facade::base(int level, const FacadeEdge& e)
{
	const Vec3 outside = e.f.point({ e.length / 2, -60, 0 });
	if (level > L1 && !contains(t.slab[level], outside.x, outside.y)) { return; }
	const Polygon* below = level > L1 ? &t.slab[level] : nullptr;
	const double z = level == L1 ? 28 : JOINT - 2;
	PartDef* block = a.part(Kind::INSULATION, "Facade base", "blocks of high-strength foam glass with waterproofing, carry the glass wall", "Foam glass", "light frame", { a.extrude(a.polygon(mitred(e, 5, 48, below)), Frame{}, BUILD_UP - 2), a.extrude(a.polygon(mitred(e, 50, FRAME_1 - 2, below)), Frame{}, BUILD_UP - 2, "insulation") });
	block->width = FRAME_1 - 7;
	block->length = e.length;
	a.place(block, e.f.at(0, 0, slabTop(level)), t.storey[level]);
	if (t.isDoor(level, e.p, e.q)) { return; }
	PartDef* upper = a.part(Kind::CLADDING, "Base panel", "closes the joint below the glass, insulated", "Aluminium", "light frame", { a.extrude(a.polygon(mitred(e, 5, 40, below)), Frame{}, z + 1), a.extrude(a.polygon(mitred(e, 50, FRAME_1 - 2, below)), Frame{}, z + 1, "insulation") });
	upper->width = FRAME_1 - 7;
	upper->length = e.length;
	a.place(upper, e.f.at(0, 0, floorLevel(level) - 1), t.storey[level]);
}

// White line in front of the glass at each floor
void Facade::band(int level, const FacadeEdge& e)
{
	PartDef* part = a.part(Kind::CLADDING, "Band", "aluminium profile in front of the glass, on brackets in the joint, powder coated white", ALUMINIUM, "band", { a.extrude(a.polygon(mitred(e, -BAND, -1)), Frame{}, 230) });
	part->width = BAND - 1;
	part->length = e.length;
	a.place(part, e.f.at(0, 0, floorLevel(level) + storeyHeight(level) - 235), t.storey[level]);
}

void Facade::storey(int level)
{
	const double H = storeyHeight(level), bottom = level == L1 ? 30 : JOINT;
	const Element curtain = a.group(Kind::CURTAIN_WALL, level == ROOF ? "Glass parapet" : "Glass facade " + t.levelName(level), fmt("structural glazing, triple, panes %.2f m high", (H - JOINT - bottom) / 1000), frameAt(0, 0, floorLevel(level)), t.storey[level], CURTAIN_WALL_PROPERTIES);
	for (const FacadeEdge& e : facadeEdges(t.glass[level]))
	{
		if (e.fire_wall) { fireWall(level, e); continue; }
		unit(level, e, curtain);
		post(e, floorLevel(level) + bottom, H - JOINT - bottom, curtain);
		base(level, e);
		band(level, e);
	}
	if (level > L1) { fireStop(level); }
}

void buildFacade(OrganPipes& t)
{
	Facade facade(t);
	for (int level = L1; level <= ROOF; ++level) { facade.storey(level); }
}
