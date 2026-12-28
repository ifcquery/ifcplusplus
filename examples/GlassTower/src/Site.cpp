#include <algorithm>

#include "Facade.h"
#include "Riverside.h"

// The surroundings: the plaza between two open rivers, a stepped bank, a bridge, trees, roads and the neighbouring buildings as simple blocks.

namespace
{
	const double PLAZA_END = 58.5, RING_END = 80, IHK_SOUTH = 40;		// the paving with stone slabs ends here: x beside the neighbour, x at the Goerdelerring, y below the neighbour
	static_assert(WATER == GROUND_WATER);
	const Rect MATS[] = { { 10800, 25300, 12590, 27900 }, { 32410, 25300, 34200, 27900 } };		// in front of both ends of the hall
	const double DARK_Y = 25250;													// the gap between the prisms continues as a band of dark stone, one field wide

	const std::vector<Bed> BEDS = {
		{ { 47250, -5850, 56250, 20700 }, Edge::KERB, false }, { { 47250, 24750, 55800, 41400 }, Edge::KERB, true }, { { 58500, 49050, 69300, 53550 }, Edge::CORTEN, true },
		{ { -17100, 16650, -6300, 21150 }, Edge::CONCRETE, true }, { { -20700, 30150, -11700, 34200 }, Edge::CONCRETE, true } };

	class Site : Riverside
	{
	public:
		explicit Site(GlassTower& tower) : Riverside(tower, L1, { 0, 0 }, fromMap, PLAZA_END, RING_END, IHK_SOUTH), t(tower), f(tower.a) {}
		void build();

	private:
		void base();
		void plaza();
		void trees();
		void equipment();

		GlassTower& t;
		Furniture f;
	};
}

// ---- where the building meets the ground --------------------------------------------------------------------------
void Site::base()
{
	const int storey = t.storey[L1];
	const Polygon& glass = t.glass[L1];
	auto ring = [&](double outer, double inner, double z0, double z1, const std::string& style = "") { return a.extrude(a.polygon(offsetPolygon(glass, { outer }), { offsetPolygon(glass, { inner }) }), frameAt(0, 0, z0), z1 - z0, style); };
	auto put = [&](PartDef* part, double width) { part->width = width; a.place(part, Frame{}, storey); };
	// above the basement at both ends of the gap
	const Polygon &h = HIGH_PRISM, &l = LOW_PRISM;
	std::vector<Body> bodies;
	for (const Polygon& p : { Polygon{ h[2], { BRIDGE_0, GAP_0 }, { BRIDGE_0, GAP_1 }, l[4] }, Polygon{ { BRIDGE_1, GAP_0 }, h[1], l[0], { BRIDGE_1, GAP_1 } } }) { bodies.push_back(a.extrude(a.polygon(p), frameAt(0, 0, slabTop(L1)), UNDER_BEDDING - slabTop(L1))); }
	put(a.part(Kind::INSULATION, "Vacuum insulation 30", "with waterproofing above it, below the paving next to the glass", "Vacuum insulation panel", "membrane", bodies), UNDER_BEDDING - slabTop(L1));

	put(a.part(Kind::INSULATION, "Facade base", "blocks of high-strength foam glass, carry the glass wall", "Foam glass", "insulation", { ring(50, FRAME_1 - 2, slabTop(L1), -2) }), FRAME_1 - 52);
	put(a.part(Kind::CLADDING, "Base panel", "aluminium sheet 3 mm on the foam glass, waterproofing behind it", "Aluminium, natural anodised", "dark frame", { ring(5, 48, slabTop(L1), -2) }), 43);
	put(a.part(Kind::FLOORING, "Edge channel 110", "with a grille, for the cables of the facade", "Aluminium", "aluminium", { ring(FRAME_1 + 2, FRAME_1 + 6, slabTop(L1), -22), ring(302, 306, slabTop(L1), -22), ring(FRAME_1 + 6, 302, slabTop(L1), slabTop(L1) + 4), ring(FRAME_1 + 2, 306, -20, 0) }), 306 - FRAME_1);
	for (const FacadeEdge& e : facadeEdges(glass))
	{
		if (e.turn0 < 0 && e.turn1 < 0) { continue; }		// doors only
		// mitred at the corners of the building
		auto mitre = [](double turn) { return turn > 0 ? std::tan(turn / 2) : 0; };
		double from = e.turn0 > 0 ? 1 : e.glass0;
		auto upper = [&](double to)
		{
			if (to - from < 100) { return; }
			const double k0 = from <= 1 ? mitre(e.turn0) : 0, k1 = to >= e.length - 1 ? mitre(e.turn1) : 0, l = to - from;
			auto body = [&](double y0, double y1, const char* style) { return a.extrude(a.polygon({ { k0 * y0, y0 }, { l - k1 * y0, y0 }, { l - k1 * y1, y1 }, { k0 * y1, y1 } }), Frame{}, 31, style); };
			PartDef* part = a.part(Kind::CLADDING, "Base panel, upper part", "closes the joint below the glass, insulated", "Aluminium, natural anodised", "dark frame", { body(5, 48, ""), body(48, FRAME_1 - 2, "insulation") });
			part->length = l;
			part->width = FRAME_1 - 7;
			a.place(part, e.f.at(from, 0, -1), storey);
		};
		for (int k = 0; k < e.units; ++k)
		{
			const Vec3 middle = e.f.point({ (k + 0.5) * e.module(), 0, 0 });
			if (std::none_of(std::begin(FACADE_DOORS), std::end(FACADE_DOORS), [&](const Pt& p) { return std::hypot(p.x - middle.x, p.y - middle.y) < 700; })) { continue; }
			upper(k * e.module());
			from = (k + 1) * e.module();
		}
		upper(e.turn1 > 0 ? e.length - 1 : e.glass1);
	}
	// drain in front of the glass, so that the floor inside and outside can have the same level
	PartDef* drain = a.part(Kind::DRAIN, "Facade drain 150", "stainless steel channel with grating, DN 100 outlets every 9 m", "1.4301", "stainless", { ring(-155, -5, UNDER_BEDDING, SURFACE) });
	a.assign(t.system(Flow::RAINWATER, L1), a.place(drain, Frame{}, storey));
	for (const Rect& m : MATS)
	{
		PartDef* mat = a.part(Kind::FLOORING, "Entrance mat", "aluminium profiles with rubber, level with the floor of the hall", "Rubber", "black", { bx(0, 0, UNDER_STONE, m.x1 - m.x0, m.y1 - m.y0, -3) });
		mat->width = -UNDER_STONE;
		mat->length = m.x1 - m.x0;
		a.place(mat, frameAt(m.x0, m.y0, 0), storey);
		stone.add(rect(m.x0 - 5, m.y0 - 5, m.x1 + 5, m.y1 + 5));
	}
	for (const Polygon& p : convexPieces(offsetPolygon(glass, { -160 }))) { stone.add(p); }
	for (const Polygon& p : convexPieces(offsetPolygon(t.glass[B1], { -INSULATION - 1 }))) { ground.add(p); }
}

// ---- rivers -------------------------------------------------------------------------------------------------------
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
	// band of light on both sides of the dark stone, from the entrance to the crossing
	PartDef* strip = a.part(Kind::SITE_LIGHT, "Ground light 2650", "LED profile, walkable, 12 W/m, 2700 K, IP 67", "Aluminium", "stainless", { bx(0, 0, -50, 2650, 44, -4, "stainless"), bx(8, 5, -4, 2642, 39, 0, "led") });
	for (double y : { DARK_Y - 25, DARK_Y + FIELD - 25 })
	{
		stone.add(rect(6500 - 12 * FIELD, y, 6750, y + 50));
		for (int i = 1; i <= 12; ++i) { light(strip, frameAt(6500 - i * FIELD + 25, y + 3, SURFACE)); }
	}

	underPaving();

	Rect box = bounds(inside[0]);
	for (const Polygon& p : inside) { const Rect r = bounds(p); box = { std::min(box.x0, r.x0), std::min(box.y0, r.y0), std::max(box.x1, r.x1), std::max(box.y1, r.y1) }; }
	const double y_first = DARK_Y - FIELD * std::ceil((DARK_Y - box.y0) / FIELD), x_first = 6750 - FIELD * std::ceil((6750 - box.x0) / FIELD);
	for (double x = x_first; x < box.x1; x += FIELD)
	{
		for (double y = y_first; y < box.y1; y += FIELD)
		{
			const bool dark = std::abs(y - DARK_Y) < 1 && x < plaza_end * 1000 - 12000;
			pavingField(x, y, dark, random.below(6), stone, inside);
		}
	}
}

// ---- trees and equipment ------------------------------------------------------------------------------------------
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
	for (double y : { -1500.0, 6000.0, 13500.0 }) { plant(51700 + random.between(-900, 900), y, 45, true); }
	for (double y : { 28300.0, 33300.0, 38300.0 }) { for (double x : { 49400.0, 53500.0 }) { plant(x + random.between(-250, 250), y + (x < 50000 ? 0 : 1500), 0, false); } }
	for (double x : { 61200.0, 66600.0 }) { plant(x, 51300, 440, false); }
	for (double x : { -14600.0, -9000.0 }) { plant(x, 18900, 380, true); }
	plant(-16200, 32170, 380, true);
	for (const Pt& p : { Pt{ 71000, 11000 }, Pt{ 80500, 6500 }, Pt{ 90000, 11500 }, Pt{ 99500, 3500 }, Pt{ 99000, 14500 } }) { plant(p.x, p.y, 45, true, false); }
}

void Site::equipment()
{
	treesAtTheRing();
	PartDef* seat = bench();
	for (const Vec3& p : { Vec3{ 46600, 0, 90 }, Vec3{ 46600, 9000, 90 }, Vec3{ 46600, 29500, 90 }, Vec3{ 46600, 37000, 90 }, Vec3{ 64000, 54400, 0 }, Vec3{ 60600, 54400, 0 } }) { light(seat, frameAt(p.x, p.y, SURFACE).turned(p.z)); }
	for (double x : { -14300.0, -9100.0 }) { light(flora.seat(3300), frameAt(x, 22600, SURFACE)); }
	PartDef* post = lampPost();
	for (const Pt& p : { Pt{ -18000, 24000 }, Pt{ -8100, 24000 }, Pt{ -18000, 29200 }, Pt{ -7500, 29200 }, Pt{ 1500, 6500 }, Pt{ 45500, -4500 }, Pt{ 45500, 4500 }, Pt{ 45500, 22700 }, Pt{ 45500, 43200 }, Pt{ 56800, 47500 }, Pt{ 71500, 50500 }, Pt{ 72000, 60000 } }) { light(post, frameAt(p.x, p.y, SURFACE)); }
	for (double x = -39000 + 4300; x < 27000; x += 17200) { light(post, bank_frame.at(x, 14600, SURFACE)); }
	PartDef* pole = bollard();
	for (int i = 0; i < 9; ++i) { a.place(pole, frameAt(-26600, 19500 + 1800.0 * i, SURFACE), site); }
	PartDef* bin = litterBin();
	for (const Pt& p : { Pt{ -5200, 22600 }, Pt{ 46500, 3500 }, Pt{ 46500, 42600 }, Pt{ 57000, 54400 } }) { a.place(bin, frameAt(p.x, p.y, SURFACE), site); }
	for (int i = 0; i < 12; ++i) { a.place(f.bicycleStand(), frameAt(57300, -4000 + 1100.0 * i, SURFACE).turned(90), site); }
}

void Site::build()
{
	base();
	rivers();
	trees();
	equipment();
	plaza();
	streets({ { 64, 5 }, { 106, -8 }, { 106, 20 }, { 88, 22 }, { 64, 24 } });
	neighbours();
}

void buildSite(GlassTower& t)
{
	Site(t).build();
}
