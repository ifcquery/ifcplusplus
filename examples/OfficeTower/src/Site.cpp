#include <algorithm>

#include "Furniture.h"
#include "Tower.h"

// The plaza around the building: paving laid slab by slab with its layers below, planted beds, water basin, trees, benches and lights,
// and what closes the building towards the ground: insulation of the basement, base of the glass walls, drain in front of the doors.

namespace
{
	const double MODULE = 450;				// half a paving slab. All beds follow this grid
	const double FIELD = 6 * MODULE;		// paving slabs are placed in fields of 2.7 x 2.7 m
	const Rect SITE = { -13 * FIELD, -11 * FIELD, 22 * FIELD, 24 * FIELD };
	const double SURFACE = -15, STONE = 60, BEDDING = 45, SUBBASE = 350;	// top of the paving, thickness of the layers
	const double UNDER_STONE = SURFACE - STONE, UNDER_BEDDING = UNDER_STONE - BEDDING;
	const double BAND_Y = -11250;			// line of light in the paving, 450 mm wide
	const Rect DARK = { -7 * FIELD, -4 * FIELD, 9 * FIELD, FIELD };		// dark stone around the water basin and in front of the entrance
	const Rect POOL = { -14850, -6750, -4050, -3150 };
	const Rect MAT = { 9000, 1400, 21010, 2835 };	// in front of the entrance doors

	enum class Edge { KERB, CORTEN, CONCRETE, STONE_WALL };
	struct Bed
	{
		Rect r;
		Edge edge;
		bool planted;		// with grasses and shrubs, otherwise lawn
	};
	const std::vector<Bed> BEDS = {
		{ { -35100, -29700, -21600, -14400 }, Edge::KERB, false }, { { -35100, -14400, -26100, 3600 }, Edge::KERB, false }, { { -26100, -14400, -21600, 3600 }, Edge::KERB, true },
		{ { -35100, 7200, -22950, 60300 }, Edge::KERB, false }, { { -22950, 7200, -18900, 60300 }, Edge::KERB, true },
		{ { -18900, -7200, -15300, 3600 }, Edge::CORTEN, true }, { { -15300, 9000, -12600, 16200 }, Edge::CORTEN, true }, { { -15300, 19800, -12600, 27000 }, Edge::CORTEN, true },
		{ { -15300, 30600, -12600, 37800 }, Edge::CORTEN, true }, { { -15300, 41400, -12600, 48600 }, Edge::CORTEN, true },
		{ { -11700, -900, -4500, 450 }, Edge::STONE_WALL, true },
		{ { 24300, -9900, 33300, -7200 }, Edge::CORTEN, true }, { { 36900, -9900, 45900, -7200 }, Edge::CORTEN, true },
		{ { -14400, -17100, 18900, -12600 }, Edge::CONCRETE, true }, { { -14400, -29700, 59400, -21600 }, Edge::KERB, false },
		{ { 51300, -17100, 59400, 60300 }, Edge::KERB, false }, { { 28800, 43200, 47700, 60300 }, Edge::KERB, false } };

	bool insideConvex(const Pt& a, const Pt& b, const Pt& p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) >= 0; }

	// the part of a convex polygon on one side of the line from a to b
	Polygon clip(const Polygon& p, const Pt& a, const Pt& b, bool left)
	{
		Polygon result;
		for (size_t i = 0; i < p.size(); ++i)
		{
			const Pt &q = p[i], &r = p[(i + 1) % p.size()];
			const bool q_in = insideConvex(a, b, q) == left, r_in = insideConvex(a, b, r) == left;
			if (q_in) { result.push_back(q); }
			if (q_in != r_in)
			{
				const double dq = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x), dr = (b.x - a.x) * (r.y - a.y) - (b.y - a.y) * (r.x - a.x), s = dq / (dq - dr);
				result.push_back({ q.x + (r.x - q.x) * s, q.y + (r.y - q.y) * s });
			}
		}
		return result;
	}

	Rect bounds(const Polygon& p)
	{
		Rect r = { 1e30, 1e30, -1e30, -1e30 };
		for (const Pt& q : p) { r = { std::min(r.x0, q.x), std::min(r.y0, q.y), std::max(r.x1, q.x), std::max(r.y1, q.y) }; }
		return r;
	}

	class Site
	{
	public:
		explicit Site(Tower& tower) : t(tower), a(tower.a), f(tower.a), site(tower.a.siteContainer()) {}
		void build();

	private:
		void base();
		void layers();
		void paving();
		void beds();
		void pool();
		void trees();
		void equipment();
		std::vector<Polygon> cut(const Polygon& slab) const;
		Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "") { return a.box(x0, y0, z0, x1, y1, z1, style); }
		Element light(PartDef* part, const Frame& at) { const Element e = a.place(part, at, site); a.assign(t.system(Flow::LIGHTING, L1), e); return e; }
		void slab(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Region>& regions, double z0, double z1);
		PartDef* planting(int variant);
		PartDef* tree(int variant);
		PartDef* seat(double length);

		Tower& t;
		Author& a;
		Furniture f;
		int site;
		Random random{ 77 };
		std::vector<Polygon> obstacles;		// convex: here is no paving
		std::vector<Rect> obstacle_bounds, column_bases;
		std::map<int, PartDef*> plantings, tree_parts;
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

	auto obstacle = [&](const Polygon& p) { obstacles.push_back(p); obstacle_bounds.push_back(bounds(p)); };
	for (const Polygon& p : convexPieces(offsetPolygon(t.glass[L1], { -160 }))) { obstacle(p); }
	for (const Rect& r : column_bases) { obstacle(rect(r.x0 - 5, r.y0 - 5, r.x1 + 5, r.y1 + 5)); }
	for (const Rect& r : holes) { obstacle(rect(r.x0, r.y0, r.x1, r.y1)); }
	obstacle(rect(MAT.x0 - 5, MAT.y0 - 5, MAT.x1 + 5, MAT.y1 + 5));
	obstacle(rect(-21600, BAND_Y, 45900, BAND_Y + MODULE));
}

std::vector<Polygon> Site::cut(const Polygon& slab) const
{
	std::vector<Polygon> pieces = { slab };
	const Rect box = bounds(slab);
	for (size_t i = 0; i < obstacles.size(); ++i)
	{
		if (!obstacle_bounds[i].overlaps(box)) { continue; }
		std::vector<Polygon> rest;
		for (Polygon p : pieces)
		{
			const Polygon& o = obstacles[i];
			for (size_t k = 0; k < o.size() && p.size() > 2; ++k)
			{
				const Polygon outside = clip(p, o[k], o[(k + 1) % o.size()], false);
				if (outside.size() > 2 && std::abs(signedArea(outside)) > 1) { rest.push_back(outside); }
				p = clip(p, o[k], o[(k + 1) % o.size()], true);
			}
		}
		pieces = rest;
	}
	// no splinters
	pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const Polygon& p) { const Rect r = bounds(p); return std::abs(signedArea(p)) < 2000 || r.x1 - r.x0 < 20 || r.y1 - r.y0 < 20; }), pieces.end());
	return pieces;
}

void Site::paving()
{
	// slabs 900 x 450 in running bond, with a joint of 5 mm
	auto field = [&](double x0, double y0, bool dark, int variant)
	{
		Random colour(300 + variant);
		std::vector<Body> bodies;
		bool whole = true;
		for (int row = 0; row < 6; ++row)
		{
			for (double x = row % 2 ? -MODULE : 0; x < FIELD - 1; x += 2 * MODULE)
			{
				const Rect r = { std::max(0.0, x) + 2.5, row * MODULE + 2.5, std::min(FIELD, x + 2 * MODULE) - 2.5, (row + 1) * MODULE - 2.5 };
				const double c = colour.next();
				const std::string style = dark ? (c < 0.88 ? "granite dark" : "granite mid") : (c < 0.66 ? "granite light" : "granite mid");
				const std::vector<Polygon> pieces = cut(rect(x0 + r.x0, y0 + r.y0, x0 + r.x1, y0 + r.y1));
				whole = whole && pieces.size() == 1 && std::abs(std::abs(signedArea(pieces[0])) - (r.x1 - r.x0) * (r.y1 - r.y0)) < 1;
				for (const Polygon& p : pieces)
				{
					if (p.size() == 4 && std::abs(std::abs(signedArea(p)) - (bounds(p).x1 - bounds(p).x0) * (bounds(p).y1 - bounds(p).y0)) < 1)
					{
						const Rect b = bounds(p);
						bodies.push_back(bx(b.x0 - x0, b.y0 - y0, 0, b.x1 - x0, b.y1 - y0, STONE, style));
						continue;
					}
					Polygon local;
					for (const Pt& q : p) { local.push_back({ q.x - x0, q.y - y0 }); }
					bodies.push_back(a.extrude(a.polygon(local), Frame{}, STONE, style));
				}
			}
		}
		if (bodies.empty()) { return; }
		PartDef* part = a.part(Kind::PAVING, dark ? "Paving, dark granite" : "Paving, light granite", whole ? "field 2.7 x 2.7 m, slabs 900 x 450 x 60 mm, flamed" : "field 2.7 x 2.7 m, slabs 900 x 450 x 60 mm, flamed, cut to fit", "Granite", dark ? "granite dark" : "granite light", bodies);
		part->width = STONE;
		a.place(part, frameAt(x0, y0, UNDER_STONE), site);
	};
	for (double x = SITE.x0; x < SITE.x1 - 1; x += FIELD)
	{
		for (double y = SITE.y0; y < SITE.y1 - 1; y += FIELD)
		{
			field(x, y, DARK.contains(x + FIELD / 2, y + FIELD / 2), random.below(6));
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
PartDef* Site::planting(int variant)
{
	PartDef*& part = plantings[variant];
	if (part) { return part; }
	Random r(900 + variant);
	std::vector<Body> bodies;
	auto clump = [&](double x, double y, double height, int blades, const std::string& style)
	{
		// each blade is bent outwards, with a triangular cross section
		Mesh m;
		for (int i = 0; i < blades; ++i)
		{
			const double turn = r.between(0, 2 * PI), h = height * r.between(0.65, 1.1), reach = h * r.between(0.12, 0.62), w = r.between(3.5, 6), b = r.between(0, 70);
			const Vec3 out = { std::cos(turn), std::sin(turn), 0 }, side = { -out.y * w, out.x * w, 0 };
			const Vec3 p0 = Vec3{ x, y, 0 } + out * b, p1 = p0 + out * (reach * 0.32) + Vec3{ 0, 0, h * 0.62 }, p2 = p0 + out * reach + Vec3{ 0, 0, h * 0.93 };
			const int n = static_cast<int>(m.points.size());
			for (const Vec3& p : { p0 - side, p0 + side, p0 + out * 3, p1 - side, p1 + side, p1 + out * 3, p2 }) { m.points.push_back(p); }
			for (const std::array<int, 3>& f : { std::array<int, 3>{ 0, 1, 2 }, { 0, 3, 4 }, { 0, 4, 1 }, { 1, 4, 5 }, { 1, 5, 2 }, { 2, 5, 3 }, { 2, 3, 0 }, { 3, 6, 4 }, { 4, 6, 5 }, { 5, 6, 3 } }) { m.triangles.push_back({ n + f[0], n + f[1], n + f[2] }); }
		}
		bodies.push_back(a.mesh(m, style));
	};
	auto shrub = [&](double x, double y, double size, const std::string& style) { bodies.push_back(a.mesh(Furniture::leaves(r, 190, { x, y, size * 0.62 }, { size * 0.75, size * 0.75, size * 0.6 }, 95, 42), style)); };
	const char* names[] = { "Feather grass", "Low shrubs", "Fountain grass with shrubs", "Sedge" };
	for (int i = 0; i < 3; ++i)
	{
		for (int k = 0; k < 3; ++k)
		{
			const double x = -450 + 450 * i + r.between(-90, 90), y = -450 + 450 * k + r.between(-90, 90);
			switch (variant % 4)
			{
			case 0: clump(x, y, r.between(480, 700), 46, (i + k) % 3 ? "grass" : "grass dry"); break;
			case 1: shrub(x, y, r.between(330, 460), (i + k) % 2 ? "leaf dark" : "leaf"); break;
			case 2: if ((i + k) % 2) { shrub(x, y, r.between(280, 380), "leaf light"); } else { clump(x, y, r.between(560, 800), 60, "grass"); } break;
			default: clump(x, y, r.between(330, 460), 56, (i * k) % 2 ? "leaf light" : "grass"); break;
			}
		}
	}
	part = a.part(Kind::GRASS, names[variant % 4], "planting, 9 plants on 1.35 x 1.35 m", "Plants", "grass", bodies);
	part->weight = 12;
	return part;
}

PartDef* Site::seat(double length)
{
	// block with a shadow gap and a light at its base
	PartDef* p = a.part(Kind::BENCH, fmt("Seat block %.1f m", length / 1000), "precast concrete, 450 mm high, LED line at the base", "C30/37", "concrete outside", { bx(-length / 2 + 40, -165, 0, length / 2 - 40, 185, 60, "black"), bx(-length / 2, -225, 60, length / 2, 225, 450), bx(-length / 2 + 60, -180, 38, length / 2 - 60, -165, 58, "led") });
	p->length = length;
	return p;
}

void Site::beds()
{
	for (const Bed& b : BEDS)
	{
		const double dx = b.r.x1 - b.r.x0, dy = b.r.y1 - b.r.y0;
		const Frame at = frameAt(b.r.x0, b.r.y0, 0);
		double wall = 120, top = 60, soil = 0;		// width and top of the edge, top of the substrate
		const double foot = UNDER_BEDDING - SUBBASE;
		auto ring = [&](double w, double z0, double z1, const std::string& style, double inset = 0) { return a.extrude(a.polygon(rect(inset, inset, dx - inset, dy - inset), { rect(inset + w, inset + w, dx - inset - w, dy - inset - w) }), frameAt(0, 0, z0), z1 - z0, style); };
		if (b.edge == Edge::KERB)
		{
			PartDef* kerb = a.part(Kind::KERB, "Kerb 120", "granite, set in concrete, 75 mm above the paving", "Granite", "granite mid", { ring(wall, foot, top, "") });
			kerb->width = wall;
			a.place(kerb, at, site);
		}
		else
		{
			std::vector<Body> bodies;
			std::string name, description, material, style;
			if (b.edge == Edge::CORTEN)
			{
				wall = 10; top = 520; soil = 440;
				name = "Planter of weathering steel"; description = "10 mm, upper edge folded, open to the ground"; material = "Weathering steel"; style = "corten";
				bodies = { ring(10, UNDER_BEDDING, top - 10, "corten"), ring(70, top - 10, top, "corten") };
			}
			else if (b.edge == Edge::CONCRETE)
			{
				wall = 450; top = 450; soil = 380;
				name = "Planter of concrete"; description = "wall 450 mm wide and high, to sit on"; material = "C30/37"; style = "concrete outside";
				bodies = { ring(450, foot, top, "concrete outside") };
			}
			else
			{
				wall = 100; top = 420; soil = 350;
				name = "Planter of dark stone"; description = "granite slabs 100 mm with a line of light at the base"; material = "Granite"; style = "granite dark";
				bodies = { ring(80, foot, SURFACE + 60, "granite polished", 20), ring(100, SURFACE + 60, top, "granite dark"), bx(100, 2, SURFACE + 38, dx - 100, 20, SURFACE + 58, "led") };
			}
			PartDef* planter = a.part(Kind::PLANTER, fmt("%s %.1f x %.1f m", name.c_str(), dx / 1000, dy / 1000), description, material, style, bodies);
			planter->length = dx; planter->width = dy; planter->height = top;
			a.place(planter, at, site);
		}
		PartDef* substrate = a.part(Kind::SOIL, "Substrate", b.planted ? "for shrubs and trees, with bark mulch" : "topsoil below the lawn", "Substrate", "soil", { bx(wall, wall, foot, dx - wall, dy - wall, soil) });
		a.place(substrate, at, site);
		const Rect net = { b.r.x0 + wall, b.r.y0 + wall, b.r.x1 - wall, b.r.y1 - wall };
		if (!b.planted)
		{
			PartDef* lawn = a.part(Kind::GRASS, "Lawn", "on 200 mm topsoil", "Plants", "leaf", { bx(wall, wall, 0, dx - wall, dy - wall, 45) });
			a.place(lawn, at.at(0, 0, soil), site);
			continue;
		}
		const int nx = std::max(1, static_cast<int>((net.x1 - net.x0) / 1300)), ny = std::max(1, static_cast<int>((net.y1 - net.y0) / 1300));
		for (int i = 0; i < nx; ++i)
		{
			for (int k = 0; k < ny; ++k)
			{
				// drifts: neighbouring patches often have the same plants
				const double wave = std::sin(0.9 * i + b.r.x0 * 0.001) + std::sin(0.55 * k + b.r.y0 * 0.0013) + random.between(-0.5, 0.5);
				const int kind = wave > 0.8 ? 1 : wave > 0 ? 0 : wave > -0.8 ? 2 : 3;
				a.place(planting(b.edge == Edge::STONE_WALL ? 1 : kind + 4 * random.below(2)), frameAt(net.x0 + (i + 0.5) * (net.x1 - net.x0) / nx, net.y0 + (k + 0.5) * (net.y1 - net.y0) / ny, soil).turned(90 * random.below(4)), site);
			}
		}
	}
	// seat blocks along the planters and at the water
	for (const Vec3& p : { Vec3{ -19125, -3600, -90 }, Vec3{ -19125, 900, -90 } }) { light(seat(3300), frameAt(p.x, p.y, SURFACE).turned(p.z)); }
	for (double x : { -11400.0, -7500.0 }) { light(seat(3600), frameAt(x, -2700, SURFACE)); }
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
PartDef* Site::tree(int variant)
{
	PartDef*& part = tree_parts[variant];
	if (part) { return part; }
	Random r(1200 + variant);
	const bool large = variant >= 10;
	Mesh wood, foliage[3];
	int twig_number = 0;
	auto twig = [&](const Vec3& from, const Vec3& direction, double length, double cloud, int number)
	{
		const Vec3 to = from + direction * length;
		wood.append(taperedTube({ from, from + direction * (length * 0.5) + Vec3{ 0, 0, length * 0.04 }, to }, { 6, 4.5, 2.5 }, 4));
		foliage[++twig_number % 3].append(Furniture::leaves(r, number, to - direction * (length * 0.25), { cloud, cloud, cloud * 0.62 }, large ? 125 : 105, large ? 66 : 55));
	};
	auto branch = [&](const Vec3& from, const Vec3& direction, double length, double radius, int twigs, double cloud, int number)
	{
		std::vector<Vec3> path = { from };
		Vec3 d = direction;
		for (int i = 0; i < 3; ++i) { d = normalized(d + Vec3{ r.between(-0.15, 0.15), r.between(-0.15, 0.15), 0.12 }); path.push_back(path.back() + d * (length / 3)); }
		wood.append(taperedTube(path, { radius, radius * 0.75, radius * 0.5, radius * 0.25 }, 6));
		for (int i = 0; i < twigs; ++i)
		{
			const double s = 0.35 + 0.65 * i / (twigs - 1.0), k = s * 3;
			const int j = std::min(2, static_cast<int>(k));
			const Vec3 at = path[j] + (path[j + 1] - path[j]) * (k - j), side = normalized(cross(d, { 0, 0, 1 })) * (i % 2 ? 1.0 : -1.0);
			twig(at, normalized(d * r.between(0.4, 0.9) + side * (i == twigs - 1 ? 0.1 : r.between(0.5, 1)) + Vec3{ 0, 0, r.between(-0.1, 0.5) }), length * r.between(0.26, 0.42), cloud, number);
		}
	};
	double height = 0;
	if (large)
	{
		height = variant % 2 ? 9400 : 10300;
		std::vector<Vec3> trunk;
		std::vector<double> radii;
		for (int i = 0; i <= 8; ++i) { const double s = i / 8.0; trunk.push_back({ 160 * std::sin(3 * s + variant), 130 * std::sin(4 * s), -250 + (height * 0.9) * s }); radii.push_back(150 * std::pow(1 - s, 0.7) + 14); }
		radii[0] = 185;
		wood.append(taperedTube(trunk, radii, 12));
		for (int i = 0; i < 24; ++i)
		{
			const double s = 0.3 + 0.68 * i / 23, k = s * 8, turn = i * 2.4 + r.between(-0.3, 0.3), width = std::sin(PI * std::pow((s - 0.22) / 0.82, 0.75));
			const int j = std::min(7, static_cast<int>(k));
			branch(trunk[j] + (trunk[j + 1] - trunk[j]) * (k - j), normalized({ std::cos(turn), std::sin(turn), 0.25 + 0.9 * s }), 900 + 2300 * width, 58 - 40 * s, 7, 560, 68);
		}
	}
	else
	{
		height = 4700 + 250 * (variant % 4);
		const int stems = 6 + variant % 2;
		for (int n = 0; n < stems; ++n)
		{
			const double turn = 2 * PI * n / stems + r.between(-0.3, 0.3), spread = r.between(700, 1250), top = height * r.between(0.62, 0.74);
			std::vector<Vec3> path;
			for (int i = 0; i <= 5; ++i) { const double s = i / 5.0, out = 90 + spread * std::pow(s, 1.25); path.push_back({ out * std::cos(turn) + 45 * std::sin(5 * s + n), out * std::sin(turn) + 45 * std::cos(4 * s + n), -120 + top * s }); }
			wood.append(taperedTube(path, { 46, 39, 33, 28, 22, 15 }, 7));
			for (int i = 0; i < 6; ++i)
			{
				const double s = 0.46 + 0.53 * i / 5, k = s * 5, w = turn + (i % 2 ? 1 : -1) * r.between(0.3, 1.25);
				const int j = std::min(4, static_cast<int>(k));
				branch(path[j] + (path[j + 1] - path[j]) * (k - j), normalized({ std::cos(w), std::sin(w), r.between(0.45, 1.1) }), r.between(850, 1350), 15, 5, 370, 56);
			}
		}
	}
	part = a.part(Kind::TREE, large ? "Honey locust" : "Juneberry, several stems", fmt("height %.1f m", height / 1000), "Plants", "leaf", { a.mesh(wood, "bark"), a.mesh(foliage[0], "leaf"), a.mesh(foliage[1], "leaf light"), a.mesh(foliage[2], "leaf dark") });
	part->height = height;
	part->weight = large ? 1400 : 350;
	return part;
}

void Site::trees()
{
	PartDef* uplight = a.part(Kind::SITE_LIGHT, "Uplight", "spot in the ground, 9 W, 2700 K, IP 67", "1.4404", "stainless", { a.cylinder({ 0, 0, -180 }, { 0, 0, 30 }, 150, "graphite"), a.cylinder({ 0, 0, 30 }, { 0, 0, 34 }, 120, "light warm") });
	int number = 0;
	auto plant = [&](double x, double y, double ground, bool large)
	{
		a.place(tree((large ? 10 : 0) + number % (large ? 3 : 4)), frameAt(x, y, ground).turned(47 * number), site);
		light(uplight, frameAt(x + 620, y - 480, ground));
		if (!large) { light(uplight, frameAt(x - 560, y + 520, ground)); }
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
	// bench: concrete base, seat and back of wooden slats. The user looks towards +y
	std::vector<Body> b = { bx(-1200, -260, 0, 1200, 260, 400, "concrete outside"), bx(-1150, 255, 30, 1150, 262, 45, "led") };
	for (int i = 0; i < 6; ++i) { b.push_back(bx(-1180, -245 + 82.0 * i, 420, 1180, -177 + 82.0 * i, 455, "timber outside")); }
	for (double x : { -900.0, 0.0, 900.0 })
	{
		b.push_back(bx(x - 20, -240, 400, x + 20, 230, 420, "graphite"));
		b.push_back(a.tube({ { x, -235, 410 }, { x, -290, 560 }, { x, -350, 850 } }, 12, "graphite"));
	}
	for (int i = 0; i < 4; ++i) { const double z = 570 + 78.0 * i, y = -276 - 16.0 * i; b.push_back(a.extrude(a.rectangle(2360, 68), frameZX({ 0, y, z }, { 0, 0.98, 0.2 }, { 1, 0, 0 }), 28, "timber outside")); }
	PartDef* bench = a.part(Kind::BENCH, "Bench 2.4 m", "concrete base, slats of thermally treated ash, backrest", "Wood", "timber outside", b);
	bench->length = 2400;
	bench->weight = 1150;
	for (const Vec3& p : { Vec3{ -21240, -4300, -90 }, Vec3{ -21240, 1200, -90 }, Vec3{ -18520, 12500, -90 }, Vec3{ -18520, 23500, -90 }, Vec3{ -18520, 34500, -90 }, Vec3{ -18520, 45500, -90 }, Vec3{ -11000, -12220, 0 }, Vec3{ -5200, -12220, 0 }, Vec3{ 2300, -12220, 0 }, Vec3{ 9500, -12220, 0 }, Vec3{ 16000, -12220, 0 }, Vec3{ 34500, 42700, 180 }, Vec3{ 42000, 42700, 180 } })
	{
		light(bench, frameAt(p.x, p.y, SURFACE).turned(p.z));
	}

	PartDef* post = a.part(Kind::SITE_LIGHT, "Lamp post 4.8 m", "LED cylinder 48 W, 2700 K, IP 66", "S235", "graphite", { a.cylinder({ 0, 0, 0 }, { 0, 0, 14 }, 280, "graphite"), a.cylinder({ 0, 0, 14 }, { 0, 0, 4250 }, 110, "graphite"), a.cylinder({ 0, 0, 4250 }, { 0, 0, 4720 }, 104, "light warm"), a.cylinder({ 0, 0, 4720 }, { 0, 0, 4800 }, 124, "graphite") });
	post->height = 4800;
	post->weight = 65;
	for (const Pt& p : { Pt{ -11700, 7600 }, Pt{ -11700, 18000 }, Pt{ -11700, 28800 }, Pt{ -11700, 39600 }, Pt{ -11700, 50400 }, Pt{ -19600, 5400 }, Pt{ 22500, -8500 }, Pt{ 35100, -8500 }, Pt{ 47700, -8500 }, Pt{ -17500, -14800 }, Pt{ 22500, -19300 }, Pt{ 36000, -19300 }, Pt{ 49000, 5000 }, Pt{ 49000, 19000 }, Pt{ 49000, 33000 }, Pt{ 26400, 45000 }, Pt{ 26400, 56000 }, Pt{ 10000, 62500 }, Pt{ -7000, 62500 } }) { light(post, frameAt(p.x, p.y, SURFACE)); }

	PartDef* bollard = a.part(Kind::BOLLARD, "Bollard 900", "stainless steel, removable, with ring light", "1.4301", "stainless", { a.cylinder({ 0, 0, 0 }, { 0, 0, 840 }, 114), a.cylinder({ 0, 0, 840 }, { 0, 0, 852 }, 106, "led"), a.cylinder({ 0, 0, 852 }, { 0, 0, 900 }, 114) });
	bollard->height = 900;
	bollard->weight = 18;
	for (double x = 4500; x < 22000; x += 2700) { a.place(bollard, frameAt(x, -6300, SURFACE), site); }

	PartDef* bin = a.part(Kind::PLANTER, "Litter bin", "80 litres, slats of ash", "S235", "graphite", [&] { std::vector<Body> s = { a.cylinder({ 0, 0, 40 }, { 0, 0, 800 }, 400, "graphite"), a.cylinder({ 0, 0, 800 }, { 0, 0, 830 }, 450, "graphite"), a.cylinder({ 0, 0, 0 }, { 0, 0, 40 }, 340, "black") }; for (int i = 0; i < 24; ++i) { s.push_back(a.extrude(a.rectangle(18, 40), Frame{ { 0, 0, 60 } }.turned(15 * i).at(212, 0, 0), 720, "timber outside")); } return s; }());
	bin->weight = 45;
	for (const Pt& p : { Pt{ -21250, 3050 }, Pt{ -18500, 9000 }, Pt{ 12750, -12200 }, Pt{ 22700, -12200 }, Pt{ -18500, 38500 } }) { a.place(bin, frameAt(p.x, p.y, SURFACE), site); }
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
