#include <algorithm>

#include "Facade.h"
#include "Riverside.h"

// The surroundings: the plaza in front of the sharp edges, which goes on between the shards up to the hall, the paths at both rivers, the yard behind the building,
// and the joints to the existing blocks

namespace
{
	const double PLAZA_END = 59.4, RING_END = 66.8, IHK_SOUTH = 34.9;		// in m, see Riverside
	static_assert(WATER == GROUND_WATER);

	const Rect LAWN = { 43650, 4950, 58950, 19350 };			// in the yard
	const std::vector<Bed> BEDS = {
		{ { -28800, 8100, -18000, 12600 }, Edge::CONCRETE, true }, { { -28800, 23400, -18000, 27900 }, Edge::CONCRETE, true }, { { -32850, 31050, -24300, 35100 }, Edge::CONCRETE, true },
		{ { 45450, 43650, 56250, 48150 }, Edge::CORTEN, true }, { LAWN, Edge::KERB, false } };

	class Site : Riverside
	{
	public:
		explicit Site(GlassShards& shards) : Riverside(shards, L1, { -13.2, -5.1 }, fromMap, PLAZA_END, RING_END, IHK_SOUTH), t(shards), f(shards.a) {}
		void build();

	private:
		void base();
		void joints();
		void forecourts();
		void trees();
		void equipment();
		void plaza();

		GlassShards& t;
		Furniture f;
		std::vector<Polygon> forecourt;		// the wedges between the shards, from edge to edge
		Obstacles light_stone;				// without the light paving
	};
}

// ---- where the building meets the ground --------------------------------------------------------------------------
void Site::base()
{
	const int storey = t.storey[L1];
	const Polygon& glass = t.glass[L1];
	// above the basement between the shards
	Obstacles covered;
	for (const Polygon& p : convexPieces(withoutStraightCorners(glass))) { covered.add(p); stone.add(p); ground.add(p); }
	std::vector<Region> open;
	for (const Polygon& p : convexPieces(BASEMENT)) { for (const Polygon& q : covered.rest(p)) { open.push_back({ q, {} }); } }
	std::vector<Body> bodies;
	for (const Region& r : open) { bodies.push_back(a.extrude(a.polygon(r.outline), frameAt(0, 0, slabTop(L1)), UNDER_BEDDING - slabTop(L1))); }
	PartDef* vacuum = a.part(Kind::INSULATION, "Vacuum insulation 30", "with waterproofing above it, below the paving between the shards", "Vacuum insulation panel", "membrane", bodies);
	vacuum->width = UNDER_BEDDING - slabTop(L1);
	a.place(vacuum, Frame{}, storey);
	const Polygon insulated = offsetPolygon(BASEMENT, { -INSULATION });
	for (const Polygon& p : convexPieces(offsetPolygon(BASEMENT, { -INSULATION - 1 }))) { ground.add(p); }
	Obstacles higher;		// insulation of the basement walls that goes up to the paving
	for (size_t i = 0; i < BASEMENT.size(); ++i)
	{
		const size_t j = (i + 1) % BASEMENT.size();
		const Vec3 outside = edgeFrame(BASEMENT, i).point({ edgeLength(BASEMENT, i) / 2, -300, 0 });
		if (!contains(glass, outside.x, outside.y)) { higher.add({ insulated[i], insulated[j], BASEMENT[j], BASEMENT[i] }); }
	}

	for (const FacadeEdge& e : facadeEdges(glass))
	{
		if (e.fire_wall)
		{
			stone.add(inPlan(e.f, { 0, -245, e.length, 0 }));
			ground.add(inPlan(e.f, { 0, -245, e.length, 0 }));
			continue;
		}
		const bool sharp0 = e.corner0 == FacadeEdge::SHARP, sharp1 = e.corner1 == FacadeEdge::SHARP;
		// part of a profile along the wall, mitred at the corners
		auto strip = [&](double y0, double y1)
		{
			const bool wall0 = e.corner0 == FacadeEdge::FIRE_WALL, wall1 = e.corner1 == FacadeEdge::FIRE_WALL;
			const double k0 = std::tan(e.turn0 / 2), k1 = std::tan(e.turn1 / 2), g0 = y0 < FRAME_1 ? e.glass0 : e.frame0, g1 = y0 < FRAME_1 ? e.glass1 : e.frame1;
			Polygon p = { { wall0 ? g0 : y0 * k0, y0 }, { wall1 ? g1 : e.length - y0 * k1, y0 }, { wall1 ? g1 : e.length - y1 * k1, y1 }, { wall0 ? g0 : y1 * k0, y1 } };
			// in front of a sharp edge it ends square
			p = clip(p, { -300, 0 }, { -300, -1000 }, true);
			return clip(p, { e.length + 300, 0 }, { e.length + 300, 1000 }, true);
		};
		auto body = [&](const Polygon& p, double z0, double z1) { return a.extrude(a.polygon(p), frameAt(0, 0, z0), z1 - z0); };
		// behind a sharp edge there is a steel plate on the floor. margin: as long as it
		auto profile = [&](double y0, double y1, double z0, double z1, double margin0, double margin1)
		{
			Polygon p = strip(y0, y1);
			if (sharp0) { p = clip(p, { margin0, 0 }, { margin0, -1000 }, true); }
			if (sharp1) { p = clip(p, { e.length - margin1, 0 }, { e.length - margin1, 1000 }, true); }
			return body(p, z0, z1);
		};
		// around the insulation of the basement
		auto lowest = [&](double y0, double y1, std::vector<Body> bodies)
		{
			Polygon p;
			for (const Pt& q : strip(y0, y1)) { const Vec3 v = e.f.point({ q.x, q.y, 0 }); p.push_back({ v.x, v.y }); }
			for (Polygon q : higher.rest(p))
			{
				for (Pt& c : q) { const Vec3 v = e.f.inverse().point({ c.x, c.y, 0 }); c = { v.x, v.y }; }
				bodies.push_back(body(q, slabTop(L1), UNDER_BEDDING + 1));
			}
			return bodies;
		};
		const double plate0 = e.frame0 - 4, plate1 = e.length - e.frame1 - 4, back0 = (SLAB_EDGE + 100) * std::tan(e.turn0 / 2) + 5, back1 = (SLAB_EDGE + 100) * std::tan(e.turn1 / 2) + 5;
		auto channel = [&](double y0, double y1, double z0, double z1) { return profile(y0, y1, z0, z1, back0, back1); };
		auto put = [&](PartDef* part, double width) { part->width = width; part->length = e.length; return a.place(part, e.f, storey); };
		put(a.part(Kind::INSULATION, "Facade base", "blocks of high-strength foam glass, carry the glass wall", "Foam glass", "insulation", lowest(50, FRAME_1 - 2, { body(strip(50, FRAME_1 - 2), UNDER_BEDDING + 1, -17), profile(50, FRAME_1 - 2, -17, -2, plate0, plate1) })), FRAME_1 - 52);
		put(a.part(Kind::CLADDING, "Base panel", "aluminium sheet 3 mm on the foam glass, waterproofing behind it", "Aluminium, natural anodised", "dark frame", lowest(5, 48, { body(strip(5, 48), UNDER_BEDDING + 1, -2) })), 43);
		put(a.part(Kind::FLOORING, "Edge channel 110", "with a grille, for the cables of the facade", "Aluminium", "aluminium", { channel(FRAME_1 + 2, FRAME_1 + 6, slabTop(L1), -22), channel(302, 306, slabTop(L1), -22), channel(FRAME_1 + 6, 302, slabTop(L1), slabTop(L1) + 4), channel(FRAME_1 + 2, 306, -20, 0) }), 306 - FRAME_1 - 2);
		// drain in front of the glass, so that the floor inside and outside can have the same level
		a.assign(t.system(Flow::RAINWATER, L1), put(a.part(Kind::DRAIN, "Facade drain 150", "stainless steel channel with grating, DN 100 outlets every 9 m", "1.4301", "stainless", { body(strip(-155, -5), UNDER_BEDDING, SURFACE) }), 150));
		Polygon beside;
		for (const Pt& p : strip(-160, 0)) { const Vec3 v = e.f.point({ p.x, p.y, 0 }); beside.push_back({ v.x, v.y }); }
		stone.add(beside);

		// closes the joint below the glass, not at the doors
		auto door = [&](int k) { const Vec3 m = e.f.point({ (e.joints[k] + e.joints[k + 1]) / 2, 0, 0 }); return std::any_of(FACADE_DOORS.begin(), FACADE_DOORS.end(), [&](const FacadeDoor& d) { return d.level == L1 && std::hypot(d.at.x - m.x, d.at.y - m.y) < 700; }); };
		for (int k = 0; k < e.units(); ++k)
		{
			if (door(k))
			{
				const double s = (e.joints[k] + e.joints[k + 1]) / 2;
				PartDef* mat = a.part(Kind::FLOORING, "Entrance mat", "aluminium profiles with rubber, level with the paving", "Rubber", "black", { bx(-700, -1165, UNDER_STONE, 700, -165, SURFACE) });
				mat->width = SURFACE - UNDER_STONE;
				mat->length = 1400;
				a.place(mat, e.f.at(s, 0, 0), storey);
				stone.add(inPlan(e.f, { s - 705, -1170, s + 705, -155 }));
				continue;
			}
			int last = k;
			while (last + 1 < e.units() && !door(last + 1)) { ++last; }
			const bool begin = k == 0 && e.turn0 > 0 && e.corner0 != FacadeEdge::FIRE_WALL, end = last + 1 == e.units() && e.turn1 > 0 && e.corner1 != FacadeEdge::FIRE_WALL;
			const double x0 = k == 0 ? (begin ? 1 : e.glass0) : e.joints[k], x1 = last + 1 == e.units() ? (end ? e.length - 1 : e.glass1) : e.joints[last + 1], k0 = begin ? std::tan(e.turn0 / 2) : 0, k1 = end ? std::tan(e.turn1 / 2) : 0;
			const double l = x1 - x0, post0 = begin && sharp0 ? k0 * EDGE_TUBE_DEPTH + 60 : -1e6, post1 = end && sharp1 ? k1 * EDGE_TUBE_DEPTH + 60 : -1e6;		// up to the post behind a sharp edge
			auto part_of = [&](double y0, double y1, double m0, double m1, const char* style) { return a.extrude(a.polygon({ { std::max(k0 * y0, m0), y0 }, { l - std::max(k1 * y0, m1), y0 }, { l - std::max(k1 * y1, m1), y1 }, { std::max(k0 * y1, m0), y1 } }), Frame{}, 31, style); };
			PartDef* part = a.part(Kind::CLADDING, "Base panel, upper part", "closes the joint below the glass, insulated", "Aluminium, natural anodised", "dark frame", { part_of(5, 40, -1e6, -1e6, ""), part_of(48, FRAME_1 - 2, post0, post1, "insulation") });
			part->length = l;
			part->width = FRAME_1 - 7;
			a.place(part, e.f.at(x0, 0, -1), storey);
			k = last;
		}
	}
	const StairGround stair = outsideStairGround();
	for (const Rect& r : stair.foundations) { ground.add(inPlan(stair.base, r)); }
	for (const Rect& r : stair.stands) { stone.add(inPlan(stair.base, { r.x0 - 5, r.y0 - 5, r.x1 + 5, r.y1 + 5 })); }
}

// The movement joints between the wings and the existing blocks: covers in the plane of the glass, and a flashing on the roof of the block
void Site::joints()
{
	struct Joint { Pt street, yard, block_street, block_yard; double height, wall; };		// corners of the fire wall of the wing, and of the block. Heights of the block and of the wall
	for (const Joint& j : { Joint{ WING_N[1], WING_N[2], { 46098.8, -13257.5 }, { 49087.9, -3513.5 }, 17000, floorLevel(WING_N_ROOF) + 800 }, Joint{ WING_S[2], WING_S[1], { 44736, 37707 }, { 44331, 22946 }, 22000, floorLevel(WING_S_ROOF) + 800 } })
	{
		const Vec3 d = normalized({ j.yard.x - j.street.x, j.yard.y - j.street.y, 0 });
		const double l = std::hypot(j.yard.x - j.street.x, j.yard.y - j.street.y), out = j.street.y < 0 ? 1 : -1;
		const Frame f = { { j.street.x, j.street.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };		// y: positive on the left
		const Vec3 b0 = f.inverse().point({ j.block_street.x, j.block_street.y, 0 }), b1 = f.inverse().point({ j.block_yard.x, j.block_yard.y, 0 });
		auto gap = [&](double x) { return std::abs(b0.y + (b1.y - b0.y) * (x - b0.x) / (b1.x - b0.x)); };
		auto placed = [&](Polygon p, double z, double height, const char* name, const char* text)
		{
			for (Pt& q : p) { q.y *= -out; }
			if (signedArea(p) < 0) { std::reverse(p.begin(), p.end()); }
			PartDef* part = a.part(Kind::CLADDING, name, text, "Aluminium, natural anodised", "dark frame", { a.extrude(a.polygon(p), Frame{}, height) });
			part->length = std::max(height, l);
			part->width = gap(l / 2);
			a.place(part, f.at(0, 0, z), t.storey[L1]);
		};
		for (const auto& [x0, x1] : { std::make_pair(10.0, 60.0), std::make_pair(l - 60, l - 10) })
		{
			placed({ { x0, 43 }, { x1, 43 }, { x1, gap(x1) - 2 }, { x0, gap(x0) - 2 } }, SURFACE, j.height - SURFACE - 1, "Cover of the movement joint", "folded sheet with an elastic profile, takes up 25 mm in all directions");
		}
		placed({ { 10, 43 }, { l - 10, 43 }, { l - 10, gap(l - 10) + 200 }, { 10, gap(10) + 200 } }, j.height + 1, 4, "Flashing of the movement joint", "sheet on the roof of the existing block, loose on one side");
		placed({ { 10, 41 }, { l - 10, 41 }, { l - 10, 44 }, { 10, 44 } }, j.height + 6, j.wall - j.height - 6, "Cladding of the fire wall", "sheet 3 mm on the insulation, above the existing block");
		placed({ { 10, -228 }, { l - 10, -228 }, { l - 10, 60 }, { 10, 60 } }, j.wall + 1, 3, "Coping of the fire wall", "sheet 3 mm on the wall and its insulation");
	}
}

// ---- between the shards -------------------------------------------------------------------------------------------
void Site::forecourts()
{
	const Pt n = NORTH_SHARD.outline[0], m = MIDDLE.outline[0], s = SOUTH_SHARD.outline[0];
	forecourt = { { n, { FRONT_0, n.y }, { FRONT_0, lowerEdge(FRONT_0) }, m }, { m, { FRONT_0, upperEdge(FRONT_0) }, { FRONT_0, s.y }, s } };
	// a line of light in the ground from edge to edge
	const double l = 2650;
	PartDef* strip = a.part(Kind::SITE_LIGHT, "Ground light 2650", "LED profile, walkable, 12 W/m, 2700 K, IP 67", "Aluminium", "stainless", { bx(0, -22, -50, l, 22, -4, "stainless"), bx(8, -17, -4, l - 8, 17, 0, "led") });
	for (const auto& [p, q] : { std::make_pair(n, m), std::make_pair(m, s) })
	{
		const Vec3 d = normalized({ q.x - p.x, q.y - p.y, 0 });
		const Frame at = { { p.x, p.y, SURFACE }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		const double length = std::hypot(q.x - p.x, q.y - p.y);
		const int count = static_cast<int>((length - 1500) / (l + 50));
		const double from = (length - count * (l + 50)) / 2;
		for (int i = 0; i < count; ++i) { light(strip, at.at(from + 25 + i * (l + 50), 0, 0)); }
		stone.add(inPlan(at, { from, -25, length - from, 25 }));
	}
	int variant = 2;
	for (const Pt& p : { Pt{ -1200, 9500 }, Pt{ 6300, 8700 }, Pt{ 1500, 26700 }, Pt{ 7300, 27300 } })
	{
		placePlanter(t, flora, frameAt(p.x, p.y, SURFACE), variant, true, site);
		light(flora.seat(2400), frameAt(p.x, p.y + (p.y < 18000 ? 1 : -1) * 1150, SURFACE));
		++variant;
	}
}

// ---- plaza --------------------------------------------------------------------------------------------------------
void Site::plaza()
{
	const std::vector<Polygon> inside = plazaPieces();
	for (const Bed& b : BEDS)
	{
		bed(b);
		stone.add(rect(b.r.x0, b.r.y0, b.r.x1, b.r.y1));
		ground.add(rect(b.r.x0, b.r.y0, b.r.x1, b.r.y1));
	}
	outlinesOfNeighbours();
	underPaving();
	light_stone = stone;
	for (const Polygon& p : forecourt) { light_stone.add(p); }
	const double x0 = -45900, y0 = -35100;		// on the grid of the beds
	for (double x = x0; x < 1000 * RING_END; x += FIELD)
	{
		for (double y = y0; y < 100000; y += FIELD)
		{
			const int variant = random.below(6);
			pavingField(x, y, false, variant, light_stone, inside);
			if (x > -18000 && x < FRONT_0 && y > 0 && y < 32000) { pavingField(x, y, true, variant, stone, forecourt); }
		}
	}
}

void Site::trees()
{
	PartDef* spot = uplight();
	int number = 0;
	auto plant = [&](double x, double y, double level, bool large, bool lit = true)
	{
		a.place(flora.tree((large ? 10 : 0) + number % (large ? 3 : 4)), frameAt(x, y, level).turned(47 * number), site);
		if (lit) { light(spot, frameAt(x + 620, y - 480, level)); }
		++number;
	};
	for (double x : { -26500.0, -20600.0 }) { plant(x, 10350, 380, true); }
	plant(-25900, 25650, 380, true);
	plant(-20300, 25650, 380, false);
	plant(-28500, 33075, 380, true);
	for (double x : { 48300.0, 53600.0 }) { plant(x, 45900, 440, false); }
	for (const Pt& p : { Pt{ 47700, 8700 }, Pt{ 55200, 9900 }, Pt{ 50400, 15300 } }) { plant(p.x, p.y, 45, true); }
	for (const Pt& p : { Pt{ 65500, 8000 }, Pt{ 75000, 1500 }, Pt{ 84000, 8000 } }) { plant(p.x, p.y, 45, true, false); }
}

void Site::equipment()
{
	treesAtTheRing();
	PartDef* seat = bench();
	for (const Vec3& p : { Vec3{ -25200, 13450, 0 }, Vec3{ -21600, 13450, 0 }, Vec3{ -25200, 22550, 180 }, Vec3{ -21600, 22550, 180 }, Vec3{ 48600, 49000, 0 }, Vec3{ 53100, 49000, 0 }, Vec3{ LAWN.x0 - 650, 9000, 90 }, Vec3{ LAWN.x0 - 650, 15300, 90 } }) { light(seat, frameAt(p.x, p.y, SURFACE).turned(p.z)); }
	PartDef* post = lampPost();
	for (const Pt& p : { Pt{ -16200, 10800 }, Pt{ -16200, 25650 }, Pt{ -31500, 14400 }, Pt{ -31500, 21600 }, Pt{ -21600, 31500 }, Pt{ 12000, -7100 }, Pt{ 28000, -12100 }, Pt{ 43000, -16700 }, Pt{ 42600, 20250 }, Pt{ 42600, 3900 }, Pt{ 41200, 41500 }, Pt{ 43800, 49500 } }) { light(post, frameAt(p.x, p.y, SURFACE)); }
	for (double x : { 9000.0, 21000.0, 33000.0 }) { light(post, edgeFrame(river, 5).at(x, -QUAY - 900, SURFACE)); }
	for (double x = -39000 + 4300; x < 27000; x += 17200) { light(post, bank_frame.at(x, 14600, SURFACE)); }
	PartDef* pole = bollard();
	for (int i = 0; i < 4; ++i) { a.place(pole, frameAt(-40600, 20700 + 1800.0 * i, SURFACE), site); }
	PartDef* bin = litterBin();
	for (const Pt& p : { Pt{ -17300, 13450 }, Pt{ -17300, 22550 }, Pt{ 42800, 12000 }, Pt{ 44700, 49000 } }) { a.place(bin, frameAt(p.x, p.y, SURFACE), site); }
	// bicycle stands at the wall of the existing block
	const Frame wall = Frame{ { 49088, -3513, 0 }, normalized({ 22912, -7187, 0 }), normalized({ 7187, 22912, 0 }), { 0, 0, 1 } };
	for (int i = 0; i < 8; ++i) { a.place(f.bicycleStand(), wall.at(1500 + 1100.0 * i, 1300, SURFACE), site); }
}

void Site::build()
{
	base();
	joints();
	rivers();
	forecourts();
	trees();
	equipment();
	plaza();
	streets({ { 60.3, -2 }, { 92.8, -13.1 }, { 92.8, 14.9 }, { 74.8, 16.9 }, { 60.3, 18.5 } });
	neighbours();
}

void buildSite(GlassShards& t)
{
	Site(t).build();
}
