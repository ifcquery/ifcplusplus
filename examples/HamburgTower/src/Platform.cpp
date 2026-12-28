// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

// Viewing platform at +51.84 m: beams from the lift shaft over the 8 columns to the edge, an edge channel that continues the outer stringer of the stair
// and turns inwards on the last half turn, a channel around the lift shaft, a deck of larch boards and the lift head.

namespace
{
	constexpr double PLANK = 45, JOIST = 95;
	constexpr double BEAM_TOP = DECK - PLANK - JOIST;		// the beams end at the lower edge of the channels
	const char* const BEAM = "IPE160";
	constexpr double FRAME_X = SHAFT_X + STRINGER_WIDTH, FRAME_Y = SHAFT_Y + STRINGER_WIDTH;	// web of the channel around the lift shaft

	class Platform
	{
	public:
		explicit Platform(Tower& tower) : t(tower), a(tower.a), storey(tower.level[QUARTERS]) {}
		void build()
		{
			structure();
			deck();
			railing();
			liftHead();
		}

	private:
		void structure();
		void connect(const Vec3& at, const Vec3& x, double gap);
		void deck();
		void railing();
		void liftHead();
		static double web(double angle) { return platformEdge(angle) - STRINGER_WIDTH; }

		Tower& t;
		Author& a;
		int storey;
	};

	void Platform::connect(const Vec3& at, const Vec3& x, double gap)
	{
		// fin plate at a web or a column, 'gap' is the distance to the end of the beam that is bolted to it
		const double half_web = steelSection(BEAM).tw / 2;
		PartDef* fin = a.plate(Kind::CLEAT, "Fin plate of the platform", rect(gap > 30 ? 9 : 1, -60, gap + 70, 60), 10, "S355", "steel plate", { { gap + 35, -35, 18 }, { gap + 35, 35, 18 } });
		const Frame f = { at, x, { 0, 0, 1 }, cross(x, { 0, 0, 1 }) };
		a.place(fin, f.at(0, 0, half_web), storey);
		t.bolts(16, "8.8", 10 + 2 * half_web, Frame{ f.point({ 0, 0, half_web + 10 }), f.x, -f.y, -f.z }, { { gap + 35, -35 }, { gap + 35, 35 } }, storey);
	}

	void Platform::structure()
	{
		// edge channel in four pieces, it begins at the joint with the stringer of the stair
		const std::vector<double> joints = { TURN + LANDING + FACET / 2, TURN + 90 + FACET / 2, TURN + 180 + FACET / 2, TURN + 270 + FACET / 2, PLATFORM_END };
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			PartDef* part = a.part(Kind::EDGE_BEAM, "U300", "Edge channel of the platform", "S355", "steel light", { a.mesh(sweepFacets(channel(true), joints[i], joints[i + 1], platformEdge, [](double) { return DECK; })) });
			part->length = (joints[i + 1] - joints[i]) * PI / 180 * platformEdge((joints[i] + joints[i + 1]) / 2);
			a.place(part, Frame(), storey);
		}
		// channel around the lift shaft, it is carried by the columns of the shaft
		std::vector<std::vector<Vec3> > rings;
		for (const Pt& corner : { Pt{ -1, -1 }, Pt{ 1, -1 }, Pt{ 1, 1 }, Pt{ -1, 1 } })
		{
			std::vector<Vec3> ring;
			for (const Pt& p : Polygon{ { -100, 0 }, { -100, -16 }, { -10, -16 }, { -10, -284 }, { -100, -284 }, { -100, -300 }, { 0, -300 }, { 0, 0 } })
			{
				ring.push_back({ corner.x * (FRAME_X + p.x), corner.y * (FRAME_Y + p.x), p.y });
			}
			rings.push_back(ring);
		}
		PartDef* frame = a.part(Kind::EDGE_BEAM, "U300", "Welded frame around the lift shaft", "S355", "steel light", { a.mesh(sweepClosed(rings)) });
		frame->length = 4 * (FRAME_X + FRAME_Y);
		a.place(frame, frameAt(0, 0, DECK), storey);
		const double column_face = CORE_Y + steelSection("HEA160").h / 2;
		PartDef* bracket = a.plate(Kind::CLEAT, "Bracket at the lift shaft", rect(1, -120, FRAME_Y - 10 - column_face - 1, 120), 15, "S355", "steel plate");
		for (double side : { -1.0, 1.0 })
		{
			for (double x : { -CORE_X, 0.0, CORE_X })
			{
				const Vec3 out = { 0, side, 0 };
				a.place(bracket, Frame{ { x, side * column_face, DECK - STRINGER_HEIGHT / 2 }, out, { 0, 0, 1 }, cross(out, { 0, 0, 1 }) }.at(0, 0, -7.5), storey);
			}
		}

		// beams from this frame to the columns and further to the edge. Those at the odd columns point to the corners of the shaft
		const SteelSection& section = steelSection(BEAM);
		const double axis = BEAM_TOP - section.h / 2, half = section.b / 2;
		auto beam = [&](const std::string& description, const Vec3& from, const Vec3& d, double begin, double end)
		{
			a.place(a.member(Kind::BEAM, description, BEAM, end - begin, "S355", "steel light"), frameZY(from + d * begin, d, { 0, 0, 1 }), storey);
		};
		for (int c = 0; c < 8; ++c)
		{
			const Vec3 column = onCircle(45 * c, COLUMN_RADIUS, axis);
			const Vec3 target = { c % 4 == 2 ? 0 : (column.x > 0 ? CORE_X : -CORE_X), c % 4 == 0 ? 0 : (column.y > 0 ? CORE_Y : -CORE_Y), axis }, d = normalized(column - target);
			const double skew = c % 4 == 0 ? 0 : std::abs(d.x / d.y), begin = c % 4 == 0 ? (FRAME_X - CORE_X) : (FRAME_Y - CORE_Y) / std::abs(d.y);
			const double gap = 25 + half * skew, to_column = length(column - target) - COLUMN_DIAMETER / 2;
			const Vec3 start = target + d * begin, face = target + d * to_column;
			beam("Beam between the lift shaft and the column", start, d, gap, to_column - begin - 25);
			connect(start, d, gap);
			connect(face, -d, 25);
			if (c == 0)
			{
				continue;		// here the stair arrives
			}
			const Vec3 outside = column + d * (COLUMN_DIAMETER / 2);
			double l = 0;
			for (double step = 500; step > 0.05; step /= 2)
			{
				const Vec3 p = outside + d * (l + step);
				l += std::hypot(p.x, p.y) < facetRadius(TURN + walkedAngle(p), web) - 1 ? step : 0;
			}
			beam("Cantilever of the platform", outside, d, 25, l - 40);
			connect(outside, d, 25);
			connect(outside + d * l, -d, 40);
		}
		// ring between the columns. At the even ones it is bolted to the plates of the lattice, which lie in the plane of the beam
		for (int c = 0; c < 8; ++c)
		{
			const Vec3 p = onCircle(45 * c, COLUMN_RADIUS, axis), q = onCircle(45 * (c + 1), COLUMN_RADIUS, axis), d = normalized(q - p), aside = cross(d, { 0, 0, 1 }) * (15.0 / 2 + section.tw / 2 + 0.5);
			const double l = length(q - p), at_node = 362, at_column = COLUMN_DIAMETER / 2 + 45;
			const bool begins_at_node = c % 2 == 0;
			beam("Ring beam of the platform", p + aside, d, begins_at_node ? at_node : at_column, l - (begins_at_node ? at_column : at_node));
			const Vec3 node = begins_at_node ? p : q, plain = begins_at_node ? q : p, to_plain = begins_at_node ? d : -d;
			const Vec3 up = { 0, 0, 1 }, normal = normalized(aside);
			t.bolts(16, "8.8", 15 + section.tw + 0.5, Frame{ node + to_plain * 397 - normal * 7.5, d, cross(normal, d), normal }, { { 0, -35 }, { 0, 35 } }, storey);
			// the web of the beam lies beside the plane through the axis of the column
			PartDef* fin = a.plate(Kind::CLEAT, "Fin plate of the platform", rect(COLUMN_DIAMETER / 2, -60, at_column + 70, 60), 15, "S355", "steel plate", { { at_column + 35, -35, 18 }, { at_column + 35, 35, 18 } });
			const Frame f = { plain, -to_plain, up, cross(-to_plain, up) };
			a.place(fin, f.at(0, 0, -7.5), storey);
			t.bolts(16, "8.8", 15 + section.tw + 0.5, Frame{ plain - to_plain * (at_column + 35) - normal * 7.5, d, cross(normal, d), normal }, { { 0, -35 }, { 0, 35 } }, storey);
		}
	}

	void Platform::deck()
	{
		Polygon outline, support;
		auto corner = [&](double angle, double radius)
		{
			const Vec3 p = onCircle(angle, radius - 12), q = onCircle(angle, radius - 30);
			outline.push_back({ p.x, p.y });
			support.push_back({ q.x, q.y });
		};
		for (double angle = TURN + LANDING; angle < PLATFORM_END - 1; angle += FACET)
		{
			corner(angle, web(angle));
		}
		// at the end of the stair the deck reaches to the inner stringer
		for (double angle : { PLATFORM_END, PLATFORM_END + FACET, PLATFORM_END + 2 * FACET })
		{
			corner(angle, INNER_WEB - STRINGER_WIDTH);
		}
		int number = 0;
		for (const Polygon& board : boards(outline, { rect(-FRAME_X - 6, -FRAME_Y - 6, FRAME_X + 6, FRAME_Y + 6) }, 0, 140, 6))
		{
			PartDef* part = a.part(Kind::FLOORING, "Deck board", "Larch, grooved", "Larch", number++ % 5 == 2 ? "larch dark" : "larch", { a.extrude(a.polygon(board), Frame(), PLANK) });
			part->width = PLANK;
			a.place(part, frameAt(0, 0, DECK - PLANK), storey);
		}
		for (const Polygon& joist : boards(support, { rect(-FRAME_X - 10, -FRAME_Y - 10, FRAME_X + 10, FRAME_Y + 10) }, 90, 60, 440))
		{
			PartDef* part = a.part(Kind::MEMBER, "Joist", "Below the deck", "Larch", "batten", { a.extrude(a.polygon(joist), Frame(), JOIST) });
			part->length = std::hypot(joist[1].x - joist[0].x, joist[1].y - joist[0].y);
			a.place(part, frameAt(0, 0, BEAM_TOP), storey);
		}
		SpaceInfo info = { "16.01", "Viewing platform", "Viewing platform" };
		info.external = true;
		info.publicArea = true;
		info.persons = 80;
		a.addSpace(storey, info, { outline, {} }, DECK, 2500);
	}

	void Platform::railing()
	{
		// the same railing as on the stair, it follows the edge. It ends where the visitors step from the stair onto the platform
		for (int piece = 0; piece < 4; ++piece)
		{
			const double from = TURN + LANDING + FACET / 2 + piece * 90, to = piece == 3 ? PLATFORM_END : from + 90;
			std::vector<Body> bodies;
			auto line = [&](double inside, double height)
			{
				std::vector<Vec3> path;
				for (double angle : facetAngles(from, to))
				{
					path.push_back(onFacet(angle, [&](double at) { return platformEdge(at) - inside; }, height));
				}
				return path;
			};
			const std::vector<double> corners = facetAngles(from, to);
			for (size_t i = 1; i < corners.size() - (piece == 3 ? 0 : 1); ++i)
			{
				t.railingPost(bodies, frameZX(onCircle(corners[i], platformEdge(corners[i]) - 50, 0), { 0, 0, 1 }, outwards(corners[i])));
				if (i % 2 == 1)
				{
					a.assign(t.lighting, a.place(t.stairLight(), frameZX(onCircle(corners[i], platformEdge(corners[i]) - 71, DECK + 340), -outwards(corners[i]), { 0, 0, 1 }), storey));
				}
			}
			for (double height : RAILING_WIRES)
			{
				bodies.push_back(a.tube(line(50, height), 3, "wire"));
			}
			const std::vector<Vec3> rail = line(HANDRAIL_INSIDE, RAILING - HANDRAIL_RADIUS);
			bodies.push_back(a.tube(rail, HANDRAIL_RADIUS, "stainless", HANDRAIL_RADIUS - 3));
			PartDef* part = a.part(Kind::RAILING, "Railing of the platform", "Flat steel posts, stainless steel wires and handrail", "1.4401", "stainless", bodies);
			part->length = pathLength(rail);
			part->height = RAILING;
			a.place(part, frameAt(0, 0, DECK), storey);
		}
	}

	void Platform::liftHead()
	{
		// panels of glass around the shaft and a dark roof. The doors are in the south
		const double x = CORE_X + 90, y = CORE_Y + 86, height = LIFT_HEAD - DECK - 12, thickness = 24, door = 2330;
		auto panel = [&](double width, double from, double to) { PartDef* p = a.part(Kind::GLASS_PANEL, "Panel of the lift head", "Laminated glass, translucent", "Laminated glass", "shaft glass", { a.box(0, 0, from, width, thickness, to) }); p->width = thickness; p->length = to - from; return p; };
		for (int side : { -1, 1 })
		{
			const double x0 = side < 0 ? -x : 4;
			a.place(panel(x - 4, 5, height), frameAt(x0, y, DECK), storey);								// north
			a.place(panel(x - 4, door, height), frameAt(x0, -y - thickness, DECK), storey);				// above the doors
			for (int half : { 0, 1 })
			{
				// west and east
				a.place(panel(y + thickness - 2, 5, height), Frame{ { side * (x + (side < 0 ? 0 : thickness)), half == 0 ? -y - thickness : 2.0, DECK }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, storey);
			}
		}
		// piers beside the doors
		for (const auto& [from, to] : std::vector<std::pair<double, double> >{ { -x, -1270 }, { -190, 190 }, { 1270, x } })
		{
			a.place(panel(to - from, 5, door - 4), frameAt(from, -y - thickness, DECK), storey);
		}
		PartDef* roof = a.part(Kind::ROOFING, "Roof of the lift head", "Sheet metal on insulation, with a drip edge", "Aluminium", "anthracite", { a.box(-x - thickness - 30, -y - thickness - 30, 0, x + thickness + 30, y + thickness + 30, 90) });
		roof->width = 90;
		a.place(roof, frameAt(0, 0, LIFT_HEAD - 10), storey);
	}
}

void buildPlatform(Tower& t) { Platform(t).build(); }
