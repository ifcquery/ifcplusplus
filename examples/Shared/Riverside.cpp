#include "Riverside.h"

#include <algorithm>

namespace
{
	struct Neighbour
	{
		const char* name;
		double height;
		std::vector<Pt> outline;
	};
	const std::vector<Neighbour> NEIGHBOURS = {
		{ "Goerdelerring 5", 22, { { -12.6, -31.9 }, { -12.0, -32.6 }, { -11.8, -32.4 }, { -8.5, -36.3 }, { -4.5, -41.0 }, { 2.6, -49.4 }, { 3.9, -50.9 }, { 14.8, -41.3 }, { 15.0, -41.5 }, { 29.3, -29.0 }, { 29.1, -28.7 }, { 39.7, -19.4 }, { 32.0, -6.8 }, { 26.1, -10.1 }, { 18.8, -16.3 }, { 18.5, -16.0 }, { 16.9, -15.9 }, { 14.0, -18.4 }, { 14.0, -20.0 }, { 14.2, -20.3 }, { 9.7, -24.1 }, { 5.9, -20.2 } } },
		{ "Ranstädter Steinweg 1", 17, { { -12.4, 16.2 }, { -9.7, 6.3 }, { 13.6, 12.8 }, { 10.8, 22.6 } } },
		{ "Ranstädter Steinweg 3", 17, { { -35.3, 9.8 }, { -32.6, 0 }, { -9.7, 6.3 }, { -12.4, 16.2 } } },
		{ "Ranstädter Steinweg 5", 17, { { -53.3, -3.6 }, { -52.8, -5.6 }, { -32.6, 0 }, { -35.3, 9.8 }, { -55.5, 4.2 } } },
		{ "Ranstädter Steinweg 7", 17, { { -73.4, -9.2 }, { -70.7, -18.9 }, { -50.7, -13.3 }, { -52.8, -5.6 }, { -53.3, -3.6 } } },
		{ "Ranstädter Steinweg 9", 17, { { -93.4, -14.7 }, { -90.7, -24.5 }, { -70.7, -18.9 }, { -73.4, -9.2 } } },
		{ "Goerdelerring 7", 18, { { -57.1, -85.9 }, { -58.6, -87.2 }, { -58.2, -91.7 }, { -54.6, -95.9 }, { -49.4, -97.2 }, { -21.9, -73.7 }, { 4.1, -51.1 }, { 3.9, -50.9 }, { 2.6, -49.4 }, { -4.5, -41.0 }, { -8.5, -36.3 }, { -11.8, -32.4 }, { -12.0, -32.6 }, { -12.6, -31.9 }, { -13.4, -30.9 }, { -32.8, -48.3 }, { -39.8, -54.3 }, { -49.8, -63.7 }, { -45.4, -68.8 }, { -42.1, -72.6 } } },
		{ "Jacobstraße 1", 19, { { 21.9, 116.3 }, { 25.3, 111.9 }, { 31.9, 113.3 }, { 37.0, 106.5 }, { 36.3, 103.5 }, { 29.4, 96.4 }, { 24.1, 93.5 }, { 20.8, 93.9 }, { 8.3, 110.2 } } },
		{ "Ranstädter Steinweg 2", 19, { { -16.7, 78.1 }, { -11.1, 65.5 }, { 7.2, 79.3 }, { 7.8, 83.2 }, { -8.6, 104.6 }, { -23.4, 93.2 } } },
		{ "Ranstädter Steinweg 4", 17, { { -32.9, 72.5 }, { -29.3, 59.0 }, { -11.1, 65.5 }, { -16.7, 78.1 }, { -21.4, 76.0 }, { -29.8, 73.3 } } } };

	const std::vector<Pt> ELSTERMUEHLGRABEN = { { -67.8, 6.6 }, { 27.9, 33.5 }, { 45.6, 38.5 }, { 52.8, 40.4 }, { 51.5, 45.9 }, { 43.3, 43.9 }, { 26.9, 40.5 }, { 19.7, 39.0 }, { -69.0, 13.6 } };
	// new open channel of the Pleissemuehlgraben along the Goerdelerring, 10 m wide, as decided by the city in 2018. The exact line is an assumption
	const std::vector<Pt> PLEISSEMUEHLGRABEN = { { 53.2, -63.6 }, { 71.0, -27.5 }, { 88.1, 7.3 }, { 91.0, 15.5 }, { 81.5, 18.5 }, { 79.1, 11.7 }, { 62.0, -23.1 }, { 44.2, -59.2 } };

	// The following outlines are in m. Their origin is moved by 'shift' to the one of the building.
	// The block between the streets, up to the kerbs: from the crossing along the Ranstaedter Steinweg and back along the Goerdelerring
	const std::vector<Pt> KERB_NORTH = { { -24.5, 39.0 }, { -28.5, 32.0 }, { -28.5, 25.0 }, { -25.0, 18.0 }, { -18.0, 11.5 }, { 2.0, -3.5 }, { 11.3, -9.0 }, { 19.3, -11.7 }, { 35.0, -17.7 }, { 41.9, -20.4 } };
	const std::vector<Pt> KERB_EAST = { { 130.0, -47.5 }, { 176.0, -61.5 }, { 186.0, -20.0 }, { 186.0, 70.0 }, { 118.4, 108.0 }, { 92.0, 106.0 } };
	const std::vector<Pt> KERB_SOUTH = { { 67.9, 91.9 }, { 0.0, 51.5 } };
	const std::vector<Pt> OTHER_SIDE = { { -16.0, -54.0 }, { 30.0, -53.5 }, { 56.0, -52.0 }, { 100.0, -65.5 }, { 100.0, -96.0 }, { -16.0, -96.0 } };		// block on the other side of the Ranstaedter Steinweg
	const Rect STREETS = { -70, -100, 190, 125 };

	const double ROAD = -150;		// top of the asphalt
	// Along the northern wall of the new channel beside the bridge, in mm. x: upstream from the bend, y: towards the Goerdelerring
	const double BANK_0 = 3000, BANK_1 = 29000;										// stepped bank
	const double BRIDGE_X0 = 32000, BRIDGE_X1 = BRIDGE_X0 + BRIDGE_WIDTH;
	const double CHEEK = 400;		// walls at both ends of the stepped bank
	const int BANK_STEPS = 5;
	const double WALKWAY = -2300, WALKWAY_DEPTH = 2000;								// path just above the water
}

Polygon metres(const std::vector<Pt>& p)
{
	Polygon q;
	for (const Pt& c : p) { q.push_back({ 1000 * c.x, 1000 * c.y }); }
	if (signedArea(q) < 0) { std::reverse(q.begin(), q.end()); }
	return q;
}
Frame edgeFrame(const Polygon& p, size_t i)
{
	const Pt &u = p[i], &v = p[(i + 1) % p.size()];
	const Vec3 d = normalized({ v.x - u.x, v.y - u.y, 0 });
	return { { u.x, u.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
}
double edgeLength(const Polygon& p, size_t i) { const Pt &u = p[i], &v = p[(i + 1) % p.size()]; return std::hypot(v.x - u.x, v.y - u.y); }
Polygon inPlan(const Frame& f, const Rect& r)
{
	Polygon p;
	for (const Pt& c : rect(r.x0, r.y0, r.x1, r.y1)) { const Vec3 v = f.point({ c.x, c.y, 0 }); p.push_back({ v.x, v.y }); }
	return p;
}
double heightAt(const Pt& p, const Pt& q, double x) { return p.y + (q.y - p.y) * (x - p.x) / (q.x - p.x); }

Riverside::Riverside(Building& building, int ground_floor, const Pt& outline_shift, Pt (*map)(double, double), double x_plaza, double x_ring, double y_ihk)
	: Outdoor(building, ground_floor, 88), plaza_end(x_plaza), ring_end(x_ring), ihk_south(y_ihk), shift(outline_shift), from_map(map)
{
	kerb_north = shifted(KERB_NORTH);
	kerb_east = shifted(KERB_EAST);
	kerb_south = shifted(KERB_SOUTH);
	other_side = shifted(OTHER_SIDE);
	river = mapped(PLEISSEMUEHLGRABEN);
	elster = mapped(ELSTERMUEHLGRABEN);
	bank_frame = edgeFrame(river, 6);
	auto outside = [&](const char* ifc_class, const char* type, const char* prefix, const char* set, int flags, const char* quantities, int cost) { return a.addKind({ ifc_class, type, prefix, set, flags, quantities, cost, ClashGroup::OUTSIDE }); };
	quay = outside("IfcWall", "RETAININGWALL", "QW", "Pset_WallCommon", KindInfo::EXTERNAL, "Qto_WallBaseQuantities", 565);
	water = outside("IfcGeographicElement", "USERDEFINED", "WA", "", 0, "", 0);
	neighbour = outside("IfcBuildingElementProxy", "ELEMENT", "NB", "Pset_BuildingElementProxyCommon", 0, "", 0);
	deck = outside("IfcSlab", "USERDEFINED", "BD", "Pset_SlabCommon", KindInfo::LOAD_BEARING | KindInfo::EXTERNAL, "Qto_SlabBaseQuantities", 531);
}

Polygon Riverside::mapped(const std::vector<Pt>& p) const
{
	Polygon q;
	for (const Pt& c : p) { q.push_back(from_map(c.x, c.y)); }
	if (signedArea(q) < 0) { std::reverse(q.begin(), q.end()); }
	return q;
}

PartDef* Riverside::solid(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Region>& regions, double z0, double z1)
{
	std::vector<Body> bodies;
	for (const Region& r : regions) { bodies.push_back(a.extrude(a.polygon(r.outline, r.voids), Frame{}, z1 - z0)); }
	PartDef* part = a.part(kind, name, description, material, style, bodies);
	part->width = z1 - z0;
	a.place(part, frameAt(0, 0, z0), site);
	return part;
}

// ---- rivers -------------------------------------------------------------------------------------------------------
// Railing on the coping. The bars are 116 mm apart
void Riverside::railing(const Frame& edge, double from, double to)
{
	if (to - from < 300) { return; }
	const int n = static_cast<int>(std::ceil((to - from) / 1600));
	const double l = (to - from) / n, height = 1100;
	const std::vector<Body> post = { bx(-30, -6, 0, 30, 6, height - 43, "graphite"), bx(-60, -45, 0, 60, 45, 10, "graphite") };
	std::vector<Body> bodies = post;
	bodies.insert(bodies.end(), { bx(30, -5, 90, l - 30, 5, 110, "graphite"), bx(30, -5, height - 90, l - 30, 5, height - 70, "graphite"),
		a.tube({ { 2, 0, height - 21 }, { l - 2, 0, height - 21 } }, 21, "stainless") });
	const int bars = static_cast<int>(std::ceil(l / 128)) - 1;
	for (int i = 1; i <= bars; ++i) { const double x = i * l / (bars + 1); bodies.push_back(bx(x - 6, -6, 110, x + 6, 6, height - 90, "graphite")); }
	PartDef* part = a.part(Kind::RAILING, fmt("Railing at the water %.2f m", l / 1000), "flat steel posts, bars 12 mm, stainless handrail", "S235", "graphite", bodies);
	part->height = height;
	part->length = l;
	for (int i = 0; i < n; ++i) { a.place(part, edge.at(from + i * l, 0, SURFACE), site); }
	PartDef* last = a.part(Kind::RAILING, "End post of the railing", "flat steel 60 x 12", "S235", "graphite", post);
	last->height = height - 43;
	last->length = 60;
	a.place(last, edge.at(to, 0, SURFACE), site);
}

// End of the open water: wall with an opening, and the first 4.5 m of the covered channel
void Riverside::culvert(const Frame& edge, double width, double corner_0, double corner_1, const std::string& name)
{
	const int n = width > 7000 ? 2 : 1;
	const double pier = 500, opening = (width - (n + 1) * pier) / n, top = -900, depth = 4500;
	const double coping = SURFACE - COPING;
	std::vector<Polygon> voids;
	for (int i = 0; i < n; ++i) { const double x = pier + i * (opening + pier); voids.push_back(rect(x, RIVER_BED, x + opening, top)); }
	// seen from the water: x along the edge, the wall stands behind it
	std::vector<Body> bodies = { a.extrude(a.polygon(rect(0, QUAY_FOOT, width, coping), voids), Frame{ { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, QUAY, "limestone") };
	for (const Polygon& mitre : { Polygon{ { 0, 0 }, { corner_0, -QUAY }, { 0, -QUAY } }, Polygon{ { width, 0 }, { width, -QUAY }, { corner_1, -QUAY } } }) { bodies.push_back(a.extrude(a.polygon(mitre), frameAt(0, 0, QUAY_FOOT), coping - QUAY_FOOT, "limestone")); }
	bodies.push_back(bx(0, -QUAY - depth, top, width, -QUAY, top + 300));
	bodies.push_back(bx(0, -QUAY - depth, QUAY_FOOT, width, -QUAY, RIVER_BED));
	for (int i = 0; i <= n; ++i) { const double x = i * (opening + pier); bodies.push_back(bx(x, -QUAY - depth, RIVER_BED, x + pier, -QUAY, top)); }
	bodies.push_back(bx(pier, -QUAY - depth, RIVER_BED, width - pier, -QUAY - depth + 20, top, "black"));
	PartDef* part = a.part(quay, "Culvert of the " + name, "the river continues below the street", "C35/45", "concrete outside", bodies);
	part->width = QUAY;
	part->length = width;
	part->height = coping - QUAY_FOOT;
	a.place(part, edge, site);
	std::vector<Body> inside;
	for (int i = 0; i < n; ++i) { const double x = pier + i * (opening + pier); inside.push_back(bx(x, -QUAY - depth + 20, RIVER_BED, x + opening, 0, WATER)); }
	a.place(a.part(water, "Water in the culvert", name, "Water", "river", inside), edge, site);
}

void Riverside::channel(const std::string& name, const Polygon& p, const std::vector<size_t>& portals, const std::vector<std::pair<size_t, std::vector<QuayPart> > >& special)
{
	const Polygon outer = offsetPolygon(p, { -QUAY });
	solid(Kind::SUBBASE, "River bed", "gravel 200 mm on clay, " + name, "Gravel", "pebbles", { { p, {} } }, RIVER_BED - 200, RIVER_BED);
	solid(water, name, fmt("water, 1.0 m deep, level %.2f m below the ground floor", -WATER / 1000), "Water", "river", { { p, {} } }, RIVER_BED, WATER);
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Frame edge = edgeFrame(p, i), back = edge.inverse();
		const double length = edgeLength(p, i), coping = SURFACE - COPING;
		const Vec3 o0 = back.point({ outer[i].x, outer[i].y, 0 }), o1 = back.point({ outer[(i + 1) % p.size()].x, outer[(i + 1) % p.size()].y, 0 });
		const bool portal = std::count(portals.begin(), portals.end(), i) > 0;
		if (portal) { culvert(edge, length, o0.x, o1.x, name); }
		std::vector<QuayPart> parts = { { 0, length, coping, true } };
		for (const auto& [index, list] : special) { if (index == i) { parts = list; } }
		for (const QuayPart& q : parts)
		{
			// at the corners both walls meet in a mitre
			const bool first = q.from <= 0, last = q.to >= length;
			auto outline = [&](double overhang) { return Polygon{ { first ? 0 : q.from, 0 }, { first ? o0.x : q.from, -QUAY }, { last ? o1.x : q.to, -QUAY }, { last ? length : q.to, 0 }, { last ? length - (o1.x - length) * overhang / QUAY : q.to, overhang }, { first ? -o0.x * overhang / QUAY : q.from, overhang } }; };
			auto extruded = [&](Polygon s, double z0, double z1)
			{
				if (signedArea(s) < 0) { std::reverse(s.begin(), s.end()); }
				return a.extrude(a.polygon(withoutStraightCorners(s)), frameAt(0, 0, z0), z1 - z0);
			};
			if (!portal)
			{
				Polygon s = outline(0);
				s.resize(4);
				PartDef* wall = a.part(quay, "River wall 500", "concrete with a face of sandstone", "C35/45", "limestone", { extruded(s, QUAY_FOOT, q.top) });
				wall->width = QUAY;
				wall->length = q.to - q.from;
				wall->height = q.top - QUAY_FOOT;
				a.place(wall, edge, site);
			}
			if (!q.coping) { continue; }
			PartDef* stones = a.part(Kind::KERB, "Coping 540x150", "granite, set in mortar", "Granite", "granite light", { extruded(outline(40), coping, SURFACE) });
			stones->width = QUAY + 40;
			stones->length = q.to - q.from;
			a.place(stones, edge, site);
			railing(edge.at(0, -QUAY / 2, 0), first ? (o0.x > -1 ? o0.x / 2 : 0) + 80 : q.from + 60, last ? length + std::min(0.0, o1.x - length) / 2 - 80 : q.to - 60);
		}
	}
	for (const Polygon& piece : convexPieces(offsetPolygon(p, { -QUAY - 5 }))) { stone.add(piece); ground.add(piece); }
}

// Big steps to sit on, with a stair at both ends, down to a path just above the water
void Riverside::bank(const Frame& f0, double first, double last)
{
	const double stair = 2400, coping = SURFACE - COPING;
	const double rise = (SURFACE - WALKWAY) / BANK_STEPS, tread = (BANK_DEPTH - WALKWAY_DEPTH) / (BANK_STEPS - 1);
	const double x0 = first + CHEEK, x1 = last - CHEEK, s0 = x0 + stair, s1 = x1 - stair;
	auto along = [&](const Polygon& yz, double from, double to, const std::string& style) { Polygon p = yz; if (signedArea(p) < 0) { std::reverse(p.begin(), p.end()); } return a.extrude(a.polygon(p), Frame{ { from, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, to - from, style); };
	auto steps = [&](int risers, double from, double to)
	{
		Polygon p;
		const int n = risers - 1;
		const double h = (SURFACE - WALKWAY) / risers, d = (BANK_DEPTH - WALKWAY_DEPTH) / n;
		for (int i = 0; i < n; ++i) { p.push_back({ -BANK_DEPTH + i * d, SURFACE - (i + 1) * h }); p.push_back({ -BANK_DEPTH + (i + 1) * d, SURFACE - (i + 1) * h }); }
		p.push_back({ -WALKWAY_DEPTH, WALKWAY });
		p.push_back({ -WALKWAY_DEPTH, WALKWAY - 500 });
		p.push_back({ -BANK_DEPTH, SURFACE - h - 500 });
		return along(p, from, to, "concrete outside");
	};
	std::vector<Body> bodies = { steps(BANK_STEPS, s0, s1), steps(14, x0, s0), steps(14, s1, x1), along({ { -WALKWAY_DEPTH, WALKWAY }, { 0, WALKWAY }, { 0, QUAY_FOOT }, { -600, QUAY_FOOT }, { -600, WALKWAY - 500 }, { -WALKWAY_DEPTH, WALKWAY - 500 } }, x0, x1, "concrete outside") };
	bodies.push_back(bx(x0, -BANK_DEPTH - 400, SURFACE - rise - 500, x1, -BANK_DEPTH, coping, "concrete outside"));
	PartDef* part = a.part(quay, "Stepped bank", fmt("%d steps of %.0f mm to sit on, two stairs with 14 risers of %.0f mm, path 2 m wide at the water", BANK_STEPS - 1, rise, (SURFACE - WALKWAY) / 14), "C35/45", "concrete outside", bodies);
	part->length = x1 - x0;
	part->height = SURFACE - QUAY_FOOT;
	part->width = BANK_DEPTH;
	a.place(part, f0, site);
	PartDef* edge = a.part(Kind::KERB, "Upper step", "granite, 400 mm wide", "Granite", "granite light", { bx(0, 0, 0, x1 - x0, 400, COPING) });
	edge->length = x1 - x0;
	edge->width = 400;
	a.place(edge, f0.at(x0, -BANK_DEPTH - 400, coping), site);

	// seats of wood on some of the steps, with a line of light below the front edge
	const double seat = 2900;
	std::vector<Body> slats;
	for (int i = 0; i < 6; ++i) { slats.push_back(bx(0, 20 + i * 82.0, 25, seat, 90 + i * 82.0, 65, "timber outside")); }
	for (double x : { 200.0, seat / 2, seat - 200 }) { slats.push_back(bx(x - 25, 30, 0, x + 25, 490, 25, "graphite")); }
	PartDef* bench = a.part(Kind::BENCH, "Seat on the steps", "slats of thermally treated ash", "Wood", "timber outside", slats);
	bench->length = seat;
	PartDef* line = a.part(Kind::SITE_LIGHT, "Step light", "LED profile below the edge of a step, 6 W/m, 2700 K, IP 67", "Aluminium", "stainless", { bx(0, 0, 0, seat, 14, 20, "led") });
	const int columns = static_cast<int>((s1 - s0) / (seat + 500));
	const double pitch = (s1 - s0) / columns;
	for (int i = 0; i < columns; ++i)
	{
		for (int k = 0; k + 1 < BANK_STEPS; ++k)
		{
			const double y = -BANK_DEPTH + (k + 1) * tread, z = SURFACE - (k + 1) * rise, x = s0 + i * pitch + (pitch - seat) / 2;
			light(line, f0.at(x, y, z - 40));
			if ((i + k) % 2 == 0) { a.place(bench, f0.at(x, y - 540, z), site); }
		}
	}
	// walls at both ends, with railings. Handrails at the stairs
	PartDef* cheek = a.part(quay, "End wall of the stepped bank", "concrete with a face of sandstone", "C35/45", "limestone", { bx(0, 0, QUAY_FOOT, CHEEK, BANK_DEPTH + 400, coping), bx(0, 0, coping, CHEEK, BANK_DEPTH + 400, SURFACE, "granite light") });
	cheek->width = CHEEK;
	cheek->length = BANK_DEPTH + 400;
	cheek->height = SURFACE - QUAY_FOOT;
	const double slope = (SURFACE - WALKWAY) / (BANK_DEPTH - WALKWAY_DEPTH);
	auto at = [&](double y, double h) { return Vec3{ 0, y, std::min(SURFACE, SURFACE - (y + BANK_DEPTH) * slope) + h }; };
	std::vector<Body> rail = { a.tube({ at(-BANK_DEPTH - 250, 900), at(-BANK_DEPTH, 900), at(-WALKWAY_DEPTH, 900) }, 21) };
	for (int i : { 0, 4, 8, 12 }) { const double y = -BANK_DEPTH + (i + 0.5) * (BANK_DEPTH - WALKWAY_DEPTH) / 13; rail.push_back(a.tube({ at(y, 900), { 0, y, SURFACE - (i + 1) * (SURFACE - WALKWAY) / 14 + 1 } }, 17)); }
	PartDef* handrail = a.part(Kind::HANDRAIL, "Handrail at the river", "42.4 mm on posts", "1.4301", "stainless", rail);
	handrail->length = std::hypot(BANK_DEPTH - WALKWAY_DEPTH, SURFACE - WALKWAY);
	for (double x : { first, last - CHEEK })
	{
		a.place(cheek, f0.at(x, -BANK_DEPTH - 400, 0), site);
		railing(Frame{ f0.point({ x + CHEEK / 2, -BANK_DEPTH - 400, 0 }), f0.y, -f0.x, f0.z }, 60, BANK_DEPTH + 340);
	}
	for (double x : { x0 + 120, s1 + 60 }) { a.place(handrail, f0.at(x, 0, 0), site); }
	const Polygon area = inPlan(f0, { first - 5, -BANK_DEPTH - 405, last + 5, 0 });
	stone.add(area);
	ground.add(area);
}

void Riverside::bridge(const Frame& edge, double x)
{
	const Frame at = edge.at(x, -QUAY, 0);
	const double w = BRIDGE_WIDTH, l = 10000 + 2 * QUAY, top = SURFACE - 40;
	std::vector<Body> bodies = { bx(0, 0, top - 180, w, l, top, "concrete outside") };
	for (double x : { 500.0, w / 2, w - 500 }) { bodies.push_back(bx(x - 150, 0, SURFACE - BRIDGE_DECK, x + 150, l, SURFACE - BRIDGE_DECK + 20, "steel plate")); bodies.push_back(bx(x - 7, 0, SURFACE - BRIDGE_DECK + 20, x + 7, l, top - 200, "steel plate")); bodies.push_back(bx(x - 150, 0, top - 200, x + 150, l, top - 180, "steel plate")); }
	PartDef* part = a.part(deck, "Bridge deck", "composite bridge: three welded girders of 210 mm and a slab of 180 mm, for deliveries and the fire brigade, 12 t axle load to be proved", "C35/45", "concrete outside", bodies);
	part->width = w;
	part->length = l;
	a.place(part, at, site);
	PartDef* surface = a.part(Kind::PAVING, "Surface of the bridge", "mastic asphalt 40 mm", "Asphalt", "asphalt", { bx(200, 0, 0, w - 200, l, 40) });
	surface->width = 40;
	a.place(surface, at.at(0, 0, top), site);
	PartDef* kerb = a.part(Kind::KERB, "Edge of the bridge", "granite 200 x 40 mm, with the railing", "Granite", "granite light", { bx(0, 0, 0, 200, l, 40) });
	kerb->width = 200;
	kerb->length = l;
	for (double x : { 0.0, w - 200 })
	{
		a.place(kerb, at.at(x, 0, top), site);
		railing(Frame{ at.point({ x + 100, 0, 0 }), at.y, -at.x, at.z }, 60, l - 60);
	}
}

void Riverside::rivers()
{
	// the edges of the channels are numbered like the points in the lists at the top of this file, their direction is kept: the water is on the left
	const double coping = SURFACE - COPING, length = edgeLength(river, 6), opposite = edgeLength(river, 0);
	auto across = [&](double x) { return edgeFrame(river, 0).inverse().point(bank_frame.point({ x, 10000, 0 })).x; };		// both walls are not exactly parallel
	const double b0 = across(BRIDGE_X1) - 5, b1 = across(BRIDGE_X0) + 5;
	channel("Pleissemuehlgraben", river, { 3, 7 }, {
		{ 6, { { 0, BANK_0, coping, true }, { BANK_1, BRIDGE_X0, coping, true }, { BRIDGE_X0, BRIDGE_X1, SURFACE - BRIDGE_DECK, false }, { BRIDGE_X1, length, coping, true } } },
		{ 0, { { 0, b0, coping, true }, { b0, b1, SURFACE - BRIDGE_DECK, false }, { b1, opposite, coping, true } } } });
	channel("Elstermuehlgraben", elster, { 3, 8 }, {});
	bank(bank_frame, BANK_0, BANK_1);
	bridge(bank_frame, BRIDGE_X0);
}

// ---- plaza and streets --------------------------------------------------------------------------------------------
std::vector<Polygon> Riverside::plazaPieces() const
{
	std::vector<Pt> outline = kerb_north;
	const Pt corner = { plaza_end, heightAt(kerb_north.back(), kerb_east.front(), plaza_end) }, ring = { ring_end, heightAt(kerb_south.front(), kerb_east.back(), ring_end) };
	for (const Pt& p : { corner, Pt{ plaza_end, ihk_south }, Pt{ ring_end, ihk_south }, ring, kerb_south[0], kerb_south[1] }) { outline.push_back(p); }
	return convexPieces(metres(outline));
}

void Riverside::outlinesOfNeighbours()
{
	for (const Neighbour& n : NEIGHBOURS) { for (const Polygon& p : convexPieces(mapped(n.outline))) { stone.add(p); ground.add(p); } }
}

void Riverside::underPaving()
{
	const std::vector<Polygon> inside = plazaPieces();
	auto layer = [&](const std::string& name, const std::string& description, const std::string& style, const Obstacles& without, double z0, double z1)
	{
		std::vector<Region> regions;
		for (const Polygon& p : inside) { for (const Polygon& q : without.rest(p)) { regions.push_back({ q, {} }); } }
		solid(Kind::SUBBASE, name, description, "Gravel", style, regions, z0, z1);
	};
	layer("Subbase 350", "crushed stone 0/45, compacted, frost protection", "gravel", ground, UNDER_BEDDING - SUBBASE, UNDER_BEDDING);
	layer("Bedding 45", "grit 2/5", "gravel", stone, UNDER_BEDDING, UNDER_STONE);
}

void Riverside::streets(const std::vector<Pt>& lawn)
{
	// ---- the rest of the block: yards and pavements around the neighbours, with the northern channel as a slot
	const Polygon outer = offsetPolygon(elster, { -QUAY });
	std::vector<Pt> yard = { { plaza_end, ihk_south } };
	const double end = 1000 * plaza_end;
	yard.push_back({ plaza_end, heightAt(outer[1], outer[0], end) / 1000 });
	yard.push_back({ outer[0].x / 1000, outer[0].y / 1000 });
	yard.push_back({ outer[8].x / 1000, outer[8].y / 1000 });
	yard.push_back({ plaza_end, heightAt(outer[7], outer[8], end) / 1000 });
	yard.push_back({ plaza_end, heightAt(kerb_north.back(), kerb_east.front(), plaza_end) });
	yard.insert(yard.end(), kerb_east.begin(), kerb_east.end());
	yard.push_back({ ring_end, heightAt(kerb_south.front(), kerb_east.back(), ring_end) });
	yard.push_back({ ring_end, ihk_south });
	solid(Kind::PAVING, "Paving of the yards", "concrete slabs, schematic", "C30/37", "granite mid", { { metres(yard), {} } }, SURFACE - 150, SURFACE);
	solid(Kind::GRASS, "Lawn in the yard", "schematic", "Plants", "lawn", { { metres(lawn), {} } }, SURFACE, 45);
	const Polygon other = metres(other_side);
	solid(Kind::PAVING, "Pavement on the other side", "concrete slabs, schematic", "C30/37", "granite mid", { { other, {} } }, SURFACE - 150, SURFACE);

	// ---- kerbs and roads
	std::vector<Pt> block = kerb_north;
	block.insert(block.end(), kerb_east.begin(), kerb_east.end());
	block.insert(block.end(), kerb_south.begin(), kerb_south.end());
	const Polygon inner = metres(block), kerb = offsetPolygon(inner, { -150 }), other_kerb = offsetPolygon(other, { -150 });
	PartDef* stones = solid(Kind::KERB, "Kerb 150", "granite, 135 mm above the road", "Granite", "granite light", { { kerb, { inner } }, { other_kerb, { other } } }, ROAD - 240, SURFACE);
	stones->width = 150;
	const Rect s = { 1000 * (STREETS.x0 + shift.x), 1000 * (STREETS.y0 + shift.y), 1000 * (STREETS.x1 + shift.x), 1000 * (STREETS.y1 + shift.y) };
	PartDef* road = solid(Kind::PAVING, "Road", "asphalt, schematic: the lanes are not surveyed", "Asphalt", "asphalt", { { rect(s.x0, s.y0, s.x1, s.y1), { kerb, other_kerb } } }, ROAD - 240, ROAD);
	road->layers = { { "Asphalt", 40, "Surface" }, { "Asphalt", 200, "Base" } };

	// lanes, parallel to the kerbs
	std::vector<Body> paint;
	auto lane = [&](const Pt& p, const Pt& q, double distance, double from, double to, bool dashed)
	{
		const Vec3 d = normalized({ q.x - p.x, q.y - p.y, 0 });
		const Frame at = { { 1000 * p.x, 1000 * p.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		for (double x = from; x < to; x += dashed ? 9000 : to - from) { paint.push_back(a.extrude(a.rectangle(dashed ? 3000 : to - from, 120), at.at(x + (dashed ? 1500 : (to - from) / 2), distance, 0), 3)); }
	};
	const Pt ring_0 = kerb_south[1], ring_1 = kerb_south[0], north_0 = kerb_north.back(), north_1 = kerb_east[0];
	for (double y : { 3500.0, 7000.0 }) { lane(ring_0, ring_1, y, -14000, 100000, true); lane(ring_0, ring_1, y + 13500, -14000, 90000, true); }
	for (double y : { 10500.0, 13500.0 }) { lane(ring_0, ring_1, y, -14000, 95000, false); }
	for (double y : { -3500.0, -7000.0 }) { lane(north_0, north_1, y, -12000, 110000, true); lane(north_0, north_1, y - 13000, 0, 110000, true); }
	for (double y : { -10500.0, -13000.0 }) { lane(north_0, north_1, y, -6000, 110000, false); }
	// crossings for pedestrians
	auto crossing = [&](const Pt& p, const Pt& q, double length)
	{
		const Vec3 d = normalized({ q.x - p.x, q.y - p.y, 0 });
		const Frame at = { { 1000 * (p.x + shift.x), 1000 * (p.y + shift.y), 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		for (double x = 700; x < length; x += 1000) { paint.push_back(a.extrude(a.rectangle(500, 4000), at.at(x, 0, 0), 3)); }
	};
	crossing({ -20.0, 41.5 }, { -31.0, 62.0 }, 24000);
	crossing({ -28.7, 27.0 }, { -60.0, 22.0 }, 26000);
	crossing({ -4.0, 0.8 }, { -22.0, -25.0 }, 30000);
	PartDef* marks = a.part(Kind::PAVING, "Road markings", "schematic", "Plastic", "white", paint);
	marks->width = 3;
	a.place(marks, frameAt(0, 0, ROAD), site);
}

void Riverside::treesAtTheRing()
{
	// tree pits in the pavement along the Goerdelerring: the row of trees stays
	const double pit = 800;
	PartDef* frame = a.part(Kind::KERB, "Tree pit 1.6 x 1.6 m", "steel frame, gravel as mulch", "S235", "corten", { a.extrude(a.polygon(rect(-pit, -pit, pit, pit), { rect(-pit + 12, -pit + 12, pit - 12, pit - 12) }), frameAt(0, 0, UNDER_BEDDING - SUBBASE), SURFACE + 5 - UNDER_BEDDING + SUBBASE), bx(-pit + 12, -pit + 12, UNDER_BEDDING - SUBBASE, pit - 12, pit - 12, SURFACE - 20, "bark") });
	int number = 0;
	for (double x = -37000; x < 27000; x += 8600)
	{
		const Frame at = bank_frame.at(x, 13350, 0);
		a.place(frame, at, site);
		a.place(flora.tree(10 + number % 3), at.at(0, 0, SURFACE - 20).turned(61 * number), site);
		++number;
		const Polygon p = inPlan(at, { -pit - 5, -pit - 5, pit + 5, pit + 5 });
		stone.add(p);
		ground.add(p);
	}
}

void Riverside::neighbours()
{
	const double foot = SURFACE;
	for (const Neighbour& n : NEIGHBOURS)
	{
		const Polygon outline = mapped(n.outline);
		PartDef* part = a.part(neighbour, n.name, fmt("neighbouring building as a block, height of %.0f m estimated", n.height), "Clay", "neighbour", { a.extrude(a.polygon(outline), frameAt(0, 0, foot), n.height * 1000 - foot) });
		part->height = n.height * 1000;
		a.place(part, Frame{}, site, n.name);
	}
}
