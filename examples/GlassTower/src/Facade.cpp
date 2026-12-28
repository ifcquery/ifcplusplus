#include "Facade.h"

#include <algorithm>

// The envelope below the crowns: unitised glass walls, one unit is 1.5 m wide and one storey high. The glass covers the ceilings and ends at a narrow
// aluminium band in front of each floor. The ground floor has doors, and glass canopies stand in front of both ends of the hall.

const char* const ALUMINIUM = "Aluminium, natural anodised";
const char* const GLASS_UNIT = "Insulating glass unit";

namespace
{
	double turnAngle(const Pt& a, const Pt& b, const Pt& c)
	{
		return std::atan2((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x), (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y));
	}

	class Facade
	{
	public:
		explicit Facade(GlassTower& tower) : t(tower), a(tower.a), random(21) {}
		void build();

	private:
		void storey(int level);
		void wall(int level, const FacadeEdge& e);
		void canopy(double x0, double x1);
		void place(PartDef* part, double thickness, double height, const Frame& f, In where) { part->width = thickness; part->length = height; a.place(part, f, where); }

		GlassTower& t;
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
		const Pt &u = p[i], &v = p[(i + 1) % n];
		const Vec3 d = normalized({ v.x - u.x, v.y - u.y, 0 });
		FacadeEdge e;
		e.f = { { u.x, u.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		e.length = std::hypot(v.x - u.x, v.y - u.y);
		e.turn0 = turnAngle(p[(i + n - 1) % n], u, v);
		e.turn1 = turnAngle(u, v, p[(i + 2) % n]);
		e.units = std::max(1, static_cast<int>(std::lround(e.length / UNIT)));
		// the glass goes up to the corner, the frames behind it end at the corner post
		auto glass = [](double turn) { return turn > 0 ? FRAME_0 * std::tan(turn / 2) + 6 : 8; };
		auto frame = [](double turn) { return turn > 0 ? std::max(50.0, FRAME_1 * std::tan(turn / 2)) + 4 : MULLION; };
		e.glass0 = glass(e.turn0);
		e.glass1 = e.length - glass(e.turn1);
		e.frame0 = frame(e.turn0);
		e.frame1 = e.length - frame(e.turn1);
		edges.push_back(e);
	}
	return edges;
}

void placeCornerPost(GlassTower& t, const FacadeEdge& edge, double z, double height, In where, const std::vector<Cut>& cuts)
{
	Author& a = t.a;
	const double turn = edge.turn0;
	Body body;
	if (turn < 0)
	{
		body = a.box(-FRAME_1, 0, 0, 0, FRAME_1, height);
	}
	else
	{
		// narrow between the edges of the glass, wide between the frames. The other wall is mirrored at the bisector
		const double g = edge.glass0 - 3, e = edge.frame0 - 2, tangent = FRAME_1 * std::tan(turn / 2);
		const Vec3 d = { -std::cos(turn), std::sin(turn), 0 }, inward = { d.y, -d.x, 0 };
		const auto other = [&](double u, double v) { return Pt{ d.x * u + inward.x * v, d.y * u + inward.y * v }; };
		body = a.extrude(a.polygon({ { 0, 0 }, { g, 0 }, { g, FRAME_0 }, { e, FRAME_0 }, { e, FRAME_1 }, { tangent, FRAME_1 }, other(e, FRAME_1), other(e, FRAME_0), other(g, FRAME_0), other(g, 0) }), Frame{}, height);
	}
	body.cuts = cuts;
	PartDef* post = a.part(Kind::MULLION, "Corner post", fmt("aluminium profile with thermal break, %.0f degrees", 180 - turn * 180 / PI), ALUMINIUM, "dark frame", { body });
	post->length = height;
	a.place(post, edge.f.at(0, 0, z), where);
}

WallBody wallPolygon(Author& a, Polygon p, double y0, double y1, const std::string& style)
{
	const Rect r = bounds(p);
	for (Pt& q : p) { q = { std::round((q.x - r.x0) * 10) / 10, std::round((q.y - r.y0) * 10) / 10 }; }
	return { a.extrude(a.polygon(p), Frame{ { 0, y1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, y1 - y0, style), r.x0, r.y0 };
}

void Facade::wall(int level, const FacadeEdge& e)
{
	const bool ground = level == L1, bridge = e.turn0 < 0 && e.turn1 < 0;
	const int storey = t.storey[level];
	const double H = storeyHeight(level), bottom = ground ? 30 : BAND / 2, top = H + BAND / 2, ceiling = ceilingHeight(level);
	const Frame f = e.f.at(0, 0, floorLevel(level));
	const Element curtain = a.group(Kind::CURTAIN_WALL, ground ? "Glass facade of the ground floor" : bridge ? "Glass facade of the bridge" : "Glass facade", fmt("unitised, triple glazing, unit 1.5 m x %.2f m", H / 1000), f, storey, CURTAIN_WALL_PROPERTIES);
	const std::vector<double> joints = ground ? std::vector<double>{ bottom, 2600, H - BAND / 2 } : std::vector<double>{ bottom, H - BAND / 2 };
	auto isDoor = [&](int k)
	{
		if (!ground) { return false; }
		if (bridge) { return true; }		// both ends of the hall
		const Vec3 middle = e.f.point({ (k + 0.5) * e.module(), 0, 0 });
		return std::any_of(std::begin(FACADE_DOORS), std::end(FACADE_DOORS), [&](const Pt& p) { return std::hypot(p.x - middle.x, p.y - middle.y) < 700; });
	};

	for (int k = 0; k <= e.units; ++k)
	{
		if (e.post(k)) { continue; }
		const double length = top - bottom - 10;
		std::vector<Body> bodies = { a.extrude(a.hollow(MULLION, FRAME_1 - FRAME_0, ground ? 8 : 3, 0), frameAt(0, (FRAME_0 + FRAME_1) / 2, 0), length) };
		if (k > 0 && k < e.units) { bodies.push_back(a.box(-6, 4, 0, 6, FRAME_0, length, "black")); }		// gasket in the joint
		PartDef* part = a.part(Kind::MULLION, "Mullion 60x150", ground ? "aluminium profile with thermal break and steel core" : "aluminium profile with thermal break, two halves", ALUMINIUM, "dark frame", bodies);
		part->length = length;
		a.place(part, f.at(e.mullion(k), 0, bottom + 5), curtain);
	}
	for (int k = 0; k < e.units; ++k)
	{
		const double x0 = k == 0 ? e.glass0 : k * e.module() + 8, x1 = k == e.units - 1 ? e.glass1 : (k + 1) * e.module() - 8;
		const double m0 = k == 0 ? e.frame0 : e.mullion(k) + MULLION / 2, m1 = k == e.units - 1 ? e.frame1 : e.mullion(k + 1) - MULLION / 2, w = m1 - m0;
		const bool door = isDoor(k);
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			if (i == 0 && door)
			{
				PartDef* leaf = entranceDoor(a);
				const double jamb = (w - leaf->width) / 2;
				PartDef* strip = a.part(Kind::MULLION, "Door jamb", "aluminium profile between the mullion and the door", ALUMINIUM, "dark frame", { a.box(0, 0, 0, jamb, 90, 2570) });
				strip->length = 2570;
				a.place(leaf, f.at((m0 + m1) / 2, FRAME_0, 0), curtain);
				for (double x : { m0, m1 - jamb }) { a.place(strip, f.at(x, FRAME_0 + 5, 0), curtain); }
				continue;
			}
			const double z0 = joints[i] + (i == 0 ? 0 : 8), z1 = joints[i + 1] - (i + 2 == joints.size() ? 0 : 8);
			PartDef* pane = a.part(Kind::GLASS_PANEL, "Triple glazing", ground ? "laminated outside, Ug 0.6, low iron" : "8 / 12 / 6 / 12 / 8 mm, Ug 0.6, g 0.30", GLASS_UNIT, ground ? "glass clear" : "glass facade", { a.box(0, 0, 0, x1 - x0, 40, z1 - z0) });
			place(pane, 40, z1 - z0, f.at(x0, 0, z0), curtain);
			if (i == 0) { t.daylight[level] += (x1 - x0) * (ceiling - z0) * 1e-6; }
		}
		std::vector<double> transoms = { bottom + 30, ceiling, H + 70 };
		if (door) { transoms.front() = 2600; }
		else if (ground) { transoms.push_back(2600); }
		for (double z : transoms)
		{
			PartDef* part = a.part(Kind::TRANSOM, "Transom 50x150", "aluminium profile with thermal break", ALUMINIUM, "dark frame",
				{ a.extrude(a.hollow(FRAME_1 - FRAME_0, 50, 3, 0), Frame{ { 0, (FRAME_0 + FRAME_1) / 2, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, w) });
			part->length = w;
			a.place(part, f.at(m0, 0, z), curtain);
		}
		// behind the glass above the ceiling, and behind the band in front of the floor
		const double s0 = ceiling + 28, s1 = H + 42;
		PartDef* box = a.part(Kind::SPANDREL, "Shadow box", "aluminium sheet behind the glass, mineral wool 110 mm, steel back pan", "Aluminium", "shadow box",
			{ a.box(m0 - x0 + 3, 74, 0, m1 - x0 - 3, 77, s1 - s0), a.box(m0 - x0 + 3, 77, 0, m1 - x0 - 3, 190, s1 - s0, "insulation"), a.box(m0 - x0 + 3, 190, 0, m1 - x0 - 3, 192, s1 - s0, "galvanised"), a.box(0, 2, H - BAND / 2 + 6 - s0, x1 - x0, 40, H + BAND / 2 - 6 - s0, "dark frame") });
		box->weight = w * (s1 - s0) * 1e-6 * 38;
		place(box, 118, s1 - s0, f.at(x0, 0, s0), curtain);
		if (!ground && !bridge)
		{
			// roller blind. At a corner the blinds of both walls must not meet
			auto margin = [&](double turn, double frame) { return turn > 0 ? std::max(frame, (FRAME_1 + 100) * std::tan(turn / 2)) + 8 : frame + 10; };
			const double b0 = k == 0 ? margin(e.turn0, m0) : m0 + 10, b1 = k == e.units - 1 ? e.length - margin(e.turn1, e.length - m1) : m1 - 10;
			const double drop = random.next() < 0.12 ? 300 * (1 + random.below(6)) : 0;
			std::vector<Body> bodies = { a.box(0, 0, -80, b1 - b0, 80, 0, "dark frame") };
			if (drop > 0)
			{
				bodies.push_back(a.box(15, 38, -80 - drop, b1 - b0 - 15, 40, -80, "fabric sand"));
				bodies.push_back(a.box(15, 32, -100 - drop, b1 - b0 - 15, 46, -80 - drop, "dark frame"));
			}
			a.place(a.part(Kind::BLIND, "Roller blind", drop > 0 ? fmt("lowered by %.0f mm", drop) : "open", "Fabric", "fabric sand", bodies), f.at(b0, FRAME_1 + 15, ceiling - 30), curtain);
		}
	}
	// band in front of the floor above, in pieces of three units with a mitre at the corners
	const double depth = 60, behind = -2;
	const int pieces = (e.units + 2) / 3;
	for (int i = 0; i < pieces; ++i)
	{
		const double from = i * 3 * e.module() + (i > 0 ? 3 : 0), to = i + 1 < pieces ? (i + 1) * 3 * e.module() - 3 : e.length;
		const double k0 = i == 0 ? std::tan(e.turn0 / 2) : 0, k1 = i + 1 == pieces ? std::tan(e.turn1 / 2) : 0;		// change of the length for each mm outwards
		PartDef* band = a.part(Kind::CLADDING, "Floor band 200x60", "aluminium profile in front of the floor", ALUMINIUM, "aluminium",
			{ a.extrude(a.polygon({ { -k0 * depth, -depth }, { to - from + k1 * depth, -depth }, { to - from - k1 * behind, behind }, { k0 * behind, behind } }), Frame{}, BAND) });
		band->weight = (to - from) / 1000 * 6.5;
		place(band, 4, to - from, f.at(from, 0, H - BAND / 2), curtain);
	}
	// mineral wool between the slab edge and the facade
	if (!ground)
	{
		auto margin = [](double turn, double at) { return at * std::tan(turn / 2) + (turn > 0 ? 2 : 0); };
		const double y0 = FRAME_1 + 9, y1 = SLAB_EDGE, x0 = margin(e.turn0, e.turn0 > 0 ? y1 : y0), x1 = e.length - margin(e.turn1, e.turn1 > 0 ? y1 : y0);
		const int n = static_cast<int>(std::ceil((x1 - x0) / 9000));
		for (int i = 0; i < n; ++i)
		{
			PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and facade, EI 120", "Mineral wool", "insulation", { a.box(0, y0, -BUILD_UP - SLAB, (x1 - x0) / n, y1, -BUILD_UP) });
			stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
			place(stop, SLAB, (x1 - x0) / n, f.at(x0 + i * (x1 - x0) / n, 0, 0), storey);
		}
	}
}

void Facade::storey(int level)
{
	const double bottom = level == L1 ? 30 : BAND / 2, top = storeyHeight(level) + BAND / 2;
	for (const FacadeEdge& e : facadeEdges(t.glass[level]))
	{

		// the walls of the winter garden are in Crown.cpp, also its corner with this wall
		const bool crown = level == L18 && e.f.o.y > GAP_1 - 1;
		if (crown && e.f.point({ e.length, 0, 0 }).y > GAP_1 - 1) { continue; }

		wall(level, e);
		if (!crown) { placeCornerPost(t, e, floorLevel(level) + bottom + 5, top - bottom - 10, t.storey[level]); }
	}
}

// Glass roof between the prisms in front of the doors of the hall, bolted to the mullions on both sides
void Facade::canopy(double x0, double x1)
{
	const double z = 3300, y0 = GAP_0 + 4, y1 = GAP_1 - 4;
	const Element group = a.assembly("CAN", "Steel assembly", "Entrance canopy", frameAt(0, 0, z), t.storey[L1], STEEL_FABRICATION);
	PartDef* beam = a.part(Kind::BEAM, "RHS 120x60x5", "canopy beam, bolted through the joint of the glass", "S355J2", "dark frame",
		{ a.extrude(a.hollow(60, 120, 5, 8), Frame{ { 0, 0, -60 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }.at(0, 0, -(y1 - y0) + 12), y1 - y0 - 24), a.box(-50, 0, -140, 50, 12, 20, "steel plate"), a.box(-50, y1 - y0 - 12, -140, 50, y1 - y0, 20, "steel plate") });
	beam->length = y1 - y0;
	PartDef* light = a.part(Kind::LIGHT, "Light strip 2500", "LED profile below the canopy beam, 14 W/m, 3000 K, IP 65", "Aluminium", "dark frame", { a.box(-20, 220, -145, 20, 2720, -120), a.box(-15, 225, -147, 15, 2715, -145, "led") });
	light->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SURFACE" });
	const int n = static_cast<int>(std::lround((x1 - x0) / UNIT));
	for (int i = 0; i <= n; ++i)
	{
		const double x = x0 + i * UNIT + (i == 0 && x0 > 20000 ? 90 : i == n && x1 < 20000 ? -90 : i == 0 ? 60 : i == n ? -60 : 0);		// clear of the wall with the doors, and behind the corner
		a.place(beam, frameAt(x, y0, z), group);
		a.place(light, frameAt(x, y0, z), t.storey[L1]);
	}
	for (int i = 0; i < n; ++i)
	{
		const double from = x0 + i * UNIT + (i == 0 && x0 > 20000 ? 70 : 5), to = x0 + (i + 1) * UNIT - (i + 1 == n && x1 < 20000 ? 70 : 5);
		PartDef* pane = a.part(Kind::CANOPY_GLASS, "Canopy glass", "2 x 10 mm laminated, partly toughened", "Laminated glass", "glass clear", { a.box(0, 20, 0, to - from, y1 - y0 - 20, 21) });
		pane->width = 21;
		a.place(pane, frameAt(from, y0, z + 4), group);
	}
}

void Facade::build()
{
	for (int level = L1; level < PLANT; ++level) { storey(level); }
	canopy(HIGH_PRISM[2].x, BRIDGE_0);
	canopy(BRIDGE_1, LOW_PRISM[0].x);
}

void buildFacade(GlassTower& t)
{
	Facade(t).build();
}
