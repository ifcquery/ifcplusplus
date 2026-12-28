#include "Facade.h"

#include <algorithm>
#include <functional>

// The roofs: the highest one with its parapet of glass, the terraces on the outer shards and on the wings, and the glass over the cracks above the hall.

namespace
{
	const char* STEEL = "S355J2";
	const char* COAT = "white";				// of the steel
	const double BALUSTRADE = 1150;
	const double CURB_0 = 345, CURB_1 = 425;	// steel sheet behind the parapet of glass

	// Side of a roof. What stands along it is made of strips with mitres at the corners, 'depth' is the distance from the plane of the glass
	struct Side
	{
		enum End { MITRE, WALL, FIRE_WALL };
		FacadeEdge e;
		End end0 = MITRE, end1 = MITRE;
		double start(double depth) const { return end0 == FIRE_WALL ? e.glass0 - JOINT : end0 == WALL ? 20 / std::sin(e.turn0) - depth / std::tan(e.turn0) : depth * std::tan(e.turn0 / 2) + 2; }
		double end(double depth) const { return e.length - (end1 == FIRE_WALL ? e.length - e.glass1 - JOINT : end1 == WALL ? 20 / std::sin(e.turn1) - depth / std::tan(e.turn1) : depth * std::tan(e.turn1 / 2) + 2); }
		Polygon strip(double d0, double d1, double x0 = -1e6, double x1 = 1e6) const
		{
			const Polygon p = { { start(d0), d0 }, { end(d0), d0 }, { end(d1), d1 }, { start(d1), d1 } };
			return clip(clip(p, { x0, 0 }, { x0, -1000 }, true), { x1, 0 }, { x1, 1000 }, true);
		}
	};

	struct Roofs
	{
		GlassShards& t;
		Author& a;

		// Strip from x0 to x1 along a side: one part, moved to its beginning so that equal pieces are the same part. layers: depth and height
		struct Layer { double d0, d1, z0, z1; const char* style; };
		void piece(const Side& s, Kind kind, const std::string& name, const std::string& description, const char* material, const char* style, const std::vector<Layer>& layers, double x0, double x1, double z, int storey)
		{
			std::vector<Body> bodies;
			double from = 1e9, to = -1e9;
			std::vector<std::pair<Polygon, Layer> > shapes;
			for (const Layer& l : layers)
			{
				const Polygon p = s.strip(l.d0, l.d1, x0, x1);
				if (p.size() < 3 || std::abs(signedArea(p)) < 500) { continue; }
				for (const Pt& q : p) { from = std::min(from, q.x); to = std::max(to, q.x); }
				shapes.push_back({ p, l });
			}
			if (shapes.empty()) { return; }
			for (auto& [p, l] : shapes)
			{
				for (Pt& q : p) { q = { std::round((q.x - from) * 10) / 10, std::round(q.y * 10) / 10 }; }
				bodies.push_back(a.extrude(a.polygon(p), frameAt(0, 0, l.z0), l.z1 - l.z0, l.style));
			}
			PartDef* part = a.part(kind, name, description, material, style, bodies);
			part->length = to - from;
			part->height = layers[0].z1 - layers[0].z0;
			part->width = layers[0].d1 - layers[0].d0;
			a.place(part, s.e.f.at(from, 0, z), storey);
		}
		void terrace(const Terrace& roof);
		void highest();
		void hallRoof(double x0, double x1, const std::function<double(double)>& y0, const std::function<double(double)>& y1, bool falls_to_y0);
	};
}

// Balustrade of glass in the plane of the facade, and the pavement on the insulation
void Roofs::terrace(const Terrace& roof)
{
	const int storey = t.storey[roof.level];
	const double z = floorLevel(roof.level);
	const std::vector<FacadeEdge> edges = facadeEdges(roof.outline);
	const size_t n = edges.size();
	std::vector<double> distance;
	for (size_t i = 0; i < n; ++i)
	{
		distance.push_back(roof.glass[i] ? 12 : edges[i].fire_wall ? 232 : TERRACE_EDGE);
		if (roof.glass[i] || edges[i].fire_wall) { continue; }
		const size_t before = (i + n - 1) % n, after = (i + 1) % n;
		auto end = [&](size_t k) { return roof.glass[k] ? Side::WALL : edges[k].fire_wall ? Side::FIRE_WALL : Side::MITRE; };
		const Side s = { edges[i], end(before), end(after) };
		for (int k = 0; k < s.e.units(); ++k)
		{
			const double x0 = k == 0 ? -1e6 : s.e.joints[k] + JOINT, x1 = k + 1 == s.e.units() ? 1e6 : s.e.joints[k + 1] - JOINT;
			piece(s, Kind::RAILING, "Glass balustrade", "2 x 12 mm laminated, in the plane of the facade, clamped at the lower end", "Laminated glass", "glass clear", { { 0, 25, JOINT, BALUSTRADE, "" }, { 26, 60, JOINT, 150, "dark frame" }, { 60, TERRACE_EDGE - 4, -6, 0, "dark frame" } }, x0, x1, z, storey);
		}
		// up to the walls at both ends
		auto margin = [&](Side::End type, double turn, bool last) { return type == Side::MITRE ? (turn > 0 ? SLAB_EDGE * std::tan(turn / 2) + 2 : (FRAME_1 + 9) * std::tan(turn / 2)) : (last ? s.e.length - std::min(s.end(FRAME_1 + 9), s.end(SLAB_EDGE)) : std::max(s.start(FRAME_1 + 9), s.start(SLAB_EDGE))); };
		placeFireStop(t, s.e, roof.level, { { margin(s.end0, s.e.turn0, false), s.e.length - margin(s.end1, s.e.turn1, true) } });
	}
	const Polygon inner = offsetPolygon(roof.outline, distance);
	std::vector<Polygon> beds;
	if (roof.level == NORTH_SHARD.top) { beds = gardenBeds(); }
	PartDef* insulation = a.part(Kind::ROOFING, "Roof build-up 100", "foam glass 90 mm in bitumen on the slab, two layers of bitumen membrane, root-proof", "Foam glass", "black", { a.extrude(a.polygon(inner), frameAt(0, 0, -BUILD_UP), 100) });
	insulation->width = 100;
	insulation->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.35 });
	a.place(insulation, frameAt(0, 0, z), storey);
	PartDef* stone = a.part(Kind::FLOORING, "Pavement on pedestals", "granite slabs 900 x 450 x 40 mm, open joints, on pedestals of 10 mm", "Granite", "granite light", { a.extrude(a.polygon(inner, beds), frameAt(0, 0, -40), 40) });
	stone->width = 40;
	stone->with({ "Pset_CoveringCommon", "FlammabilityRating", "A1fl" });
	a.place(stone, frameAt(0, 0, z), storey);
	for (const Polygon& bed : beds)
	{
		const Polygon outer = offsetPolygon(bed, { 3 }), soil = offsetPolygon(bed, { 123 });
		PartDef* rim = a.part(Kind::PLANTER, "Edge of the bed", "limestone 120 mm, seat height 420 mm", "Limestone", "limestone", { a.extrude(a.polygon(outer, { soil }), frameAt(0, 0, -50), 50 + BED) });
		a.place(rim, frameAt(0, 0, z), storey);
		PartDef* earth = a.part(Kind::SOIL, "Light substrate 410", "1100 kg/m3 when wet, on a drainage board", "Substrate", "soil", { a.extrude(a.polygon(offsetPolygon(soil, { 3 })), frameAt(0, 0, -50), 50 + BED - 60) });
		a.place(earth, frameAt(0, 0, z), storey);
	}
}

// Behind the parapet of glass: a sheet of steel with a cover up to the edge, the insulation of the roof and the exit from the plant
void Roofs::highest()
{
	const int storey = t.storey[ROOF];
	const double z = floorLevel(ROOF), top = HIGHEST - z;
	for (const FacadeEdge& e : facadeEdges(MIDDLE.outline))
	{
		const Side s = { e };
		for (int k = 0; k < s.e.units(); k += 2)
		{
			const double x0 = k == 0 ? -1e6 : s.e.joints[k] + 2, x1 = k + 2 >= s.e.units() ? 1e6 : s.e.joints[k + 2] - 2;
			piece(s, Kind::UPSTAND, "Upstand of the roof", "steel sheet on posts behind the parapet of glass, membrane up to the cover", STEEL, "galvanised", { { CURB_0, CURB_1, -BUILD_UP, top - 7, "" } }, x0, x1, z, storey);
			piece(s, Kind::COPING, "Cover of the parapet", "aluminium 6 mm, falls to the roof", ALUMINIUM, "dark frame", { { 2, CURB_1 + 15, top - 6, top, "" } }, x0, x1, z, storey);
		}
	}
	const Core& c = CORE_1;
	const double lining = 110, east = 8;		// in the east the vent pipes stand at the wall
	const Rect h = ROOF_HATCH;
	auto hatch = [&](double d) { return rect(h.x0 - d, h.y0 - d, h.x1 + d, h.y1 + d); };
	std::vector<Polygon> voids = { rect(c.x0 - lining - 3, c.y0 - lining - 3, c.x1 + east + 3, c.y1 + lining + 3), hatch(103) };
	for (const Rect& r : ROOF_DUCTS) { voids.push_back(rect(r.x0 + 45, r.y0 + 45, r.x1 - 45, r.y1 - 45)); }
	for (const Vec3& hole : SLAB_HOLES) { voids.push_back(regularPolygon(hole.z / 2 + 5, 24)); for (Pt& p : voids.back()) { p.x += hole.x; p.y += hole.y; } }
	const Profile* outline = a.polygon(offsetPolygon(MIDDLE.outline, { CURB_1 + 3 }), voids);
	PartDef* roof = a.part(Kind::ROOFING, "Roof build-up 150", "foam glass 100 mm in bitumen, two layers of bitumen membrane, protection layer, gravel 40 mm", "Foam glass", "concrete outside",
		{ a.extrude(outline, frameAt(0, 0, -BUILD_UP), 102, "insulation"), a.extrude(outline, frameAt(0, 0, -48), 8, "black"), a.extrude(outline, frameAt(0, 0, -40), 40, "concrete outside") });
	roof->width = BUILD_UP;
	roof->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.35 });
	a.place(roof, frameAt(0, 0, z), storey);
	// the walls of the core end above the roof
	const double lid = floorLevel(PLANT) + CORE_TOP + CORE_ROOF - z;
	std::vector<Polygon> vents;
	for (const Pt& p : PRESSURE_DUCTS) { vents.push_back(rect(p.x - c.x0 - PRESSURE_DUCT / 2 - 20, p.y - c.y0 - PRESSURE_DUCT / 2 - 20, p.x - c.x0 + PRESSURE_DUCT / 2 + 20, p.y - c.y0 + PRESSURE_DUCT / 2 + 20)); }
	PartDef* cover = a.part(Kind::ROOFING, "Insulation of the core 80", "foam glass with sheet steel around the head of the core", "Foam glass", "galvanised", { a.extrude(a.polygon(rect(-lining, -lining, c.x1 - c.x0 + east, c.y1 - c.y0 + lining), { rect(-3, -3, c.x1 - c.x0 + 2, c.y1 - c.y0 + 3) }), frameAt(0, 0, -BUILD_UP), BUILD_UP + lid),
		a.extrude(a.polygon(rect(-lining, -lining, c.x1 - c.x0 + east, c.y1 - c.y0 + lining), vents), frameAt(0, 0, lid), 80) });
	cover->width = 80;
	a.place(cover, frameAt(c.x0, c.y0, z), storey);
	PartDef* exit = a.part(Kind::SKYLIGHT, "Roof hatch 1000 x 1000", "insulated cover with gas springs, opens from the plant", ALUMINIUM, "dark frame",
		{ a.extrude(a.polygon(rect(-600, -600, 600, 600), { rect(-500, -500, 500, 500) }), frameAt(0, 0, -BUILD_UP), BUILD_UP + 300), a.box(-620, -620, 300, 620, 620, 380) });
	exit->width = 1000;
	exit->height = 1000;
	a.place(exit, frameAt((h.x0 + h.x1) / 2, (h.y0 + h.y1) / 2, z), storey);
	const double rise = z + 250 - floorLevel(PLANT);
	std::vector<Body> ladder;
	for (double x : { -225.0, 225.0 }) { ladder.push_back(a.box(x - 25, -8, 0, x + 25, 8, rise)); }
	for (int i = 1; i * 280.0 < rise - 60; ++i) { ladder.push_back(a.cylinder({ -217, 0, i * 280.0 }, { 217, 0, i * 280.0 }, 28)); }
	PartDef* rungs = a.part(Kind::STAIR, "Fixed ladder", "steel, galvanised, with a fall arrest rail", STEEL, "galvanised", ladder);
	rungs->height = rise;
	a.place(rungs, frameAt((h.x0 + h.x1) / 2, h.y1 - 60, floorLevel(PLANT)), t.storey[PLANT]);
}

// Roof of the hall in a crack, at the height of the floor L2. The bars lie on ledgers at the edges of the floors
void Roofs::hallRoof(double x0, double x1, const std::function<double(double)>& y0, const std::function<double(double)>& y1, bool falls_to_y0)
{
	const int storey = t.storey[L2];
	const double top = floorLevel(L2) - 10, fall = 80, reach = 48, high = 200, wide = 80;
	const Element group = a.assembly("HR", "Steel assembly", "Glass roof of the hall", frameAt(0, 0, floorLevel(L2)), storey, STEEL_FABRICATION);
	const int n = static_cast<int>(std::lround((x1 - x0) / UNIT));
	auto barAt = [&](int i) { return i == 0 ? x0 + 45 : i == n ? x1 - 45 : x0 + i * (x1 - x0) / n; };
	auto height = [&](double x, double y) { return top - fall + fall / 7000 * (falls_to_y0 ? y - y0(x) : y1(x) - y); };		// one plane: the lower side is parallel to x
	for (int i = 0; i <= n; ++i)
	{
		const double x = barAt(i), slack = wide / 2 * std::max(std::abs(y0(x + 1) - y0(x)), std::abs(y1(x + 1) - y1(x)));
		const Vec3 p = { x, y0(x) - reach + slack, height(x, y0(x)) }, q = { x, y1(x) + reach - slack, height(x, y1(x)) };
		const double l = length(q - p);
		// local: x across, y down
		const Frame f = frameZY(p, normalized(q - p), { 0, 0, 1 });
		std::vector<Body> bodies = { a.extrude(a.hollow(wide, high, 8, 12), frameAt(0, -PANE - 8 - high / 2, 0), l), a.box(-wide / 2 + 5, -PANE - 8, 0, wide / 2 - 5, -PANE, l, "black") };
		if (i > 0 && i < n) { bodies.push_back(a.box(-6, -PANE, reach + 10, 6, -3, l - reach - 10, "black")); }
		PartDef* bar = a.part(Kind::MULLION, "Glazing bar RHS 200x80x8", "steel, with the gaskets of the glass", STEEL, "dark frame", bodies);
		bar->length = l;
		a.place(bar, f, group);
	}
	for (int i = 0; i < n; ++i)
	{
		const double from = i == 0 ? x0 + 4 : barAt(i) + JOINT, to = i + 1 == n ? x1 - 4 : barAt(i + 1) - JOINT;
		const double a0 = std::max(y0(from), y0(to)) + 4, b0 = y1(from) - 4, b1 = y1(to) - 4;
		const Vec3 p = { from, a0, height(from, a0) }, q = { from, b0, height(from, b0) };
		const Vec3 v = normalized(q - p), u = { 1, 0, 0 };
		const Frame f = { p, u, v, cross(u, v) };
		const double w = to - from, l0 = b0 - a0, l1 = b1 - a0;
		const bool vent = i % 3 == 1;
		const double shorter = std::min(l0, l1);
		std::vector<Body> bodies = { a.extrude(a.polygon({ { 0, vent ? 1600.0 : 0.0 }, { std::round(w), vent ? 1600.0 : 0.0 }, { std::round(w), std::round(l1) }, { 0, std::round(l0) } }), frameAt(0, 0, -PANE), PANE) };
		PartDef* pane = a.part(Kind::GLASS_PANEL, "Roof glazing", "10 mm toughened / 16 / 2 x 8 mm laminated, Ug 1.0, g 0.25", GLASS_UNIT, "glass clear", bodies);
		pane->width = PANE;
		pane->height = shorter;
		a.place(pane, f, group);
		if (!vent) { continue; }
		PartDef* flap = a.part(Kind::SKYLIGHT, "Smoke vent 1480 x 1580", "glazed flap with electric drive, opens with the smoke detectors", ALUMINIUM, "dark frame",
			{ a.box(50, 50, -36, w - 50, 1540, -4, "glass clear"), a.box(0, 0, -PANE, w, 50, 0), a.box(0, 1540, -PANE, w, 1590, 0), a.box(0, 50, -PANE, 50, 1540, 0), a.box(w - 50, 50, -PANE, w, 1540, 0), a.box(w / 2 - 200, 60, -90, w / 2 + 200, 110, -PANE, "equipment light") });
		flap->width = w;
		flap->height = 1590;
		flap->weight = 170;
		a.place(flap, f, group);
	}
	// ledgers at the edges of the floors, and sheets that close the gap below the walls of the crack
	for (bool second : { false, true })
	{
		const auto& y = second ? y1 : y0;
		const Vec3 p = { x0, y(x0), 0 }, q = { x1, y(x1), 0 };
		const Vec3 d = second ? normalized(p - q) : normalized(q - p);		// the floor is on the right
		const Frame f = { second ? q : p, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		const double l = length(q - p), z = height(x0, y(x0)) - PANE - 8;
		PartDef* ledger = a.part(Kind::BEAM, "RHS 200x120x8", "bolted to the edge of the floor through the mineral wool, carries the glazing bars", STEEL, COAT,
			{ a.extrude(a.hollow(120, 200, 8, 12), Frame{ { 0, -reach - 62, -100 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, l) });
		ledger->length = l;
		a.place(ledger, f.at(0, 0, z), group);
		PartDef* sheet = a.part(Kind::FLASHING, "Closing sheet", "below the wall of the crack, sealed to the glass roof", "1.4301", "stainless", { a.box(4, -200, 0, l - 4, -2, 2), a.box(4, -4, -(floorLevel(L2) - 2 - height(x0, y(x0)) - 1), l - 4, -2, 0) });
		sheet->length = l;
		a.place(sheet, f.at(0, 0, floorLevel(L2) - 2), storey);
	}
}

void buildRoofs(GlassShards& t)
{
	Roofs roofs{ t, t.a };
	for (const Terrace& roof : terraces()) { roofs.terrace(roof); }
	roofs.highest();
	roofs.hallRoof(FRONT_1, REAR_0, [](double) { return NORTH_SHARD.outline[0].y; }, lowerEdge, true);
	roofs.hallRoof(FRONT_1, REAR_0, upperEdge, [](double) { return SOUTH_SHARD.outline[0].y; }, false);
}
