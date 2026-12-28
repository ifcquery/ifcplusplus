#include "Facade.h"

#include <algorithm>

// The envelope: panes from floor to floor, bonded to frames behind them, with joints of 16 mm and nothing in front of the glass.
// The vertical joints have the same places on all floors. They are counted from the sharp edges.

const char* const ALUMINIUM = "Aluminium, dark anodised";
const char* const GLASS_UNIT = "Insulating glass unit";

namespace
{
	const double WALL_0 = 20, WALL_1 = 220;		// fire wall against an existing block: distance from the boundary

	double turnAngle(const Pt& a, const Pt& b, const Pt& c)
	{
		return std::atan2((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x), (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y));
	}

	bool same(const Pt& a, const Pt& b) { return std::hypot(a.x - b.x, a.y - b.y) < 1; }
	bool atNeighbour(const Pt& a, const Pt& b) { return (same(a, WING_N[1]) && same(b, WING_N[2])) || (same(a, WING_S[1]) && same(b, WING_S[2])); }

	// The joints of the sides of the shards are counted from here
	struct Grid { Pt origin, on; double shift = 0; };
	const std::vector<Grid>& grids()
	{
		static const std::vector<Grid> all = [] {
			std::vector<Grid> g;
			// shifted, so that the first pane at a sharp edge is wide
			for (const auto& [s, shift] : { std::make_pair(&NORTH_SHARD, 0.0), std::make_pair(&MIDDLE, 900.0), std::make_pair(&SOUTH_SHARD, 750.0) }) { g.push_back({ s->outline[0], s->outline[1], shift }); g.push_back({ s->outline[0], s->outline[2], shift }); }
			g.push_back({ MIDDLE.outline[1], MIDDLE.outline[2] });
			return g;
		}();
		return all;
	}

	class Facade
	{
	public:
		explicit Facade(GlassShards& shards) : t(shards), a(shards.a), random(21) {}
		void build();

	private:
		void storey(int level);
		void wall(int level, const FacadeEdge& e);
		void fireWall(int level, const FacadeEdge& e);
		void place(PartDef* part, double thickness, double height, const Frame& f, In where) { part->width = thickness; part->length = height; a.place(part, f, where); }

		GlassShards& t;
		Author& a;
		Random random;
	};
}

double FacadeEdge::mullion(int k) const
{
	if (k == 0) { return corner0 == STRAIGHT ? 0 : frame0 - MULLION / 2; }
	if (k == units()) { return corner1 == STRAIGHT ? length : frame1 + MULLION / 2; }
	return joints[k];
}

std::vector<FacadeEdge> facadeEdges(const Polygon& p)
{
	std::vector<FacadeEdge> edges;
	const size_t n = p.size();
	for (size_t i = 0; i < n; ++i)
	{
		const Pt &before = p[(i + n - 1) % n], &u = p[i], &v = p[(i + 1) % n], &after = p[(i + 2) % n];
		const Vec3 d = normalized({ v.x - u.x, v.y - u.y, 0 });
		FacadeEdge e;
		e.f = { { u.x, u.y, 0 }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		e.length = std::hypot(v.x - u.x, v.y - u.y);
		e.turn0 = turnAngle(before, u, v);
		e.turn1 = turnAngle(u, v, after);
		e.fire_wall = atNeighbour(u, v);
		auto corner = [](double turn, bool neighbour) { return neighbour ? FacadeEdge::FIRE_WALL : std::abs(turn) < 0.002 ? FacadeEdge::STRAIGHT : turn < 0 ? FacadeEdge::CONCAVE : turn > 2 ? FacadeEdge::SHARP : FacadeEdge::CONVEX; };
		e.corner0 = corner(e.turn0, atNeighbour(before, u));
		e.corner1 = corner(e.turn1, atNeighbour(v, after));
		auto glass = [](FacadeEdge::Corner c, double turn)
		{
			if (c == FacadeEdge::FIRE_WALL) { return (WALL_1 + 10 + FRAME_1 * std::abs(std::cos(turn))) / std::sin(turn) + JOINT; }
			return c == FacadeEdge::CONVEX || c == FacadeEdge::SHARP ? FRAME_0 * std::tan(turn / 2) + 6 : JOINT;
		};
		auto frame = [&](FacadeEdge::Corner c, double turn)
		{
			if (c == FacadeEdge::FIRE_WALL) { return glass(c, turn) - JOINT + MULLION; }
			if (c == FacadeEdge::SHARP) { return FRAME_1 * std::tan(turn / 2) + 110; }
			return c == FacadeEdge::CONVEX ? std::max(50.0, FRAME_1 * std::tan(turn / 2)) + 4 : c == FacadeEdge::STRAIGHT ? MULLION / 2 : MULLION;
		};
		e.glass0 = glass(e.corner0, e.turn0);
		e.glass1 = e.length - glass(e.corner1, e.turn1);
		e.frame0 = frame(e.corner0, e.turn0);
		e.frame1 = e.length - frame(e.corner1, e.turn1);
		// joints
		e.joints = { 0 };
		bool found = false;
		for (const Grid& g : grids())
		{
			const double l = std::hypot(g.on.x - g.origin.x, g.on.y - g.origin.y), gx = (g.on.x - g.origin.x) / l, gy = (g.on.y - g.origin.y) / l;
			auto away = [&](const Pt& q) { return std::abs((q.x - g.origin.x) * gy - (q.y - g.origin.y) * gx); };
			if (away(u) > 1 || away(v) > 1) { continue; }
			std::vector<double> at;
			const double s0 = (u.x - g.origin.x) * gx + (u.y - g.origin.y) * gy, s1 = (v.x - g.origin.x) * gx + (v.y - g.origin.y) * gy;
			for (double joint = std::floor(std::min(s0, s1) / UNIT) * UNIT + g.shift; joint < std::max(s0, s1); joint += UNIT)
			{
				const double s = std::abs(joint - s0), sharp = std::min(s0, s1) < 1 && g.shift > 0 ? 1000 : 600;		// the first pane at a sharp edge is wide
				if ((joint - s0) * (s1 - s0) > 0 && s > (s0 < s1 ? sharp : 600) && s < e.length - (s0 < s1 ? 610 : sharp)) { at.push_back(s); }
			}
			std::sort(at.begin(), at.end());
			e.joints.insert(e.joints.end(), at.begin(), at.end());
			found = true;
			break;
		}
		if (std::abs(u.x - REAR) < 1 && std::abs(v.x - REAR) < 1)
		{
			// the walls between the outer shards and the rear bridges end at a mullion, the units on both sides of it are equal
			double from = 0;
			std::vector<double> ends = { e.length };
			for (double y : { NORTH_SHARD.outline[0].y, SOUTH_SHARD.outline[0].y }) { const double s = (y - u.y) / (v.y - u.y) * e.length; if (s > 100 && s < e.length - 100) { ends.insert(ends.begin(), s); } }
			for (double to : ends)
			{
				const double y = u.y + (from + to) / 2 * (v.y > u.y ? 1 : -1), length = to - from;
				const int units = static_cast<int>(length < 4000 ? std::ceil(length / UNIT) : std::round(length / UNIT));
				const bool bridge = y > NORTH_SHARD.outline[0].y && y < SOUTH_SHARD.outline[0].y;
				if (bridge) { for (double at : { (length - UNIT) / 2, (length + UNIT) / 2 }) { e.joints.push_back(from + at); } }		// space for a door in the middle
				else { for (int k = 1; k < units; ++k) { e.joints.push_back(from + k * length / units); } }
				if (to < e.length) { e.joints.push_back(to); }
				from = to;
			}
		}
		else if (!found)
		{
			const int units = std::max(1, static_cast<int>(std::lround(e.length / UNIT)));
			for (int k = 1; k < units; ++k) { e.joints.push_back(k * e.length / units); }
		}
		e.joints.push_back(e.length);
		edges.push_back(e);
	}
	return edges;
}

Body cornerLite(Author& a, const FacadeEdge& e, bool end, double x, double height)
{
	const double k = std::tan((end ? e.turn1 : e.turn0) / 2), blade = ((end ? e.corner1 : e.corner0) == FacadeEdge::SHARP ? 40 : 8) + 1, g = end ? e.length - e.glass1 : e.glass0;
	Polygon p = { { blade, 0 }, { g, 0 }, { g, LITE } };
	if (LITE * k + 1 > blade + 1) { p.push_back({ LITE * k + 1, LITE }); p.push_back({ blade, (blade - 1) / k }); }
	else { p.push_back({ blade, LITE }); }
	for (Pt& q : p) { q = { std::round(((end ? e.length - q.x : q.x) - x) * 10) / 10, std::round(q.y * 10) / 10 }; }
	if (end) { std::reverse(p.begin(), p.end()); }
	return a.extrude(a.polygon(p), Frame{}, height);
}

void placeCorner(GlassShards& t, const FacadeEdge& e, double z, double height, In where)
{
	if (e.corner0 == FacadeEdge::STRAIGHT || e.corner0 == FacadeEdge::FIRE_WALL) { return; }
	Author& a = t.a;
	const Frame at = e.f.at(0, 0, z);
	auto part = [&](Kind kind, const std::string& name, const std::string& description, const char* material, const char* style, const Polygon& p)
	{
		PartDef* post = a.part(kind, name, description, material, style, { a.extrude(a.polygon(p), Frame{}, height) });
		post->length = height;
		a.place(post, at, where);
	};
	if (e.corner0 == FacadeEdge::CONCAVE)
	{
		part(Kind::MULLION, "Corner post", "aluminium profile with thermal break, inner corner", ALUMINIUM, "dark frame", { { 0, 2 }, { 0, FRAME_1 }, e.bisector(FRAME_1), e.mirrored(0, FRAME_1), e.mirrored(0, 2) });
		return;
	}
	const double g = e.glass0 - 3, inner = e.frame0 - 2, degrees = 180 - e.turn0 * 180 / PI;
	if (e.corner0 == FacadeEdge::SHARP)
	{
		part(Kind::MULLION, "Edge blade", fmt("solid profile between the outer panes, %.1f degrees", degrees), "1.4404", "stainless", { { 0, 0 }, { 40, 0 }, e.mirrored(40, 0) });
		part(Kind::MULLION, "Edge filler", fmt("structural silicone and aluminium between the insulating glass units, %.1f degrees", degrees), ALUMINIUM, "black", { e.bisector(LITE + 1.5), { g, LITE + 1.5 }, { g, PANE }, e.bisector(PANE), e.mirrored(g, PANE), e.mirrored(g, LITE + 1.5) });
		return;
	}
	part(Kind::MULLION, "Corner joint", "silicone between the outer panes", "Silicone", "black", { { 0, 0 }, { 8, 0 }, e.mirrored(8, 0) });
	const double back = FRAME_1 * std::tan(e.turn0 / 2);
	Polygon p = { e.bisector(LITE + 1.5), { g, LITE + 1.5 }, { g, FRAME_0 }, { inner, FRAME_0 }, { inner, FRAME_1 } };
	if (back < inner - 1) { p.push_back({ back, FRAME_1 }); }
	for (const Pt& q : { Pt{ inner, FRAME_1 }, Pt{ inner, FRAME_0 }, Pt{ g, FRAME_0 }, Pt{ g, LITE + 1.5 } }) { p.push_back(e.mirrored(q.x, q.y)); }
	part(Kind::MULLION, "Corner post", fmt("aluminium profile with thermal break behind the glass, %.0f degrees", degrees), ALUMINIUM, "dark frame", p);
}

Polygon edgePlate(const FacadeEdge& e, double front, double back)
{
	const double x = e.frame0 - 8;
	return { e.bisector(front), { x, front }, { x, FRAME_1 + 3 }, e.bisector(back), e.mirrored(x, FRAME_1 + 3), e.mirrored(x, front) };
}

void placeEdgePlate(GlassShards& t, const FacadeEdge& e, int level)
{
	Author& a = t.a;
	const std::string angle = fmt(", %.1f degrees", 180 - e.turn0 * 180 / PI);
	const Pt leg = e.bisector(SLAB_EDGE + 60);
	PartDef* plate = a.part(Kind::PLATE, "Edge plate 15 mm", "floor behind the sharp edge, holds the post, stands on the slab" + angle, "S355J2", "dark frame", { a.extrude(a.polygon(edgePlate(e, 50, SLAB_EDGE + 100)), frameAt(0, 0, BUILD_UP - 15), 15), a.cylinder({ leg.x, leg.y, 0 }, { leg.x, leg.y, BUILD_UP - 15 }, 50) });
	plate->width = 15;
	a.place(plate, e.f.at(0, 0, slabTop(level)), t.storey[level]);
}

void placeEdgeTube(GlassShards& t, const FacadeEdge& e, double z, double height, In where)
{
	Author& a = t.a;
	const Pt c = e.bisector(EDGE_TUBE_DEPTH), m = e.mirrored(c.x - 20, 41), n = e.mirrored(c.x + 20, 41), o = e.mirrored(c.x + 20, 48), q = e.mirrored(c.x - 20, 48);
	std::vector<Body> bodies = { a.extrude(a.ring(EDGE_TUBE, EDGE_TUBE - 16), frameAt(c.x, c.y, 0), height), a.extrude(a.polygon(rect(c.x - 20, 41, c.x + 20, 48)), Frame{}, height, "black"), a.extrude(a.polygon({ m, q, o, n }), Frame{}, height, "black") };
	PartDef* tube = a.part(Kind::FACADE_POST, "Edge post CHS 101.6x8", fmt("behind the sharp edge, with gaskets to both panes, %.1f degrees", 180 - e.turn0 * 180 / PI), "S355J2", "dark frame", bodies);
	tube->length = height;
	a.place(tube, e.f.at(0, 0, z), where);
}

void placeFireStop(GlassShards& t, const FacadeEdge& e, int level, const std::vector<std::pair<double, double> >& ranges)
{
	Author& a = t.a;
	const double y0 = FRAME_1 + 9, y1 = SLAB_EDGE;
	auto margin = [&](FacadeEdge::Corner c, double turn) { return c == FacadeEdge::FIRE_WALL ? (y1 + y1 * std::abs(std::cos(turn))) / std::sin(turn) + 2 : c == FacadeEdge::STRAIGHT ? 0 : turn > 0 ? y1 * std::tan(turn / 2) + 2 : y0 * std::tan(turn / 2); };
	std::vector<std::pair<double, double> > parts = ranges;
	if (parts.empty())
	{
		// not where the floor goes on in front of the glass: there is the roof of a wing
		const double end = e.length - margin(e.corner1, e.turn1);
		double start = margin(e.corner0, e.turn0);
		for (double x = start; x < end; x += 50)
		{
			const Vec3 p = e.f.point({ x, -300, 0 });
			if (!contains(t.slab[level], p.x, p.y)) { continue; }
			if (x - start > 100) { parts.push_back({ start, x - 50 }); }
			start = x + 50 + SLAB_EDGE;
		}
		if (end - start > 100) { parts.push_back({ start, end }); }
	}
	for (const auto& [x0, x1] : parts)
	{
		const int n = static_cast<int>(std::ceil((x1 - x0) / 9000));
		for (int i = 0; i < n; ++i)
		{
			// one can see its end through the glass of a sharp edge: there it has a cover
			const double l = (x1 - x0) / n, c0 = i == 0 && x0 < 2000 && e.corner0 == FacadeEdge::SHARP ? 2 : 0, c1 = i == n - 1 && x1 > e.length - 2000 && e.corner1 == FacadeEdge::SHARP ? 2 : 0;
			std::vector<Body> bodies = { a.box(c0, y0, -BUILD_UP - SLAB, l - c1, y1, -BUILD_UP) };
			if (c0 > 0) { bodies.push_back(a.box(0, y0, -BUILD_UP - SLAB, c0, y1, -BUILD_UP, "shadow box")); }
			if (c1 > 0) { bodies.push_back(a.box(l - c1, y0, -BUILD_UP - SLAB, l, y1, -BUILD_UP, "shadow box")); }
			PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and facade, EI 120", "Mineral wool", "insulation", bodies);
			stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
			stop->width = SLAB;
			stop->length = l;
			a.place(stop, e.f.at(x0 + i * l, 0, floorLevel(level)), t.storey[level]);
		}
	}
	if (e.corner0 != FacadeEdge::SHARP) { return; }
	// the floor ends behind the sharp edge. In front of the post the steel plate closes the storey
	PartDef* wool = a.part(Kind::FIRE_STOP, "Fire stop at the edge", fmt("mineral wool with a cover of aluminium, EI 120, %.1f degrees", 180 - e.turn0 * 180 / PI), "Mineral wool", "shadow box", { a.extrude(a.polygon(edgePlate(e, EDGE_TUBE_DEPTH + EDGE_TUBE / 2 + 2, y1 - 2)), Frame{}, SLAB) });
	wool->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
	wool->width = SLAB;
	a.place(wool, e.f.at(0, 0, steelTop(level)), t.storey[level]);
}

void Facade::wall(int level, const FacadeEdge& e)
{
	const bool ground = level == L1, parapet = level == ROOF, bridge = std::abs(e.f.x.x) < 0.01 && e.f.o.x < REAR + 1 && e.corner0 != FacadeEdge::CONVEX && e.corner1 != FacadeEdge::CONVEX;
	const int storey = t.storey[level];
	const double H = storeyHeight(level), bottom = ground ? 30 : JOINT, top = H - JOINT;
	const Frame f = e.f.at(0, 0, floorLevel(level));
	const Element curtain = a.group(Kind::CURTAIN_WALL, ground ? "Glass facade of the ground floor" : bridge ? "Glass facade of the bridge" : parapet ? "Glass parapet" : "Glass facade", fmt("structural glazing, triple, panes %.2f m high", (top - bottom) / 1000), f, storey, CURTAIN_WALL_PROPERTIES);
	auto isDoor = [&](int k)
	{
		const Vec3 middle = e.f.point({ (e.joints[k] + e.joints[k + 1]) / 2, 0, 0 });
		return std::any_of(FACADE_DOORS.begin(), FACADE_DOORS.end(), [&](const FacadeDoor& d) { return d.level == level && std::hypot(d.at.x - middle.x, d.at.y - middle.y) < 700; });
	};
	const char* text = ground ? "12 / 12 / 8 / 12 / 2 x 6 mm laminated, low iron, Ug 0.6, g 0.38" : "10 / 12 / 6 / 12 / 8 mm, low iron outside, Ug 0.6, g 0.30";

	const int n = e.units();
	for (int k = 0; k <= n; ++k)
	{
		if (e.post(k) || (k == n && e.corner1 == FacadeEdge::STRAIGHT)) { continue; }
		const double length = top - bottom;
		std::vector<Body> bodies = { a.extrude(a.hollow(MULLION, FRAME_1 - FRAME_0, ground ? 8 : 3, 0), frameAt(0, (FRAME_0 + FRAME_1) / 2, 0), length) };
		if ((k > 0 && k < n) || (k == 0 && e.corner0 == FacadeEdge::STRAIGHT)) { bodies.push_back(a.box(-6, 6, 0, 6, FRAME_0, length, "black")); }		// gasket in the joint
		PartDef* part = a.part(Kind::MULLION, "Mullion 60x150", ground ? "aluminium profile with thermal break and steel core" : "aluminium profile with thermal break, two halves", ALUMINIUM, "dark frame", bodies);
		part->length = length;
		a.place(part, f.at(e.mullion(k), 0, bottom), curtain);
	}
	for (int k = 0; k < n; ++k)
	{
		const double x0 = e.from(k), x1 = e.to(k), m0 = k == 0 ? e.frame0 : e.mullion(k) + MULLION / 2, m1 = k == n - 1 ? e.frame1 : e.mullion(k + 1) - MULLION / 2, w = m1 - m0;
		const bool door = isDoor(k), lite0 = k == 0 && e.post(0), lite1 = k == n - 1 && e.post(n);
		if (door)
		{
			PartDef* leaf = entranceDoor(a);
			const double jamb = (w - leaf->width) / 2;
			PartDef* strip = a.part(Kind::MULLION, "Door jamb", "aluminium profile between the mullion and the door", ALUMINIUM, "dark frame", { a.box(0, 0, 0, jamb, 90, 2570) });
			strip->length = 2570;
			a.place(leaf, f.at((m0 + m1) / 2, FRAME_0, 0), curtain);
			for (double x : { m0, m1 - jamb }) { a.place(strip, f.at(x, FRAME_0 + 5, 0), curtain); }
		}
		const double z0 = door ? 2600 + JOINT : bottom, z1 = top;
		std::vector<Body> bodies = { a.box(0, 0, 0, x1 - x0, PANE, z1 - z0) };
		double seen = x1 - x0;
		for (bool end : { false, true })
		{
			if (!(end ? lite1 : lite0)) { continue; }
			bodies.push_back(cornerLite(a, e, end, x0, z1 - z0));
			seen += (end ? e.length - e.glass1 : e.glass0) - 8;
		}
		const Vec3 middle = e.f.point({ (x0 + x1) / 2, 0, 0 });
		const bool fire = level < WING_N_ROOF && std::hypot(middle.x - WING_STAIR.x + 2180, middle.y - WING_STAIR.y - 510) < 5200;		// beside the outside stair
		PartDef* pane = a.part(Kind::GLASS_PANEL, fire ? "Fire-resistant triple glazing" : "Triple glazing", fire ? std::string(text) + ", inner pane EI 60" : text, GLASS_UNIT, ground ? "glass clear" : "glass facade", bodies);
		if (fire) { pane->with({ "Pset_CurtainWallCommon", "FireRating", "EI 60" }); }
		place(pane, PANE, z1 - z0, f.at(x0, 0, z0), curtain);
		if (!parapet) { t.daylight[level] += (x1 - x0) * (H - SPANDREL - z0) * 1e-6; }
		t.glass_area += (seen * (z1 - z0) + (door ? (x1 - x0) * 2550 : 0)) * 1e-6;
		if (w > 60)
		{
			std::vector<double> transoms = { door ? 2608.0 + 25 : bottom + 32, H - JOINT - 32 };
			if (!parapet) { transoms.push_back(H - SPANDREL); }
			for (double z : transoms)
			{
				PartDef* part = a.part(Kind::TRANSOM, "Transom 50x150", "aluminium profile with thermal break", ALUMINIUM, "dark frame",
					{ a.extrude(a.hollow(FRAME_1 - FRAME_0, 50, 3, 0), Frame{ { 0, (FRAME_0 + FRAME_1) / 2, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, w) });
				part->length = w;
				a.place(part, f.at(m0, 0, z), curtain);
			}
		}
		// light sheet behind the glass in front of the floor and its beams
		const double s0 = parapet ? bottom + 60 : H - SPANDREL + 28, s1 = H - JOINT - 60, end0 = m0 - x0 + 3, end1 = m1 - x0 - 3;
		const double c0 = k == 0 && e.corner0 == FacadeEdge::SHARP ? 3 : 0, c1 = k == n - 1 && e.corner1 == FacadeEdge::SHARP ? 3 : 0;		// cover of its end
		bodies = { a.box(end0, 74, 0, end1, 77, s1 - s0), a.box(end0 + c0, 77, 0, end1 - c1, 190, s1 - s0, "insulation"), a.box(end0, 190, 0, end1, 192, s1 - s0, "galvanised") };
		if (c0 > 0) { bodies.push_back(a.box(end0, 77, 0, end0 + c0, 190, s1 - s0)); }
		if (c1 > 0) { bodies.push_back(a.box(end1 - c1, 77, 0, end1, 190, s1 - s0)); }
		PartDef* box = a.part(Kind::SPANDREL, "Shadow box", "light aluminium sheet behind the glass, mineral wool 110 mm, steel back pan", "Aluminium", "shadow box", bodies);
		box->weight = w * (s1 - s0) * 1e-6 * 38;
		place(box, 118, s1 - s0, f.at(x0, 0, s0), curtain);
		if (!ground && !bridge && !parapet)
		{
			// roller blind. At a corner the blinds of both walls must not meet
			auto margin = [&](double turn) { return turn > 0.01 ? (FRAME_1 + 100) * std::tan(turn / 2) + 8 : 0; };
			const double b0 = std::max(m0 + 10, margin(e.turn0)), b1 = std::min(m1 - 10, e.length - margin(e.turn1));
			const double lowered = random.next();
			const int steps = random.below(6);
			if (b1 - b0 < 400) { continue; }
			const double drop = lowered < 0.08 ? 300 * (1 + steps) : 0;
			bodies = { a.box(0, 0, -80, b1 - b0, 80, 0, "dark frame") };
			if (drop > 0)
			{
				bodies.push_back(a.box(15, 38, -80 - drop, b1 - b0 - 15, 40, -80, "fabric sand"));
				bodies.push_back(a.box(15, 32, -100 - drop, b1 - b0 - 15, 46, -80 - drop, "dark frame"));
			}
			a.place(a.part(Kind::BLIND, "Roller blind", drop > 0 ? fmt("lowered by %.0f mm", drop) : "open", "Fabric", "fabric sand", bodies), f.at(b0, FRAME_1 + 15, H - SPANDREL - 30), curtain);
		}
	}
	// the end of a fire wall is behind dark glass
	for (bool end : { false, true })
	{
		if ((end ? e.corner1 : e.corner0) != FacadeEdge::FIRE_WALL) { continue; }
		const double w = (end ? e.length - e.glass1 : e.glass0) - 2 * JOINT;
		PartDef* panel = a.part(Kind::CLADDING, "Enamelled glass", "12 mm toughened, dark, in front of the fire wall", "Toughened glass", "dark frame", { a.box(0, 0, 0, w, 12, top - bottom), a.box(20, 12, 20, 60, 50, top - bottom - 20, "galvanised"), a.box(w - 60, 12, 20, w - 20, 50, top - bottom - 20, "galvanised") });
		place(panel, 12, top - bottom, f.at(end ? e.glass1 + JOINT : JOINT, 0, bottom), curtain);
		t.glass_area += w * (top - bottom) * 1e-6;
	}
	t.facade_area += e.length * H * 1e-6;
	if (!ground) { placeFireStop(t, e, level); }
}

// Fire wall against an existing block, with a joint of 60 mm to it. The site is on the other side
void Facade::fireWall(int level, const FacadeEdge& e)
{
	const bool roof = level == (e.f.o.y < 0 ? WING_N_ROOF : WING_S_ROOF) - 1;
	const double z0 = level == L1 ? -150 : -BUILD_UP - SLAB / 2, z1 = roof ? storeyHeight(level) + 800 : storeyHeight(level) - BUILD_UP - SLAB / 2 - 20;
	auto start = [](double turn) { return 60 / std::sin(turn) + WALL_1 * std::abs(std::cos(turn) / std::sin(turn)); };
	const double x0 = start(e.turn0), x1 = e.length - start(e.turn1);
	PartDef* wall = a.part(Kind::WALL, "Fire wall 200", "reinforced concrete against the existing block, no openings", "C30/37", "concrete", { a.box(0, WALL_0, 0, x1 - x0, WALL_1, z1 - z0), a.box(0, -40, 0, x1 - x0, WALL_0, z1 - z0, "insulation") });
	wall->width = WALL_1 - WALL_0;
	wall->length = x1 - x0;
	wall->height = z1 - z0;
	wall->with({ "Pset_WallCommon", "FireRating", "REI 90-M" })->with({ "Pset_WallCommon", "IsExternal", true })->with({ "Reinforcement", "Ratio", "110 kg/m3" });
	a.place(wall, e.f.at(x0, 0, floorLevel(level) + z0), t.storey[level]);
	if (level > L1)
	{
		const double s0 = start(e.turn0) + 160, s1 = e.length - start(e.turn1) - 160;		// behind the frames of the glass
		PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and fire wall, EI 120", "Mineral wool", "insulation", { a.box(0, WALL_1 + 2, -BUILD_UP - SLAB, s1 - s0, SLAB_EDGE, -BUILD_UP) });
		stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
		stop->width = SLAB;
		stop->length = s1 - s0;
		a.place(stop, e.f.at(s0, 0, floorLevel(level)), t.storey[level]);
	}
}

void Facade::storey(int level)
{
	const double H = storeyHeight(level), bottom = level == L1 ? 30 : JOINT;
	for (const Polygon& outline : t.storeyEdges(level))
	{
		for (const FacadeEdge& e : facadeEdges(outline))
		{
			if (e.fire_wall) { fireWall(level, e); continue; }
			wall(level, e);
			placeCorner(t, e, floorLevel(level) + bottom, H - JOINT - bottom, t.storey[level]);
			if (e.corner0 != FacadeEdge::SHARP) { continue; }
			placeEdgePlate(t, e, level);
			placeEdgeTube(t, e, floorLevel(level), H - 15, t.storey[level]);
		}
	}
}

void Facade::build()
{
	for (int level = L1; level <= ROOF; ++level) { storey(level); }
}

void buildFacade(GlassShards& t)
{
	Facade(t).build();
}
