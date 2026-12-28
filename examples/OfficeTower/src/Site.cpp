#include <algorithm>

#include "Outdoor.h"
#include "Tower.h"

// The plaza around the building: paving laid slab by slab with its layers below, planted beds, water basin, trees, benches and lights,
// and what closes the building towards the ground: insulation of the basement, base of the glass walls, drain in front of the doors.

namespace
{
	const Rect SITE = { -13 * FIELD, -11 * FIELD, 22 * FIELD, 24 * FIELD };
	const double BAND_Y = -11250;			// line of light in the paving, 450 mm wide
	const Rect DARK = { -7 * FIELD, -4 * FIELD, 9 * FIELD, FIELD };		// dark stone around the water basin and in front of the entrance
	const Rect POOL = { -14850, -6750, -4050, -3150 };
	const Rect MAT = { 9000, 1400, 21010, 2835 };	// in front of the entrance doors

	const std::vector<Bed> BEDS = {
		{ { -35100, -29700, -21600, -14400 }, Edge::KERB, false }, { { -35100, -14400, -26100, 3600 }, Edge::KERB, false }, { { -26100, -14400, -21600, 3600 }, Edge::KERB, true },
		{ { -35100, 7200, -22950, 60300 }, Edge::KERB, false }, { { -22950, 7200, -18900, 60300 }, Edge::KERB, true },
		{ { -18900, -7200, -15300, 3600 }, Edge::CORTEN, true }, { { -15300, 9000, -12600, 16200 }, Edge::CORTEN, true }, { { -15300, 19800, -12600, 27000 }, Edge::CORTEN, true },
		{ { -15300, 30600, -12600, 37800 }, Edge::CORTEN, true }, { { -15300, 41400, -12600, 48600 }, Edge::CORTEN, true },
		{ { -11700, -900, -4500, 450 }, Edge::STONE_WALL, true },
		{ { 24300, -9900, 33300, -7200 }, Edge::CORTEN, true }, { { 36900, -9900, 45900, -7200 }, Edge::CORTEN, true },
		{ { -14400, -17100, 18900, -12600 }, Edge::CONCRETE, true }, { { -14400, -29700, 59400, -21600 }, Edge::KERB, false },
		{ { 51300, -17100, 59400, 60300 }, Edge::KERB, false }, { { 28800, 43200, 47700, 60300 }, Edge::KERB, false } };

	class Site : Outdoor
	{
	public:
		explicit Site(Tower& tower) : Outdoor(tower, L1, 77), t(tower), f(tower.a) {}
		void build();

	private:
		void base();
		void layers();
		void paving();
		void beds();
		void pool();
		void trees();
		void equipment();
		void slab(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Region>& regions, double z0, double z1);

		Tower& t;
		Furniture f;
		Obstacles obstacles;		// here is no paving
		std::vector<Rect> column_bases;
	};
}

void Site::slab(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Region>& regions, double z0, double z1)
{
	for (const Region& r : regions)
	{
		PartDef* part = a.part(kind, name, description, material, style, { a.extrude(a.polygon(r.outline, r.voids), Frame{}, z1 - z0) });
		part->width = z1 - z0;
		a.place(part, frameAt(0, 0, z0), site);
	}
}

// ---- where the building meets the ground --------------------------------------------------------------------------
void Site::base()
{
	const int storey = t.storey[L1];
	const Polygon &basement = t.glass[B1], &glass = t.glass[L1];
	// insulation outside the basement walls
	PartDef* insulation = a.part(Kind::INSULATION, "Perimeter insulation 120", "extruded polystyrene, glued, drainage mat outside", "XPS", "insulation", { a.extrude(a.polygon(offsetPolygon(basement, { -120 }), { basement }), Frame{}, slabTop(L1) - RAFT_TOP) });
	insulation->width = 120;
	a.place(insulation, frameAt(0, 0, RAFT_TOP), t.storey[B1]);

	// columns that stand in front of the glass
	std::vector<Polygon> voids = { glass };
	for (const Column& c : t.columns)
	{
		if (c.from == L1 && !contains(glass, c.x, c.y))
		{
			const double diameter = t.columnSize(c, L1).diameter, w = diameter / 2 + 140;
			column_bases.push_back({ c.x - w, c.y - w, c.x + w, c.y + w });
			voids.push_back(rect(c.x - w, c.y - w, c.x + w, c.y + w));
			PartDef* cover = a.part(Kind::CLADDING, "Column base cover", "steel plate 8 mm in two halves above the anchor bolts", "1.4301", "stainless", { a.extrude(a.polygon(rect(-w, -w, w, w), {}, { { 0, 0, diameter + 10 } }), Frame{}, 8) });
			cover->width = 8;
			a.place(cover, frameAt(c.x, c.y, -20), storey);
		}
	}
	PartDef* vacuum = a.part(Kind::INSULATION, "Vacuum insulation 30", "with waterproofing above it, below the paving next to the glass", "Vacuum insulation panel", "membrane", { a.extrude(a.polygon(basement, voids), Frame{}, UNDER_BEDDING - slabTop(L1)) });
	vacuum->width = UNDER_BEDDING - slabTop(L1);
	a.place(vacuum, frameAt(0, 0, slabTop(L1)), storey);

	// base of the glass walls, lower at the doors
	PartDef* lower = a.part(Kind::CLADDING, "Base panel", "insulated aluminium panel below the glass wall", "Aluminium, anodised bronze", "dark frame", { a.extrude(a.polygon(offsetPolygon(glass, { 5 }), { offsetPolygon(glass, { 49 }) }), Frame{}, -2 - slabTop(L1)) });
	lower->width = 44;
	a.place(lower, frameAt(0, 0, slabTop(L1)), storey);
	for (size_t i = 0; i < glass.size(); ++i)
	{
		const Pt &p = glass[i], &q = glass[(i + 1) % glass.size()];
		if (p.x == 27000 && q.y == 1500) { continue; }		// natural stone
		const double l = std::hypot(q.x - p.x, q.y - p.y);
		const Frame w = { { p.x, p.y, -2 }, { (q.x - p.x) / l, (q.y - p.y) / l, 0 }, { -(q.y - p.y) / l, (q.x - p.x) / l, 0 }, { 0, 0, 1 } };
		std::vector<std::pair<double, double> > parts = { { 52, l - 52 } };
		if (p.y == 3000 && q.y == 3000) { parts = { { 52, 6000 }, { 9000, 10500 }, { 13500, 15000 }, { 18000, l - 5 } }; }		// between the doors
		if (p.y == 1500 && q.y == 1500) { parts = { { 4550, l - 52 } }; }
		for (const auto& [from, to] : parts)
		{
			PartDef* upper = a.part(Kind::CLADDING, "Base panel, upper part", "closes the joint below the glass", "Aluminium, anodised bronze", "dark frame", { bx(0, 5, 0, to - from, 49, 30) });
			upper->width = 44;
			upper->length = to - from;
			a.place(upper, w.at(from, 0, 0), storey);
		}
	}
	// drain in front of the glass, so that the floor inside and outside can have the same level
	PartDef* drain = a.part(Kind::DRAIN, "Facade drain 150", "stainless steel channel with grating, DN 100 outlets every 9 m", "1.4301", "stainless", { a.extrude(a.polygon(offsetPolygon(glass, { -155 }), { offsetPolygon(glass, { -5 }) }), Frame{}, SURFACE - UNDER_BEDDING - 1) });
	a.assign(t.system(Flow::RAINWATER, L1), a.place(drain, frameAt(0, 0, UNDER_BEDDING), storey));
	PartDef* mat = a.part(Kind::FLOORING, "Entrance mat", "aluminium profiles with rubber, level with the floor of the lobby", "Rubber", "black", { bx(MAT.x0, MAT.y0, UNDER_STONE, MAT.x1, MAT.y1, -1), bx(MAT.x0, MAT.y1 + 10, SURFACE, MAT.x1, 2995, -3, "stainless") });
	mat->width = -UNDER_STONE;
	a.place(mat, Frame{}, storey);
}

// ---- layers below the paving --------------------------------------------------------------------------------------
void Site::layers()
{
	std::vector<Rect> holes = { POOL };
	for (const Bed& b : BEDS) { holes.push_back(b.r); }
	auto around = [&](std::vector<Region> regions, const std::vector<Polygon>& voids)
	{
		// the building lies inside the first region that contains its corner
		for (Region& r : regions) { if (contains(r.outline, -100, -100)) { r.voids.insert(r.voids.end(), voids.begin(), voids.end()); break; } }
		return regions;
	};
	slab(Kind::SUBBASE, "Subbase 350", "crushed stone 0/45, compacted, frost protection", "Gravel", "gravel", around(rectRegion({ SITE }, holes), { offsetPolygon(t.glass[B1], { -121 }) }), UNDER_BEDDING - SUBBASE, UNDER_BEDDING);
	std::vector<Polygon> voids = { offsetPolygon(t.glass[L1], { -156 }) };
	for (const Rect& c : column_bases) { voids.push_back(rect(c.x0, c.y0, c.x1, c.y1)); }
	slab(Kind::SUBBASE, "Bedding 45", "grit 2/5", "Gravel", "gravel", around(rectRegion({ SITE }, holes), voids), UNDER_BEDDING, UNDER_STONE);

	for (const Polygon& p : convexPieces(offsetPolygon(t.glass[L1], { -160 }))) { obstacles.add(p); }
	for (const Rect& r : column_bases) { obstacles.add(rect(r.x0 - 5, r.y0 - 5, r.x1 + 5, r.y1 + 5)); }
	for (const Rect& r : holes) { obstacles.add(rect(r.x0, r.y0, r.x1, r.y1)); }
	obstacles.add(rect(MAT.x0 - 5, MAT.y0 - 5, MAT.x1 + 5, MAT.y1 + 5));
	obstacles.add(rect(-21600, BAND_Y, 45900, BAND_Y + MODULE));
}

void Site::paving()
{
	for (double x = SITE.x0; x < SITE.x1 - 1; x += FIELD)
	{
		for (double y = SITE.y0; y < SITE.y1 - 1; y += FIELD)
		{
			const bool dark = DARK.contains(x + FIELD / 2, y + FIELD / 2);
			pavingField(x, y, dark, random.below(6), obstacles);
		}
	}
	// line of light
	PartDef* band = a.part(Kind::PAVING, "Band of dark granite", "450 mm wide, with a slot for the light", "Granite", "granite dark", { bx(3, 3, 0, 1347, 197, STONE), bx(1353, 3, 0, 2697, 197, STONE), bx(3, 253, 0, 1347, 447, STONE), bx(1353, 253, 0, 2697, 447, STONE), bx(3, 200, 0, 597, 250, STONE), bx(2103, 200, 0, 2697, 250, STONE) });
	band->width = STONE;
	PartDef* strip = a.part(Kind::SITE_LIGHT, "Ground light 1500", "LED profile, walkable, 12 W/m, 2700 K, IP 67", "Aluminium", "stainless", { bx(-748, -22, -50, 748, 22, -4, "stainless"), bx(-740, -17, -4, 740, 17, 0, "led") });
	for (double x = -21600; x < 45899; x += FIELD)
	{
		a.place(band, frameAt(x, BAND_Y, UNDER_STONE), site);
		light(strip, frameAt(x + FIELD / 2, BAND_Y + MODULE / 2, SURFACE));
	}
}

// ---- beds ---------------------------------------------------------------------------------------------------------
void Site::beds()
{
	for (const Bed& b : BEDS) { bed(b); }
	// seat blocks along the planters and at the water
	for (const Vec3& p : { Vec3{ -19125, -3600, -90 }, Vec3{ -19125, 900, -90 } }) { light(flora.seat(3300), frameAt(p.x, p.y, SURFACE).turned(p.z)); }
	for (double x : { -11400.0, -7500.0 }) { light(flora.seat(3600), frameAt(x, -2700, SURFACE)); }
}

// ---- water basin --------------------------------------------------------------------------------------------------
void Site::pool()
{
	const double dx = POOL.x1 - POOL.x0, dy = POOL.y1 - POOL.y0, floor = -450, rim = 100;
	const Polygon outer = rect(0, 0, dx, dy);
	PartDef* basin = a.part(Kind::WATER_BASIN, "Water basin 10.8 x 3.6 m", "concrete, lined with polished granite, 0.45 m deep, overflow into a channel", "Granite", "granite polished",
		{ a.extrude(a.polygon(outer), frameAt(0, 0, floor - 200), 200, "concrete"), a.extrude(a.polygon(outer, { rect(200, 200, dx - 200, dy - 200) }), frameAt(0, 0, floor), rim - floor), a.box(200, 200, floor, dx - 200, dy - 200, floor + 30), a.box(200, 200, floor + 30, dx - 200, dy - 200, rim - 12, "water") });
	basin->length = dx; basin->width = dy; basin->height = rim - floor;
	a.place(basin, frameAt(POOL.x0, POOL.y0, 0), site);
	Random r(5);
	Mesh jet;
	for (int i = 0; i < 90; ++i)
	{
		// drops and threads of water that rise and fall outwards
		const double turn = r.between(0, 2 * PI), h = r.between(60, 430), out = (1 - h / 470) * r.between(30, 150), s = r.between(7, 16);
		Mesh drop = cushion(s, s, s * r.between(2, 7), 2, 6, 4);
		drop.place(frameAt(out * std::cos(turn), out * std::sin(turn), h));
		jet.append(drop);
	}
	jet.append(turned({ { 34, 0 }, { 30, 150 }, { 22, 330 }, { 0, 440 } }, 10));
	PartDef* fountain = a.part(Kind::WATER_BASIN, "Fountain jet", "foam nozzle, 0.45 m high, with floating ring light", "Water", "water jet", { a.mesh(jet), a.extrude(a.ring(230, 170), Frame{}, 8, "led") });
	for (double s : { 0.2, 0.5, 0.8 }) { light(fountain, frameAt(POOL.x0 + s * dx, (POOL.y0 + POOL.y1) / 2, rim - 12)); }
}

// ---- trees --------------------------------------------------------------------------------------------------------
void Site::trees()
{
	PartDef* spot = uplight();
	int number = 0;
	auto plant = [&](double x, double y, double ground, bool large)
	{
		a.place(flora.tree((large ? 10 : 0) + number % (large ? 3 : 4)), frameAt(x, y, ground).turned(47 * number), site);
		light(spot, frameAt(x + 620, y - 480, ground));
		if (!large) { light(spot, frameAt(x - 560, y + 520, ground)); }
		++number;
	};
	// planters: soil 440 mm above the floor
	plant(-16500, -4300, 440, false);
	plant(-17300, 900, 440, false);
	for (double y : { 11000.0, 14300.0, 21800.0, 25100.0, 32600.0, 35900.0, 43400.0, 46700.0 }) { plant(-13950 + random.between(-150, 150), y, 440, false); }
	for (double x : { 26400.0, 31200.0, 39000.0, 43800.0 }) { plant(x, -8550, 440, false); }
	for (double x : { -1700.0, 5900.0, 13400.0 }) { plant(x, -14900 + random.between(-150, 150), 380, true); }
	// beds and lawns
	for (double y : { 11300.0, 18900.0, 26400.0, 34200.0, 41900.0, 49700.0, 56900.0 }) { plant(-20900 + random.between(-250, 250), y, 0, true); }
	plant(-24000, -900, 0, false);
	for (const Pt& p : { Pt{ -31000, -24000 }, Pt{ -30500, -8000 }, Pt{ -30000, 1000 }, Pt{ -29000, 13000 }, Pt{ -30500, 24000 }, Pt{ -29000, 37000 }, Pt{ -31000, 50000 }, Pt{ -6000, -25500 }, Pt{ 4500, -26000 }, Pt{ 15500, -25200 }, Pt{ 27000, -26000 }, Pt{ 38000, -25300 }, Pt{ 50000, -26000 },
		Pt{ 55500, -11000 }, Pt{ 55200, 1000 }, Pt{ 55700, 13000 }, Pt{ 55200, 25000 }, Pt{ 55600, 37500 }, Pt{ 55300, 50500 }, Pt{ 33500, 48000 }, Pt{ 42500, 47500 }, Pt{ 38500, 56000 } }) { plant(p.x, p.y, 45, true); }
}

// ---- benches, lamps and bicycle stands ----------------------------------------------------------------------------
void Site::equipment()
{
	for (const Vec3& p : { Vec3{ -21240, -4300, -90 }, Vec3{ -21240, 1200, -90 }, Vec3{ -18520, 12500, -90 }, Vec3{ -18520, 23500, -90 }, Vec3{ -18520, 34500, -90 }, Vec3{ -18520, 45500, -90 }, Vec3{ -11000, -12220, 0 }, Vec3{ -5200, -12220, 0 }, Vec3{ 2300, -12220, 0 }, Vec3{ 9500, -12220, 0 }, Vec3{ 16000, -12220, 0 }, Vec3{ 34500, 42700, 180 }, Vec3{ 42000, 42700, 180 } })
	{
		light(bench(), frameAt(p.x, p.y, SURFACE).turned(p.z));
	}

	for (const Pt& p : { Pt{ -11700, 7600 }, Pt{ -11700, 18000 }, Pt{ -11700, 28800 }, Pt{ -11700, 39600 }, Pt{ -11700, 50400 }, Pt{ -19600, 5400 }, Pt{ 22500, -8500 }, Pt{ 35100, -8500 }, Pt{ 47700, -8500 }, Pt{ -17500, -14800 }, Pt{ 22500, -19300 }, Pt{ 36000, -19300 }, Pt{ 49000, 5000 }, Pt{ 49000, 19000 }, Pt{ 49000, 33000 }, Pt{ 26400, 45000 }, Pt{ 26400, 56000 }, Pt{ 10000, 62500 }, Pt{ -7000, 62500 } }) { light(lampPost(), frameAt(p.x, p.y, SURFACE)); }

	for (double x = 4500; x < 22000; x += 2700) { a.place(bollard(), frameAt(x, -6300, SURFACE), site); }

	for (const Pt& p : { Pt{ -21250, 3050 }, Pt{ -18500, 9000 }, Pt{ 12750, -12200 }, Pt{ 22700, -12200 }, Pt{ -18500, 38500 } }) { a.place(litterBin(), frameAt(p.x, p.y, SURFACE), site); }
	for (int i = 0; i < 14; ++i) { a.place(f.bicycleStand(), frameAt(29600 + 1100.0 * i, 40600, SURFACE), site); }
}

void Site::build()
{
	base();
	layers();
	paving();
	beds();
	pool();
	trees();
	equipment();
}

void buildSite(Tower& t)
{
	Site(t).build();
}
