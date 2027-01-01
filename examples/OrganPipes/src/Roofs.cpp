#include "Facade.h"
#include "Plants.h"

#include <algorithm>
#include <stdexcept>

// The roofs: a round garden on each pipe that ends below the highest one, and the highest roof with its parapet of glass

namespace
{
	const double BALUSTRADE = 1150, TERRACE_EDGE = 230;
	const double PLANTER = 600;					// height of the beds
	const double CURB_0 = 345, CURB_1 = 425;	// steel sheet behind the parapet of glass

	Polygon circle(const Pt& c, double r, int n)
	{
		Polygon p = regularPolygon(r, n);
		for (Pt& q : p) { q.x += c.x; q.y += c.y; }
		return p;
	}

	struct Roofs
	{
		OrganPipes& t;
		Author& a;
		Plants flora;
		int number = 0;

		// strip along one side of a roof
		void piece(const FacadeEdge& e, const Polygon& shape, Kind kind, const std::string& name, const std::string& text, const char* material, const char* style, double z0, double z1, double z, int storey)
		{
			Polygon p = shape;
			if (p[1].x - p[0].x < 60 || p[2].x - p[3].x < 60) { return; }
			for (Pt& q : p) { q = { std::round(q.x * 10) / 10, std::round(q.y * 10) / 10 }; }
			PartDef* part = a.part(kind, name, text, material, style, { a.extrude(a.polygon(p), frameAt(0, 0, z0), z1 - z0) });
			part->length = e.length;
			part->height = z1 - z0;
			part->width = p[2].y - p[1].y;
			a.place(part, e.f.at(0, 0, z), storey);
		}
		Polygon floorOf(const Terrace& roof, const std::vector<FacadeEdge>& edges) const;
		void terrace(const Terrace& roof);
		void garden(const Pt& middle, double radius, double z, int storey);
		void highest();
	};
}

void Roofs::garden(const Pt& c, double radius, double z, int storey)
{
	const Frame at = frameAt(c.x, c.y, z);
	PartDef* rim = a.part(Kind::PLANTER, "Round bed", fmt("limestone 120 mm, diameter %.1f m", radius / 500), "Limestone", "limestone", { a.extrude(a.polygon(regularPolygon(radius, 48), { regularPolygon(radius - 120, 48) }), frameAt(0, 0, -50), 50 + PLANTER) });
	a.place(rim, at, storey);
	PartDef* earth = a.part(Kind::SOIL, "Light substrate 590", "1100 kg/m3 when wet, on a drainage board", "Substrate", "soil", { a.extrude(a.polygon(regularPolygon(radius - 123, 48)), frameAt(0, 0, -50), PLANTER - 10) });
	a.place(earth, at, storey);
	const double top = PLANTER - 60, inner = radius - 160;
	// a maple with shrubs in a ring around it, only shrubs on the small roofs
	const bool tree = radius > 2400;
	if (tree) { a.place(flora.maple(number % 3), at.at(0, 0, top).turned(70 * number), storey); }
	else { a.place(flora.azalea(1), at.at(0, 0, top), storey); }
	const double ring = inner - 500;
	const int n = static_cast<int>(2 * PI * ring / 1050);
	for (int k = 0; k < n && ring > (tree ? 1100 : 900); ++k) { a.place(flora.azalea(k % 2), at.turned(360.0 * k / n).at(ring, 0, top), storey); }
	++number;
}

// Floor of a terrace: between the inner side of its edge and the glass of the higher pipes. The two lines meet at very small angles, so they are cut with each other
Polygon Roofs::floorOf(const Terrace& roof, const std::vector<FacadeEdge>& edges) const
{
	std::vector<double> distance;
	for (const FacadeEdge& e : edges) { distance.push_back(e.fire_wall ? WALL_1 + 12 : TERRACE_EDGE); }
	const Polygon edge = offsetPolygon(t.glass[roof.level - 1], distance), glass = offsetPolygon(t.glass[roof.level], { -12 });
	const size_t n = edge.size(), m = glass.size();
	size_t first = 0;
	while (std::hypot(edges[first].p.x - roof.outline[0].x, edges[first].p.y - roof.outline[0].y) > 1) { ++first; }
	struct Crossing { size_t i, k; double s; Pt p; };
	std::vector<Crossing> crossings;
	// one side before and after the free ones: the lines may cross there
	for (size_t i = first + n - 1; i < first + n + roof.free_edges + 1; ++i)
	{
		const Pt &a = edge[i % n], &b = edge[(i + 1) % n];
		for (size_t k = 0; k < m; ++k)
		{
			const Pt &c = glass[k], &d = glass[(k + 1) % m];
			const double cross = (b.x - a.x) * (d.y - c.y) - (b.y - a.y) * (d.x - c.x);
			if (std::abs(cross) < 1e-6) { continue; }
			const double s = ((c.x - a.x) * (d.y - c.y) - (c.y - a.y) * (d.x - c.x)) / cross, u = ((c.x - a.x) * (b.y - a.y) - (c.y - a.y) * (b.x - a.x)) / cross;
			if (s >= 0 && s < 1 && u >= 0 && u < 1) { crossings.push_back({ i, k, i + s, { a.x + s * (b.x - a.x), a.y + s * (b.y - a.y) } }); }
		}
	}
	std::sort(crossings.begin(), crossings.end(), [](const Crossing& a, const Crossing& b) { return a.s < b.s; });
	// the longest part outside of the higher pipes
	Polygon best;
	for (size_t c = 0; c + 1 < crossings.size(); ++c)
	{
		const Crossing &from = crossings[c], &to = crossings[c + 1];
		Polygon p = { from.p };
		for (size_t i = from.i + 1; i <= to.i; ++i) { p.push_back(edge[i % n]); }
		p.push_back(to.p);
		for (size_t k = to.k; k != from.k; k = (k + m - 1) % m) { p.push_back(glass[k]); }
		if (p.size() > best.size()) { best = p; }
	}
	if (best.empty()) { throw std::runtime_error("terrace without a floor"); }
	return best;
}

// Balustrade of glass in the plane of the facade, and the pavement on the insulation
void Roofs::terrace(const Terrace& roof)
{
	const int storey = t.storey[roof.level];
	const double z = floorLevel(roof.level);
	const Polygon& higher = t.glass[roof.level];
	const std::vector<FacadeEdge> edges = facadeEdges(t.glass[roof.level - 1]);
	const size_t n = edges.size();
	size_t first = 0;
	while (std::hypot(edges[first].p.x - roof.outline[0].x, edges[first].p.y - roof.outline[0].y) > 1) { ++first; }
	for (size_t i = first; i < first + roof.free_edges; ++i)
	{
		const FacadeEdge& e = edges[i % n];
		if (e.fire_wall) { continue; }
		// up to the glass of the higher pipes
		auto strip = [&](double d0, double d1, double space)
		{
			Polygon p = { { e.fire0 ? e.start(0, space) : d0 * e.k0() + space, d0 }, { 0, d0 }, { 0, d1 }, { e.fire0 ? e.start(0, space) : d1 * e.k0() + space, d1 } };
			p[1].x = e.fire1 ? e.end(0, space) : e.length - d0 * e.k1() - space;
			p[2].x = e.fire1 ? e.end(0, space) : e.length - d1 * e.k1() - space;
			auto near = [&](const Pt& q) { const Vec3 v = e.f.point({ q.x, q.y, 0 }); return behind(higher, v.x, v.y) > -14; };
			while (p[0].x < p[1].x && (near(p[0]) || near(p[3]))) { p[0].x += 10; p[3].x += 10; }
			while (p[0].x < p[1].x && (near(p[1]) || near(p[2]))) { p[1].x -= 10; p[2].x -= 10; }
			return p;
		};
		piece(e, strip(0, 25, JOINT), Kind::RAILING, "Glass balustrade", "2 x 12 mm laminated, in the plane of the facade, clamped at the lower end", "Laminated glass", "glass clear", JOINT, BALUSTRADE, z, storey);
		piece(e, strip(26, 60, 1), Kind::RAILING, "Clamping profile", "aluminium, holds the glass balustrade", ALUMINIUM, "light frame", JOINT, 150, z, storey);
		piece(e, strip(60, TERRACE_EDGE - 4, 1), Kind::FLASHING, "Edge of the terrace", "aluminium sheet up to the pavement", ALUMINIUM, "light frame", -6, 0, z, storey);
	}
	const Polygon inner = floorOf(roof, edges);
	std::vector<Polygon> beds;
	// the largest bed with a path of 1.5 m around it
	const Rect box = bounds(inner);
	double space = 0;
	Pt middle;
	for (double x = box.x0; x < box.x1; x += 100) { for (double y = box.y0; y < box.y1; y += 100) { const double d = behind(inner, x, y); if (d > space) { space = d; middle = { x, y }; } } }
	const double radius = std::floor(std::min(space - 1500, 3000.0) / 50) * 50;
	if (radius >= 700)
	{
		beds.push_back(circle(middle, radius + 3, 48));
		garden(middle, radius, z, storey);
	}
	PartDef* insulation = a.part(Kind::ROOFING, "Roof build-up 100", "foam glass 90 mm in bitumen on the slab, two layers of bitumen membrane, root-proof", "Foam glass", "black", { a.extrude(a.polygon(inner), frameAt(0, 0, -BUILD_UP), 100) });
	insulation->width = 100;
	insulation->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.35 });
	a.place(insulation, frameAt(0, 0, z), storey);
	PartDef* stone = a.part(Kind::FLOORING, "Pavement on pedestals", "granite slabs 40 mm, open joints, on pedestals of 10 mm", "Granite", "granite light", { a.extrude(a.polygon(inner, beds), frameAt(0, 0, -40), 40) });
	stone->width = 40;
	stone->with({ "Pset_CoveringCommon", "FlammabilityRating", "A1fl" });
	a.place(stone, frameAt(0, 0, z), storey);
}

// Behind the parapet of glass: a sheet of steel with a cover up to the edge, the insulation of the roof and the exit from the plant
void Roofs::highest()
{
	const int storey = t.storey[ROOF];
	const double z = floorLevel(ROOF), top = HIGHEST - z;
	for (const FacadeEdge& e : facadeEdges(t.glass[ROOF]))
	{
		piece(e, e.strip(CURB_0, CURB_1, 2), Kind::UPSTAND, "Upstand of the roof", "steel sheet on posts behind the parapet of glass, membrane up to the cover", "S355J2", "galvanised", -BUILD_UP, top - 7, z, storey);
		piece(e, e.strip(2, CURB_1 + 15, 2), Kind::COPING, "Cover of the parapet", "aluminium 6 mm, falls to the roof", ALUMINIUM, "light frame", top - 6, top, z, storey);
	}
	const Rect h = ROOF_HATCH;
	const Profile* outline = a.polygon(offsetPolygon(t.glass[ROOF], { CURB_1 + 3 }), { rect(h.x0 - 103, h.y0 - 103, h.x1 + 103, h.y1 + 103) });
	PartDef* roof = a.part(Kind::ROOFING, "Roof build-up 150", "foam glass 100 mm in bitumen, two layers of bitumen membrane, protection layer, gravel 40 mm", "Foam glass", "concrete outside",
		{ a.extrude(outline, frameAt(0, 0, -BUILD_UP), 102, "insulation"), a.extrude(outline, frameAt(0, 0, -48), 8, "black"), a.extrude(outline, frameAt(0, 0, -40), 40, "concrete outside") });
	roof->width = BUILD_UP;
	roof->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.35 });
	a.place(roof, frameAt(0, 0, z), storey);
	PartDef* exit = a.part(Kind::SKYLIGHT, "Roof hatch 1000 x 1000", "insulated cover with gas springs, opens from the plant", ALUMINIUM, "light frame",
		{ a.extrude(a.polygon(rect(-600, -600, 600, 600), { rect(-500, -500, 500, 500) }), frameAt(0, 0, -BUILD_UP), BUILD_UP + 300), a.box(-620, -620, 300, 620, 620, 380) });
	exit->width = 1000;
	exit->height = 1000;
	a.place(exit, frameAt((h.x0 + h.x1) / 2, (h.y0 + h.y1) / 2, z), storey);
	const double rise = z + 250 - floorLevel(PLANT);
	std::vector<Body> ladder;
	for (double x : { -225.0, 225.0 }) { ladder.push_back(a.box(x - 25, -8, 0, x + 25, 8, rise)); }
	for (int i = 1; i * 280.0 < rise - 60; ++i) { ladder.push_back(a.cylinder({ -217, 0, i * 280.0 }, { 217, 0, i * 280.0 }, 28)); }
	PartDef* rungs = a.part(Kind::STAIR, "Fixed ladder", "steel, galvanised, with a fall arrest rail", "S355J2", "galvanised", ladder);
	rungs->height = rise;
	a.place(rungs, frameAt((h.x0 + h.x1) / 2, h.y1 - 60, floorLevel(PLANT)), t.storey[PLANT]);
}

void buildRoofs(OrganPipes& t)
{
	Roofs roofs{ t, t.a, Plants(t.a) };
	for (const Terrace& roof : terraces()) { roofs.terrace(roof); }
	roofs.highest();
}
