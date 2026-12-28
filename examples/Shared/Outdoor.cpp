#include "Outdoor.h"

#include <algorithm>

std::vector<Polygon> Obstacles::rest(const Polygon& convex) const
{
	std::vector<Polygon> pieces = { convex };
	const Rect box = bounds(convex);
	for (size_t i = 0; i < polygons.size(); ++i)
	{
		if (!boxes[i].overlaps(box)) { continue; }
		std::vector<Polygon> rest;
		for (Polygon p : pieces)
		{
			const Polygon& o = polygons[i];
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

void Outdoor::pavingField(double x0, double y0, bool dark, int variant, const Obstacles& obstacles, const std::vector<Polygon>& inside)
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
			const Polygon slab = rect(x0 + r.x0, y0 + r.y0, x0 + r.x1, y0 + r.y1);
			std::vector<Polygon> pieces = inside.empty() ? obstacles.rest(slab) : std::vector<Polygon>{};
			for (const Polygon& area : inside)
			{
				Polygon p = slab;
				for (size_t k = 0; k < area.size() && p.size() > 2; ++k) { p = clip(p, area[k], area[(k + 1) % area.size()], true); }
				if (p.size() < 3) { continue; }
				const std::vector<Polygon> rest = obstacles.rest(p);
				pieces.insert(pieces.end(), rest.begin(), rest.end());
			}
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
}

void Outdoor::bed(const Bed& b)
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
		return;
	}
	const int nx = std::max(1, static_cast<int>((net.x1 - net.x0) / 1300)), ny = std::max(1, static_cast<int>((net.y1 - net.y0) / 1300));
	for (int i = 0; i < nx; ++i)
	{
		for (int k = 0; k < ny; ++k)
		{
			// drifts: neighbouring patches often have the same plants
			const double wave = std::sin(0.9 * i + b.r.x0 * 0.001) + std::sin(0.55 * k + b.r.y0 * 0.0013) + random.between(-0.5, 0.5);
			const int kind = wave > 0.8 ? 1 : wave > 0 ? 0 : wave > -0.8 ? 2 : 3;
			const double turn = 90 * random.below(4);
			a.place(flora.planting(b.edge == Edge::STONE_WALL ? 1 : kind + 4 * random.below(2)), frameAt(net.x0 + (i + 0.5) * (net.x1 - net.x0) / nx, net.y0 + (k + 0.5) * (net.y1 - net.y0) / ny, soil).turned(turn), site);
		}
	}
}

PartDef* Outdoor::uplight()
{
	PartDef* part = a.part(Kind::SITE_LIGHT, "Uplight", "spot in the ground, 9 W, 2700 K, IP 67", "1.4404", "stainless", { a.cylinder({ 0, 0, -180 }, { 0, 0, 30 }, 150, "graphite"), a.cylinder({ 0, 0, 30 }, { 0, 0, 34 }, 120, "light warm") });
	return part;
}

PartDef* Outdoor::bench()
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
	PartDef* part = a.part(Kind::BENCH, "Bench 2.4 m", "concrete base, slats of thermally treated ash, backrest", "Wood", "timber outside", b);
	part->length = 2400;
	part->weight = 1150;
	return part;
}

PartDef* Outdoor::lampPost()
{
	PartDef* part = a.part(Kind::SITE_LIGHT, "Lamp post 4.8 m", "LED cylinder 48 W, 2700 K, IP 66", "S235", "graphite", { a.cylinder({ 0, 0, 0 }, { 0, 0, 14 }, 280, "graphite"), a.cylinder({ 0, 0, 14 }, { 0, 0, 4250 }, 110, "graphite"), a.cylinder({ 0, 0, 4250 }, { 0, 0, 4720 }, 104, "light warm"), a.cylinder({ 0, 0, 4720 }, { 0, 0, 4800 }, 124, "graphite") });
	part->height = 4800;
	part->weight = 65;
	return part;
}

PartDef* Outdoor::bollard()
{
	PartDef* part = a.part(Kind::BOLLARD, "Bollard 900", "stainless steel, removable, with ring light", "1.4301", "stainless", { a.cylinder({ 0, 0, 0 }, { 0, 0, 840 }, 114), a.cylinder({ 0, 0, 840 }, { 0, 0, 852 }, 106, "led"), a.cylinder({ 0, 0, 852 }, { 0, 0, 900 }, 114) });
	part->height = 900;
	part->weight = 18;
	return part;
}

PartDef* Outdoor::litterBin()
{
	PartDef* part = a.part(Kind::PLANTER, "Litter bin", "80 litres, slats of ash", "S235", "graphite", [&] { std::vector<Body> s = { a.cylinder({ 0, 0, 40 }, { 0, 0, 800 }, 400, "graphite"), a.cylinder({ 0, 0, 800 }, { 0, 0, 830 }, 450, "graphite"), a.cylinder({ 0, 0, 0 }, { 0, 0, 40 }, 340, "black") }; for (int i = 0; i < 24; ++i) { s.push_back(a.extrude(a.rectangle(18, 40), Frame{ { 0, 0, 60 } }.turned(15 * i).at(212, 0, 0), 720, "timber outside")); } return s; }());
	part->weight = 45;
	return part;
}
