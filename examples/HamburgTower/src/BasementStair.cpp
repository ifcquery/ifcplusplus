// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Fabrication.h"
#include "Pavilion.h"

// Two curved stairs from the restaurant to the basement. The pieces fit through the opening in the floor: strings of flat steel with the supports of the treads, treads of oak that are screwed to them,
// handrails with their brackets at the wall, and a railing at the end of each opening

namespace
{
	const Vec3 UP = { 0, 0, 1 };
	constexpr int RISERS = 15;
	constexpr double RISER = -BASEMENT / RISERS, TREAD = 45, TREAD_GAP = 5;
	constexpr double INNER = STAIR_OPENING + 15, OUTER = 19588;		// outer faces of the strings, distance from the axis of the shell
	constexpr double STRING = 10, SUPPORT = 8, HEAD = 10, FOOT = 10;
	constexpr double RAIL = 21, RAIL_WALL = 3, RAIL_FROM_WALL = 75, WALL_PLATE = 8;

	class BasementStairs
	{
	public:
		explicit BasementStairs(Tower& tower) : t(tower), a(tower.a) {}
		std::vector<Vec3> build();

	private:
		static Vec3 at(double azimuth, double radius, double z) { const Pt p = shellPoint(azimuth, SHELL_RADIUS - radius); return { p.x, p.y, z }; }
		static Vec3 outwards(double azimuth) { return { std::cos(azimuth * PI / 180), std::sin(azimuth * PI / 180), 0 }; }
		static double step(const StairOpening& s) { return (s.bottom - s.top) / (RISERS - 1); }
		static Vec3 down(const StairOpening& s) { const Vec3 d = cross(UP, outwards(s.top)); return step(s) > 0 ? d : -d; }		// direction of the stair at its upper end
		void string(const StairOpening& s, bool outer, const Element& stair);
		void treads(const StairOpening& s, const Element& stair);
		void handrail(const StairOpening& s, const Element& stair);
		PartDef* screw(int diameter, int length, double plate);

		Tower& t;
		Author& a;
	};

	// Screw in wood or in the studs of a light wall. The head is above the plate, z points out of the plate
	PartDef* BasementStairs::screw(int diameter, int length, double plate)
	{
		PartDef* part = a.part(Kind::BOLT, std::to_string(diameter) + "x" + std::to_string(length), "Screw with a round head", "A4-70", "stainless", { a.extrude(a.circle(2 * diameter), frameAt(0, 0, plate), 0.6 * diameter), a.extrude(a.circle(diameter), frameAt(0, 0, plate - length), length) });
		part->diameter = diameter;
		part->length = length;
		part->clash = Clash::NONE;
		return part;
	}

	void BasementStairs::string(const StairOpening& s, bool outer, const Element& stair)
	{
		const double r0 = outer ? OUTER - STRING : INNER, face = outer ? r0 : r0 + STRING, side = outer ? -1 : 1;		// the treads are on this side
		const Vec3 start = down(s) * HEAD;
		std::vector<std::vector<Vec3> > rings;
		for (int i = 0; i < RISERS; ++i)
		{
			const double z = -(i + 0.5) * RISER, low = i > RISERS - 3 ? BASEMENT + FOOT : z - 230;
			std::vector<Vec3> ring;
			for (const Pt& p : rect(r0, low, r0 + STRING, std::max(z + 40, BASEMENT + 60))) { ring.push_back(at(s.top + i * step(s), p.x, p.y) + (i == 0 ? start : Vec3{ 0, 0, 0 })); }
			rings.push_back(ring);
		}
		Workpiece piece(t, "String of the stair to the basement", "BS");
		PartDef* steel = a.part(Kind::MEMBER, "PL270x10", "String of the stair", "S355", "anthracite", { a.mesh(sweep(rings, rect(0, 0, STRING, 270), rect(0, 0, STRING, 270))) });
		steel->length = std::round(length(rings.back()[0] - rings.front()[0]));
		const int number = piece.add(steel);
		// facet between two rings: x along the string, y to the treads
		auto facet = [&](int i, double z)
		{
			const Vec3 p = at(s.top + (i - 1) * step(s), face, z) + (i == 1 ? start : Vec3{ 0, 0, 0 }), q = at(s.top + i * step(s), face, z), d = normalized(q - p), y = cross(UP, d) * (dot(cross(UP, d), outwards(s.top)) * side > 0 ? 1 : -1);
			return Frame{ mix(p, q, 0.5), cross(y, UP), y, UP };
		};
		const double leg = piece.leg("tread support");
		PartDef* support = a.plate(Kind::CLEAT, "Support of a tread", rect(-100, 0, 100, 40), SUPPORT, "S355", "anthracite", { { -70, 24, 7 }, { 70, 24, 7 } });
		for (int i = 1; i < RISERS; ++i)
		{
			const Frame f = facet(i, -i * RISER - TREAD - SUPPORT);
			piece.weld("tread support", piece.add(support, f), number, f, plateBeads({ -100, 0, SUPPORT / 2 }, { 100, 0, SUPPORT / 2 }, UP, SUPPORT, { 0, 1, 0 }, leg), 200);
			for (double x : { -70.0, 70.0 }) { a.place(screw(6, 40, SUPPORT), Frame{ f.point({ x, 24, SUPPORT }), f.x, -f.y, -UP }, stair); }
		}
		// upper end: a plate at the edge of the floor
		const Vec3 radial = outwards(s.top) * side, front = down(s);
		const Frame head = { at(s.top, face, 0), cross(UP, front), UP, front };
		const double x = dot(head.x, radial);			// the plate reaches to the treads in this direction
		auto wide = [&](double from, double to, double z0, double z1) { return rect(std::min(x * from, x * to), z0, std::max(x * from, x * to), z1); };
		std::vector<Vec3> holes;
		for (double z : { -150.0, -250.0 }) { holes.push_back({ x * 62, z, 14 }); }
		const int upper = piece.add(a.plate(Kind::BASE_PLATE, "Head of a string", wide(-STRING - 7, 92, -290, -110), HEAD, "S355", "anthracite", holes), head);
		piece.weld("string head", number, upper, head, plateBeads({ -x * STRING / 2, -284, HEAD }, { -x * STRING / 2, -116, HEAD }, { 1, 0, 0 }, STRING, { 0, 0, 1 }, piece.leg("string head")), 168);
		for (const Vec3& p : holes) { a.place(a.anchor(12, "8.8", 110, 0, HEAD), head.at(p.x, p.y, 0), stair); }
		// lower end: a plate on the floor
		const Frame foot = facet(RISERS - 1, BASEMENT);
		const int lower = piece.add(a.plate(Kind::BASE_PLATE, "Foot of a string", rect(-100, -STRING - 7, 100, 82), FOOT, "S355", "anthracite", { { -60, 50, 14 }, { 60, 50, 14 } }), foot);
		piece.weld("string foot", number, lower, foot, plateBeads({ -95, -STRING / 2, FOOT }, { 95, -STRING / 2, FOOT }, { 0, 1, 0 }, STRING, UP, piece.leg("string foot")), 190);
		for (double at_x : { -60.0, 60.0 }) { a.place(a.anchor(12, "8.8", 110, 0, FOOT), foot.at(at_x, 50, 0), stair); }
		piece.place(Frame(), stair);
	}

	void BasementStairs::treads(const StairOpening& s, const Element& stair)
	{
		const double middle = (INNER + OUTER) / 2;
		for (int i = 1; i < RISERS; ++i)
		{
			const double begin = s.top + (i - 1) * step(s), tangential = step(s) > 0 ? 1 : -1;
			const Frame f = Frame{ at(begin, middle, -i * RISER - TREAD), outwards(begin), cross(UP, outwards(begin)), UP };
			// the first one leaves space for the plates at the edge of the floor
			const double from = i == 1 ? tangential * (HEAD + 4) / middle * 180 / PI : 0, to = 1.08 * step(s);
			auto corner = [&](double angle, double r) { return Pt{ r * std::cos(angle * PI / 180) - middle, r * std::sin(angle * PI / 180) }; };
			const double inner = INNER + STRING + TREAD_GAP, outer = OUTER - STRING - TREAD_GAP;
			PartDef* tread = a.part(Kind::MEMBER, "Tread", "Oak", "Oak", "oak furniture", { a.extrude(a.polygon({ corner(from, inner), corner(from, outer), corner(to, outer), corner(to, inner) }), Frame(), TREAD) });
			tread->length = std::round(outer - inner);
			a.place(tread, f, stair);
		}
	}

	void BasementStairs::handrail(const StairOpening& s, const Element& stair)
	{
		// bent at each riser. The joint and the brackets are between two bends
		auto axis = [&](double i) { const double before = std::floor(i); auto corner = [&](double k) { return at(s.top + k * step(s), WEST_WALL + WALL / 2 + RAIL_FROM_WALL, -(k + 0.5) * RISER + 950); }; return before == i ? corner(i) : mix(corner(before), corner(before + 1), i - before); };
		const double joint = 7.5;
		for (const auto& [from, to, brackets] : std::vector<std::tuple<double, double, std::vector<double> > >{ { 0, joint, { 1.5, 5.5 } }, { joint, RISERS - 1, { 9.5, 12.5 } } })
		{
			std::vector<Vec3> path = { axis(from) };
			for (double i = std::floor(from) + 1; i < to; ++i) { path.push_back(axis(i)); }
			path.push_back(axis(to));
			// open joint of 2 mm
			path.front() = path.front() + normalized(path[1] - path[0]);
			path.back() = path.back() + normalized(path[path.size() - 2] - path.back());
			Workpiece piece(t, "Segment of the handrail", "HS", true);
			PartDef* tube = a.part(Kind::HANDRAIL, "CHS42x3", "Handrail at the wall, bent at the risers", "1.4401", "stainless", { a.tube(path, RAIL, "", RAIL - RAIL_WALL) });
			tube->length = std::round(pathLength(path));
			const int rail = piece.add(tube);
			for (double i : brackets)
			{
				// the bracket is square to the handrail: x points away from the wall, y upwards, z along the handrail
				const Vec3 p = axis(i), d = normalized(axis(i + 0.1) - p), x = normalized(cross(d, UP)) * (dot(cross(d, UP), outwards(s.top)) > 0 ? 1 : -1);
				const Vec3 along = cross(d, x).z > 0 ? d : -d;
				const Frame f = { p, x, cross(along, x), along };
				const double wall = -RAIL_FROM_WALL + 6, front = wall + WALL_PLATE;
				constexpr double NOTCH = RAIL + 0.3;
				constexpr int STEPS = 8;
				auto arc = [&](int k) { return mix(205.0, 290.0, k / static_cast<double>(STEPS)) * PI / 180; };
				Polygon outline = { { front, -66 }, { 12, -34 } };
				for (int k = STEPS; k >= 0; --k) { outline.push_back({ NOTCH * std::cos(arc(k)), NOTCH * std::sin(arc(k)) }); }
				outline.push_back({ front, -22 });
				const int bracket = piece.add(a.plate(Kind::CLEAT, "Bracket of the handrail", outline, 8, "1.4401", "stainless", {}), f.at(0, 0, -4));
				const Frame plate = { { wall, -44, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
				const int disc = piece.add(a.plate(Kind::BASE_PLATE, "Wall plate of the handrail", regularPolygon(45, 32), WALL_PLATE, "1.4401", "stainless", { { 0, -28, 11 }, { 0, 28, 11 } }), f * plate);
				piece.weld("handrail plate", bracket, disc, f, plateBeads({ front, -66, 0 }, { front, -22, 0 }, { 0, 0, 1 }, 8, { 1, 0, 0 }, piece.leg("handrail plate")), 44);
				const double leg = piece.leg("handrail bracket");
				std::vector<Mesh> beads;
				for (double z : { -4.0, 4.0 })
				{
					std::vector<BeadSection> sections;
					for (int k = 0; k <= STEPS; ++k)
					{
						const Vec3 away = { std::cos(arc(k)), std::sin(arc(k)), 0 }, root = away * RAIL + Vec3{ 0, 0, z };
						sections.push_back({ root, root + away * leg, root + Vec3{ 0, 0, z > 0 ? leg : -leg } });
					}
					beads.push_back(sweepBead(sections));
				}
				piece.weld("handrail bracket", bracket, rail, f, beads, std::round(85 * PI / 180 * RAIL));
				for (double z : { -28.0, 28.0 })
				{
					// above the floor the wall is a light one with studs, below it is made of concrete
					const Frame hole = f * plate.at(0, z, 0);
					if (hole.o.z > SLAB_TOP) { a.place(screw(10, 80, WALL_PLATE), hole, stair); }
					else { a.place(a.anchor(10, "A4-70", 80, 0, WALL_PLATE, "stainless"), hole, stair); }
				}
			}
			piece.place(Frame(), stair);
		}
		const Vec3 d = normalized(axis(joint + 0.1) - axis(joint));
		PartDef* sleeve = a.part(Kind::HANDRAIL, "Sleeve 35.6x3", "Joint of the handrail, glued and secured with set screws", "1.4401", "stainless", { a.tube({ { 0, 0, -50 }, { 0, 0, 50 } }, 17.8, "", 14.8) });
		sleeve->length = 100;
		a.place(sleeve, frameZY(axis(joint), d, UP), stair);
	}

	std::vector<Vec3> BasementStairs::build()
	{
		std::vector<Vec3> anchors;
		for (const StairOpening& s : STAIR_OPENINGS)
		{
			const Element stair = a.group(Kind::MAIN_STAIR, "Stair to the basement", "Curved stair along the kitchen wall", Frame(), t.basement, {
				{ "Pset_StairCommon", "NumberOfRiser", Property::COUNT, RISERS }, { "Pset_StairCommon", "NumberOfTreads", Property::COUNT, RISERS - 1 }, { "Pset_StairCommon", "RiserHeight", Property::LENGTH, RISER },
				{ "Pset_StairCommon", "TreadLength", Property::LENGTH, std::round(std::abs(step(s)) * PI / 180 * (INNER + OUTER) / 2) }, { "Pset_StairCommon", "HandicapAccessible", false } });
			for (bool outer : { false, true }) { string(s, outer, stair); }
			treads(s, stair);
			handrail(s, stair);
			// railing at the end of the opening, its outer side is above the stair
			const double azimuth = s.bottom + (step(s) > 0 ? 0.32 : -0.32);
			std::vector<Vec3> line = { at(azimuth, OUTER - 20, 0), at(azimuth, INNER, 0) };
			if (step(s) < 0) { std::swap(line[0], line[1]); }
			const Element railing = a.group(Kind::RAILING, "Railing of the stair opening", "Posts of flat steel, handrail and wires of stainless steel", Frame(), t.ground, { { "Pset_RailingCommon", "Height", Property::LENGTH, RAILING } });
			const std::vector<Vec3> more = railingOnConcrete(t, line, 190, railing);
			anchors.insert(anchors.end(), more.begin(), more.end());
		}
		return anchors;
	}
}

std::vector<Vec3> buildBasementStairs(Tower& t) { return BasementStairs(t).build(); }
