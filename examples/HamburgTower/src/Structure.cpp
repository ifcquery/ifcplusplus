// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Stringers.h"

// Primary structure: foundation slab with the hydraulic levelling ring, 8 columns with the diamond lattice between them, the steel frame of the lift shaft
// that is held by horizontal tubes at each node, and the inclined struts that carry the outer stringer of the stair and the edge of the platform.

namespace
{
	const double CHORD = 2 * COLUMN_RADIUS * std::sin(PI / 8);		// between two columns
	constexpr double RADIUS = COLUMN_DIAMETER / 2;
	constexpr double NODE_LENGTH = 600;				// a node is a short piece of the column with the plates, the columns are plugged on it
	constexpr double COLUMN_TOP = DECK - 150;		// below the cap plate
	constexpr double FOOT_PLATE = 50;
	// rods that hold the feet of the columns. They pass through the levelling ring into the slab. x points outwards
	const std::vector<Pt> RODS = { { -165, -125 }, { 165, -125 }, { 165, 125 }, { -165, 125 }, { -55, -205 }, { 55, -205 }, { 55, 205 }, { -55, 205 } };
	constexpr double BRACE_DIAMETER = 100;
	constexpr double SHAFT_FOOT = -60;
	const char* const SHAFT_BEAM = "IPE160";

	Slot slotAtColumn(double slope) { return { std::ceil((RADIUS + 20 + BRACE_DIAMETER / 2 * std::sin(slope)) / std::cos(slope) / 10) * 10 }; }
	const double SLOPE = std::atan2(STOREY / 2, CHORD);		// of the diagonals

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
		void levellingRing();
		// 'tube' is the number of the round tube in the piece, x points outwards
		void nodePlates(Workpiece& piece, int tube, int column, int node, double origin);
		void headPlates(Workpiece& piece, int tube, int column, double origin);
		PartDef* nodeTube(const std::string& below, const std::string& section, const std::string& above, double length);
		void plug(Workpiece& piece, int tube, double z, bool up, const std::string& column);
		void plugBolts(const Frame& axis, double z, bool up, const std::string& column, In where);
		// tubes from the lattice to the lift shaft
		struct Spoke
		{
			Vec3 from, d;
			double length, cover;		// from the node to the axis of the shaft column or beam, and from there to its surface
			bool on_beam;				// west and east: the tube ends at the web of a beam
		};
		Spoke spoke(int column, int node) const;
		void spokePlate(Workpiece& piece, int steel, const Frame& inverse, const Spoke& s);

		Tower& t;
		Author& a;
	};

	void Structure::foundation()
	{
		PartDef* slab = a.part(Kind::RAFT, "Foundation slab", "Circular slab on the landfill, 16 m wide and 0.70 m thick", "C30/37", "concrete slab", { a.extrude(a.polygon(regularPolygon(FOUNDATION_RADIUS, 64)), Frame(), FOUNDATION_THICKNESS) });
		a.place(slab, frameAt(0, 0, FOUNDATION_TOP - FOUNDATION_THICKNESS), t.foundation);

		// the landfill settles: 12 hydraulic jacks below the ring and the lift shaft keep the tower vertical
		const double grout = 20, base = 30, lift = -RING_HEIGHT - base - (FOUNDATION_TOP + grout + base);		// height of the cylinder with its piston
		auto jack = [&](double cylinder, double piston, const std::string& load)
		{
			PartDef* part = a.part(t.jack, "Hydraulic jack " + load, "Levels the tower when the ground settles", "Hydraulic cylinder", "hydraulic", { a.cylinder({ 0, 0, 0 }, { 0, 0, lift - 200 }, cylinder),
				a.cylinder({ 0, 0, lift - 200 }, { 0, 0, lift - 25 }, piston, "chrome"), a.revolve({ { 0, lift - 25 }, { piston / 2 + 5, lift - 25 }, { piston / 2 + 15, lift - 8 }, { piston / 2 + 15, lift }, { 0, lift } }, {}, "steel"),
				a.cylinder({ cylinder / 2 - 5, 0, 60 }, { cylinder / 2 + 35, 0, 60 }, 40, "chrome"), a.cylinder({ cylinder / 2 - 5, 0, lift - 250 }, { cylinder / 2 + 35, 0, lift - 250 }, 40, "chrome") });
			part->with({ "Pset_ActuatorTypeHydraulicActuator", "InputPressure", Property::PRESSURE, 7e7 });
			return part;
		};
		PartDef* head = a.plate(Kind::BASE_PLATE, "Head plate of the jack", regularPolygon(140, 32), base, "S355", "steel plate");
		auto place = [&](const Frame& foot, double half, const std::vector<Vec3>& holes, PartDef* cylinder)
		{
			a.place(a.part(Kind::GROUT, "Grout pad", "Below the jack", "C30/37", "concrete", { a.box(-half - 10, -half - 10, 0, half + 10, half + 10, grout) }), foot, t.foundation);
			const Element plate = a.place(a.plate(Kind::BASE_PLATE, "Base plate of the jack", rect(-half, -half, half, half), base, "S355", "steel plate", holes), foot.at(0, 0, grout), t.foundation);
			a.place(cylinder, foot.at(0, 0, grout + base), t.foundation);
			a.place(head, foot.at(0, 0, grout + base + lift), t.foundation);
			return plate;
		};
		std::vector<Vec3> rod_holes;
		for (const Pt& p : RODS) { rod_holes.push_back({ p.x, p.y, 39 }); }
		for (int c = 0; c < 8; ++c) { place(frameZX(columnAxis(c, FOUNDATION_TOP), { 0, 0, 1 }, outwards(45 * c)), 270, rod_holes, jack(340, 240, "4000 kN")); }
		PartDef* anchor = a.anchor(24, "8.8", 450, grout, base);
		for (int corner = 0; corner < 4; ++corner)
		{
			const Frame foot = frameAt(corner % 2 == 0 ? -CORE_X : CORE_X, corner < 2 ? -CORE_Y : CORE_Y, FOUNDATION_TOP);
			const Element plate = place(foot, 200, { { -155, -155, 28 }, { 155, -155, 28 }, { 155, 155, 28 }, { -155, 155, 28 } }, jack(240, 150, "1000 kN"));
			for (const Pt& p : { Pt{ -155, -155 }, Pt{ 155, -155 }, Pt{ 155, 155 }, Pt{ -155, 155 } })
			{
				a.place(anchor, foot.at(p.x, p.y, grout), plate);
			}
		}
		levellingRing();

		// frame below the lift shaft
		const double axis = -RING_HEIGHT + 110;
		PartDef* longer = a.member(Kind::BEAM, "Base frame of the lift shaft", "HEB220", 2 * CORE_X + 360, "S355", "steel light");
		for (int side : { -1, 1 })
		{
			a.place(longer, frameZY({ -CORE_X - 180, side * CORE_Y, axis }, { 1, 0, 0 }, { 0, 0, 1 }), t.foundation);
		}
		for (double x : { -CORE_X, 0.0, CORE_X })
		{
			// between the flanges of the longer ones
			const double l = 2 * (CORE_Y - steelSection("HEB220").tw / 2), thickness = 15;
			std::vector<Vec3> holes;
			std::vector<Pt> bolts;
			for (const Pt& p : { Pt{ -45, -33 }, Pt{ 45, -33 }, Pt{ 45, 33 }, Pt{ -45, 33 } })
			{
				holes.push_back({ p.x, p.y, 18 });
				bolts.push_back(p);
			}
			PartDef* plate = a.plate(Kind::FLANGE_PLATE, "End plate of the base frame", rect(-90, -70, 90, 70), thickness, "S355", "steel plate", holes);
			Workpiece beam(t, "Base frame of the lift shaft", "BF");
			const int member = beam.add(a.member(Kind::BEAM, "Base frame of the lift shaft", "HEB140", l - 2 * thickness, "S355", "steel light"), frameAt(0, 0, thickness)), first = beam.add(plate), second = beam.add(plate, frameAt(0, 0, l - thickness));
			const Frame f = frameZY({ x, -l / 2, axis }, { 0, 1, 0 }, { 0, 0, 1 });
			// the plates are as high as the section, so there are no welds at the outer faces of its flanges
			const SectionContour contour(steelSection("HEB140"), 1, 1, 3);
			for (const auto& [plate_number, plane] : { std::pair<int, Frame>{ first, frameAt(0, 0, thickness) }, { second, Frame{ { 0, 0, l - thickness }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } } } })
			{
				std::vector<Mesh> beads;
				for (int side : { -1, 1 }) { beads.push_back(bead(plane, contour.side(side), beam.leg("base frame"), beam.leg("base frame"))); }
				beam.weld("base frame", member, plate_number, Frame(), beads, contour.side(1).length() * 2);
			}
			beam.place(f, t.foundation);
			const double web = steelSection("HEB220").tw;
			t.bolts(16, "8.8", thickness + web, Frame{ f.point({ 0, 0, thickness }), f.x, -f.y, -f.z }, bolts, t.foundation);
			t.bolts(16, "8.8", thickness + web, f.at(0, 0, l - thickness), bolts, t.foundation);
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
	}

	void Structure::levellingRing()
	{
		// a welded box 510 x 300 x 25 mm that joins the feet of the columns, in four equal segments. Their joints are in the middle of a facet, beside the webs
		constexpr double T = 25, WEB = 240, FLANGE = 255, START = 1.5 * FACET, PLATE = 25;
		Workpiece piece(t, "Segment of the levelling ring", "LR");
		const double c = std::cos(FACET / 2 * PI / 180);
		std::vector<double> corners;
		for (double angle = 2 * FACET; angle < START + 90; angle += FACET) { corners.push_back(angle); }
		// line of points at a distance from the axis of the box, between the end plates
		auto line = [&](double aside, double z, double end)
		{
			const double r = COLUMN_RADIUS + aside;
			std::vector<Vec3> p = { outwards(START) * (r * c) + forwards(START) * end + Vec3{ 0, 0, z } };
			for (double angle : corners) { p.push_back(onCircle(angle, r, z)); }
			p.push_back(outwards(START + 90) * (r * c) - forwards(START + 90) * end + Vec3{ 0, 0, z });
			return p;
		};
		Polygon outline;
		for (const Vec3& p : line(-FLANGE, 0, PLATE)) { outline.push_back({ p.x, p.y }); }
		const std::vector<Vec3> outside = line(FLANGE, 0, PLATE);
		for (size_t i = outside.size(); i-- > 0;) { outline.push_back({ outside[i].x, outside[i].y }); }
		std::vector<Vec3> holes;
		for (int column : { 1, 2 })
		{
			const Frame f = frameZX(columnAxis(column, 0), { 0, 0, 1 }, outwards(45 * column));
			for (const Pt& p : RODS) { const Vec3 q = f.point({ p.x, p.y, 0 }); holes.push_back({ q.x, q.y, 45 }); }
		}
		if (signedArea(outline) < 0) { std::reverse(outline.begin(), outline.end()); }
		PartDef* flange = a.plate(Kind::FLANGE_PLATE, "Flange of the levelling ring", outline, T, "S355", "steel light", holes);
		const int lower_flange = piece.add(flange, frameAt(0, 0, -RING_HEIGHT)), upper_flange = piece.add(flange, frameAt(0, 0, -T));
		const double leg = piece.leg("ring seam"), length = 2 * PI * COLUMN_RADIUS / 4 - 2 * PLATE, end = PLATE + piece.leg("ring end");
		for (int side : { -1, 1 })
		{
			const Polygon section = side < 0 ? rect(-WEB, T - RING_HEIGHT, T - WEB, -T) : rect(WEB - T, T - RING_HEIGHT, WEB, -T);
			std::vector<std::vector<Vec3> > rings(corners.size() + 2);
			for (const Pt& p : section) { const std::vector<Vec3> l = line(p.x, p.y, PLATE); for (size_t i = 0; i < l.size(); ++i) { rings[i].push_back(l[i]); } }
			PartDef* web = a.part(Kind::WEB_PLATE, "Web of the levelling ring", "Bent at each column and between them", "S355", "steel light", { a.mesh(sweep(rings, section, section)) });
			web->length = length;
			web->width = T;
			const int number = piece.add(web);
			for (int up : { 1, -1 })
			{
				const double z = up > 0 ? T - RING_HEIGHT : -T;
				const std::vector<Vec3> root = line(side * WEB, z, end), on_flange = line(side * (WEB + leg), z, end);
				std::vector<BeadSection> sections;
				for (size_t i = 0; i < root.size(); ++i) { sections.push_back({ root[i], on_flange[i], root[i] + Vec3{ 0, 0, up * leg } }); }
				piece.weld("ring seam", number, up > 0 ? lower_flange : upper_flange, Frame(), std::vector<Mesh>{ sweepBead(sections) }, length);
			}
		}
		// end plates
		std::vector<Vec3> bolt_holes;
		std::vector<Pt> bolts;
		for (int side : { -1, 1 }) for (double z : { -120.0, -190.0, -260.0 })
		{
			bolt_holes.push_back({ side * 290.0, z, 26 });
			bolts.push_back({ side * 290.0, z });
		}
		PartDef* end_plate = a.plate(Kind::FLANGE_PLATE, "End plate of the levelling ring", { { -330, -315 }, { 330, -315 }, { 330, -85 }, { 265, -85 }, { 265, 12 }, { -265, 12 }, { -265, -85 }, { -330, -85 } }, PLATE, "S355", "steel plate", bolt_holes);
		BeadPath around;
		around.loop = true;
		around.points = { { -FLANGE, -RING_HEIGHT }, { FLANGE, -RING_HEIGHT }, { FLANGE, T - RING_HEIGHT }, { WEB, T - RING_HEIGHT }, { WEB, -T }, { FLANGE, -T }, { FLANGE, 0 }, { -FLANGE, 0 }, { -FLANGE, -T }, { -WEB, -T }, { -WEB, T - RING_HEIGHT }, { -FLANGE, T - RING_HEIGHT } };
		for (int end : { 0, 1 })
		{
			const double angle = START + 90 * end, sign = end == 0 ? 1 : -1;
			const Frame f = { outwards(angle) * (COLUMN_RADIUS * c), outwards(angle) * sign, { 0, 0, 1 }, forwards(angle) * sign };
			const int number = piece.add(end_plate, f);
			piece.weld("ring end", number, upper_flange, f, std::vector<Mesh>{ bead(frameAt(0, 0, PLATE), around, piece.leg("ring end"), piece.leg("ring end")) }, around.length());
		}
		// below each column the load goes straight to the jack
		const double tube_leg = piece.leg("ring tube");
		for (int column : { 1, 2 })
		{
			const Frame f = frameAt(columnAxis(column, T - RING_HEIGHT));
			const int tube = piece.add(a.member(Kind::COLUMN, "Tube below the column", "CHS300x40", RING_HEIGHT - 2 * T, "S355", "steel light"), f);
			piece.weld("ring tube", tube, lower_flange, f, std::vector<Body>{ filletRing(a, 150, tube_leg) }, 2 * PI * 150);
			piece.weld("ring tube", tube, upper_flange, Frame{ columnAxis(column, -T), { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } }, std::vector<Body>{ filletRing(a, 150, tube_leg) }, 2 * PI * 150);
		}
		// the floor lies on angles at the inner web
		PartDef* ledge = a.part(Kind::MEMBER, "L60x6", "Support of the floor at the levelling ring", "S235", "steel plate", { a.box(-6, -240, -140, 0, 240, -76), a.box(-60, -240, -82, -6, 240, -76) });
		ledge->length = 480;
		const double ledge_leg = piece.leg("ring ledge");
		for (int i = 1; i <= 4; ++i)
		{
			const double angle = 2 * FACET * i + FACET / 2;
			const Frame f = frameZX(onCircle(angle, (COLUMN_RADIUS - WEB) * c), { 0, 0, 1 }, outwards(angle));
			const int number = piece.add(ledge, f);
			piece.weld("ring ledge", number, 2, f, std::vector<Mesh>{ lineBead({ 0, -240, -76 }, { 0, 240, -76 }, { 0, 0, ledge_leg }, { -ledge_leg, 0, 0 }), lineBead({ 0, -240, -140 }, { 0, 240, -140 }, { 0, 0, -ledge_leg }, { -ledge_leg, 0, 0 }) }, 960);
		}
		for (int k = 0; k < 4; ++k)
		{
			const Frame turned = Frame().turned(-90 * k);
			piece.place(turned, t.foundation);
			t.bolts(24, "10.9", 2 * PLATE, turned * Frame{ outwards(START) * (COLUMN_RADIUS * c) - forwards(START) * PLATE, outwards(START), { 0, 0, 1 }, forwards(START) }, bolts, t.foundation);
		}
	}

	// ---- columns: nodes with all plates come from the workshop, plain tubes are plugged on them --------------------------
	const std::string THICK = "CHS200x40", THIN = "CHS200x10";
	struct Plug
	{
		double radius, inner, in_node, in_column, weld;
		int bolt;
		std::vector<double> bolts;
	};
	const Plug& plugFor(const std::string& column)
	{
		static const Plug low = { 59, 0, 80, 330, 30, 30, { 70, 160, 250 } }, top = { 89, 73, 60, 250, 7, 24, { 70, 160 } };
		return column == THICK ? low : top;
	}

	PartDef* Structure::nodeTube(const std::string& below, const std::string& section, const std::string& above, double l)
	{
		// both ends have a chamfer for the welds of the plugs. Without a column below it stands on a plate, without one above it has a cap.
		// Where the columns get thinner the end is bored out for the larger plug
		const double outer = steelSection(section).h / 2, inner = outer - steelSection(section).tw;
		Polygon p;
		if (below.empty()) { p = { { inner, 2 }, { outer, 2 + outer - inner } }; }
		else { p = { { inner, plugFor(below).weld }, { inner + CHAMFER * plugFor(below).weld, 0 }, { outer, 0 } }; }
		p.push_back({ outer, l });
		if (above.empty()) { p.push_back({ inner, l }); }
		else
		{
			const Plug& plug = plugFor(above);
			const double bore = std::max(inner, plug.radius + 1);
			p.push_back({ bore + CHAMFER * plug.weld, l });
			p.push_back({ bore, l - plug.weld });
			if (bore > inner) { p.insert(p.end(), { { bore, l - plug.in_node - 5 }, { inner, l - plug.in_node - 5 } }); }
		}
		PartDef* part = a.part(Kind::COLUMN, section, "Node of the column", "S355", "steel light", { a.revolve(p, {}) });
		part->length = l;
		return part;
	}

	void Structure::plug(Workpiece& piece, int tube, double z, bool up, const std::string& column)
	{
		// round bar or thick tube in the end of a node, it fits into the column
		const Plug& p = plugFor(column);
		const double l = p.in_node + p.in_column;
		PartDef* part = a.part(Kind::MEMBER, p.inner > 0 ? "CHS178x16" : "RD118", "Plug of the node", "S355", "steel plate", { p.inner > 0 ? a.extrude(a.ring(2 * p.radius, 2 * p.inner), Frame(), l) : a.extrude(a.circle(2 * p.radius), Frame(), l) });
		part->length = l;
		const Frame end = up ? frameAt(0, 0, z) : Frame{ { 0, 0, z }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } };
		const std::string design = column == THICK ? "plug low" : "plug top";
		piece.weld(design, piece.add(part, end.at(0, 0, -p.in_node)), tube, end, std::vector<Body>{ plugRing(a, p.radius, p.radius + 1, p.weld) }, 2 * PI * p.radius);
	}

	void Structure::plugBolts(const Frame& axis, double z, bool up, const std::string& column, In where)
	{
		const Plug& p = plugFor(column);
		for (size_t i = 0; i < p.bolts.size(); ++i)
		{
			const Vec3 u = i % 2 == 0 ? axis.y : axis.x;
			t.bolts(p.bolt, "10.9", 2 * RADIUS, Frame{ axis.point({ 0, 0, z + (up ? 1 : -1) * p.bolts[i] }) - u * RADIUS, axis.z, cross(u, axis.z), u }, { { 0, 0 } }, where);
		}
	}

	void Structure::nodePlates(Workpiece& piece, int tube, int column, int node, double origin)
	{
		// x points outwards, the origin of the plates is the node
		const double z = nodeLevel(node) - origin;
		const bool top = node == 2 * QUARTERS;
		const Slot slot = slotAtColumn(SLOPE);
		std::vector<Vec3> holes;
		Polygon outline;
		const auto [p0, p1] = plateEnd(SLOPE, slot.plate());
		const double low = node > 1 ? -230 : -60, high = top ? -15 : 230;
		if (node > 1)
		{
			outline = { { RADIUS, low }, { p1.x, -p1.y }, { p0.x, -p0.y } };
			holes = { slot.hole(-SLOPE, 0), slot.hole(-SLOPE, 1) };
		}
		else
		{
			outline = { { RADIUS, low } };
		}
		if (top)
		{
			// here the ring beams of the platform are bolted to the same plate
			outline.insert(outline.end(), { { p0.x + 10, -125 }, { 502, -125 }, { 502, high }, { RADIUS, high } });
			for (double x : { 397.0, 467.0 }) { for (double y : { -35.0, -105.0 }) { holes.push_back({ x, y, 18 }); } }
		}
		else
		{
			outline.insert(outline.end(), { p0, p1, { RADIUS, high } });
			holes.push_back(slot.hole(SLOPE, 0));
			holes.push_back(slot.hole(SLOPE, 1));
		}
		// a plate in a plane through the axis of the tube, x points away from it
		auto plate = [&](PartDef* part, const Vec3& x, double thickness, double z0, double z1, const std::string& design)
		{
			const int number = piece.add(part, frameZX({ 0, 0, z }, cross(x, { 0, 0, 1 }), x).at(0, 0, -thickness / 2));
			piece.weld(design, number, tube, frameZX({ 0, 0, z }, { 0, 0, 1 }, x), plateOnTube(RADIUS, thickness, z0, z1, piece.leg(design)), 2 * (z1 - z0));
			return number;
		};
		PartDef* gusset = a.plate(Kind::GUSSET, "Node of the lattice", outline, GUSSET_THICKNESS, "S355", "steel plate", holes);
		for (int side : { -1, 1 }) { plate(gusset, { -std::sin(PI / 8), side * std::cos(PI / 8), 0 }, GUSSET_THICKNESS, low, high, lower(node) ? "gusset low" : "gusset top"); }
		if (node % 8 == column)
		{
			// the inner stringer of the stair is bolted to this bracket, the bolts are in one line because the stringer has a corner here
			const double end = INNER_WEB - 10 - 4 - COLUMN_RADIUS, thickness = 12;
			const double rise = node % 2 == 0 ? 0 : 40 * (stringerLevel(45 * node + 1) - stringerLevel(45 * node - 1)) / (2 * PI / 180 * INNER_WEB);
			const int bracket = plate(a.plate(Kind::CLEAT, "Bracket of the stair", rect(RADIUS, -100, end - thickness, 100), 20, "S355", "steel plate"), { 1, 0, 0 }, 20, -100, 100, "stair bracket");
			const int head = piece.add(a.plate(Kind::CLEAT, "Plate at the stringer", { { -40, -130 - rise }, { 40, -130 + rise }, { 40, 115 + rise }, { -40, 115 - rise } }, thickness, "S355", "steel plate", { { 0, STRINGER_BOLTS[0], 18 }, { 0, STRINGER_BOLTS[1], 18 }, { 0, STRINGER_BOLTS[2], 18 } }),
				Frame{ { end, 0, z }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } });
			piece.weld("stair bracket plate", bracket, head, Frame(), edgeBeads(Frame{ { end - thickness, 0, z }, { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }, -100, 100, 20, piece.leg("stair bracket plate")), 400);
		}
		for (int m = FIRST_STRUT; m <= LAST_STRUT; ++m)
		{
			const StrutData s = strutAt(m);
			if (s.column == column && s.node == node)
			{
				const Slot foot = slotAtColumn(s.slope);
				const auto [q0, q1] = plateEnd(s.slope, foot.plate());
				plate(a.plate(Kind::GUSSET, "Foot of the strut", { { RADIUS, 45 }, q0, q1, { RADIUS, 290 } }, GUSSET_THICKNESS, "S355", "steel plate", { foot.hole(s.slope, 0), foot.hole(s.slope, 1) }), { 1, 0, 0 }, GUSSET_THICKNESS, 45, 290, "strut foot");
			}
		}
		for (int storeys = 1; storeys <= 3; ++storeys)
		{
			// for the tube to the hull
			if ((node + 2 * storeys) % 8 == column && spacerLength(node + 2 * storeys, storeys) > 0)
			{
				plate(a.plate(Kind::CLEAT, "Plate for a spacer of the hull", rect(RADIUS, -30, RADIUS + 90, 30), 10, "S355", "steel plate", { { RADIUS + 55, 0, 18 } }), { 1, 0, 0 }, 10, -30, 30, "spacer fin");
			}
		}
		if (!top)
		{
			// horizontal tube to the lift shaft
			const Slot foot = { RADIUS + 30 };
			const Vec3 d = frameZX({}, { 0, 0, 1 }, outwards(45 * column)).inverse().direction(spoke(column, node).d);
			plate(a.plate(Kind::GUSSET, "Plate for the tube to the lift shaft", rect(RADIUS, -55, foot.plate(), 55), GUSSET_THICKNESS, "S355", "steel plate", { foot.hole(0, 0, 18), foot.hole(0, 1, 18) }), d, GUSSET_THICKNESS, -55, 55, "spoke fin");
		}
	}

	void Structure::headPlates(Workpiece& piece, int tube, int c, double origin)
	{
		// beams of the platform: one leads to the lift shaft and one to the edge
		const Frame axis = frameZX(columnAxis(c, PLATFORM_BEAM_AXIS), { 0, 0, 1 }, outwards(45 * c)), inverse = frameZX(columnAxis(c, origin), { 0, 0, 1 }, outwards(45 * c)).inverse();
		const PlatformBeam b = platformBeam(c);
		const int where = t.level[QUARTERS];
		auto fin = [&](const Fin& f, const Vec3& x, const std::string& design)
		{
			const Frame world = { axis.o, x, { 0, 0, 1 }, cross(x, { 0, 0, 1 }) };
			const int number = piece.add(f.plate(a), inverse * world.at(0, 0, f.half_web));
			piece.weld(design, number, tube, inverse * world, f.onTube(RADIUS, piece.leg(design)), 2 * f.height);
			f.bolts(t, world, where);
		};
		fin({ RADIUS, RADIUS + 25 }, -b.d, "platform fin");
		if (c > 0 && !fixedBeam(c)) { fin({ RADIUS, RADIUS + 25, 2, 104, 54, 4 }, b.d, "platform fin strong"); }
		if (fixedBeam(c))
		{
			const double end = b.to_edge - b.to_column - FIXED_BEAM_JOINT - 20;
			const Frame f = inverse * Frame{ axis.o, b.d, cross({ 0, 0, 1 }, b.d), { 0, 0, 1 } };
			PartDef* beam = a.part(Kind::BEAM, "HEB160", "Beam of the platform, fixed at the column", "S355", "steel light", { a.mesh(sectionOnTube("HEB160", RADIUS, end)) });
			beam->length = std::round(end - 60);
			const int number = piece.add(beam, f), plate = piece.add(jointPlate(a), f * Frame{ { end, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } });
			piece.weld("fixed cantilever", number, tube, f, std::vector<Mesh>{ contourOnTube("HEB160", RADIUS, piece.leg("fixed cantilever")) }, contourLength("HEB160"));
			piece.weld("fixed beam joint", number, plate, f, contourBeads("HEB160", Frame{ { end, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { -1, 0, 0 } }, piece.leg("fixed beam joint")), contourLength("HEB160"));
		}
	}

	void Structure::columns()
	{
		std::vector<Vec3> holes;
		for (const Pt& p : RODS) { holes.push_back({ p.x, p.y, 39 }); }
		PartDef* foot_plate = a.plate(Kind::BASE_PLATE, "Foot of the column", rect(-212, -260, 212, 260), FOOT_PLATE, "S355", "steel plate", holes);
		// threaded rods from the slab through the base plate of the jack and the ring, with nuts below and above each of them
		const double top = FOOT_PLATE + 6 + 29 + 35, bottom = FOUNDATION_TOP - 600, jack_plate = FOUNDATION_TOP + 50;
		std::vector<Body> bodies = { a.extrude(a.circle(36), frameAt(0, 0, bottom), top - bottom), a.extrude(a.ring(105, 38), frameAt(0, 0, bottom + 45), 30) };
		const Profile *nut = a.polygon(regularPolygon(60 / std::sqrt(3.0), 6), {}, { { 0, 0, 36 } }), *washer = a.ring(66, 37);
		for (const auto& [z, up] : { std::pair<double, bool>{ FOOT_PLATE, true }, { -RING_HEIGHT, false }, { jack_plate, true }, { bottom + 45, false } })
		{
			bodies.push_back(a.extrude(washer, frameAt(0, 0, up ? z : z - 6), 6));
			bodies.push_back(a.extrude(nut, frameAt(0, 0, up ? z + 6 : z - 35), 29));
		}
		PartDef* rod = a.part(Kind::ANCHOR, "M36x" + std::to_string(static_cast<int>(top - bottom)) + " 10.9", "Threaded rod that holds the column on the slab", "10.9", "bolt", bodies);
		rod->diameter = 36;
		rod->length = top - bottom;
		rod->clash = Clash::IN_CONCRETE;

		for (int c = 0; c < 8; ++c)
		{
			const Frame axis = frameZX(columnAxis(c, 0), { 0, 0, 1 }, outwards(45 * c));
			const int first = c % 2 == 0 ? 2 : 1, last = c % 2 == 0 ? 2 * QUARTERS : 2 * QUARTERS - 1;
			auto cap = [&](Workpiece& piece, int tube, double z)
			{
				const int plate = piece.add(a.plate(Kind::COVER_PLATE, "Head of the column", regularPolygon(94, 32), 10, "S355", "steel plate"), frameAt(0, 0, z));
				piece.weld("column cap", plate, tube, frameAt(0, 0, z), std::vector<Body>{ filletRing(a, 94, piece.leg("column cap")) }, 2 * PI * 94);
			};
			for (int node = first; node <= last; node += 2)
			{
				const std::string below = lower(node - 2) ? THICK : THIN, above = lower(node) ? THICK : THIN;
				const double z = nodeLevel(node), z0 = z - NODE_LENGTH / 2, z1 = node == 2 * QUARTERS ? COLUMN_TOP : z + NODE_LENGTH / 2;
				if (node == first)
				{
					// the lowest piece is thicker, it stands on the levelling ring. A disc carries the node
					const double disc = 80, head = z0 - disc;
					Workpiece foot(t, "Foot of the column", "CF");
					const int plate = foot.add(foot_plate), lowest = foot.add(preparedTube(a, Kind::COLUMN, "Lowest piece of the column", "CHS300x40", head - FOOT_PLATE, { TubeEnd::ON_PLATE, TubeEnd::ON_PLATE }), frameAt(0, 0, FOOT_PLATE));
					const int middle = foot.add(a.plate(Kind::COVER_PLATE, "Head of the lowest piece", regularPolygon(150, 64), disc, "S355", "steel plate"), frameAt(0, 0, head));
					const int tube = foot.add(nodeTube("", THICK, above, NODE_LENGTH), frameAt(0, 0, z0));
					foot.weld("column foot", lowest, plate, frameAt(0, 0, FOOT_PLATE), std::vector<Body>{ plateRing(a, 150, 110, 12) }, 2 * PI * 150);
					foot.weld("column head disc", lowest, middle, Frame{ { 0, 0, head }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } }, std::vector<Body>{ plateRing(a, 150, 110, 0) }, 2 * PI * 150);
					foot.weld("column node", tube, middle, frameAt(0, 0, z0), std::vector<Body>{ plateRing(a, 100, 60, 12) }, 2 * PI * 100);
					nodePlates(foot, tube, c, node, 0);
					plug(foot, tube, z1, true, above);
					foot.place(axis, t.level[0]);
					for (const Pt& p : RODS) { a.place(rod, axis.at(p.x, p.y, 0), t.foundation); }
				}
				else
				{
					const int where = t.storeyAt(z0);
					a.place(a.member(Kind::COLUMN, "Column of the lattice", below, STOREY - NODE_LENGTH, "S355", "steel light"), axis.at(0, 0, z0 - STOREY + NODE_LENGTH), t.storeyAt(z0 - STOREY + NODE_LENGTH));
					Workpiece piece(t, "Node of the column", "CN");
					const bool at_top = node == 2 * QUARTERS;
					const int tube = piece.add(nodeTube(below, below, at_top ? "" : above, z1 - z0));
					nodePlates(piece, tube, c, node, z0);
					plug(piece, tube, 0, false, below);
					plugBolts(axis, z0, false, below, where);
					if (at_top)
					{
						cap(piece, tube, z1 - z0);
						headPlates(piece, tube, c, z0);
					}
					else { plug(piece, tube, z1 - z0, true, above); }
					piece.place(axis.at(0, 0, z0), where);
				}
				if (node < 2 * QUARTERS) { plugBolts(axis, z1, true, above, t.storeyAt(z1)); }
				if (node == 2 * QUARTERS - 1)
				{
					// between the last node and the platform
					const double head = COLUMN_TOP - 300;
					a.place(a.member(Kind::COLUMN, "Column of the lattice", THIN, head - z1, "S355", "steel light"), axis.at(0, 0, z1), t.storeyAt(z1));
					Workpiece piece(t, "Head of the column", "CH");
					const int tube = piece.add(nodeTube(THIN, THIN, "", COLUMN_TOP - head));
					plug(piece, tube, 0, false, THIN);
					plugBolts(axis, head, false, THIN, t.level[QUARTERS]);
					cap(piece, tube, COLUMN_TOP - head);
					headPlates(piece, tube, c, head);
					// plates for the ring beams, in the direction of the next columns
					const Frame local = axis.at(0, 0, head).inverse();
					PartDef* plate = a.plate(Kind::CLEAT, "Fin plate of the platform", rect(RADIUS, -60, RADIUS + 185, 60), 15, "S355", "steel plate", { { 180, -35, 18 }, { 180, 35, 18 }, { 250, -35, 18 }, { 250, 35, 18 } });
					for (int next : { 1, 7 })
					{
						const Vec3 x = local.direction(normalized(columnAxis(c + next, 0) - columnAxis(c, 0)));
						const Frame f = frameZX({ 0, 0, PLATFORM_BEAM_AXIS - head }, cross(x, { 0, 0, 1 }), x);
						const int number = piece.add(plate, f.at(0, 0, -7.5));
						piece.weld("platform fin strong", number, tube, frameZX(f.o, { 0, 0, 1 }, x), plateOnTube(RADIUS, 15, -60, 60, piece.leg("platform fin strong")), 240);
					}
					piece.place(axis.at(0, 0, head), t.level[QUARTERS]);
				}
			}
		}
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
				slottedTube(t, { Kind::BRACE, "Diagonal", "D", lower(node) ? "CHS100x20" : "CHS100x10", lower(node) ? "brace low" : "brace top" }, columnAxis(here ? c : next, nodeLevel(node)), columnAxis(here ? next : c, nodeLevel(node + 1)), inside, slot, slot, t.storeyAt(nodeLevel(node)));
			}
		}
	}

	// ---- lift shaft ----------------------------------------------------------------------------------------------------
	Structure::Spoke Structure::spoke(int c, int node) const
	{
		const Vec3 out = outwards(45 * c);
		Spoke s;
		s.on_beam = c % 4 == 0;
		s.from = columnAxis(c, nodeLevel(node));
		const Vec3 end = { c % 4 == 2 ? 0 : (out.x > 0 ? CORE_X : -CORE_X), s.on_beam ? 0 : (out.y > 0 ? CORE_Y : -CORE_Y), s.from.z };
		s.length = length(end - s.from);
		s.d = normalized(end - s.from);
		s.cover = s.on_beam ? steelSection(SHAFT_BEAM).tw / 2 : steelSection("HEA160").h / 2 / std::abs(s.d.y);
		return s;
	}
	Slot slotAtShaft(double cover, const Vec3& d, bool on_beam) { return { std::ceil(on_beam ? 60 : cover + 20 + BRACE_DIAMETER / 2 * std::abs(d.x / d.y)) }; }

	void Structure::spokePlate(Workpiece& piece, int steel, const Frame& inverse, const Spoke& s)
	{
		// plate at the flange of a shaft column, or at the web of a beam. It meets the column at the corners of the shaft at an angle
		const Slot slot = slotAtShaft(s.cover, s.d, s.on_beam);
		const Vec3 x = -s.d, normal = s.on_beam ? Vec3{ x.x > 0 ? 1.0 : -1.0, 0, 0 } : Vec3{ 0, x.y > 0 ? 1.0 : -1.0, 0 };
		const Vec3 end = s.from + s.d * s.length, surface = end + x * s.cover;
		const Frame f = { end, x, { 0, 0, 1 }, cross(x, { 0, 0, 1 }) };
		const Vec3 n = f.inverse().direction(normal);
		PartDef* plate = cutPlate(a, Kind::GUSSET, "Plate for the tube to the lift shaft", rect(s.on_beam ? s.cover : s.cover - 8, -55, slot.plate(), 55), GUSSET_THICKNESS, "steel plate", { slot.hole(0, 0, 18), slot.hole(0, 1, 18) },
			s.on_beam ? std::vector<Cut>() : std::vector<Cut>{ { Vec3{ s.cover, 0, GUSSET_THICKNESS / 2 }, -n } });
		const int number = piece.add(plate, inverse * f.at(0, 0, -GUSSET_THICKNESS / 2));
		const Frame plane = { surface, { 0, 0, 1 }, cross(normal, { 0, 0, 1 }), normal };
		piece.weld("spoke fin", number, steel, inverse * plane, edgeBeads(Frame(), -55, 55, GUSSET_THICKNESS, piece.leg("spoke fin"), 0, plane.inverse().direction(x)), 220);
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
		const SteelSection &column = steelSection("HEA160"), &section = steelSection(SHAFT_BEAM);
		const double face = column.h / 2;
		const Frame down = { {}, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } };
		for (double x : { -CORE_X, 0.0, CORE_X })
		{
			for (double y : { -CORE_Y, CORE_Y })
			{
				for (size_t i = 0; i + 1 < joints.size(); ++i)
				{
					Workpiece piece(t, "Shaft column", "SC");
					const double foot = i == 0 ? -20 : 0, l = joints[i + 1] - joints[i];
					const int member = piece.add(a.member(Kind::COLUMN, "Column of the lift shaft", "HEA160", l - 20 - foot - 20, "S355", "steel light"), frameAt(0, 0, foot + 20));
					const int first = piece.add(i == 0 ? foot_plate : plate, frameAt(0, 0, foot));
					const int second = piece.add(i + 2 < joints.size() ? plate : a.plate(Kind::COVER_PLATE, "Head of the shaft column", rect(-80, -86, 80, 86), 20, "S355", "steel plate"), frameAt(0, 0, l - 20));
					const double leg = piece.leg("shaft column");
					piece.weld("shaft column", member, first, Frame(), contourBeads("HEA160", frameAt(0, 0, foot + 20), leg), contourLength("HEA160"));
					piece.weld("shaft column", member, second, Frame(), contourBeads("HEA160", down.at(0, 0, 20 - l), leg), contourLength("HEA160"));
					// plates for the tubes from the lattice, and brackets for the frame of the platform
					const Frame world = frameAt(x, y, joints[i]), inverse = world.inverse();
					for (int c = 0; c < 8; ++c)
					{
						for (int node = c % 2 == 0 ? 2 : 1; node < 2 * QUARTERS; node += 2)
						{
							const Spoke s = spoke(c, node);
							const Vec3 end = s.from + s.d * s.length;
							if (!s.on_beam && std::hypot(end.x - x, end.y - y) < 1 && end.z > joints[i] && end.z < joints[i + 1]) { spokePlate(piece, member, inverse, s); }
						}
					}
					if (i + 2 == joints.size())
					{
						const Vec3 out = { 0, y > 0 ? 1.0 : -1.0, 0 };
						const double depth = FRAME_Y - 10 - CORE_Y - face, thickness = 12;
						const Frame f = Frame{ { x, y + out.y * face, DECK - STRINGER_HEIGHT / 2 }, out, { 0, 0, 1 }, cross(out, { 0, 0, 1 }) };
						const int bracket = piece.add(a.plate(Kind::CLEAT, "Bracket at the lift shaft", rect(0, -120, depth - thickness, 120), 15, "S355", "steel plate"), inverse * f.at(0, 0, -7.5));
						const int head = piece.add(a.plate(Kind::CLEAT, "Plate at the frame around the lift shaft", rect(-56, -120, 56, 120), thickness, "S355", "steel plate", { { -34, -85, 18 }, { 34, -85, 18 }, { 34, 85, 18 }, { -34, 85, 18 } }), inverse * Frame{ f.point({ depth - thickness, 0, 0 }), -f.z, f.y, f.x });
						const double leg2 = piece.leg("shaft bracket");
						std::vector<Mesh> beads = edgeBeads(Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, -120, 120, 15, leg2);
						piece.weld("shaft bracket", bracket, member, inverse * f, beads, 480);
						beads = edgeBeads(Frame{ { depth - thickness, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { -1, 0, 0 } }, -120, 120, 15, leg2);
						piece.weld("shaft bracket", bracket, head, inverse * f, beads, 480);
						t.bolts(16, "8.8", thickness + 10, Frame{ f.point({ depth - thickness, 0, 0 }), -f.z, f.y, f.x }, { { -34, -85 }, { 34, -85 }, { 34, 85 }, { -34, 85 } }, t.level[QUARTERS]);
					}
					piece.place(world, t.storeyAt(joints[i]));
					t.bolts(16, "8.8", i == 0 ? 20 + steelSection("HEB220").tf : 40, i == 0 ? Frame{ { x, y, SHAFT_FOOT }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } } : frameAt(x, y, joints[i] - 20), i == 0 ? foot_bolts : bolts, t.storeyAt(joints[i]));
				}
			}
		}
		// beams at each storey and below the roof of the lift head
		struct Span
		{
			Pt from, to;
		};
		const double web = column.tw / 2, plate_thickness = 10;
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
		PartDef* end_plate = a.plate(Kind::FLANGE_PLATE, "End plate of the shaft beam", rect(-50, -87, 50, 87), plate_thickness, "S355", "steel plate", { { -30, -45, 14 }, { 30, -45, 14 }, { 30, 45, 14 }, { -30, 45, 14 } });
		const std::vector<Pt> four = { { -30, -45 }, { 30, -45 }, { 30, 45 }, { -30, 45 } };
		for (int level = 1; level <= QUARTERS + 1; ++level)
		{
			const double z = level > QUARTERS ? LIFT_HEAD - 40 - section.h / 2 : nodeLevel(2 * level);
			const int where = t.level[std::min(level, QUARTERS)];
			for (const Span& s : spans)
			{
				const Vec3 from = { s.from.x, s.from.y, z }, to = { s.to.x, s.to.y, z };
				const double l = length(to - from);
				Workpiece beam(t, "Shaft beam", "SB");
				const int member = beam.add(a.member(Kind::BEAM, "Beam of the lift shaft", SHAFT_BEAM, l - 2 * plate_thickness, "S355", "steel light"), frameAt(0, 0, plate_thickness));
				const int first = beam.add(end_plate), second = beam.add(end_plate, frameAt(0, 0, l - plate_thickness));
				const double leg = beam.leg("shaft beam");
				beam.weld("shaft beam", member, first, Frame(), std::vector<Mesh>{ contourBead(SHAFT_BEAM, frameAt(0, 0, plate_thickness), leg) }, contourLength(SHAFT_BEAM));
				beam.weld("shaft beam", member, second, Frame(), std::vector<Mesh>{ contourBead(SHAFT_BEAM, down.at(0, 0, plate_thickness - l), leg) }, contourLength(SHAFT_BEAM));
				const Frame f = frameZY(from, to - from, { 0, 0, 1 });
				if (level < QUARTERS && std::abs(s.from.x - s.to.x) < 1 && std::abs(s.from.x) > 1) { spokePlate(beam, member, f.inverse(), spoke(s.from.x < 0 ? 0 : 4, 2 * level)); }
				beam.place(f, where);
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
			for (int node = c % 2 == 0 ? 2 : 1; node < 2 * QUARTERS; node += 2)
			{
				const Spoke s = spoke(c, node);
				slottedTube(t, { Kind::STRUT, "Tube to the lift shaft", "HT", "CHS100x5", "spoke", 16, "8.8" }, s.from, s.from + s.d * s.length, cross({ 0, 0, 1 }, s.d), { RADIUS + 30 }, slotAtShaft(s.cover, s.d, s.on_beam), t.storeyAt(s.from.z));
			}
		}
	}

	void Structure::struts()
	{
		const Slot top = { 70 };
		for (int m = FIRST_STRUT; m <= LAST_STRUT; ++m)
		{
			const StrutData s = strutAt(m);
			const Vec3 out = outwards(s.angle), side = cross(out, { 0, 0, 1 }), from = columnAxis(s.column, nodeLevel(s.node)), to = from + out * s.run + Vec3{ 0, 0, s.rise };
			const int where = t.storeyAt(from.z);
			slottedTube(t, { Kind::STRUT, m <= 2 * QUARTERS ? "Strut of the stair" : "Strut of the platform", "ST", "CHS100x10", "strut" }, from, to, side, slotAtColumn(s.slope), top, where);
			// it stands at a corner of the stringer, in the middle between the flanges of both facets
			const Frame before = flangeFrame(true, s.angle - 1, STRINGER_WIDTH / 2, false), after = flangeFrame(true, s.angle + 1, STRINGER_WIDTH / 2, false);
			const Vec3 up = -normalized(before.z + after.z), middle = before.x + after.x, along = normalized(middle - up * dot(middle, up));
			strutHead(t, to, out, s.slope, top, along, up, where);
		}
	}
}

void buildStructure(Tower& t) { Structure(t).build(); }
