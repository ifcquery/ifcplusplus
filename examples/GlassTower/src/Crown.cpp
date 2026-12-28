#include "Facade.h"

#include <algorithm>

// The glass crowns: vertical glass walls that end at a sloping glass roof. The high crown is an open screen around the plant: single laminated glass, solar cells
// in the roof, louvres for the air. The low crown is the heated winter garden with insulating glass.
//
// Each roof has a frame R: x horizontal, y up the slope, z outwards. 'Depth' is the distance below the outer face of the glass:
// glass, glazing bars 100 mm, and steel beams 300 mm that lie in one layer. The beams rest on the inner columns, on the cores and on posts behind the glass walls.

namespace
{
	const char* STEEL = "S355J2";
	const char* COAT = "white";				// of the steel
	const double POST_0 = 245;				// front of the steel posts behind the outer face of the glass
	const double EDGE_BEAM_1 = 395;			// back of the edge beams
	const double CAP = 80, GUTTER = 300;	// covers along the edges, and width of the gutters behind them
	const double RAIL = 100;				// height of the horizontal rails
	const double BEAM = 300;				// height of all steel beams

	struct Spec
	{
		std::string name;
		int level;
		Polygon outline;
		double z0, gx, gy;				// height of the roof: z0 + gx * x + gy * y
		double glass;					// thickness of the panes
		bool screen;					// the open crown above the plant
		std::vector<double> primary;	// lines of the primary beams along the slope: x of the roof frame
		double purlin0;					// plan coordinate of the first purlin, they stand 3 m apart
		std::vector<Vec3> cores;		// supports on the walls of a core: x, y, top of the wall
		double open0 = 0, open1 = 0;	// range of x where the wall at y = 28100 has no glass below the roof of the gap
	};

	class Crown
	{
	public:
		Crown(GlassTower& tower, const Spec& spec);
		void build();

	private:
		struct Edge : FacadeEdge
		{
			Frame p;				// for profiles along the upper edge: origin at the first corner, z along the edge, x into the building, y upwards
			Pt t2, w;				// in this profile frame: direction down into the roof, and its outer normal
			double length3;			// of the sloping edge
			double h0, h1;			// height of the roof above the floor at both ends
			bool gutter;
			double height(double x) const { return h0 + (h1 - h0) * x / length; }
			double slope() const { return t2.y / t2.x; }		// of the roof across the edge
		};
		double roof(double x, double y) const { return s.z0 + s.gx * x + s.gy * y; }
		Vec3 onRoof(double x, double y, double depth) const { return { x, y, roof(x, y) - depth / R.z.z }; }		// depth: at right angles to the glass
		std::pair<double, double> fit(const std::vector<Vec3>& points, const Vec3& direction, double margin, double gutter_margin) const;
		void along(const Edge& e, const Polygon& profile, const Polygon& hole, Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double max_length, In where, bool cost_width = false, const FacadeEdge* before = nullptr, const FacadeEdge* after = nullptr);
		void edges();
		void wall(const Edge& e);
		void panes();
		void steel();
		void columns();
		std::vector<Body> solarCells(const Polygon& pane, double width, double height);

		GlassTower& t;
		Author& a;
		Spec s;
		Frame R;
		double up_plan;				// distance in plan for each mm up the slope
		std::vector<Edge> E;
		std::vector<double> purlins;	// y of the roof frame
		Element group, roof_glass;
		CrownData data;
	};

	Polygon counterClockwise(Polygon p)
	{
		if (signedArea(p) < 0) { std::reverse(p.begin(), p.end()); }
		return p;
	}
}

Crown::Crown(GlassTower& tower, const Spec& spec) : t(tower), a(tower.a), s(spec)
{
	const double slope = std::hypot(s.gx, s.gy);
	const Vec3 up = normalized({ s.gx, s.gy, slope * slope });
	const Vec3 outwards = normalized({ -s.gx, -s.gy, 1 });
	R = { { 0, 0, s.z0 }, cross(up, outwards), up, outwards };
	up_plan = 1 / std::sqrt(1 + slope * slope);
	data.name = s.name;
	data.slope = std::atan(slope) * 180 / PI;
	data.glass = s.glass;
	for (const FacadeEdge& f : facadeEdges(s.outline))
	{
		Edge e;
		static_cast<FacadeEdge&>(e) = f;
		const Vec3 q = f.f.point({ f.length, 0, 0 }), p3 = { f.f.o.x, f.f.o.y, roof(f.f.o.x, f.f.o.y) }, q3 = { q.x, q.y, roof(q.x, q.y) }, d = normalized(q3 - p3);
		e.length3 = length(q3 - p3);
		e.p = { p3, f.f.y, cross(d, f.f.y), d };
		const Vec3 inwards = cross(R.z, d);		// lies in the roof, at right angles to the edge
		e.t2 = { dot(inwards, e.p.x), dot(inwards, e.p.y) };
		e.w = { dot(R.z, e.p.x), dot(R.z, e.p.y) };
		e.h0 = p3.z - floorLevel(s.level);
		e.h1 = q3.z - floorLevel(s.level);
		e.gutter = (s.gx * f.f.y.x + s.gy * f.f.y.y) / slope > 0.3;		// the roof rises from this edge
		E.push_back(e);
	}
}

// Range of a member that runs in a direction inside the walls: all of its longitudinal edges (points) stay behind the outer face of the glass
std::pair<double, double> Crown::fit(const std::vector<Vec3>& points, const Vec3& direction, double margin, double gutter_margin) const
{
	double lo = -1e9, hi = 1e9;
	for (const Edge& e : E)
	{
		for (const Vec3& p : points)
		{
			const double at = dot(p - e.f.o, e.f.y) - (e.gutter ? gutter_margin : margin), rate = dot(direction, e.f.y);
			if (std::abs(rate) < 1e-9) { if (at < 0) { return { 0, 0 }; } }
			else if (rate > 0) { lo = std::max(lo, -at / rate); }
			else { hi = std::min(hi, -at / rate); }
		}
	}
	return { lo, std::max(lo, hi) };
}

// Profile along the sloping upper edge of a wall, with mitres at both corners, or up to the cover of the wall before or after it
void Crown::along(const Edge& e, const Polygon& profile, const Polygon& hole, Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double max_length, In where, bool cost_width, const FacadeEdge* before, const FacadeEdge* after)
{
	const double reach = 700;
	const int pieces = static_cast<int>(std::ceil(e.length3 / max_length));
	const Profile* section = a.polygon(counterClockwise(profile), hole.empty() ? std::vector<Polygon>{} : std::vector<Polygon>{ counterClockwise(hole) });
	for (int i = 0; i < pieces; ++i)
	{
		const bool first = i == 0, last = i + 1 == pieces;
		const double from = first ? -reach : i * e.length3 / pieces + 2, to = last ? e.length3 + reach : (i + 1) * e.length3 / pieces - 2;
		const Frame at = e.p.at(0, 0, from);
		Body body = a.extrude(section, Frame{}, to - from);
		auto cut = [&](double x, double turn, double sign, const FacadeEdge* end)
		{
			if (end)
			{
				const Frame inverse = at.inverse();
				body.cuts.push_back({ inverse.point(end->f.o + end->f.y * (CAP + 6)), inverse.direction(-end->f.y) });
				return;
			}
			// vertical plane through the bisector of the corner
			const Vec3 corner = e.f.point({ x, 0, 0 }), normal = e.f.x * (sign * std::cos(turn / 2)) + e.f.y * std::sin(turn / 2);
			const Frame inverse = at.inverse();
			body.cuts.push_back({ inverse.point(corner - normal * 1.0), inverse.direction(normal) });
		};
		if (first) { cut(0, e.turn0, -1, before); }
		if (last) { cut(e.length, e.turn1, 1, after); }
		PartDef* part = a.part(kind, name, description, material, style, { body });
		part->length = (first ? 0 : from) < 0 ? 0 : std::min(e.length3, to) - std::max(0.0, from);
		if (cost_width) { part->width = 4; }
		a.place(part, at, where);
	}
}

void Crown::edges()
{
	const int storey = t.storey[s.level];
	for (size_t i = 0; i < E.size(); ++i)
	{
		const Edge &e = E[i], &before = E[(i + E.size() - 1) % E.size()], &after = E[(i + 1) % E.size()];
		const double k = std::sqrt(1 + e.slope() * e.slope()), m = e.slope(), T = s.glass;
		auto pq = [&](double p, double q) { return Pt{ e.t2.x * p + e.w.x * q, e.t2.y * p + e.w.y * q }; };		// along the roof, and outwards
		auto below = [&](double x, double depth) { return Pt{ x, m * x - depth * k }; };
		along(e, { { 0, 0 }, { 0, -CAP }, { e.t2.x * CAP, e.t2.y * CAP - CAP }, { e.t2.x * CAP, e.t2.y * CAP } }, {}, Kind::COPING, "Edge cover", "aluminium profile between the wall and the sloping glass", ALUMINIUM, "aluminium", 6000, group, true);
		along(e, { { FRAME_0, m * FRAME_0 - CAP - 4 }, { 75, m * 75 - CAP - 4 }, below(75, T + 111), below(FRAME_0, T + 111) }, {}, Kind::CLADDING, "Edge panel", "insulated panel between the glazing bars and the wall", ALUMINIUM, "dark frame", 6000, group, true);
		along(e, { below(FRAME_0, T + 112), below(FRAME_1, T + 112), below(FRAME_1, T + 172), below(FRAME_0, T + 172) }, {}, Kind::TRANSOM, "Edge transom 60x150", "aluminium profile at the upper edge of the wall", ALUMINIUM, "dark frame", 6000, group);
		const double t0 = T + 110, wall = 10;
		along(e, { below(POST_0, t0), below(EDGE_BEAM_1, t0), below(EDGE_BEAM_1, t0 + BEAM), below(POST_0, t0 + BEAM) }, { below(POST_0 + wall, t0 + wall), below(EDGE_BEAM_1 - wall, t0 + wall), below(EDGE_BEAM_1 - wall, t0 + BEAM - wall), below(POST_0 + wall, t0 + BEAM - wall) },
			Kind::EDGE_BEAM, "Edge beam 300x150x10", "welded box along the edge of the sloping glass", STEEL, COAT, 9000, group);
		if (e.gutter)
		{
			const double p0 = CAP + 4, p1 = CAP + GUTTER, b = -(T + 104);
			along(e, { pq(p0, -2), pq(p0, b), pq(p1, b), pq(p1, -T - 10), pq(p1 - 5, -T - 10), pq(p1 - 5, b + 5), pq(p0 + 5, b + 5), pq(p0 + 5, -2) }, {}, Kind::GUTTER, "Gutter 300", "stainless steel, heated, below the edge of the sloping glass", "1.4301", "stainless", 6000, storey, false, before.gutter ? nullptr : &before, after.gutter ? nullptr : &after);
		}
	}
}

void Crown::wall(const Edge& e)
{
	const int storey = t.storey[s.level];
	const double T = s.screen ? s.glass : 40;		// of the panes in the wall
	const Frame f = e.f.at(0, 0, floorLevel(s.level));
	const Element curtain = a.group(Kind::CURTAIN_WALL, s.screen ? "Glass screen of the high crown" : "Glass wall of the winter garden", s.screen ? "laminated glass in front of steel posts, not heated" : "triple glazing in front of steel posts", f, storey, s.screen ? std::vector<Property>{} : CURTAIN_WALL_PROPERTIES);
	const double steepness = std::cos(std::atan((e.h1 - e.h0) / e.length)), k = std::sqrt(1 + e.slope() * e.slope());
	const double top_gap = (CAP + 4 + std::max(0.0, -e.slope()) * T) / steepness;		// vertical distance of the panes from the edge
	const Vec3 normal = f.inverse().direction(R.z);
	auto roofPlane = [&](double x, double depth) { return Cut{ { x, 0, e.height(x) - depth * k / steepness }, normal }; };		// in the frame of the wall
	auto moved = [](Cut c, double x, double z) { c.point.x -= x; c.point.z -= z; return c; };
	auto isOpen = [&](int unit) { const double x = f.point({ (unit + 0.5) * e.module(), 0, 0 }).x; return s.open1 > s.open0 && std::abs(e.f.o.y - GAP_1) < 1 && std::abs(e.f.x.y) < 0.1 && x > s.open0 && x < s.open1; };
	const double gap_line = steelTop(L19) + 150 - floorLevel(s.level);		// lower edge of the glass above the roof of the gap

	// fields between the posts: two units
	std::vector<int> posts;
	for (int i = 0; i < e.units; i += 2) { posts.push_back(i); }
	posts.push_back(e.units);
	for (size_t field = 0; field + 1 < posts.size(); ++field)
	{
		const int k0 = posts[field], k1 = posts[field + 1];
		const double x0 = k0 == 0 ? e.frame0 : e.mullion(k0) + 2, x1 = k1 == e.units ? e.frame1 : e.mullion(k1) - 2, lowest = std::min(e.height(k0 * e.module()), e.height(k1 * e.module()));
		const bool open = isOpen(k0) || isOpen(k1 - 1);
		std::vector<double> lines = { BAND / 2 };		// lower edge of the panes, then the joints
		if (open) { lines.push_back(gap_line); }
		for (double z = STOREY; !open && z < lowest - 700; z += STOREY) { lines.push_back(z); }
		for (size_t i = 0; i < lines.size(); ++i)
		{
			const double axis = i == 0 ? lines[0] + 5 + RAIL / 2 : lines[i];
			double r0 = x0, r1 = x1;
			if (i == 0 && isOpen(k0)) { r0 = isOpen(k1 - 1) ? r1 : e.mullion(k0 + 1) - MULLION / 2; }
			else if (i == 0 && isOpen(k1 - 1)) { r1 = e.mullion(k0 + 1) + MULLION / 2; }
			if (r1 - r0 < 10) { continue; }
			std::vector<Body> bodies = { a.extrude(a.hollow(FRAME_1 - FRAME_0, RAIL, 6.3, 10), Frame{ { 0, (FRAME_0 + FRAME_1) / 2, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, r1 - r0) };
			for (int u = k0; u < k1 && i > 0; ++u) { bodies.push_back(a.box((u == 0 ? e.glass0 : u * e.module() + 8) - r0, 4, -6, (u == e.units - 1 ? e.glass1 : (u + 1) * e.module() - 8) - r0, FRAME_0, 6, "black")); }
			PartDef* rail = a.part(Kind::TRANSOM, "Rail RHS 150x100x6.3", "between the steel posts, carries the glass", STEEL, "dark frame", bodies);
			rail->length = r1 - r0;
			a.place(rail, f.at(r0, 0, axis), curtain);
		}
		for (int u = k0; u < k1; ++u)
		{
			const double g0 = u == 0 ? e.glass0 : u * e.module() + 8, g1 = u == e.units - 1 ? e.glass1 : (u + 1) * e.module() - 8;
			for (size_t i = 0; i < lines.size(); ++i)
			{
				if (i == 0 && isOpen(u)) { continue; }
				const bool last = i + 1 == lines.size();
				const double z0 = lines[i] + (i == 0 ? 0 : 8);
				const Polygon pane = last ? Polygon{ { g0, z0 }, { g1, z0 }, { g1, e.height(g1) - top_gap }, { g0, e.height(g0) - top_gap } } : rect(g0, z0, g1, lines[i + 1] - 8);
				const double high = bounds(pane).y1 - z0;
				const bool intake = i == 0;
				if (s.screen && !last && (intake || (i == 2 && std::abs(e.f.x.y) > 0.99)))
				{
					// air for the plant: glass blades, open for one half of the area. The outlet is on the side of the old town, higher up
					std::vector<Body> blades;
					const double w = g1 - g0, m0 = u == 0 ? e.frame0 - g0 : 0, m1 = u == e.units - 1 ? e.frame1 - g0 : w;
					const int n = static_cast<int>(high / 245);
					for (int j = 0; j < n; ++j) { blades.push_back(a.extrude(a.rectangle(260, 12), Frame{ { m0, 0, (j + 0.5) * high / n }, normalized({ 0, 0.75, 1 }), cross({ 1, 0, 0 }, normalized({ 0, 0.75, 1 })), { 1, 0, 0 } }, m1 - m0)); }
					PartDef* louvre = a.part(Kind::LOUVRE, intake ? "Glass louvre, air intake" : "Glass louvre, air outlet", "blades 260 x 12 mm of toughened glass, free area 50 %", "Laminated glass", "glass clear", blades);
					louvre->width = 200;
					louvre->height = high;
					a.place(louvre, f.at(g0, -40, z0), curtain);
					continue;
				}
				const WallBody body = wallPolygon(a, pane, 0, T);
				PartDef* part = a.part(Kind::GLASS_PANEL, s.screen ? "Laminated glass" : "Triple glazing", s.screen ? "2 x 12 mm, screen around the plant" : "laminated inside, Ug 0.6, g 0.30", s.screen ? "Laminated glass" : GLASS_UNIT, s.screen ? "glass clear" : "glass facade", { body.body });
				part->width = T;
				part->length = high;
				a.place(part, f.at(body.x, 0, body.z), curtain);
			}
		}
		// mullions between the rails
		for (int u = k0; u <= (field + 2 == posts.size() ? k1 : k1 - 1); ++u)
		{
			if (e.post(u)) { continue; }
			const double x = e.mullion(u);
			const bool in_open = isOpen(std::min(u, e.units - 1)) && isOpen(std::max(u - 1, 0));
			std::vector<double> at = lines;
			if (u == k0 && field > 0)		// the rails of the field before this one can have more or fewer joints: the lower ones are the same
			{
				const double before = std::min(e.height(posts[field - 1] * e.module()), e.height(k0 * e.module()));
				const bool open_before = isOpen(posts[field - 1]) || isOpen(k0 - 1);
				std::vector<double> more = { BAND / 2 };
				if (open || open_before) { more.push_back(gap_line); }
				for (double z = STOREY; !open_before && z < before - 700; z += STOREY) { more.push_back(z); }
				if (more.size() > at.size()) { at = more; }
			}
			for (size_t i = 0; i < at.size(); ++i)
			{
				if (i == 0 && in_open) { continue; }
				const bool last = i + 1 == at.size();
				const double z0 = i == 0 ? at[0] + 5 + RAIL + 2 : at[i] + RAIL / 2 + 2, joint = i == 0 ? at[0] : at[i], z1 = last ? e.height(x) + 600 : at[i + 1] - RAIL / 2 - 2, joint1 = last ? z1 : at[i + 1];
				Body profile = a.extrude(a.hollow(MULLION, FRAME_1 - FRAME_0, 3, 0), frameAt(0, (FRAME_0 + FRAME_1) / 2, z0 - joint), z1 - z0), gasket = a.extrude(a.rectangle(12, FRAME_0 - 4), frameAt(0, (FRAME_0 + 4) / 2, 0), joint1 - joint, "black");
				if (last)
				{
					profile.cuts.push_back(moved(roofPlane(x, s.glass + 178), x, joint));
					gasket.cuts.push_back(moved(roofPlane(x, CAP + 6), x, joint));
				}
				PartDef* mullion = a.part(Kind::MULLION, "Mullion 60x150", "aluminium profile with thermal break, between the rails", ALUMINIUM, "dark frame", { profile, gasket });
				mullion->length = (last ? e.height(x) - 300 : z1) - z0;
				a.place(mullion, f.at(x, 0, joint), curtain);
			}
		}
	}
	// steel posts
	for (size_t i = 1; i + 1 < posts.size(); ++i)
	{
		const double x = e.mullion(posts[i]), high = e.height(x) - (s.glass + 110 + BEAM) * k / steepness;
		const int size = high < 6000 ? 0 : high < 11000 ? 1 : 2;
		const double depth = CROWN_POSTS[size].depth, width = CROWN_POSTS[size].width;
		data.post[size] = std::max(data.post[size], high + BUILD_UP);
		std::vector<Body> bodies = { a.extrude(a.hollow(width, depth, CROWN_POSTS[size].thickness, 15), frameAt(0, POST_0 + depth / 2, 20), high + 1000), a.box(-width / 2 - 50, POST_0, 0, width / 2 + 50, POST_0 + depth + 60, 20, "steel plate") };
		bodies[0].cuts.push_back(moved(roofPlane(x, s.glass + 110 + BEAM + 4), x, -BUILD_UP));
		const bool open = isOpen(std::min(posts[i], e.units - 1)) || isOpen(posts[i] - 1);
		if (open) { bodies.push_back(a.box(-40, FRAME_1 + 2, gap_line - 40 + BUILD_UP, 40, POST_0, gap_line + 40 + BUILD_UP)); }
		else
		{
			const double lowest = std::max(std::min(e.height(posts[i - 1] * e.module()), e.height(x)), std::min(e.height(posts[i + 1] * e.module()), e.height(x)));
			for (double z = STOREY; z < lowest - 700; z += STOREY) { bodies.push_back(a.box(-40, FRAME_1 + 2, z - 40 + BUILD_UP, 40, POST_0, z + 40 + BUILD_UP)); }
		}
		PartDef* post = a.part(Kind::FACADE_POST, CROWN_POSTS[size].name, "steel post behind the glass, carries the edge of the sloping glass", STEEL, COAT, bodies);
		post->length = high;
		a.place(post, f.at(x, 0, -BUILD_UP), storey);
	}
	// corner posts: aluminium between the glass, a steel tube behind it
	{
		Cut cut = roofPlane(0, s.glass + 178);
		cut.point.z -= BAND / 2 + 5;
		// clear of the lower rails
		placeCornerPost(t, e, floorLevel(s.level) + BAND / 2 + 5, e.h0 + 600, storey, { cut });
		const double r = CROWN_CORNER / 2, across = POST_0 + r, x = across * std::tan(e.turn0 / 2), high = e.h0 - (s.glass + 110 + BEAM) * k / steepness;
		const Vec3 centre = f.point({ x, across, -BUILD_UP });
		std::vector<Body> bodies = { a.extrude(a.ring(CROWN_CORNER, CROWN_CORNER - 2 * CROWN_CORNER_WALL), frameAt(0, 0, 20), high + 1500), a.extrude(a.circle(CROWN_CORNER + 60), Frame{}, 20, "steel plate") };
		const Vec3 below = onRoof(centre.x, centre.y, s.glass + 110 + BEAM + 4);
		bodies[0].cuts.push_back({ { 0, 0, below.z - centre.z }, R.z });
		PartDef* post = a.part(Kind::FACADE_POST, fmt("Corner post CHS %gx%g", CROWN_CORNER, CROWN_CORNER_WALL), "steel post behind the corner", STEEL, COAT, bodies);
		post->length = below.z - centre.z;
		data.corner = std::max(data.corner, post->length);
		a.place(post, frameAt(centre), storey);
	}
	const double y0 = FRAME_1 + 9, y1 = SLAB_EDGE, s0 = y1 * std::tan(e.turn0 / 2) + 2, s1 = e.length - y1 * std::tan(e.turn1 / 2) - 2;
	if (!s.screen && std::abs(e.f.o.y - GAP_1) < 1 && std::abs(e.f.x.y) < 0.1)
	{
		// only beside the bridge
		for (const auto& [from, to] : { std::make_pair(s0, BRIDGE_0 - e.f.o.x), std::make_pair(BRIDGE_1 - e.f.o.x, s1) })
		{
			PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and facade, EI 120", "Mineral wool", "insulation", { a.box(0, y0, -BUILD_UP - SLAB, to - from, y1, -BUILD_UP) });
			stop->width = SLAB;
			stop->length = to - from;
			stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
			a.place(stop, f.at(from, 0, 0), storey);
		}
		return;
	}
	const int n = static_cast<int>(std::ceil((s1 - s0) / 9000));
	for (int i = 0; i < n; ++i)
	{
		PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and facade, EI 120", "Mineral wool", "insulation", { a.box(0, y0, -BUILD_UP - SLAB, (s1 - s0) / n, y1, -BUILD_UP) });
		stop->width = SLAB;
		stop->length = (s1 - s0) / n;
		stop->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
		a.place(stop, f.at(s0 + i * (s1 - s0) / n, 0, 0), storey);
	}
}

// Cells on the lower side of a pane, in a grid that is the same for all panes
std::vector<Body> Crown::solarCells(const Polygon& pane, double width, double height)
{
	const double cell = 166, pitch = 200;
	const Polygon inside = offsetPolygon(pane, { 30 });
	const int nx = static_cast<int>((width - 60) / pitch), ny = static_cast<int>((height - 60) / pitch);
	Mesh mesh;
	for (int i = 0; i < nx; ++i)
	{
		for (int j = 0; j < ny; ++j)
		{
			const double x = width / 2 + (i - nx / 2.0) * pitch + (pitch - cell) / 2, y = height / 2 + (j - ny / 2.0) * pitch + (pitch - cell) / 2;
			const Polygon corners = rect(x, y, x + cell, y + cell);
			if (!std::all_of(corners.begin(), corners.end(), [&](const Pt& p) { return contains(inside, p.x, p.y); })) { continue; }
			std::vector<std::vector<Vec3> > rings(2);
			for (const Pt& p : corners) { rings[0].push_back({ p.x, p.y, -1 }); rings[1].push_back({ p.x, p.y, 0 }); }
			mesh.append(loft(rings));
		}
	}
	return mesh.points.empty() ? std::vector<Body>{} : std::vector<Body>{ a.mesh(mesh, "solar") };
}

void Crown::panes()
{
	const double T = s.glass;
	roof_glass = a.group(Kind::CURTAIN_WALL, s.screen ? "Sloping glass of the high crown" : "Sloping glass of the winter garden", s.screen ? "laminated glass with solar cells" : "triple glazing, laminated inside", R, t.storey[s.level], s.screen ? std::vector<Property>{} : CURTAIN_WALL_PROPERTIES);
	Polygon outline;
	std::vector<double> inset;
	const Frame inverse = R.inverse();
	for (const Edge& e : E)
	{
		const Vec3 p = inverse.point({ e.f.o.x, e.f.o.y, roof(e.f.o.x, e.f.o.y) });
		outline.push_back({ p.x, p.y });
		// next to the cover of the edge, whose side is parallel to the wall and not to the edge of the pane
		inset.push_back(e.gutter ? CAP + GUTTER - 40 : CAP + 4 + std::max(0.0, -e.t2.y / e.w.y) * T);
	}
	const Polygon inside = offsetPolygon(outline, inset);
	const Rect box = bounds(inside);
	const double first = s.screen ? HIGH_PRISM[4].y : LOW_PRISM[4].x;
	for (double x = first - UNIT; x < box.x1; x += UNIT)
	{
		const Polygon strip = clip(clip(inside, { x + 8, 0 }, { x + 8, 1 }, false), { x + UNIT - 8, 0 }, { x + UNIT - 8, 1 }, true);
		if (strip.size() < 3) { continue; }
		const Rect range = bounds(strip);
		if (range.x1 - range.x0 < 60) { continue; }
		// joints above the purlins. A small piece at the end belongs to the next pane
		std::vector<double> joints = { range.y0 - 100 };
		for (double y : purlins)
		{
			if (y > range.y0 && y < range.y1) { joints.push_back(y); }
		}
		joints.push_back(range.y1 + 100);
		auto piece = [&](double y0, double y1) { return clip(clip(strip, { 0, y0 }, { 1, y0 }, true), { 0, y1 }, { 1, y1 }, false); };
		auto area = [&](size_t i) { const Polygon p = piece(joints[i], joints[i + 1]); return p.size() < 3 ? 0 : std::abs(signedArea(p)) * 1e-6; };
		while (joints.size() > 2 && area(0) < 0.5) { joints.erase(joints.begin() + 1); }
		while (joints.size() > 2 && area(joints.size() - 2) < 0.5) { joints.erase(joints.end() - 2); }
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			Polygon pane = piece(joints[i] + 2, joints[i + 1] - 2);
			if (pane.size() < 3) { continue; }
			// all inner panes have the same origin in their cell
			const double x0 = x + 8, y0 = i == 0 ? range.y0 : joints[i] + 2, height = (i + 2 == joints.size() ? range.y1 : joints[i + 1] - 2) - y0;
			for (Pt& p : pane) { p = { std::round((p.x - x0) * 10) / 10, std::round((p.y - y0) * 10) / 10 }; }
			pane = withoutStraightCorners(pane);
			const double m2 = std::abs(signedArea(pane)) * 1e-6;
			std::vector<Body> bodies = { a.extrude(a.polygon(counterClockwise(pane)), Frame{}, T) };
			data.pane = std::max(data.pane, height);
			if (i > 0)
			{
				// silicone in the joint to the pane below
				const std::vector<std::pair<double, double> > joint = clipLine(strip, true, joints[i]);
				if (!joint.empty()) { bodies.push_back(a.box(joint.front().first - x0 + 2, -3.5, 3, joint.front().second - x0 - 2, -0.5, T - 3, "black")); }
			}
			if (!s.screen)
			{
				PartDef* part = a.part(Kind::GLASS_PANEL, "Roof glazing", "10 mm toughened / 16 / 6 / 16 / 2 x 8 mm laminated, Ug 0.7, g 0.25", GLASS_UNIT, "glass facade", bodies);
				part->width = T;
				a.place(part, R.at(x0, y0, -T), roof_glass);
				continue;
			}
			const std::vector<Body> cells = solarCells(pane, UNIT - 16, height);
			bodies.insert(bodies.end(), cells.begin(), cells.end());
			PartDef* part = a.part(Kind::SOLAR_PANEL, "Solar glass", "2 x 12 mm laminated glass with crystalline cells, 65 % covered", "Laminated glass", "glass clear", bodies);
			part->length = height;
			part->width = UNIT - 16;
			part->height = T;
			part->weight = m2 * 60;
			const double power = cells.empty() ? 0 : m2 * SOLAR_POWER * 0.65;
			part->with({ "Photovoltaics", "PeakPower", Property::POWER, std::round(power) })->with({ "Photovoltaics", "ModuleArea", Property::AREA, std::round(m2 * 100) / 100 });
			a.assign(t.system(Flow::ELECTRICAL, s.level), a.place(part, R.at(x0, y0, -T), roof_glass));
			t.solar.area += m2;
			t.solar.power += power / 1000;
			++t.solar.modules;
		}
	}
}

void Crown::steel()
{
	const double T = s.glass, top = -(T + 110), margin = EDGE_BEAM_1 + 4;
	const PlateGirder primary = CROWN_PRIMARY, purlin = CROWN_PURLIN;
	auto section = [&](const PlateGirder& p) { return a.polygon({ { -p.b / 2, -p.h / 2 }, { p.b / 2, -p.h / 2 }, { p.b / 2, -p.h / 2 + p.tf }, { p.tw / 2, -p.h / 2 + p.tf }, { p.tw / 2, p.h / 2 - p.tf }, { p.b / 2, p.h / 2 - p.tf }, { p.b / 2, p.h / 2 }, { -p.b / 2, p.h / 2 }, { -p.b / 2, p.h / 2 - p.tf }, { -p.tw / 2, p.h / 2 - p.tf }, { -p.tw / 2, -p.h / 2 + p.tf }, { -p.b / 2, -p.h / 2 + p.tf } }); };
	auto range = [&](const std::vector<Pt>& corners, double depth0, double depth1, bool up, double m, double gm)
	{
		// corners: position across the member
		std::vector<Vec3> points;
		for (const Pt& c : corners) { for (double z : { -depth0, -depth1 }) { points.push_back(up ? R.point({ c.x, 0, z }) : R.point({ 0, c.x, z })); } }
		return fit(points, up ? R.y : R.x, m, gm);
	};
	std::vector<std::pair<double, double> > girder(s.primary.size());
	for (size_t i = 0; i < s.primary.size(); ++i)
	{
		const double x = s.primary[i];
		const auto [y0, y1] = range({ { x - primary.b / 2, 0 }, { x + primary.b / 2, 0 } }, -top, -top + BEAM, true, margin, margin);
		girder[i] = { y0, y1 };
		const int pieces = static_cast<int>(std::ceil((y1 - y0) / 12500));
		for (int k = 0; k < pieces; ++k)
		{
			double from = y0 + (y1 - y0) * k / pieces, to = y0 + (y1 - y0) * (k + 1) / pieces;
			// the splices stay away from the purlins
			auto shifted = [&](double at) { for (double p : purlins) { if (std::abs(p - at) < 400) { return p + 400; } } return at; };
			if (k > 0) { from = shifted(from); }
			if (k + 1 < pieces) { to = shifted(to); }
			const double l = to - from;
			std::vector<Body> bodies = { a.extrude(section(primary), Frame{ {}, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }.at(0, 0, -(l - 20)), l - 40) };
			for (double end : { 0.0, l - 20 }) { bodies.push_back(a.box(-primary.b / 2, end, -primary.h / 2, primary.b / 2, end + 20, primary.h / 2, "steel plate")); }
			for (double p : purlins)
			{
				if (p < from + 100 || p > to - 100) { continue; }
				for (double side : { -1.0, 1.0 }) { bodies.push_back(a.box(std::min(side * primary.tw / 2, side * primary.b / 2), p - from - 7.5, -primary.h / 2 + primary.tf, std::max(side * primary.tw / 2, side * primary.b / 2), p - from + 7.5, primary.h / 2 - primary.tf, "steel plate")); }
			}
			PartDef* beam = a.part(Kind::BEAM, primary.name, "primary beam below the sloping glass, with stiffeners for the purlins", STEEL, COAT, bodies);
			beam->length = l;
			a.place(beam, R.at(x, from, top - BEAM / 2), group, s.screen ? fmt("Crown beam y = %.1f m", x / 1000) : fmt("Crown beam x = %.1f m", x / 1000));
		}
	}
	for (double y : purlins)
	{
		auto [x0, x1] = range({ { y - purlin.b / 2, 0 }, { y + purlin.b / 2, 0 } }, -top, -top + BEAM, false, margin, margin);
		std::vector<double> cuts;
		for (size_t i = 0; i < s.primary.size(); ++i)
		{
			const double x = s.primary[i], before = x - primary.b / 2 - 2, after = x + primary.b / 2 + 2;
			if (after < x0 || before > x1 || y < girder[i].first - 100 || y > girder[i].second + 100) { continue; }
			// no short pieces between a primary beam and the edge
			if (before < x0 + 800) { x0 = after; }
			else if (after > x1 - 800) { x1 = before; }
			else { cuts.push_back(before); cuts.push_back(after); }
		}
		if (x1 - x0 < 800) { continue; }
		std::vector<double> ends = { x0 };
		ends.insert(ends.end(), cuts.begin(), cuts.end());
		ends.push_back(x1);
		for (size_t i = 0; i + 1 < ends.size(); i += 2)
		{
			const double l = ends[i + 1] - ends[i];
			PartDef* beam = a.part(Kind::PURLIN, purlin.name, "purlin, bolted to the stiffeners of the primary beams", STEEL, COAT,
				{ a.extrude(section(purlin), Frame{ { 15, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, l - 30), a.box(0, -purlin.b / 2, -purlin.h / 2, 15, purlin.b / 2, purlin.h / 2, "steel plate"), a.box(l - 15, -purlin.b / 2, -purlin.h / 2, l, purlin.b / 2, purlin.h / 2, "steel plate") });
			beam->length = l;
			a.place(beam, R.at(ends[i], y, top - BEAM / 2), group);
			data.purlin = std::max(data.purlin, l);
		}
	}
	// glazing bars
	const double first = s.screen ? HIGH_PRISM[4].y : LOW_PRISM[4].x, b0 = T + 8, b1 = T + 108;
	for (double x = first; x < first + 60000; x += UNIT)
	{
		const auto [y0, y1] = range({ { x - 30, 0 }, { x + 30, 0 } }, b0, b1, true, 90, (CAP + GUTTER) * 0.97 + 45);
		if (y1 - y0 < 300 || y1 > 1e8) { continue; }
		std::vector<double> ends = { y0 };
		for (size_t i = 0; i < purlins.size(); i += 2) { if (purlins[i] > y0 + 1500 && purlins[i] < y1 - 1500) { ends.push_back(purlins[i]); } }
		ends.push_back(y1);
		for (size_t i = 0; i + 1 < ends.size(); ++i)
		{
			const double from = ends[i] + (i > 0 ? 2 : 0), l = ends[i + 1] - (i + 2 < ends.size() ? 2 : 0) - from;
			PartDef* bar = a.part(Kind::MULLION, "Glazing bar RHS 100x60x5", "steel, with the gaskets of the sloping glass", STEEL, "dark frame",
				{ a.extrude(a.hollow(60, 100, 5, 8), Frame{ { 0, l, -(b0 + b1) / 2 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, l), a.box(-25, 0, -b0, 25, l, -T, "black"), a.box(-6, 0, -T, 6, l, -4, "black") });
			bar->length = l;
			a.place(bar, R.at(x, from, 0), group);
		}
	}
}

// Columns below the primary beams, on the columns of the frame and on the walls of the core
void Crown::columns()
{
	const int storey = t.storey[s.level];
	const double depth = s.glass + 110 + BEAM;
	struct Support { double x, y, base, plate; std::string name; };
	std::vector<Support> supports;
	auto onLine = [&](double x, double y) { return std::any_of(s.primary.begin(), s.primary.end(), [&](double line) { return std::abs((s.screen ? y : x) - line) < 1; }); };
	for (const Column& c : t.columns)
	{
		if (c.to == s.level && onLine(c.x, c.y)) { supports.push_back({ c.x, c.y, slabTop(s.level), CROWN_TUBE + 160, "Crown column " + c.axis }); }
	}
	for (const Vec3& c : s.cores) { supports.push_back({ c.x, c.y, c.z, s.screen ? 380.0 : 290.0, "Crown column on the core" }); }
	for (const Support& p : supports)
	{
		const bool stub = p.plate < CROWN_TUBE + 100;
		const double d = stub ? 219.1 : CROWN_TUBE, wall = stub ? 10 : CROWN_TUBE_WALL, plate = p.plate / 2;
		const Vec3 head = onRoof(p.x, p.y, depth + 22), centre = R.inverse().point(head);
		std::vector<Body> bodies = { a.extrude(a.ring(d, d - 2 * wall), frameAt(0, 0, 30), head.z - p.base + 500), a.box(-plate, -plate, 0, plate, plate, 30, "steel plate") };
		bodies[0].cuts.push_back({ { 0, 0, head.z - p.base }, R.z });
		const Frame slanting = frameAt(p.x, p.y, p.base).inverse() * R.at(centre.x, centre.y, -depth - 22);
		bodies.push_back(a.extrude(a.rectangle(290, d + 60), slanting, 20, "steel plate"));
		PartDef* column = a.part(Kind::COLUMN, fmt("CHS %gx%g", d, wall), stub ? "short column on the wall of the core" : "column of the crown, on the column of the frame below", STEEL, COAT, bodies);
		column->length = head.z - p.base;
		if (column->count == 0) { column->with({ "Pset_ColumnCommon", "FireRating", "R 30" }); }
		a.place(column, frameAt(p.x, p.y, p.base), storey, p.name);
		if (!stub) { data.column = std::max(data.column, head.z - p.base); }
		// roof that rests on this support: half of the distances to the next supports
		auto line = [&](const Support& q) { return s.screen ? q.y : q.x; };
		auto position = [&](const Support& q) { return s.screen ? q.x : q.y; };
		double before = -1e9, after = 1e9;
		for (const Support& q : supports) { if (line(q) == line(p) && &q != &p) { (position(q) < position(p) ? before : after) = position(q) < position(p) ? std::max(before, position(q)) : std::min(after, position(q)); } }
		const std::vector<std::pair<double, double> > whole = clipLine(s.outline, s.screen, line(p));
		before = std::max(before, whole.front().first);
		after = std::min(after, whole.front().second);
		double left = 1e9, right = 1e9;
		for (double other : s.primary) { if (other < line(p)) { left = std::min(left, line(p) - other); } if (other > line(p)) { right = std::min(right, other - line(p)); } }
		const std::vector<std::pair<double, double> > across = clipLine(s.outline, !s.screen, position(p));
		left = std::min(left, line(p) - across.front().first);
		right = std::min(right, across.front().second - line(p));
		data.primary = std::max({ data.primary, position(p) - before, after - position(p) });
		data.strip = std::max(data.strip, (left + right) / 2);
		if (!stub) { data.area = std::max(data.area, (left + right) / 2 * (after - before) / 2 * 1e-6); }
	}
	data.primary /= up_plan;
}

void Crown::build()
{
	const int storey = t.storey[s.level];
	// purlins every 3 m in plan
	const double step = 2 * UNIT / up_plan, start = s.screen ? -(s.purlin0 + 60000) / up_plan : s.purlin0 / up_plan;
	for (int i = 0; i < 40; ++i)
	{
		const double y = start + i * step;
		const auto [x0, x1] = fit({ R.point({ 0, y, 0 }) }, R.x, EDGE_BEAM_1 + 100, EDGE_BEAM_1 + 100);
		if (x1 - x0 > 800 && x1 < 1e8) { purlins.push_back(y); }
	}
	group = a.assembly("CR", "Steel assembly", s.screen ? "Steel structure of the high crown" : "Steel structure of the winter garden roof", frameAt(0, 0, floorLevel(s.level)), storey, STEEL_FABRICATION);
	edges();
	for (const Edge& e : E) { wall(e); }
	panes();
	steel();
	columns();
	t.crowns.push_back(data);
}

// Flat glass roof of the hall between the prisms, above the winter garden and the office floor next to it. It falls to a gutter along the winter garden
void buildGapRoof(GlassTower& t)
{
	Author& a = t.a;
	const int storey = t.storey[L18];
	const double x0 = BRIDGE_0 + FRAME_1 + 5, x1 = BRIDGE_1 - FRAME_1 - 5, y0 = GAP_0 - 200, y1 = GAP_1 - 320, high = slabTop(L19) + 12, fall = 100;
	const Element group = a.assembly("GR", "Steel assembly", "Glass roof of the hall", frameAt(0, 0, high), storey, STEEL_FABRICATION);
	const Frame slope = frameZY({ 0, y0, high }, normalized({ 0, y1 - y0, -fall }), { 0, 0, 1 });		// x to the left when looking along the bars
	const double l = std::hypot(y1 - y0, fall);
	PartDef* ledger = a.part(Kind::BEAM, "RHS 150x150x6.3", "bolted to the edge of the floor, carries the glazing bars", STEEL, COAT, { a.extrude(a.hollow(150, 150, 6.3, 10), Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, x1 - x0) });
	ledger->length = x1 - x0;
	a.place(ledger, frameAt(x0, y0 + 75, high - 82), group);
	// steel channel with brackets to the posts of the winter garden
	const double g0 = y1 - 40, g1 = GAP_1 - 8, bottom = high - 312, front = high - fall - 4;
	std::vector<Body> bodies = { a.extrude(a.polygon({ { g0, front }, { g0, bottom }, { g1, bottom }, { g1, high - 22 }, { g1 - 6, high - 22 }, { g1 - 6, bottom + 6 }, { g0 + 6, bottom + 6 }, { g0 + 6, front } }), Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, x1 - x0, "stainless") };
	for (double x = BRIDGE_0 + 2 * UNIT; x < BRIDGE_1 - UNIT; x += 2 * UNIT) { bodies.push_back(a.box(x - x0 - 10, g1, bottom + 20, x - x0 + 10, GAP_1 + POST_0, bottom + 140, COAT)); }
	PartDef* gutter = a.part(Kind::GUTTER, "Gutter beam 350x210", "folded steel plate 6 mm, heated, on brackets", "1.4301", "stainless", bodies);
	gutter->length = x1 - x0;
	a.place(gutter, frameAt(x0, 0, 0), storey);
	const int n = static_cast<int>(std::lround((BRIDGE_1 - BRIDGE_0) / UNIT));
	auto barAt = [&](int i) { return i == 0 ? x0 + 32 : i == n ? x1 - 32 : BRIDGE_0 + i * UNIT; };
	for (int i = 0; i <= n; ++i)
	{
		const bool end = i == 0 || i == n;
		std::vector<Body> parts = { a.extrude(a.hollow(60, 100, 5, 8), frameAt(0, 50, 0), l), a.box(end ? -30 : -25, 100, 0, end ? 30 : 25, 108, l, "black") };
		if (!end) { parts.push_back(a.box(-6, 108, 150, 6, 144, l, "black")); }
		PartDef* bar = a.part(Kind::MULLION, "Glazing bar RHS 100x60x5", "steel, with the gaskets of the glass", STEEL, "dark frame", parts);
		bar->length = l;
		a.place(bar, Frame{ { barAt(i), slope.o.y, slope.o.z }, slope.x, slope.y, slope.z }, group);
	}
	for (int i = 0; i < n; ++i)
	{
		const double from = i == 0 ? x0 + 3 : barAt(i) + 8, w = (i + 1 == n ? x1 - 3 : barAt(i + 1) - 8) - from;
		const bool vent = i % 3 == 1;
		// slope.x points to -x
		std::vector<Body> parts = { a.box(-w, 108, 150, 0, 148, l + 30, "glass facade") };
		if (vent) { parts = { a.box(-w + 45, 112, 195, -45, 144, l - 15, "glass facade"), a.box(-w, 108, 150, 0, 150, 195), a.box(-w, 108, l - 15, 0, 150, l + 30), a.box(-w, 108, 195, -w + 45, 150, l - 15), a.box(-45, 108, 195, 0, 150, l - 15), a.box(-w / 2 - 200, 60, l - 90, -w / 2 + 200, 107, l - 30, "equipment light") }; }
		PartDef* pane = vent ? a.part(Kind::SKYLIGHT, "Smoke vent 1500 x 2700", "glazed flap with electric drive, opens with the smoke detectors", ALUMINIUM, "dark frame", parts) : a.part(Kind::GLASS_PANEL, "Roof glazing", "10 mm toughened / 16 / 2 x 8 mm laminated, Ug 1.0, g 0.25", GLASS_UNIT, "glass facade", parts);
		pane->width = vent ? w : 40;
		pane->height = l - 120;
		if (vent) { pane->weight = 180; }
		a.place(pane, Frame{ { from, slope.o.y, slope.o.z }, slope.x, slope.y, slope.z }, group);
	}
	PartDef* seal = a.part(Kind::FLASHING, "Sealing strip", "between the glass roof and the walls at the ends of the hall", ALUMINIUM, "aluminium", { a.box(-3.5, 105, 150, 3.5, 150, l + 30) });
	seal->length = l;
	for (double x : { x0 - 1, x1 + 1 }) { a.place(seal, Frame{ { x, slope.o.y, slope.o.z }, slope.x, slope.y, slope.z }, storey); }
	PartDef* flashing = a.part(Kind::FLASHING, "Flashing", "between the glass roof and the facade above it", ALUMINIUM, "aluminium", { a.box(0, 0, 0, x1 - x0, 45, slabTop(L19) + BUILD_UP + BAND / 2 - 6 - (high + 152)) });
	flashing->length = x1 - x0;
	a.place(flashing, frameAt(x0, GAP_0 - 47, high + 152), storey);
}

void buildCrowns(GlassTower& t)
{
	Spec high;
	high.name = "High crown";
	high.level = PLANT;
	high.outline = HIGH_PRISM;
	high.z0 = highRoof(0);
	high.gx = highRoof(1) - highRoof(0);
	high.gy = 0;
	high.glass = 26;
	high.screen = true;
	high.primary = { 4500, 13500, 22500 };
	high.purlin0 = HIGH_PRISM[2].x;
	for (double x : { 13500.0, 22500.0, 31500.0 }) { for (double y : { 13500.0, 22500.0 }) { high.cores.push_back({ x, y, floorLevel(PLANT) + CORE_TOP + CORE_ROOF }); } }
	Crown(t, high).build();

	Spec low;
	low.name = "Winter garden";
	low.level = L18;
	low.outline = LOW_PRISM;
	low.z0 = lowRoof(0);
	low.gx = 0;
	low.gy = lowRoof(1) - lowRoof(0);
	low.glass = 54;
	low.screen = false;
	low.primary = { 13500, 22500, 31500, 36000 };
	low.purlin0 = GAP_1;
	for (double y : { 29850.0, 36150.0 }) { low.cores.push_back({ 31500, y, floorLevel(L18) + CORE_TOP_2 + CORE_ROOF_2 }); }
	low.open0 = BRIDGE_0;
	low.open1 = BRIDGE_1;
	Crown(t, low).build();
	buildGapRoof(t);
}
