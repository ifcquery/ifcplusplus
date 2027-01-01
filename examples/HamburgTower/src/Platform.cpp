// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Stringers.h"

// Viewing platform at +51.84 m: beams from the lift shaft over the 8 columns to the edge, an edge channel that continues the outer stringer of the stair
// and turns inwards on the last half turn, a channel around the lift shaft, a deck of larch boards and the lift head.
// The edge channel comes in the same segments as the stringer, with the outer beams and the brackets of the hull welded to it. All other beams are bolted.

namespace
{
	constexpr double PLANK = 45, JOIST = 90, PAD = 5;
	const Vec3 UP = { 0, 0, 1 };
	const char* const BEAM = "IPE160";

	class Platform
	{
	public:
		explicit Platform(Tower& tower) : t(tower), a(tower.a), storey(tower.level[QUARTERS]) {}
		void build()
		{
			edge();
			edgeEnd();
			shaftFrame();
			ringBeams();
			deck();
			liftHead();
		}

	private:
		void edge();
		void edgeEnd();
		void shaftFrame();
		void ringBeams();
		void fin(Workpiece& piece, int steel, const Frame& inverse, const Vec3& at, const Vec3& normal, const Vec3& x, double begin);
		void deck();
		void liftHead();
		static double web(double angle) { return platformEdge(angle) - STRINGER_WIDTH; }
		// a beam that carries the joists
		void support(const Vec3& from, const Vec3& to) { supports.push_back({ { from.x, from.y }, { to.x, to.y } }); }

		Tower& t;
		Author& a;
		int storey;
		std::vector<std::pair<Pt, Pt> > supports;
	};

	// Beams between the ring and the edge at the corners between the columns
	struct SecondaryBeam
	{
		double angle, begin, end;		// distances from the web of the ring beam, along the beam
		Vec3 from, d;					// on the outer face of this web
	};
	Frame ringBeam(int c)
	{
		// z leads from column c to the next one, y is up. The web lies beside the plates at the columns, on the inner side
		const Vec3 p = columnAxis(c, PLATFORM_BEAM_AXIS), d = normalized(columnAxis(c + 1, PLATFORM_BEAM_AXIS) - p);
		return frameZY(p + cross(d, UP) * (15.0 / 2 + steelSection(BEAM).tw / 2 + 0.5), d, UP);
	}
	std::vector<SecondaryBeam> secondaryBeams(int c)
	{
		std::vector<SecondaryBeam> beams;
		const Frame ring = ringBeam(c);
		const SteelSection& section = steelSection(BEAM);
		const Vec3 out = cross(UP, ring.z);
		for (int corner = 4 * c + 1; corner < 4 * c + 4; ++corner)
		{
			if (corner < 2 || corner == 31) { continue; }		// here the stair arrives, and there the edge channel ends at the inner stringer
			SecondaryBeam b;
			b.angle = TURN + corner * FACET;
			b.d = outwards(b.angle);
			const double c0 = dot(b.d, out), skew = std::sqrt(std::max(0.0, 1 - c0 * c0)) / c0;
			b.from = b.d * ((dot(ring.o, out) + section.tw / 2) / c0) + UP * PLATFORM_BEAM_AXIS;
			b.begin = (section.b / 2 + 15) / c0 + section.b / 2 * skew - section.tw / 2;
			b.end = toPlatformEdge(b.from, b.d);
			beams.push_back(b);
		}
		return beams;
	}

	void Platform::edge()
	{
		std::vector<double> joints;
		for (double joint : stringerJoints(true)) { if (joint > TURN + FACET) { joints.push_back(joint); } }
		joints.push_back(PLATFORM_END);
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			StringerSegment piece(t, StringerSegment::EDGE, joints[i], joints[i + 1], Frame());
			for (double angle = TURN + FACET; angle < PLATFORM_END; angle += FACET) { if (piece.contains(angle)) { piece.rimBracket(angle); } }
			for (int c = 0; c < 8; ++c)
			{
				const PlatformBeam b = platformBeam(c);
				const Vec3 end = b.target + b.d * b.to_edge;
				if (c > 0 && piece.contains(TURN + walkedAngle(end)))
				{
					// where there are no struts, only a short piece with an end plate is welded to the channel
					const double joint = b.to_edge - FIXED_BEAM_JOINT;
					piece.platformBeam("HEB160", b.target, b.d, fixedBeam(c) ? joint : b.to_column + COLUMN_DIAMETER / 2 + 25, b.to_edge, "platform beam strong", fixedBeam(c));
					if (fixedBeam(c)) { t.bolts(20, "10.9", 40, frameZY(b.target + b.d * (joint - 20), b.d, UP), JOINT_BOLTS, storey); }
					support(b.target + b.d * (b.to_column + 110), end);
				}
				for (const SecondaryBeam& s : secondaryBeams(c))
				{
					if (!piece.contains(s.angle)) { continue; }
					piece.platformBeam(BEAM, s.from, s.d, s.begin, s.end, "platform beam");
					support(s.from + s.d * s.begin, s.from + s.d * s.end);
				}
			}
			piece.place(Frame(), storey);
			if (i > 0) { spliceStringer(t, true, joints[i], storey); }
		}
	}

	void Platform::edgeEnd()
	{
		// the edge channel ends beside the inner stringer of the stair, which has reached the same level. Both are bolted together through a packer
		constexpr double BEFORE_END = 85, X = 30, Y = 40, LEVEL = -180, THICKEST = 40;
		const double angle = PLATFORM_END - BEFORE_END / INNER_WEB * 180 / PI;
		auto normal = [&](bool outer, double at) { const Vec3 along = flangeFrame(outer, at, 0, true).x; return normalized(Vec3{ -along.y, along.x, 0 }); };
		const Vec3 n = normal(false, angle - 360), beside = onFacet(angle, web, DECK + LEVEL);
		const Frame f = { onFacet(angle, [](double) { return INNER_WEB; }, DECK + LEVEL), cross(UP, n), UP, n };
		std::vector<Vec3> holes;
		std::vector<Pt> bolts;
		for (int x : { -1, 1 }) { for (int y : { -1, 1 }) { holes.push_back({ x * X, y * Y, 18 }); bolts.push_back({ x * X, y * Y }); } }
		a.place(cutPlate(a, Kind::CLEAT, "Packer between the edge channel and the inner stringer", rect(-60, -70, 60, 70), THICKEST, "steel plate", holes, { { f.inverse().point(beside), f.inverse().direction(normal(true, angle)) } }), f, storey);
		t.bolts(16, "8.8", 20 + dot(beside - f.o, n), f.at(0, 0, -10), bolts, storey);
	}

	void Platform::fin(Workpiece& piece, int steel, const Frame& inverse, const Vec3& at, const Vec3& normal, const Vec3& x, double begin)
	{
		// fin plate on a web. The beam in the direction x begins at the distance 'begin' from 'at' and is bolted to the plate
		constexpr double THICKNESS = 10, HEIGHT = 120;
		const double half_web = steelSection(BEAM).tw / 2, aside = half_web + THICKNESS / 2, hole = begin + 35;
		const Frame f = { at, x, UP, cross(x, UP) };
		const Vec3 n = f.inverse().direction(normal), middle = { -aside * n.z / n.x, 0, aside }, half = { 0, HEIGHT / 2, 0 };
		const int number = piece.add(cutPlate(a, Kind::CLEAT, "Fin plate of the platform", rect(-10, -HEIGHT / 2, begin + 70, HEIGHT / 2), THICKNESS, "steel plate", { { hole, -35, 18 }, { hole, 35, 18 } }, { { { 0, 0, -half_web }, -n } }), inverse * f.at(0, 0, half_web));
		piece.weld("platform fin", number, steel, inverse * f, plateBeads(middle - half, middle + half, { 0, 0, 1 }, THICKNESS, n, piece.leg("platform fin")), 2 * HEIGHT);
		t.bolts(16, "8.8", THICKNESS + 2 * half_web, Frame{ f.point({ hole, 0, half_web + THICKNESS }), f.x, -f.y, -f.z }, { { 0, -35 }, { 0, 35 } }, storey);
	}

	void Platform::shaftFrame()
	{
		// four channels around the lift shaft, welded in the workshop: 3.2 m x 2.4 m. It is bolted to the columns of the shaft
		Workpiece piece(t, "Frame around the lift shaft", "FR");
		const Polygon section = { { -100, 0 }, { -100, -16 }, { -10, -16 }, { -10, -284 }, { -100, -284 }, { -100, -300 }, { 0, -300 }, { 0, 0 } };
		std::vector<double> setback;
		for (const Pt& p : section) { setback.push_back(p.y > -1 || p.y < 1 - STRINGER_HEIGHT ? 1 + 16 * std::tan(PI / 6) : 1); }
		const std::vector<Pt> corners = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };		// south, east, north, west
		std::vector<std::vector<Vec3> > rings;
		for (const Pt& corner : corners)
		{
			std::vector<Vec3> ring;
			for (const Pt& p : section) { ring.push_back({ corner.x * (FRAME_X + p.x), corner.y * (FRAME_Y + p.x), p.y }); }
			rings.push_back(ring);
		}
		const MitredSection frame = mitred(section, setback, rings, true);
		std::vector<int> sides;
		auto own = [&](size_t i) { const Vec3 p = rings[i][7], q = rings[(i + 1) % 4][7]; return frameZX((p + q) * 0.5, UP, normalized(q - p)); };
		auto local = [&](Mesh mesh, const Frame& f) { mesh.place(f.inverse()); return mesh; };
		for (size_t i = 0; i < 4; ++i)
		{
			PartDef* part = a.part(Kind::EDGE_BEAM, "U300", "Frame around the lift shaft", "S355", "steel light", { a.mesh(local(frame.pieces[i], own(i))) });
			part->length = std::round(frame.lengths[i]);
			sides.push_back(piece.add(part, own(i)));
		}
		for (size_t i = 0; i < 4; ++i)
		{
			const Frame corner = frameZX(rings[(i + 1) % 4][7], UP, own(i).x);
			piece.weld("shaft frame", sides[i], sides[(i + 1) % 4], corner, std::vector<Mesh>{ local(frame.welds[i], corner) }, STRINGER_HEIGHT + 2 * std::sqrt(2.0) * STRINGER_WIDTH);
		}
		// beams to the columns. Those at the odd columns point to the corners of the shaft
		for (int c = 0; c < 8; ++c)
		{
			const PlatformBeam b = platformBeam(c);
			const bool along_x = c % 4 == 0;
			const Vec3 normal = along_x ? Vec3{ b.d.x > 0 ? 1.0 : -1.0, 0, 0 } : Vec3{ 0, b.d.y > 0 ? 1.0 : -1.0, 0 };
			const double start = along_x ? FRAME_X - CORE_X : (FRAME_Y - CORE_Y) / std::abs(b.d.y), skew = along_x ? 0 : std::abs(b.d.x / b.d.y), gap = 25 + steelSection(BEAM).b / 2 * skew;
			const Vec3 at = b.target + b.d * start;
			fin(piece, sides[along_x ? (c == 0 ? 3 : 1) : (b.d.y > 0 ? 2 : 0)], frameAt(0, 0, DECK).inverse(), at, normal, b.d, gap);
			const double l = b.to_column - COLUMN_DIAMETER / 2 - 25 - start - gap;
			a.place(a.member(Kind::BEAM, "Beam between the lift shaft and the column", BEAM, l, "S355", "steel light"), frameZY(at + b.d * gap, b.d, UP), storey);
			support(at + b.d * gap, at + b.d * (gap + l));
		}
		piece.place(frameAt(0, 0, DECK), storey);
	}

	void Platform::ringBeams()
	{
		const double web = steelSection(BEAM).tw, plate = 15;
		for (int c = 0; c < 8; ++c)
		{
			// at the even columns it is bolted to the plates of the lattice, which lie in the plane of the beam
			const Frame ring = ringBeam(c), inverse = ring.inverse();
			const double l = length(columnAxis(c + 1, 0) - columnAxis(c, 0));
			const bool even = c % 2 == 0;
			const double at_node = 352, at_column = 135, begin = even ? at_node : at_column, end = l - (even ? at_column : at_node), edge = 45;		// distance of the holes from the end
			Workpiece piece(t, "Ring beam of the platform", "RB");
			const int beam = piece.add(a.member(Kind::BEAM, "Ring beam of the platform", BEAM, end - begin, "S355", "steel light"), frameAt(0, 0, begin));
			const Vec3 out = cross(UP, ring.z);
			for (const SecondaryBeam& s : secondaryBeams(c)) { fin(piece, beam, inverse, s.from, out, s.d, s.begin); }
			piece.place(ring, storey);
			support(ring.point({ 0, 0, begin }), ring.point({ 0, 0, end }));
			std::vector<Pt> positions;
			for (double at : { begin + edge, begin + edge + 70, end - edge - 70, end - edge }) { for (int row : { -1, 1 }) { positions.push_back({ at, row * 35.0 }); } }
			t.bolts(16, "8.8", plate + 0.5 + web, Frame{ ring.o + out * (web / 2 + 0.5 + plate), ring.z, UP, -out }, positions, storey);
		}
	}

	// Part of a board between two values of x or y
	Polygon cutBoard(const Polygon& board, bool along_y, double from, double to)
	{
		Polygon result = board;
		for (int side : { 1, -1 })
		{
			const double limit = side > 0 ? from : to;
			const Polygon p = result;
			result.clear();
			for (size_t i = 0; i < p.size(); ++i)
			{
				const Pt &a = p[i], &b = p[(i + 1) % p.size()];
				const double da = side * ((along_y ? a.y : a.x) - limit), db = side * ((along_y ? b.y : b.x) - limit);
				if (da >= 0) { result.push_back(a); }
				if ((da > 0 && db < 0) || (da < 0 && db > 0)) { result.push_back(mix(a, b, da / (da - db))); }
			}
		}
		return result;
	}

	// Divides a board into pieces of not more than 5 m, the joints are at some of these places
	std::vector<Polygon> dividedBoard(const Polygon& board, bool along_y, const std::vector<double>& places, double shift)
	{
		constexpr double LONGEST = 5000, GAP = 4;
		double from = 1e9, to = -1e9;
		for (const Pt& p : board) { from = std::min(from, along_y ? p.y : p.x); to = std::max(to, along_y ? p.y : p.x); }
		const int parts = static_cast<int>(std::ceil((to - from + 2 * std::abs(shift)) / LONGEST));
		std::vector<Polygon> pieces;
		double start = from;
		for (int i = 1; i <= parts; ++i)
		{
			double joint = to + 1;
			if (i < parts && !places.empty())
			{
				const double wish = mix(from, to, i / static_cast<double>(parts)) + shift;
				joint = *std::min_element(places.begin(), places.end(), [&](double a, double b) { return std::abs(a - wish) < std::abs(b - wish); });
			}
			pieces.push_back(cutBoard(board, along_y, start - (i == 1 ? 1 : 0), joint - (i < parts ? GAP / 2 : 0)));
			start = joint + GAP / 2;
		}
		return pieces;
	}

	void Platform::deck()
	{
		Polygon outline, inside;
		auto corner = [&](double angle, double radius)
		{
			const Vec3 p = onCircle(angle, radius - 12), q = onCircle(angle, radius - 30);
			outline.push_back({ p.x, p.y });
			inside.push_back({ q.x, q.y });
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
		// the joists rest on pads on the beams, there are also their joints
		std::vector<double> axes;
		PartDef* pad = a.part(Kind::GROUT, "Pad 60x80x5", "Between a joist and its beam", "EPDM", "anthracite", { a.box(-30, -40, 0, 30, 40, PAD) });
		for (const Polygon& joist : boards(inside, { rect(-FRAME_X - 10, -FRAME_Y - 10, FRAME_X + 10, FRAME_Y + 10) }, 90, 60, 440))
		{
			const auto [left, right] = std::minmax_element(joist.begin(), joist.end(), [](const Pt& p, const Pt& q) { return p.x < q.x; });
			const auto [low, high] = std::minmax_element(joist.begin(), joist.end(), [](const Pt& p, const Pt& q) { return p.y < q.y; });
			const double x = (left->x + right->x) / 2;
			axes.push_back(x);
			std::vector<double> crossings;
			for (const auto& [p, q] : supports)
			{
				if (std::abs(q.x - p.x) < 0.25 * std::abs(q.y - p.y) || (p.x - x) * (q.x - x) > 0) { continue; }
				const double y = p.y + (q.y - p.y) * (x - p.x) / (q.x - p.x);
				if (y < low->y + 60 || y > high->y - 60) { continue; }
				if (std::none_of(crossings.begin(), crossings.end(), [&](double other) { return std::abs(other - y) < 90; })) { crossings.push_back(y); }
			}
			for (double y : crossings) { a.place(pad, frameAt(x, y, PLATFORM_BEAM_TOP), storey); }
			for (const Polygon& piece : dividedBoard(joist, true, crossings, 0))
			{
				PartDef* part = a.part(Kind::MEMBER, "Joist", "Below the deck", "Larch", "batten", { a.extrude(a.polygon(piece), Frame(), JOIST) });
				double from = 1e9, to = -1e9;
				for (const Pt& p : piece) { from = std::min(from, p.y); to = std::max(to, p.y); }
				part->length = std::round(to - from);
				a.place(part, frameAt(0, 0, PLATFORM_BEAM_TOP + PAD), storey);
			}
		}
		int number = 0;
		for (const Polygon& board : boards(outline, { rect(-FRAME_X - 6, -FRAME_Y - 6, FRAME_X + 6, FRAME_Y + 6) }, 0, 140, 6))
		{
			// the joints are above the joists
			for (const Polygon& piece : dividedBoard(board, false, axes, number % 2 == 0 ? 500 : -500))
			{
				PartDef* part = a.part(Kind::FLOORING, "Deck board", "Larch, grooved", "Larch", number % 5 == 2 ? "larch dark" : "larch", { a.extrude(a.polygon(piece), Frame(), PLANK) });
				part->width = PLANK;
				a.place(part, frameAt(0, 0, DECK - PLANK), storey);
			}
			++number;
		}
		SpaceInfo info = { "16.01", "Viewing platform", "Viewing platform" };
		info.external = true;
		info.publicArea = true;
		info.persons = 80;
		a.addSpace(storey, info, { outline, {} }, DECK, 2500);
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
