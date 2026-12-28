#include "Steel.h"

#include <algorithm>
#include <stdexcept>

namespace
{
	const char* STEEL = "S355J2";
	const double RING = 190, RING_THICKNESS = 25;		// ring diaphragms of the columns
	const double GAP = 10;
}

std::vector<SteelFrame::Span> SteelFrame::cutLine(double line, double from, double to, std::vector<Support> supports, double end_plate_offset)
{
	std::sort(supports.begin(), supports.end(), [](const Support& a, const Support& b) { return a.at0 < b.at0; });
	auto distance = [&](End e) { return e == End::COLUMN ? RING + GAP : e == End::GIRDER ? end_plate_offset : e == End::WALL ? 20.0 : 0.0; };
	std::vector<Span> spans;
	double cursor = from;
	End type = End::TIP;
	auto add = [&](double end, End end_type)
	{
		if (end - cursor > 500)
		{
			if (type == End::TIP && end_type == End::TIP)
			{
				throw std::runtime_error(fmt("beam without support at %.0f, from %.0f to %.0f", line, cursor, end));
			}
			spans.push_back({ cursor, end, type, end_type, cursor + distance(type), end - distance(end_type) });
		}
	};
	for (const Support& s : supports)
	{
		if (s.at1 > from + 100 && s.at0 < to - 100)
		{
			add(s.at0, s.type);
			cursor = s.at1;
			type = s.type;
		}
	}
	add(to, End::TIP);
	return spans;
}

const Column* SteelFrame::columnAt(int level, double x, double y) const
{
	for (const Column& c : t.columns)
	{
		if (std::abs(c.x - x) < 1 && std::abs(c.y - y) < 1 && (c.from < level || (c.post && c.from == level)) && level <= c.to)
		{
			return &c;
		}
	}
	return nullptr;
}

void SteelFrame::addJoints(const Beam& beam)
{
	for (int end = 0; end < 2; ++end)
	{
		if ((end == 0 ? beam.span.start : beam.span.end) != End::GIRDER)
		{
			continue;
		}
		std::vector<GirderJoint>& joints = girder_joints[end == 0 ? beam.span.from : beam.span.to];
		auto it = std::find_if(joints.begin(), joints.end(), [&](const GirderJoint& j) { return j.at == beam.line; });
		if (it == joints.end())
		{
			joints.push_back({ beam.line });
			it = joints.end() - 1;
		}
		// the local y axis of a girder along y points to -x
		it->sides[(end == 0) == girders_along_x] = true;
		it->width = std::max(it->width, beam.section->b);
		it->height = std::max(it->height, beam.section->h);
	}
}

// The beam runs along its local x axis, z = 0 is the top of the steel
void SteelFrame::placeBeam(int level, const Beam& beam)
{
	const PlateGirder& s = *beam.section;
	const Span& span = beam.span;
	const double x0 = span.physical0, x1 = span.physical1, length = x1 - x0, z = t.steel(level);
	const Frame world = beam.along_x ? frameAt(x0, beam.line, z) : Frame{ { beam.line, x0, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };

	const double p0 = span.start == End::COLUMN ? 0 : span.start == End::TIP ? 10 : 25, p1 = span.end == End::COLUMN ? 0 : span.end == End::TIP ? 10 : 25;
	std::vector<Vec3> holes;
	for (const Opening& o : webOpenings(level, beam))
	{
		if (o.at - x0 > (span.start == End::TIP ? 350 : 500) && x1 - o.at > (span.end == End::TIP ? 350 : 500))
		{
			holes.push_back({ o.at - x0, o.z, o.diameter });
		}
	}
	const Frame web = { { 0, s.tw / 2, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	std::vector<Body> bodies;
	if (span.skew0 == 0 && span.skew1 == 0)
	{
		bodies = {
			a.extrude(a.polygon(rect(p0, -s.h + s.tf, length - p1, -s.tf), {}, holes), web, s.tw),
			a.box(p0, -s.b / 2, -s.tf, length - p1, s.b / 2, 0),
			a.box(p0, -s.b / 2, -s.h, length - p1, s.b / 2, -s.h + s.tf) };
	}
	else
	{
		// tips parallel to the edge of the floor, with their end plates
		const double k0 = span.skew0, k1 = span.skew1, c0 = std::hypot(1, k0), c1 = std::hypot(1, k1), q0 = p0 * c0, q1 = length - p1 * c1, w = s.b / 2;
		const Profile* flange = a.polygon({ { q0 - k0 * w, -w }, { q1 - k1 * w, -w }, { q1 + k1 * w, w }, { q0 + k0 * w, w } });
		bodies = {
			a.extrude(a.polygon(rect(q0 + std::abs(k0) * s.tw / 2, -s.h + s.tf, q1 - std::abs(k1) * s.tw / 2, -s.tf), {}, holes), web, s.tw),
			a.extrude(flange, frameAt(0, 0, -s.tf), s.tf),
			a.extrude(flange, frameAt(0, 0, -s.h), s.tf) };
		for (int end = 0; end < 2; ++end)
		{
			const double k = end == 0 ? k0 : k1, c = end == 0 ? c0 : c1, p = end == 0 ? p0 : p1, side = end == 0 ? 1 : -1;
			if (k == 0) { continue; }
			const Vec3 along = { k / c, 1 / c, 0 }, normal = { side / c, -side * k / c, 0 };
			bodies.push_back(a.extrude(a.rectangle(s.b * c, p), frameZX({ (end == 0 ? 0 : length) + normal.x * p / 2, normal.y * p / 2, -s.h }, { 0, 0, 1 }, along), s.h, "steel plate"));
		}
	}
	auto endPlate = [&](double from, double to)
	{
		if (to > from)
		{
			bodies.push_back(a.box(from, -s.b / 2, -s.h, to, s.b / 2, 0, "steel plate"));
		}
	};
	if (span.skew0 == 0) { endPlate(0, p0); }
	if (span.skew1 == 0) { endPlate(length - p1, length); }
	if (isGirder(beam))
	{
		// stiffeners with end plates for the secondary beams
		for (const GirderJoint& j : girder_joints[beam.line])
		{
			if (j.at < x0 || j.at > x1)
			{
				continue;
			}
			for (double side : { -1.0, 1.0 })
			{
				if (j.sides[side > 0])
				{
					const double x = j.at - x0, y0 = std::min(side * s.tw / 2, side * s.b / 2), y1 = std::max(side * s.tw / 2, side * s.b / 2), e0 = side < 0 ? -s.b / 2 - 25 : s.b / 2;
					bodies.push_back(a.box(x - 8, y0, -s.h + s.tf, x + 8, y1, -s.tf, "steel plate"));
					bodies.push_back(a.box(x - j.width / 2, e0, -j.height, x + j.width / 2, e0 + 25, 0, "steel plate"));
				}
			}
		}
	}
	PartDef* part = a.part(Kind::BEAM, s.name, beam.secondary ? "secondary beam" : isGirder(beam) ? "girder" : "column line beam", STEEL, "steel", bodies);
	part->length = length;
	if (part->count == 0)
	{
		part->with({ "Pset_BeamCommon", "Span", Property::LENGTH, std::round(span.to - span.from) })->with({ "Pset_BeamCommon", "FireRating", fmt("R %d", fire) });
		part->with({ "Fabrication", "ShearStuds", "19 x 125 mm, spacing 150 mm" })->with({ "Fabrication", "Coating", "Intumescent coating" })->with({ "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" });
	}
	const Element element = a.place(part, world, t.storey[level]);
	t.beams.push_back({ level, beam.along_x, beam.line, span.from, span.to, span.start, span.end, beam.section });

	// connections at both ends
	for (int end = 0; end < 2; ++end)
	{
		const End type = end == 0 ? span.start : span.end;
		const double at = end == 0 ? span.from : span.to;
		// frame of the end: x along the beam away from the support
		const Vec3 direction = (beam.along_x ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }) * (end == 0 ? 1 : -1);
		const Frame node = { beam.along_x ? Vec3{ at, beam.line, z } : Vec3{ beam.line, at, z }, direction, cross({ 0, 0, 1 }, direction), { 0, 0, 1 } };
		if (type == End::COLUMN)
		{
			for (size_t c = 0; c < t.columns.size(); ++c)
			{
				const Column& column = t.columns[c];
				if (&column == columnAt(level, column.x, column.y) && std::hypot(column.x - node.o.x, column.y - node.o.y) < 400)
				{
					const double r = std::hypot(column.x - node.o.x, column.y - node.o.y);
					const Element bolts = columnConnection({ { column.x, column.y, z }, node.x, node.y, node.z }, r, s, element);
					column_joints.push_back({ c, level, direction, beam.section, element, bolts });
				}
			}
			continue;
		}
		if (type == End::TIP)
		{
			continue;
		}
		// end plate connection: on a girder the bolts go through both plates, on the core they are screwed into the embedded plate
		std::vector<Body> bolts;
		const double face = type == End::GIRDER ? GIRDER_WIDTH / 2 : 0, column = s.b >= 300 ? 100 : 60;
		for (double y : { -column, column })
		{
			for (double row : { -65.0, -150.0, -s.h + 150, -s.h + 65 })
			{
				if (type == End::GIRDER)
				{
					bolts.push_back(hexagon(a, { face, y, row }, { -16, 0, 0 }, 36));
					bolts.push_back(hexagon(a, { face + 50, y, row }, { 16, 0, 0 }, 36));
				}
				else
				{
					bolts.push_back(hexagon(a, { 45, y, row }, { 18, 0, 0 }, 46));
				}
			}
		}
		PartDef* group = a.part(Kind::BOLTS, type == End::GIRDER ? "8 bolts M24 10.9" : "8 bolts M30 10.9", type == End::GIRDER ? "end plate connection of the secondary beam" : "end plate on embedded plate", "10.9", "bolt", bolts);
		group->diameter = type == End::GIRDER ? 24 : 30;
		group->length = type == End::GIRDER ? 90 : 80;
		group->pieces = 8;
		a.place(group, node, element);
		if (type == End::WALL)
		{
			// the plate ends within the corner of the core and above the drywalls. The studs of two walls pass each other at the corner
			const double half = s.b / 2 + 20, below = 45, shift = beam.along_x ? 0 : 40;
			std::vector<Body> plate = { a.box(0, -half, -s.h - below, 20, half, 0) };
			for (double y : { -half + 70, 0.0, half - 70 })
			{
				for (double row : { -60 - shift, -250 - shift, -s.h + shift })
				{
					plate.push_back(a.cylinder({ 0, y, row }, { -200, y, row }, 22));
				}
			}
			PartDef* embedded = a.part(Kind::PLATE, fmt("Embedded plate %.0f x %.0f x 20", s.h + below, 2 * half), "with headed studs 22 x 200", STEEL, "steel plate", plate);
			embedded->width = 20;
			embedded->clash = Clash::IN_CONCRETE;
			a.place(embedded, node, t.storey[level]);
		}
	}
}

// Bolted moment connection: splice plates from the ring diaphragms of the column to the flanges, fin plate for the web.
// 'node': on the axis of the column, x along the beam
Element SteelFrame::columnConnection(const Frame& node, double r, const PlateGirder& s, const Element& beam)
{
	const double from = r + 20, to = r + RING + GAP + 180, t_plate = 20, inner = s.tw / 2 + 18, bottom = -s.h;
	PartDef* top = a.part(Kind::SPLICE_PLATE, "Splice plates, top flange", "below the ring and the flange, on both sides of the web", STEEL, "steel plate",
		{ a.box(from, inner, -s.tf - t_plate, to, s.b / 2, -s.tf), a.box(from, -s.b / 2, -s.tf - t_plate, to, -inner, -s.tf) });
	PartDef* lower = a.part(Kind::SPLICE_PLATE, "Splice plates, bottom flange", "below and above the ring and the flange", STEEL, "steel plate",
		{ a.box(from, -s.b / 2, bottom - t_plate, to, s.b / 2, bottom), a.box(from, inner, bottom + s.tf, to, s.b / 2, bottom + s.tf + t_plate), a.box(from, -s.b / 2, bottom + s.tf, to, -inner, bottom + s.tf + t_plate) });
	top->width = lower->width = t_plate;
	a.place(top, node, beam);
	a.place(lower, node, beam);

	std::vector<Body> bolts;
	int number = 0;
	const std::vector<double> rows = s.b >= 300 ? std::vector<double>{ s.b / 2 - 37, s.b / 2 - 110 } : std::vector<double>{ s.b / 2 - 38 };
	for (double row : rows)
	{
		for (double y : { -row, row })
		{
			for (double x : { r + 60, r + 140, r + RING + GAP + 50, r + RING + GAP + 130 })
			{
				bolts.push_back(hexagon(a, { x, y, -s.tf - t_plate }, { 0, 0, -22 }, 41));
				bolts.push_back(hexagon(a, { x, y, bottom + s.tf + t_plate }, { 0, 0, 17 }, 41));
				bolts.push_back(hexagon(a, { x, y, bottom - t_plate }, { 0, 0, -22 }, 41));
				number += 2;
			}
		}
	}
	for (double z : { -120.0, -210.0, -s.h + 210, -s.h + 120 })
	{
		const double x = r + RING + GAP + 70;
		bolts.push_back(hexagon(a, { x, s.tw / 2 + 12, z }, { 0, 17, 0 }, 41));
		bolts.push_back(hexagon(a, { x, -s.tw / 2, z }, { 0, -17, 0 }, 41));
		++number;
	}
	PartDef* group = a.part(Kind::BOLTS, fmt("%d bolts M27 10.9", number), "flange splices and fin plate at the column", "10.9", "bolt", bolts);
	group->diameter = 27;
	group->length = 80;
	group->pieces = number;
	return a.place(group, node, beam);
}

void SteelFrame::edgeBeams(int level)
{
	for (const Polygon& edge : t.floorEdges(level)) { edgeBeams(level, offsetPolygon(edge, { (SLAB_EDGE + BEAM_TIP) / 2 + 5 })); }
}

void SteelFrame::edgeBeams(int level, const Polygon& line)
{
	const double z = t.steel(level);
	for (size_t i = 0; i < line.size(); ++i)
	{
		const Pt& p = line[i];
		const Pt& q = line[(i + 1) % line.size()];
		const Pt& before = line[(i + line.size() - 1) % line.size()];
		const Pt& after = line[(i + 2) % line.size()];
		const Vec3 direction = normalized({ q.x - p.x, q.y - p.y, 0 });
		// at a right angle one beam passes the end of the other, at a slanting corner both are cut back
		auto extension = [&](const Pt& u, const Pt& v, const Pt& w, bool passes)
		{
			const double turn = std::abs(std::atan2((v.x - u.x) * (w.y - v.y) - (v.y - u.y) * (w.x - v.x), (v.x - u.x) * (w.x - v.x) + (v.y - u.y) * (w.y - v.y)));
			return std::abs(turn - PI / 2) < 0.001 ? (passes ? 50.0 : -50.0) : -50 * std::tan(turn / 2) - 2;
		};
		const double start = -extension(before, p, q, false), end = std::hypot(q.x - p.x, q.y - p.y) + extension(p, q, after, true);
		std::vector<double> joints;
		const double girder = edgeGap(level, p, q);		// a girder passes between two pieces
		const int pieces = girder > 0 ? 2 : static_cast<int>(std::ceil((end - start) / 9000));
		for (int k = 0; k <= pieces; ++k) { joints.push_back(girder > 0 && k == 1 ? girder : start + (end - start) * k / pieces); }
		for (int k = 0; k < pieces; ++k)
		{
			const double gap = girder > 0 ? GIRDER_WIDTH / 2 + 10 : 0, s0 = joints[k] + (k > 0 ? gap : 0), s1 = joints[k + 1] - (k + 1 < pieces ? (girder > 0 ? gap : 5) : 0);
			PartDef* part = a.part(Kind::EDGE_BEAM, "RHS 300x100x8", "edge beam", STEEL, "steel", { a.extrude(a.hollow(300, 100, 8, 12), Frame{}, s1 - s0) });
			part->length = s1 - s0;
			a.place(part, frameZY({ p.x + direction.x * s0, p.y + direction.y * s0, z - 150 }, direction, { -direction.y, direction.x, 0 }), t.storey[level]);
		}
	}
}

void SteelFrame::columns()
{
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		const double ground = t.floors[c.from];
		double z0 = c.post ? t.steel(c.from) - 600 : ground - 55;
		int storey = c.from;
		if (!c.post)
		{
			// base plate on the slab above the basement
			const Tube size = t.columnSize(c, c.from);
			const double w = size.diameter / 2 + 130;
			std::vector<Body> bodies = { a.box(-w, -w, 0, w, w, 50) };
			PartDef* plate = a.part(Kind::BASE_PLATE, fmt("Base plate %.0f x %.0f x 50", 2 * w, 2 * w), "on 45 mm grout", STEEL, "steel plate", bodies);
			plate->width = 50;
			const Element base = a.place(plate, frameAt(c.x, c.y, ground - 105), t.storey[c.from]);		// the nuts end below the floor covering
			std::vector<Body> anchors;
			for (double x : { -w + 55, w - 55 })
			{
				for (double y : { -w + 55, w - 55 })
				{
					anchors.push_back(hexagon(a, { x, y, 50 }, { 0, 0, 28 }, 55));
					anchors.push_back(a.cylinder({ x, y, -410 }, { x, y, 0 }, 36));		// ends in the slab of 400 mm
				}
			}
			PartDef* group = a.part(Kind::ANCHORS, "4 anchor bolts M36", "cast in, 365 mm deep", "8.8", "bolt", anchors);
			group->diameter = 36;
			group->length = 490;
			group->clash = Clash::IN_CONCRETE;
			a.place(group, frameAt(c.x, c.y, ground - 105), base);
			PartDef* grout = a.part(Kind::INFILL, "Grout", "45 mm below the base plate", "C50/60", "concrete", { a.box(-w, -w, 0, w, w, 45) });
			a.place(grout, frameAt(c.x, c.y, ground - 150), t.storey[c.from]);
		}
		for (int level = c.from + 1; level <= c.to; ++level)
		{
			if (!t.onFloor(level, c.x, c.y))
			{
				continue;		// the lobby is two storeys high
			}
			const bool last = level == c.to;
			const Tube size = t.columnSize(c, c.post ? level : level - 1), next = t.columnSize(c, level);
			const bool transition = !last && next.diameter != size.diameter;
			const double z1 = last ? t.steel(level) : t.floors[level] + 1000, top = z1 - (transition ? 40 : 0), r = size.diameter / 2;
			const Frame world = frameAt(c.x, c.y, z0);
			std::vector<Body> bodies = { a.extrude(a.ring(size.diameter, size.diameter - 2 * size.thickness), Frame{}, top - z0) };
			if (transition)
			{
				bodies.push_back(a.cylinder({ 0, 0, top - z0 }, { 0, 0, z1 - z0 }, size.diameter, "steel plate"));
			}
			for (int floor = c.from; floor <= level; ++floor)
			{
				const double z = t.steel(floor) - z0;
				if (z < 1 || z > z1 - z0 + 1)
				{
					continue;
				}
				bool connected = false;
				double thickness = RING_THICKNESS;
				for (const ColumnJoint& joint : column_joints)
				{
					if (joint.column != i || joint.level != floor)
					{
						continue;
					}
					connected = true;
					if (rings_like_flanges) { thickness = std::max(thickness, joint.section->tf); }
					// fin plate next to the web
					const Frame f = Frame{ { 0, 0, z }, joint.direction, cross({ 0, 0, 1 }, joint.direction), { 0, 0, 1 } };
					const double y0 = joint.section->tw / 2, h = joint.section->h - 170;
					bodies.push_back(a.extrude(a.rectangle(RING + GAP + 130, 12), f.at(r - 5 + (RING + GAP + 130) / 2, y0 + 6, -joint.section->h / 2 - h / 2), h, "steel plate"));
				}
				if (connected)
				{
					for (double ring : { 0.0, -600 + thickness })
					{
						bodies.push_back(a.extrude(a.ring(2 * (r + RING), size.diameter), frameAt(0, 0, z + ring - thickness), thickness, "steel plate"));
					}
				}
			}
			const Element assembly = a.assembly("CA", "Steel assembly", c.post ? "Truss post" : "Composite column", world, t.storey[storey], STEEL_FABRICATION);
			PartDef* tube = a.part(Kind::COLUMN, fmt("CHS %gx%g", size.diameter, size.thickness), "filled with concrete, ring diaphragms at the floor beams", STEEL, "steel", bodies);
			tube->length = z1 - z0;
			if (tube->count == 0)
			{
				tube->with({ "Pset_ColumnCommon", "FireRating", fmt("R %d", fire) })->with({ "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" });
			}
			const Element element = a.place(tube, world, assembly, "Column " + c.axis);
			for (const ColumnJoint& joint : column_joints)
			{
				if (joint.column == i && t.steel(joint.level) > z0 + 1 && t.steel(joint.level) < z1 + 1)
				{
					a.connectWith(element, joint.beam, joint.bolts, "Moment connection");
				}
			}
			const double inner = size.diameter - 2 * size.thickness;
			PartDef* infill = a.part(Kind::INFILL, fmt("Concrete infill %g mm", inner), "self-compacting concrete, reinforcement 1.5 %", "C50/60", "concrete", { a.cylinder({ 0, 0, 0 }, { 0, 0, top - z0 }, inner) });
			infill->length = top - z0;
			a.place(infill, world, assembly);
			z0 = z1;
			storey = level;
		}
	}
}

void SteelFrame::slab(int level, const std::vector<Rect>& cores, const std::vector<Rect>& slots, const std::vector<Vec3>& holes)
{
	const Polygon outline = offsetPolygon(t.slab[level], { SLAB_EDGE });
	std::vector<Rect> cut = cores;
	std::vector<Polygon> voids, gaps;
	for (const Polygon& v : t.voids[level]) { gaps.push_back(offsetPolygon(v, { SLAB_EDGE })); }
	for (const Rect& r : cut)
	{
		voids.push_back(rect(r.x0, r.y0, r.x1, r.y1));
	}
	for (const Region& slot : rectRegion(slots, {}))
	{
		voids.push_back(slot.outline);
	}
	voids.insert(voids.end(), gaps.begin(), gaps.end());
	cut.insert(cut.end(), slots.begin(), slots.end());
	std::vector<Vec3> round;
	for (const Column& c : t.columns)
	{
		const bool in_slot = std::any_of(slots.begin(), slots.end(), [&](const Rect& r) { return r.contains(c.x, c.y); });
		if (columnAt(level, c.x, c.y) == &c && c.to > level && !in_slot && contains(outline, c.x, c.y))
		{
			round.push_back({ c.x, c.y, 2 * columnRadius(level, c) + 4 });
		}
	}
	round.insert(round.end(), holes.begin(), holes.end());
	// origin of the slab: top of the concrete
	std::vector<Body> bodies = { a.extrude(a.polygon(outline, voids, round), frameAt(0, 0, -SLAB + DECK), SLAB - DECK) };
	// ribs of the steel deck, from beam to beam
	const bool along_x = girders_along_x;
	const Rect box = bounds(outline);
	for (double at = 300 * std::floor((along_x ? box.y0 : box.x0) / 300); at < (along_x ? box.y1 : box.x1); at += 300)
	{
		Intervals rib = intersect(clipLine(outline, along_x, at - 70), clipLine(outline, along_x, at + 70));
		for (const Polygon& gap : gaps) { for (double side : { at - 70, at + 70 }) { for (const auto& [from, to] : clipLine(gap, along_x, side)) { subtract(rib, from, to); } } }
		for (const Rect& r : cut)
		{
			if (at + 70 > (along_x ? r.y0 : r.x0) && at - 70 < (along_x ? r.y1 : r.x1))
			{
				subtract(rib, along_x ? r.x0 : r.y0, along_x ? r.x1 : r.y1);
			}
		}
		for (const Vec3& r : round)
		{
			const double w = r.z / 2, across = along_x ? r.y : r.x, along = along_x ? r.x : r.y;
			if (at + 70 > across - w && at - 70 < across + w)
			{
				subtract(rib, along - w, along + w);
			}
		}
		for (const auto& s : rib)
		{
			bodies.push_back(along_x ? a.box(s.first, at - 70, -SLAB, s.second, at + 70, -SLAB + DECK, "galvanised") : a.box(at - 70, s.first, -SLAB, at + 70, s.second, -SLAB + DECK, "galvanised"));
		}
	}
	PartDef* part = a.part(level == t.top() ? Kind::ROOF_SLAB : Kind::SLAB, "Composite slab", fmt("%.0f mm: steel deck 60 mm, concrete %.0f mm above it", SLAB, SLAB - DECK), "C30/37", "concrete", bodies);
	part->width = SLAB;
	part->layers = { { "C30/37", SLAB - DECK, "Concrete" }, { "S350GD+Z275", DECK, "Steel deck with concrete ribs" } };
	part->with({ "Pset_SlabCommon", "FireRating", fmt("REI %d", fire) })->with({ "Pset_SlabCommon", "AcousticRating", "Rw 55 dB with raised floor" });
	a.place(part, frameAt(0, 0, t.slabs[level]), t.storey[level]);
}
