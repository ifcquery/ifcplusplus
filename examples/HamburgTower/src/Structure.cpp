// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

// Primary structure: foundation slab with the hydraulic levelling ring, 8 columns with the diamond lattice between them, the steel frame of the lift shaft
// that is held by horizontal tubes at each node, and the inclined struts that carry the outer stringer of the stair and the edge of the platform.

namespace
{
	const double CHORD = 2 * COLUMN_RADIUS * std::sin(PI / 8);		// between two columns
	constexpr double RADIUS = COLUMN_DIAMETER / 2;
	constexpr double NODE_LENGTH = 600;				// a node is a short piece of the column with the plates, the columns are plugged on it
	constexpr double COLUMN_TOP = DECK - 150;		// below the cap plate
	constexpr double GUSSET_THICKNESS = 15;
	constexpr double BRACE_DIAMETER = 100;
	constexpr double SHAFT_FOOT = -60;
	const char* const SHAFT_BEAM = "IPE160";

	// column 0 is in the west, column 2 in the north
	Vec3 columnAxis(int column, double z) { return onCircle(45 * column, COLUMN_RADIUS, z); }
	bool lower(int node) { return node < QUARTERS; }		// the lower half of the tower has thicker tubes

	// The tubes of the lattice have a slot at both ends and are pushed on the gusset plates. Distances from the node
	struct Slot
	{
		double start;		// of the tube
		double end() const { return start + 205; }
		double plate() const { return start + 190; }
		double bolt(int i) const { return start + 60 + 80 * i; }
		Vec3 hole(double angle, int i) const { return { bolt(i) * std::cos(angle), bolt(i) * std::sin(angle), 22 }; }
	};
	Slot slotAtColumn(double slope) { return { std::ceil((RADIUS + 20 + BRACE_DIAMETER / 2 * std::sin(slope)) / std::cos(slope) / 10) * 10 }; }
	const double SLOPE = std::atan2(STOREY / 2, CHORD);		// of the diagonals

	// Corners of the gusset plate at the end of a brace that starts at the node with the slope 'angle'
	std::pair<Pt, Pt> plateEnd(double angle, double at)
	{
		const double c = std::cos(angle), s = std::sin(angle), half_width = 45;
		return { { at * c + half_width * s, at * s - half_width * c }, { at * c - half_width * s, at * s + half_width * c } };
	}

	// They start at the node one storey below. The first flight and its landing stand on the ground
	constexpr int FIRST_STRUT = 3, LAST_STRUT = 2 * QUARTERS + 5;
	struct StrutData
	{
		double angle, level, run, rise, slope;
		int column, node;
	};
	StrutData strutAt(int m)
	{
		StrutData s;
		s.angle = 45 * m;
		s.level = walkLevel(s.angle);
		s.column = m % 8;
		s.node = m <= 2 * QUARTERS ? m - 2 : (m % 2 == 0 ? 2 * QUARTERS - 2 : 2 * QUARTERS - 1);
		s.run = (m <= 2 * QUARTERS ? stairEdge(s.angle) : platformEdge(s.angle)) - STRINGER_WIDTH / 2 - COLUMN_RADIUS;
		s.rise = s.level - STRINGER_HEIGHT - 55 - nodeLevel(s.node);
		s.slope = std::atan2(s.rise, s.run);
		return s;
	}

	class Structure
	{
	public:
		explicit Structure(Tower& tower) : t(tower), a(tower.a) {}
		void build()
		{
			foundation();
			columns();
			lattice();
			shaft();
			spokes();
			struts();
		}

	private:
		void foundation();
		void columns();
		void lattice();
		void shaft();
		void spokes();
		void struts();
		void nodePlates(Assembly& piece, int column, int node, double origin);
		void plug(Assembly& piece, double z, bool up, const std::string& node_section, const std::string& column_section);
		// tube with a slot at both ends that is bolted to the gusset plates. 'from' and 'to' are the nodes
		void brace(Kind kind, const std::string& name, const std::string& section, const Vec3& from, const Vec3& to, const Vec3& normal, const Slot& slot_from, const Slot& slot_to, int where);

		Tower& t;
		Author& a;
	};

	void Structure::foundation()
	{
		PartDef* slab = a.part(Kind::RAFT, "Foundation slab", "Circular slab on the landfill, 16 m wide and 0.70 m thick", "C30/37", "concrete slab", { a.extrude(a.polygon(regularPolygon(FOUNDATION_RADIUS, 64)), Frame(), FOUNDATION_THICKNESS) });
		a.place(slab, frameAt(0, 0, FOUNDATION_TOP - FOUNDATION_THICKNESS), t.foundation);

		// the landfill settles: 12 hydraulic jacks below the ring and the lift shaft keep the tower vertical
		const double grout = 20, base = 30, lift = -RING_HEIGHT - base - (FOUNDATION_TOP + grout + base);		// height of the cylinder with its piston
		PartDef* pad = a.part(Kind::GROUT, "Grout pad", "Below the jack", "C30/37", "concrete", { a.box(-210, -210, 0, 210, 210, grout) });
		PartDef* base_plate = a.plate(Kind::BASE_PLATE, "Base plate of the jack", rect(-200, -200, 200, 200), base, "S355", "steel plate", { { -155, -155, 28 }, { 155, -155, 28 }, { 155, 155, 28 }, { -155, 155, 28 } });
		PartDef* cylinder = a.part(t.jack, "Hydraulic jack 2000 kN", "Levels the tower when the ground settles", "Hydraulic cylinder", "hydraulic", { a.cylinder({ 0, 0, 0 }, { 0, 0, lift - 200 }, 240),
			a.cylinder({ 0, 0, lift - 200 }, { 0, 0, lift - 25 }, 150, "chrome"), a.revolve({ { 0, lift - 25 }, { 95, lift - 25 }, { 110, lift - 8 }, { 110, lift }, { 0, lift } }, {}, "steel"),
			a.cylinder({ 115, 0, 60 }, { 155, 0, 60 }, 40, "chrome"), a.cylinder({ 115, 0, lift - 250 }, { 155, 0, lift - 250 }, 40, "chrome") });
		cylinder->with({ "Pset_ActuatorTypeHydraulicActuator", "InputPressure", Property::PRESSURE, 5e7 });
		PartDef* head = a.plate(Kind::BASE_PLATE, "Head plate of the jack", rect(-140, -140, 140, 140), base, "S355", "steel plate");
		PartDef* anchor = a.anchor(24, "8.8", 450, grout, base);
		std::vector<Frame> feet;
		for (int c = 0; c < 8; ++c)
		{
			feet.push_back(frameZX(columnAxis(c, FOUNDATION_TOP), { 0, 0, 1 }, outwards(45 * c)));
		}
		for (int corner = 0; corner < 4; ++corner)
		{
			feet.push_back(frameAt(corner % 2 == 0 ? -CORE_X : CORE_X, corner < 2 ? -CORE_Y : CORE_Y, FOUNDATION_TOP));
		}
		for (const Frame& foot : feet)
		{
			a.place(pad, foot, t.foundation);
			const Element plate = a.place(base_plate, foot.at(0, 0, grout), t.foundation);
			for (const Pt& p : { Pt{ -155, -155 }, Pt{ 155, -155 }, Pt{ 155, 155 }, Pt{ -155, 155 } })
			{
				a.place(anchor, foot.at(p.x, p.y, grout), plate);
			}
			a.place(cylinder, foot.at(0, 0, grout + base), t.foundation);
			a.place(head, foot.at(0, 0, grout + base + lift), t.foundation);
		}

		// levelling ring: a welded box that joins the feet of the columns
		std::vector<Body> ring;
		for (const Polygon& section : { rect(-255, -300, 255, -275), rect(-255, -25, 255, 0), rect(-255, -275, -230, -25), rect(230, -275, 255, -25) })
		{
			std::vector<std::vector<Vec3> > rings;
			for (int corner = 0; corner < 32; ++corner)
			{
				std::vector<Vec3> corners;
				for (const Pt& p : section)
				{
					corners.push_back(onCircle(FACET * corner, COLUMN_RADIUS + p.x, p.y));
				}
				rings.push_back(corners);
			}
			ring.push_back(a.mesh(sweepClosed(rings)));
		}
		PartDef* levelling = a.part(Kind::EDGE_BEAM, "Levelling ring", "Welded box 510 x 300 x 25 mm on the jacks, it carries the 8 columns", "S355", "steel light", ring);
		levelling->length = 2 * PI * COLUMN_RADIUS;
		a.place(levelling, Frame(), t.foundation);

		// frame below the lift shaft
		const double axis = -RING_HEIGHT + 110;
		PartDef* longer = a.member(Kind::BEAM, "Base frame of the lift shaft", "HEB220", 2 * CORE_X + 360, "S355", "steel light");
		for (int side : { -1, 1 })
		{
			a.place(longer, frameZY({ -CORE_X - 180, side * CORE_Y, axis }, { 1, 0, 0 }, { 0, 0, 1 }), t.foundation);
		}
		for (double x : { -CORE_X, 0.0, CORE_X })
		{
			const double l = 2 * (CORE_Y - 110);
			PartDef* plate = a.plate(Kind::FLANGE_PLATE, "End plate of the base frame", rect(-110, -110, 110, 110), 15, "S355", "steel plate");
			Assembly beam = { "Base frame of the lift shaft", "BF" };
			beam.add(a.member(Kind::BEAM, "Base frame of the lift shaft", "HEB220", l - 30, "S355", "steel light"), frameAt(0, 0, 15));
			beam.add(plate, Frame());
			beam.add(plate, frameAt(0, 0, l - 15));
			a.place(beam, frameZY({ x, -l / 2, axis }, { 0, 1, 0 }, { 0, 0, 1 }), t.foundation);
		}

		// floor inside of the ring: boards as on the terrace on light steel frames, they can be lifted off for the levelling
		const double radius = 2700, inner_y = SHAFT_Y + 35, joint = SHAFT_X + 5, corner = std::sqrt(radius * radius - joint * joint);
		for (int side = 0; side < 4; ++side)
		{
			const bool wide = side % 2 == 0;		// south and north
			Polygon outline;
			if (wide)
			{
				outline = { { joint - 3, -inner_y }, { 3 - joint, -inner_y } };
				const double end = std::acos((joint - 3) / radius);
				for (int i = 0; i <= 12; ++i)
				{
					const double w = PI + end + (PI - 2 * end) * i / 12;
					outline.push_back({ radius * std::cos(w), radius * std::sin(w) });
				}
			}
			else
			{
				outline = { { joint + 3, 5 - corner } };
				const double end = std::asin(corner / radius);
				for (int i = 1; i < 12; ++i)
				{
					const double w = -end + 2 * end * i / 12;
					outline.push_back({ radius * std::cos(w), radius * std::sin(w) });
				}
				outline.push_back({ joint + 3, corner - 5 });
			}
			std::vector<Body> bodies;
			for (const Polygon& board : boards(outline, {}, side % 2 == 0 ? 0 : 90, 140, 6))
			{
				bodies.push_back(a.extrude(a.polygon(board), frameAt(0, 0, -45), 45));
			}
			for (const Polygon& rib : boards(outline, {}, side % 2 == 0 ? 90 : 0, 40, wide ? 560 : 640))
			{
				bodies.push_back(a.extrude(a.polygon(rib), frameAt(0, 0, -75), 30, "steel plate"));
			}
			PartDef* panel = a.part(Kind::FLOORING, "Floor panel", "Larch boards on a steel frame above the jacks, removable", "Larch", "larch", bodies);
			panel->width = 75;
			a.place(panel, Frame().turned(side < 2 ? 0 : 180), t.level[0]);
		}
		PartDef* ledge = a.part(Kind::MEMBER, "L60x6", "Support of the floor at the levelling ring", "S235", "steel plate", { a.box(-6, -240, -140, 0, 240, -76), a.box(-60, -240, -82, -6, 240, -76) });
		ledge->length = 480;
		for (int i = 0; i < 16; ++i)
		{
			const double angle = 2 * FACET * i + FACET / 2;
			a.place(ledge, frameZX(onCircle(angle, 2745 * std::cos(FACET / 2 * PI / 180) - 1), { 0, 0, 1 }, outwards(angle)), t.level[0]);
		}
	}

	void Structure::plug(Assembly& piece, double z, bool up, const std::string& node_section, const std::string& column_section)
	{
		// short tube at the end of a node, it fits into the column. The disc in the node carries it
		auto inside = [](const std::string& section) { return steelSection(section).h - 2 * steelSection(section).tw - 2; };
		const double diameter = inside(column_section);
		piece.add(a.plate(Kind::FLANGE_PLATE, "Disc in the node", regularPolygon(inside(node_section) / 2, 32), 20, "S355", "steel plate"), frameAt(0, 0, up ? z - 20 : z));
		piece.add(a.member(Kind::MEMBER, "Plug of the node", "CHS" + std::to_string(static_cast<int>(diameter)) + "x12", 150, "S355", "steel plate"), frameAt(0, 0, up ? z : z - 150));
	}

	void Structure::nodePlates(Assembly& piece, int column, int node, double origin)
	{
		// x points outwards, the origin of the plates is the node
		const double z = nodeLevel(node) - origin;
		const bool top = node == 2 * QUARTERS;
		const Slot slot = slotAtColumn(SLOPE);
		std::vector<Vec3> holes;
		Polygon outline;
		const auto [p0, p1] = plateEnd(SLOPE, slot.plate());
		if (node > 1)
		{
			outline = { { RADIUS, -230 }, { p1.x, -p1.y }, { p0.x, -p0.y } };
			holes = { slot.hole(-SLOPE, 0), slot.hole(-SLOPE, 1) };
		}
		else
		{
			outline = { { RADIUS, -60 } };
		}
		if (top)
		{
			// here the beams of the platform are bolted to the same plate
			outline.insert(outline.end(), { { p0.x + 10, -125 }, { 432, -125 }, { 432, -15 }, { RADIUS, -15 } });
			holes.push_back({ 397, -35, 18 });
			holes.push_back({ 397, -105, 18 });
		}
		else
		{
			outline.insert(outline.end(), { p0, p1, { RADIUS, 230 } });
			holes.push_back(slot.hole(SLOPE, 0));
			holes.push_back(slot.hole(SLOPE, 1));
		}
		PartDef* gusset = a.plate(Kind::GUSSET, "Node of the lattice", outline, GUSSET_THICKNESS, "S355", "steel plate", holes);
		for (int side : { -1, 1 })
		{
			const Vec3 chord = { -std::sin(PI / 8), side * std::cos(PI / 8), 0 };
			piece.add(gusset, frameZX({ 0, 0, z }, cross(chord, { 0, 0, 1 }), chord).at(0, 0, -GUSSET_THICKNESS / 2));
		}
		const Frame radial = { { 0, 0, z }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
		if (node % 8 == column)
		{
			// the inner stringer of the stair is bolted to this bracket, the bolts are in one line because the stringer has a corner here
			const double end = INNER_WEB - 10 - 4 - COLUMN_RADIUS, thickness = 12;
			const double rise = node % 2 == 0 ? 0 : 40 * (stringerLevel(45 * node + 1) - stringerLevel(45 * node - 1)) / (2 * PI / 180 * INNER_WEB);
			piece.add(a.plate(Kind::CLEAT, "Bracket of the stair", rect(RADIUS, -100, end - thickness, 100), 20, "S355", "steel plate"), radial.at(0, 0, -10));
			piece.add(a.plate(Kind::CLEAT, "Plate at the stringer", { { -40, -115 - rise }, { 40, -115 + rise }, { 40, 115 + rise }, { -40, 115 - rise } }, thickness, "S355", "steel plate", { { 0, -90, 18 }, { 0, 0, 18 }, { 0, 90, 18 } }),
				Frame{ { end, 0, z }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } });
		}
		for (int m = FIRST_STRUT; m <= LAST_STRUT; ++m)
		{
			const StrutData s = strutAt(m);
			if (s.column == column && s.node == node)
			{
				const Slot foot = slotAtColumn(s.slope);
				const auto [q0, q1] = plateEnd(s.slope, foot.plate());
				piece.add(a.plate(Kind::GUSSET, "Foot of the strut", { { RADIUS, 45 }, q0, q1, { RADIUS, 290 } }, GUSSET_THICKNESS, "S355", "steel plate", { foot.hole(s.slope, 0), foot.hole(s.slope, 1) }), radial.at(0, 0, -GUSSET_THICKNESS / 2));
			}
		}
	}

	void Structure::columns()
	{
		const std::string thick = "CHS200x40", thin = "CHS200x10";
		PartDef* foot_plate = a.plate(Kind::BASE_PLATE, "Foot of the column", rect(-185, -185, 185, 185), 30, "S355", "steel plate", { { -150, -150, 26 }, { 150, -150, 26 }, { 150, 150, 26 }, { -150, 150, 26 } });
		for (int c = 0; c < 8; ++c)
		{
			const Frame axis = frameZX(columnAxis(c, 0), { 0, 0, 1 }, outwards(45 * c));
			const int first = c % 2 == 0 ? 2 : 1, last = c % 2 == 0 ? 2 * QUARTERS : 2 * QUARTERS - 1;
			for (int node = first; node <= last; node += 2)
			{
				const std::string below = lower(node - 2) ? thick : thin, above = lower(node) ? thick : thin;
				const double z = nodeLevel(node), z0 = z - NODE_LENGTH / 2, z1 = node == 2 * QUARTERS ? COLUMN_TOP : z + NODE_LENGTH / 2;
				if (node == first)
				{
					// the lowest piece is thicker, it stands on the levelling ring
					Assembly foot = { "Foot of the column", "CF" };
					foot.add(a.member(Kind::COLUMN, "Lowest piece of the column", "CHS300x40", z0 - 60, "S355", "steel light"), frameAt(0, 0, 30));
					foot.add(foot_plate, Frame());
					foot.add(a.plate(Kind::COVER_PLATE, "Head of the lowest piece", regularPolygon(150, 32), 30, "S355", "steel plate"), frameAt(0, 0, z0 - 30));
					foot.add(a.member(Kind::COLUMN, "Node of the column", thick, NODE_LENGTH, "S355", "steel light"), frameAt(0, 0, z0));
					nodePlates(foot, c, node, 0);
					plug(foot, z1, true, thick, above);
					a.place(foot, axis, t.level[0]);
					t.bolts(24, "8.8", 30 + 25, Frame{ axis.point({ 0, 0, 30 }), axis.x, -axis.y, { 0, 0, -1 } }, { { -150, -150 }, { 150, -150 }, { 150, 150 }, { -150, 150 } }, t.level[0]);
				}
				else
				{
					const int where = t.storeyAt(z0);
					a.place(a.member(Kind::COLUMN, "Column of the lattice", below, STOREY - NODE_LENGTH, "S355", "steel light"), axis.at(0, 0, z0 - STOREY + NODE_LENGTH), t.storeyAt(z0 - STOREY + NODE_LENGTH));
					Assembly piece = { "Node of the column", "CN" };
					piece.add(a.member(Kind::COLUMN, "Node of the column", above, z1 - z0, "S355", "steel light"), Frame());
					nodePlates(piece, c, node, z0);
					plug(piece, 0, false, above, below);
					if (node < 2 * QUARTERS)
					{
						plug(piece, z1 - z0, true, above, above);
					}
					else
					{
						piece.add(a.plate(Kind::COVER_PLATE, "Head of the column", regularPolygon(RADIUS, 32), 10, "S355", "steel plate"), frameAt(0, 0, z1 - z0));
					}
					a.place(piece, axis.at(0, 0, z0), where);
				}
				if (node == 2 * QUARTERS - 1)
				{
					// between the last node and the platform
					const double head = COLUMN_TOP - 300;
					a.place(a.member(Kind::COLUMN, "Column of the lattice", thin, head - z1, "S355", "steel light"), axis.at(0, 0, z1), t.storeyAt(z1));
					Assembly piece = { "Head of the column", "CH" };
					piece.add(a.member(Kind::COLUMN, "Node of the column", thin, COLUMN_TOP - head, "S355", "steel light"), Frame());
					plug(piece, 0, false, thin, thin);
					piece.add(a.plate(Kind::COVER_PLATE, "Head of the column", regularPolygon(RADIUS, 32), 10, "S355", "steel plate"), frameAt(0, 0, COLUMN_TOP - head));
					a.place(piece, axis.at(0, 0, head), t.level[QUARTERS]);
				}
			}
		}
	}

	void Structure::brace(Kind kind, const std::string& name, const std::string& section, const Vec3& from, const Vec3& to, const Vec3& normal, const Slot& slot_from, const Slot& slot_to, int where)
	{
		const SteelSection& tube = steelSection(section);
		const double l = length(to - from), outer = tube.h / 2, inner = outer - tube.tw, gap = GUSSET_THICKNESS / 2 + 1;
		auto half = [&](int side)
		{
			Polygon p;
			const double a0 = std::acos(gap / outer), a1 = std::acos(gap / inner);
			for (int i = 0; i <= 10; ++i)
			{
				const double w = -a0 + 2 * a0 * i / 10;
				p.push_back({ side * outer * std::cos(w), side * outer * std::sin(w) });
			}
			for (int i = 10; i >= 0; --i)
			{
				const double w = -a1 + 2 * a1 * i / 10;
				p.push_back({ side * inner * std::cos(w), side * inner * std::sin(w) });
			}
			return a.polygon(p);
		};
		const Profile *left = half(-1), *right = half(1);
		const double z0 = slot_from.start, z1 = l - slot_to.start, length0 = slot_from.end() - z0, length1 = z1 - (l - slot_to.end());
		PartDef* part = a.part(kind, section, name, "S355", "steel light", { a.extrude(a.ring(tube.h, tube.h - 2 * tube.tw), frameAt(0, 0, length0), z1 - z0 - length0 - length1),
			a.extrude(left, Frame(), length0), a.extrude(right, Frame(), length0), a.extrude(left, frameAt(0, 0, z1 - z0 - length1), length1), a.extrude(right, frameAt(0, 0, z1 - z0 - length1), length1) });
		part->length = z1 - z0;
		const Frame f = frameZX(from, to - from, normal);
		a.place(part, f.at(0, 0, z0), where, name);
		// the bolts pass through both walls of the tube and the plate
		const Frame head = { f.point({ -outer, 0, 0 }), f.z, cross(f.x, f.z), f.x };
		t.bolts(20, "10.9", tube.h, head, { { slot_from.bolt(0), 0 }, { slot_from.bolt(1), 0 }, { l - slot_to.bolt(0), 0 }, { l - slot_to.bolt(1), 0 } }, where);
	}

	void Structure::lattice()
	{
		const Slot slot = slotAtColumn(SLOPE);
		for (int c = 0; c < 8; ++c)
		{
			const int next = (c + 1) % 8;
			const Vec3 inside = normalized(cross(columnAxis(next, 0) - columnAxis(c, 0), { 0, 0, 1 }));
			for (int node = 1; node < 2 * QUARTERS; ++node)
			{
				// each one leads from a node of one column to the next node of the other one
				const bool here = node % 2 == c % 2;
				brace(Kind::BRACE, "Diagonal", lower(node) ? "CHS100x20" : "CHS100x10", columnAxis(here ? c : next, nodeLevel(node)), columnAxis(here ? next : c, nodeLevel(node + 1)), inside, slot, slot, t.storeyAt(nodeLevel(node)));
			}
		}
	}

	void Structure::shaft()
	{
		// 6 columns with joints between the beams
		const std::vector<double> joints = { SHAFT_FOOT, 8880, 21840, 34800, 47760, LIFT_HEAD - 10 };
		const std::vector<Vec3> holes = { { -50, -102, 18 }, { 50, -102, 18 }, { 50, 102, 18 }, { -50, 102, 18 } };
		const std::vector<Pt> bolts = { { -50, -102 }, { 50, -102 }, { 50, 102 }, { -50, 102 } };
		PartDef* plate = a.plate(Kind::FLANGE_PLATE, "Joint of the shaft columns", rect(-80, -125, 80, 125), 20, "S355", "steel plate", holes);
		// at the foot the bolts are between the flanges of the column, because they pass through the flange of the base frame
		const std::vector<Pt> foot_bolts = { { -50, -45 }, { 50, -45 }, { 50, 45 }, { -50, 45 } };
		PartDef* foot_plate = a.plate(Kind::BASE_PLATE, "Foot of the shaft column", rect(-80, -90, 80, 90), 20, "S355", "steel plate", { { -50, -45, 18 }, { 50, -45, 18 }, { 50, 45, 18 }, { -50, 45, 18 } });
		for (double x : { -CORE_X, 0.0, CORE_X })
		{
			for (double y : { -CORE_Y, CORE_Y })
			{
				for (size_t i = 0; i + 1 < joints.size(); ++i)
				{
					Assembly column = { "Shaft column", "SC" };
					const double foot = i == 0 ? -20 : 0, l = joints[i + 1] - joints[i];
					column.add(a.member(Kind::COLUMN, "Column of the lift shaft", "HEA160", l - 20 - foot - 20, "S355", "steel light"), frameAt(0, 0, foot + 20));
					column.add(i == 0 ? foot_plate : plate, frameAt(0, 0, foot));
					column.add(i + 2 < joints.size() ? plate : a.plate(Kind::COVER_PLATE, "Head of the shaft column", rect(-80, -76, 80, 76), 20, "S355", "steel plate"), frameAt(0, 0, l - 20));
					a.place(column, frameAt(x, y, joints[i]), t.storeyAt(joints[i]));
					t.bolts(16, "8.8", i == 0 ? 20 + steelSection("HEB220").tf : 40, i == 0 ? Frame{ { x, y, SHAFT_FOOT }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } } : frameAt(x, y, joints[i] - 20), i == 0 ? foot_bolts : bolts, t.storeyAt(joints[i]));
				}
			}
		}
		// beams at each storey and below the roof of the lift head
		struct Span
		{
			Pt from, to;
		};
		const SteelSection &column = steelSection("HEA160"), &section = steelSection(SHAFT_BEAM);
		const double web = column.tw / 2, face = column.h / 2, plate_thickness = 10;
		std::vector<Span> spans;
		for (int side : { -1, 1 })
		{
			spans.push_back({ { -CORE_X + web, side * CORE_Y }, { -web, side * CORE_Y } });
			spans.push_back({ { web, side * CORE_Y }, { CORE_X - web, side * CORE_Y } });
		}
		for (double x : { -CORE_X, 0.0, CORE_X })
		{
			spans.push_back({ { x, -CORE_Y + face }, { x, CORE_Y - face } });
		}
		PartDef* end_plate = a.plate(Kind::FLANGE_PLATE, "End plate of the shaft beam", rect(-50, -82, 50, 82), plate_thickness, "S355", "steel plate", { { -30, -45, 14 }, { 30, -45, 14 }, { 30, 45, 14 }, { -30, 45, 14 } });
		const std::vector<Pt> four = { { -30, -45 }, { 30, -45 }, { 30, 45 }, { -30, 45 } };
		for (int level = 1; level <= QUARTERS + 1; ++level)
		{
			const double z = level > QUARTERS ? LIFT_HEAD - 40 - section.h / 2 : nodeLevel(2 * level);
			const int where = t.level[std::min(level, QUARTERS)];
			for (const Span& s : spans)
			{
				const Vec3 from = { s.from.x, s.from.y, z }, to = { s.to.x, s.to.y, z };
				const double l = length(to - from);
				Assembly beam = { "Shaft beam", "SB" };
				beam.add(a.member(Kind::BEAM, "Beam of the lift shaft", SHAFT_BEAM, l - 2 * plate_thickness, "S355", "steel light"), frameAt(0, 0, plate_thickness));
				beam.add(end_plate, Frame());
				beam.add(end_plate, frameAt(0, 0, l - plate_thickness));
				const Frame f = frameZY(from, to - from, { 0, 0, 1 });
				a.place(beam, f, where);
				const bool on_web = std::abs(s.from.y - s.to.y) < 1;
				const double steel = on_web ? column.tw : column.tf;
				const bool west = s.from.x < -CORE_X + 100;
				if (!on_web || west)
				{
					t.bolts(12, "8.8", plate_thickness + steel, Frame{ f.point({ 0, 0, plate_thickness }), f.x, -f.y, -f.z }, four, where);
				}
				// at the middle columns one bolt joins the beams of both sides
				t.bolts(12, "8.8", (on_web && west ? 2 : 1) * plate_thickness + steel, f.at(0, 0, l - plate_thickness), four, where);
			}
		}
	}

	void Structure::spokes()
	{
		// horizontal tubes from each node of the lattice to the lift shaft. At the level of the platform there are beams instead
		for (int c = 0; c < 8; ++c)
		{
			const Vec3 out = outwards(45 * c);
			const bool on_beam = c % 4 == 0;		// west and east: the tube ends at the web of a beam
			const Pt target = { c % 4 == 2 ? 0 : (out.x > 0 ? CORE_X : -CORE_X), on_beam ? 0 : (out.y > 0 ? CORE_Y : -CORE_Y) };
			for (int node = c % 2 == 0 ? 2 : 1; node < 2 * QUARTERS; node += 2)
			{
				const Vec3 from = columnAxis(c, nodeLevel(node)), axis_end = { target.x, target.y, from.z }, d = normalized(axis_end - from);
				// distance from the axis of the shaft column to its surface, along the tube
				const double cover = on_beam ? steelSection(SHAFT_BEAM).tw / 2 : steelSection("HEA160").h / 2 / std::abs(d.y), fin_length = 130;
				const double l = length(axis_end - from), tube_end = l - cover - fin_length + 65;
				const int where = t.storeyAt(from.z);
				PartDef* tube = a.member(Kind::STRUT, "Tube between the lattice and the lift shaft", "CHS100x5", tube_end - RADIUS, "S355", "steel light");
				a.place(tube, frameZY(from + d * RADIUS, d, { 0, 0, 1 }), where, "Horizontal tube");
				const double skew = on_beam ? 0 : 6 * std::abs(d.x / d.y) + 1;		// the plate meets the flange at an angle
				PartDef* fin = a.plate(Kind::CLEAT, "Plate at the shaft", rect(skew, -36, fin_length, 36), 12, "S355", "steel plate", { { fin_length - 32, 0, 18 } });
				const Frame plate = { axis_end - d * cover, -d, { 0, 0, 1 }, cross({ 0, 0, 1 }, d) };
				a.place(fin, plate.at(0, 0, -6), where);
				a.place(a.bolt(16, "8.8", 100), plate.at(fin_length - 32, 0, -50), where);
			}
		}
	}

	void Structure::struts()
	{
		const Slot top = { 70 };
		for (int m = FIRST_STRUT; m <= LAST_STRUT; ++m)
		{
			const StrutData s = strutAt(m);
			const auto [low, high] = plateEnd(s.slope + PI, top.plate());
			const Vec3 out = outwards(s.angle), side = cross(out, { 0, 0, 1 }), from = columnAxis(s.column, nodeLevel(s.node)), to = from + out * s.run + Vec3{ 0, 0, s.rise };
			const int where = t.storeyAt(from.z);
			brace(Kind::STRUT, m <= 2 * QUARTERS ? "Strut of the stair" : "Strut of the platform", "CHS100x10", from, to, side, slotAtColumn(s.slope), top, where);
			// head with a plate below the flange of the stringer, which is inclined in the flights
			const double rise = m % 2 == 0 || m > 2 * QUARTERS ? 0 : (stringerLevel(s.angle + FACET) - stringerLevel(s.angle - FACET)) / length(onCircle(s.angle + FACET, stairEdge(s.angle + FACET)) - onCircle(s.angle - FACET, stairEdge(s.angle - FACET)));
			PartDef* fin = a.plate(Kind::GUSSET, "Head of the strut", { high, { 47, 0 }, { 47, 35 }, { -47, 35 }, low }, GUSSET_THICKNESS, "S355", "steel plate", { top.hole(s.slope + PI, 0), top.hole(s.slope + PI, 1) });
			a.place(fin, Frame{ to - side * (GUSSET_THICKNESS / 2), out, { 0, 0, 1 }, side }, where);
			const Vec3 along = normalized(forwards(s.angle) + Vec3{ 0, 0, rise });
			const Frame head = Frame{ to + Vec3{ 0, 0, 54.5 }, along, out, cross(along, out) }.at(0, 0, -15);
			PartDef* plate = a.plate(Kind::CLEAT, "Head plate of the strut", rect(-90, -47, 90, 38), 15, "S355", "steel plate", { { -70, -18, 14 }, { 70, -18, 14 }, { 70, 20, 14 }, { -70, 20, 14 } });
			a.place(plate, head, where);
			t.bolts(12, "8.8", 15 + 16, head, { { -70, -18 }, { 70, -18 }, { 70, 20 }, { -70, 20 } }, where);
		}
	}
}

void buildStructure(Tower& t) { Structure(t).build(); }
