#include <algorithm>

#include "Facade.h"
#include "Riverside.h"

// The surroundings: the plaza, which goes on into the court between the two arms, the paths at both rivers, the yard behind the building,
// and the joints to the existing blocks

namespace
{
	const double PLAZA_END = 59.4, RING_END = 66.8, IHK_SOUTH = 34.9;		// in m, see Riverside
	static_assert(WATER == GROUND_WATER);

	const Rect LAWN = { 45450, 4950, 58950, 19350 };			// in the yard
	const std::vector<Bed> BEDS = {
		{ { -28800, 8100, -18000, 12600 }, Edge::CONCRETE, true }, { { -28800, 23400, -18000, 27900 }, Edge::CONCRETE, true }, { { -32850, 31050, -24300, 35100 }, Edge::CONCRETE, true },
		{ { 47250, 43650, 58050, 48150 }, Edge::CORTEN, true }, { LAWN, Edge::KERB, false } };
	const Rect COURT = { 5400, 4000, 27000, 30000 };			// dark paving. The arms stand on its long sides

	class Site : Riverside
	{
	public:
		explicit Site(OrganPipes& pipes) : Riverside(pipes, L1, { -13.2, -5.1 }, fromMap, PLAZA_END, RING_END, IHK_SOUTH), t(pipes), f(pipes.a) {}
		void build();

	private:
		void base();
		void joints();
		void court();
		void trees();
		void equipment();
		void plaza();

		OrganPipes& t;
		Furniture f;
	};
}

// Where the building meets the ground: a drain in front of the glass, so that the floor inside and outside can have the same level
void Site::base()
{
	const int storey = t.storey[L1];
	const Polygon& glass = t.glass[L1];
	for (const Polygon& p : convexPieces(withoutStraightCorners(glass))) { stone.add(p); ground.add(p); }
	for (const FacadeEdge& e : facadeEdges(glass))
	{
		if (e.fire_wall)
		{
			stone.add(inPlan(e.f, { 0, -100, e.length, 0 }));
			ground.add(inPlan(e.f, { 0, -100, e.length, 0 }));
			continue;
		}
		// it ends beside the existing blocks
		auto strip = [&](double y0, double y1)
		{
			Polygon p = e.strip(y0, y1);
			if (e.fire0) { p[0].x = p[3].x = 60; }
			if (e.fire1) { p[1].x = p[2].x = e.length - 60; }
			return p;
		};
		PartDef* drain = a.part(Kind::DRAIN, "Facade drain 150", "stainless steel channel with grating, DN 100 outlets every 9 m", "1.4301", "stainless", { a.extrude(a.polygon(strip(-155, -5)), frameAt(0, 0, UNDER_BEDDING), SURFACE - UNDER_BEDDING) });
		drain->width = 150;
		drain->length = e.length;
		a.assign(t.system(Flow::RAINWATER, L1), a.place(drain, e.f, storey));
		Polygon beside;
		for (const Pt& p : strip(-160, 0)) { const Vec3 v = e.f.point({ p.x, p.y, 0 }); beside.push_back({ v.x, v.y }); }
		stone.add(beside);
		if (!t.isDoor(L1, e.p, e.q)) { continue; }
		const double s = e.length / 2;
		PartDef* mat = a.part(Kind::FLOORING, "Entrance mat", "aluminium profiles with rubber, level with the paving", "Rubber", "black", { bx(-650, -1165, UNDER_STONE, 650, -165, SURFACE) });
		mat->width = SURFACE - UNDER_STONE;
		mat->length = 1300;
		a.place(mat, e.f.at(s, 0, 0), storey);
		stone.add(inPlan(e.f, { s - 655, -1170, s + 655, -155 }));
	}
}

// The movement joints to the existing blocks: covers in the plane of the glass, and a flashing on the roof of the block
void Site::joints()
{
	for (const FacadeEdge& e : facadeEdges(t.glass[L1]))
	{
		if (!e.fire_wall) { continue; }
		const Neighbour& n = NEIGHBOURS_AT[e.p.y < 0 ? 0 : 1];
		const double l = e.length, wall = floorLevel(PIPES[n.pipe].roof()) + 800, gap = NEIGHBOUR_JOINT;
		auto placed = [&](const Rect& r, double z, double height, const char* name, const char* text)
		{
			PartDef* part = a.part(Kind::CLADDING, name, text, "Aluminium, dark anodised", "dark frame", { bx(r.x0, r.y0, 0, r.x1, r.y1, height) });
			part->length = std::max(height, l);
			part->width = gap;
			a.place(part, e.f.at(0, 0, z), t.storey[L1]);
		};
		// the joint is outside: y is negative there
		const double x0 = 60 / std::sin(e.turn0) + WALL_1 * std::abs(1 / std::tan(e.turn0)) + 10, x1 = l - 60 / std::sin(e.turn1) - WALL_1 * std::abs(1 / std::tan(e.turn1)) - 10;
		for (double x : { x0, x1 - 50 }) { placed({ x, 2 - gap, x + 50, -43 }, SURFACE, n.height - SURFACE - 1, "Cover of the movement joint", "folded sheet with an elastic profile, takes up 25 mm in all directions"); }
		placed({ x0, -gap - 200, x1, -43 }, n.height + 1, 4, "Flashing of the movement joint", "sheet on the roof of the existing block, loose on one side");
		placed({ x0, -44, x1, -41 }, n.height + 6, wall - n.height - 6, "Cladding of the fire wall", "sheet 3 mm on the insulation, above the existing block");
		placed({ x0, -60, x1, WALL_1 + 8 }, wall + 1, 3, "Coping of the fire wall", "sheet 3 mm on the wall and its insulation");
	}
}

// Round bed with a maple, a seat around it, and a line of light where the court opens to the plaza
void Site::court()
{
	const Frame at = frameAt(COURT_BED.x, COURT_BED.y, SURFACE);
	const double r = COURT_BED_RADIUS;
	const int n = 96;
	PartDef* seat = a.part(Kind::BENCH, fmt("Round seat %.1f m", r / 500), "precast concrete in segments, 450 mm high, shadow gap and LED line at the base", "C30/37", "concrete outside",
		{ a.extrude(a.polygon(regularPolygon(r - 60, n), { regularPolygon(r - 460, n) }), frameAt(0, 0, SURFACE < 0 ? -60 : 0), 120, "black"), a.extrude(a.polygon(regularPolygon(r, n), { regularPolygon(r - 460, n) }), frameAt(0, 0, 60), 390), a.extrude(a.polygon(regularPolygon(r - 30, n), { regularPolygon(r - 58, n) }), frameAt(0, 0, 40), 18, "led") });
	light(seat, at);
	PartDef* earth = a.part(Kind::SOIL, "Soil of the court", "open to the ground below", "Substrate", "soil", { a.extrude(a.polygon(regularPolygon(r - 463, n)), frameAt(0, 0, -500), 880) });
	a.place(earth, at, site);
	a.place(flora.maple(1), at.at(200, -150, 380), site);
	for (int k = 0; k < 11; ++k) { a.place(flora.azalea(k), at.turned(360.0 / 11 * k).at(r - 1100, 0, 380), site); }
	for (double angle : { 60.0, 180.0, 300.0 }) { light(uplight(), at.turned(angle).at(1500, 0, 380)); }
	Polygon outer = regularPolygon(r + 4, n);
	for (Pt& p : outer) { p.x += COURT_BED.x; p.y += COURT_BED.y; }
	stone.add(outer);
	ground.add(outer);

	const double l = 2650, y0 = PIPES[N3].y + PIPES[N3].r, y1 = PIPES[S3].y - PIPES[S3].r;
	PartDef* strip = a.part(Kind::SITE_LIGHT, "Ground light 2650", "LED profile, walkable, 12 W/m, 2700 K, IP 67", "Aluminium", "stainless", { bx(0, -22, -50, l, 22, -4, "stainless"), bx(8, -17, -4, l - 8, 17, 0, "led") });
	const int count = static_cast<int>((y1 - y0 - 1000) / (l + 50));
	const double from = (y0 + y1 - count * (l + 50)) / 2;
	const Frame line = frameAt(COURT.x0, 0, SURFACE).turned(90);
	for (int i = 0; i < count; ++i) { light(strip, line.at(from + 25 + i * (l + 50), 0, 0)); }
	stone.add(rect(COURT.x0 - 25, from, COURT.x0 + 25, from + count * (l + 50)));
}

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
	const std::vector<Polygon> dark = { rect(COURT.x0, COURT.y0, COURT.x1, COURT.y1) };
	Obstacles light_stone = stone;
	light_stone.add(dark.front());
	for (double x = -45900; x < 1000 * RING_END; x += FIELD)		// on the grid of the beds
	{
		for (double y = -35100; y < 100000; y += FIELD)
		{
			const int variant = random.below(6);
			pavingField(x, y, false, variant, light_stone, inside);
			if (x + FIELD > COURT.x0 && x < COURT.x1 && y + FIELD > COURT.y0 && y < COURT.y1) { pavingField(x, y, true, variant, stone, dark); }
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
	for (double x : { 50100.0, 55400.0 }) { plant(x, 45900, 440, false); }
	for (const Pt& p : { Pt{ 49700, 8700 }, Pt{ 55800, 9900 }, Pt{ 51900, 15300 } }) { plant(p.x, p.y, 45, true); }
	for (const Pt& p : { Pt{ 65500, 8000 }, Pt{ 75000, 1500 }, Pt{ 84000, 8000 } }) { plant(p.x, p.y, 45, true, false); }
}

void Site::equipment()
{
	treesAtTheRing();
	PartDef* seat = bench();
	for (const Vec3& p : { Vec3{ -25200, 13450, 0 }, Vec3{ -21600, 13450, 0 }, Vec3{ -25200, 22550, 180 }, Vec3{ -21600, 22550, 180 }, Vec3{ 50400, 49000, 0 }, Vec3{ 54900, 49000, 0 }, Vec3{ LAWN.x0 - 650, 7500, 90 }, Vec3{ LAWN.x0 - 650, 16200, 90 } }) { light(seat, frameAt(p.x, p.y, SURFACE).turned(p.z)); }
	PartDef* post = lampPost();
	for (const Pt& p : { Pt{ -16200, 10800 }, Pt{ -16200, 25650 }, Pt{ -31500, 14400 }, Pt{ -31500, 21600 }, Pt{ -21600, 31500 }, Pt{ 12000, -7100 }, Pt{ 28000, -12100 }, Pt{ 43000, -16700 }, Pt{ 44400, 21150 }, Pt{ 44400, 3900 }, Pt{ 41200, 42500 }, Pt{ 45600, 49500 } }) { light(post, frameAt(p.x, p.y, SURFACE)); }
	for (double x : { 9000.0, 21000.0, 33000.0 }) { light(post, edgeFrame(river, 5).at(x, -QUAY - 900, SURFACE)); }
	for (double x = -39000 + 4300; x < 27000; x += 17200) { light(post, bank_frame.at(x, 14600, SURFACE)); }
	PartDef* pole = bollard();
	for (int i = 0; i < 4; ++i) { a.place(pole, frameAt(-40600, 20700 + 1800.0 * i, SURFACE), site); }
	PartDef* bin = litterBin();
	for (const Pt& p : { Pt{ -17300, 13450 }, Pt{ -17300, 22550 }, Pt{ 44600, 12000 }, Pt{ 46500, 49000 } }) { a.place(bin, frameAt(p.x, p.y, SURFACE), site); }
	// bicycle stands at the wall of the existing block
	const Frame wall = Frame{ { 49088, -3513, 0 }, normalized({ 22912, -7187, 0 }), normalized({ 7187, 22912, 0 }), { 0, 0, 1 } };
	for (int i = 0; i < 8; ++i) { a.place(f.bicycleStand(), wall.at(1500 + 1100.0 * i, 1300, SURFACE), site); }
}

void Site::build()
{
	base();
	joints();
	rivers();
	court();
	trees();
	equipment();
	plaza();
	streets({ { 60.3, -2 }, { 92.8, -13.1 }, { 92.8, 14.9 }, { 74.8, 16.9 }, { 60.3, 18.5 } });
	neighbours();
}

void buildSite(OrganPipes& t)
{
	Site(t).build();
}
