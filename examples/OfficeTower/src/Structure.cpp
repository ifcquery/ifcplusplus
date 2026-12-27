#include "Tower.h"

#include <algorithm>
#include <stdexcept>

// Steel frame with composite floors: columns, girders, secondary beams with their connections, slabs, trusses, basement and raft.
// The lines of the grid are cut with the outline of each floor. Every end of a beam is a cantilever tip or has a support.

namespace
{
	const char* STEEL = "S355J2";
	const double RING = 190, RING_THICKNESS = 25;		// ring diaphragms of the columns
	const double GAP = 10;

	using End = BeamEnd;

	struct Support { double at0, at1; End type; };		// faces on both sides
	struct Span { double from, to; End start, end; double physical0, physical1; };

	std::vector<Span> cutLine(double line, double from, double to, std::vector<Support> supports, double end_plate_offset)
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

	struct Beam
	{
		Span span;
		bool along_x;
		double line;
		const PlateGirder* section;
		bool secondary = false;
	};
	struct ColumnJoint { size_t column; int level; Vec3 direction; const PlateGirder* section; Element beam, bolts; };
	struct GirderJoint { double x; bool south = false, north = false; double width = 200; };

	using Intervals = std::vector<std::pair<double, double> >;
	Intervals intersect(const Intervals& a, const Intervals& b)
	{
		Intervals result;
		for (const auto& p : a)
		{
			for (const auto& q : b)
			{
				if (std::min(p.second, q.second) - std::max(p.first, q.first) > 50)
				{
					result.emplace_back(std::max(p.first, q.first), std::min(p.second, q.second));
				}
			}
		}
		return result;
	}
	void subtract(Intervals& a, double from, double to)
	{
		Intervals result;
		for (const auto& p : a)
		{
			if (to <= p.first || from >= p.second)
			{
				result.push_back(p);
				continue;
			}
			if (from - p.first > 50) { result.emplace_back(p.first, from); }
			if (p.second - to > 50) { result.emplace_back(to, p.second); }
		}
		a = result;
	}
}

std::vector<Rect> trussSlots(int level)
{
	if (level != L6 && level != L7)
	{
		return {};
	}
	return { { -1705, 58295, -1295, 58705 }, { -1545, 58500 - 1910, -1455, 58500 }, { -1756, 40244, -1244, 40756 }, { -1545, 40500, -1455, 40500 + 1910 } };
}

namespace
{
	class Structure
	{
	public:
		explicit Structure(Tower& tower) : t(tower), a(tower.a) {}
		void build();

	private:
		void frame(int level);
		void placeBeam(int level, const Beam& beam);
		Element columnConnection(const Frame& node, double r, const PlateGirder& s, const Element& beam);
		void edgeBeams(int level);
		void columns();
		void slab(int level);
		void trusses();
		void basement();
		const Column* columnAt(int level, double x, double y) const;

		Tower& t;
		Author& a;
		std::vector<ColumnJoint> column_joints;
		std::map<double, std::vector<GirderJoint> > girder_joints;	// of the current floor: y of the girder
	};
}

const Column* Structure::columnAt(int level, double x, double y) const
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

void Structure::frame(int level)
{
	const Polygon inside = offsetPolygon(t.slab[level], { BEAM_TIP });
	std::vector<Core> cores = { CORE_1 };
	if (level <= CORE_2.top)
	{
		cores.push_back(CORE_2);
	}
	auto radius = [&](const Column& c) { return t.columnSize(c, c.post ? level : level - 1).diameter / 2; };
	// the beams end at right angles, also at the slanting edge of the wing
	auto clip = [&](bool along_x, double line, double width) { return intersect(clipLine(inside, along_x, line - width / 2), clipLine(inside, along_x, line + width / 2)); };
	std::vector<Beam> beams;
	struct Line { double y, x0, x1; };
	std::vector<Line> girder_lines;
	girder_joints.clear();

	for (double y = 4500; y < 60000; y += 9000)
	{
		for (auto segment : clip(true, y, GIRDER.b))
		{
			if (level == L9 && y == 31500)
			{
				segment.first = 22500;		// passes through the facade to the column in front of it
			}
			std::vector<Support> supports;
			for (const Core& c : cores)
			{
				if (y > c.y0 && y < c.y1 && c.x0 > segment.first && c.x1 < segment.second)
				{
					supports.push_back({ c.x0, c.x1, End::WALL });
				}
			}
			for (double x = -1500; x < 45000; x += x < 0 ? 6000 : 9000)
			{
				if (const Column* c = columnAt(level, x, y))
				{
					supports.push_back({ x - radius(*c), x + radius(*c), End::COLUMN });
				}
			}
			for (const Span& s : cutLine(y, segment.first, segment.second, supports, 0))
			{
				const bool cantilever = (s.start == End::TIP || s.end == End::TIP) && s.to - s.from > 2000, boxes = y == 4500 && level <= L9, garden = s.from < SETBACK_X && ((level == L8 && y > SETBACK_Y) || (level == L9 && y == 22500));
				beams.push_back({ s, true, y, garden ? &GIRDER_GARDEN : cantilever || boxes || level == L2 ? &GIRDER_HEAVY : &GIRDER });
				girder_lines.push_back({ y, s.from, s.to });
			}
		}
	}

	std::vector<double> lines;
	for (double x = -1500; x < 45000; x += 3000)
	{
		lines.push_back(x);
	}
	if (level >= L6 && level <= L8)
	{
		lines.push_back(-3900);
	}
	for (double x : lines)
	{
		for (const auto& segment : clip(false, x, SECONDARY.b))
		{
			std::vector<Support> supports;
			for (const Core& c : cores)
			{
				if (x > c.x0 && x < c.x1 && c.y1 > segment.first && c.y0 < segment.second)
				{
					supports.push_back({ c.y0, c.y1, End::WALL });
				}
			}
			bool has_column = false;
			for (double y = 4500; y < 60000; y += 9000)
			{
				if (std::any_of(cores.begin(), cores.end(), [&](const Core& c) { return x > c.x0 && x < c.x1 && y > c.y0 && y < c.y1; }))
				{
					continue;
				}
				if (const Column* c = columnAt(level, x, y))
				{
					supports.push_back({ y - radius(*c), y + radius(*c), End::COLUMN });
					has_column = true;
				}
				else if (std::any_of(girder_lines.begin(), girder_lines.end(), [&](const Line& g) { return g.y == y && x > g.x0 && x < g.x1; }))
				{
					supports.push_back({ y, y, End::GIRDER });
				}
			}
			for (const Span& s : cutLine(x, segment.first, segment.second, supports, GIRDER.b / 2 + 25))
			{
				const bool box = segment.first < -1000 && s.to <= CORE_1.y0 + 200;			// carries a box that stands out
				const bool truss = x == -1500 && level >= L6 && s.from > 40000 && s.to > 41000;
				const bool stair = level == L2 && x == 19500 && s.to <= CORE_1.y0;			// carries the main stair
				const bool garden = x < SETBACK_X && ((level == L8 && s.to > SETBACK_Y) || (level == L9 && s.from > 22000));	// carries the roof garden, or a cantilever above it
				const bool corner = garden && level == L8 && x > CORE_2.x0 && x < CORE_2.x1 && s.to > SETBACK_Y;
				Beam beam = { s, false, x, corner ? (has_column ? &COLUMN_BEAM_GARDEN : &SECONDARY_GARDEN) : has_column ? (box || truss || garden ? &COLUMN_BEAM_HEAVY : &COLUMN_BEAM) : (box || stair || garden ? &SECONDARY_HEAVY : &SECONDARY), !has_column };
				for (int end = 0; end < 2; ++end)
				{
					if ((end == 0 ? s.start : s.end) != End::GIRDER)
					{
						continue;
					}
					std::vector<GirderJoint>& joints = girder_joints[end == 0 ? s.from : s.to];
					auto it = std::find_if(joints.begin(), joints.end(), [&](const GirderJoint& j) { return j.x == x; });
					if (it == joints.end())
					{
						joints.push_back({ x });
						it = joints.end() - 1;
					}
					(end == 0 ? it->north : it->south) = true;
					it->width = std::max(it->width, beam.section->b);
				}
				beams.push_back(beam);
			}
		}
	}
	for (const Beam& beam : beams)
	{
		placeBeam(level, beam);
	}
}

// The beam runs along its local x axis, z = 0 is the top of the steel
void Structure::placeBeam(int level, const Beam& beam)
{
	const PlateGirder& s = *beam.section;
	const Span& span = beam.span;
	const double x0 = span.physical0, x1 = span.physical1, length = x1 - x0, z = steelTop(level);
	const Frame world = beam.along_x ? frameAt(x0, beam.line, z) : Frame{ { beam.line, x0, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };

	const double p0 = span.start == End::COLUMN ? 0 : span.start == End::TIP ? 10 : 25, p1 = span.end == End::COLUMN ? 0 : span.end == End::TIP ? 10 : 25;
	std::vector<Vec3> holes;
	const std::vector<double>& ducts = beam.along_x ? DUCT_LINES : WING_DUCT_LINES;
	const double diameter = beam.along_x ? WEB_OPENING : WEB_OPENING_SECONDARY;
	for (double at : ducts)
	{
		if (at - x0 > (span.start == End::TIP ? 350 : 500) && x1 - at > (span.end == End::TIP ? 350 : 500) && (beam.along_x || beam.line < 25000) && (beam.line < 36000 || !beam.along_x))
		{
			holes.push_back({ at - x0, beam.along_x ? -s.h / 2 : -250, diameter });
		}
	}
	const Frame web = { { 0, s.tw / 2, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	std::vector<Body> bodies = {
		a.extrude(a.polygon(rect(p0, -s.h + s.tf, length - p1, -s.tf), {}, holes), web, s.tw),
		a.box(p0, -s.b / 2, -s.tf, length - p1, s.b / 2, 0),
		a.box(p0, -s.b / 2, -s.h, length - p1, s.b / 2, -s.h + s.tf) };
	auto endPlate = [&](double from, double to)
	{
		if (to > from)
		{
			bodies.push_back(a.box(from, -s.b / 2, -s.h, to, s.b / 2, 0, "steel plate"));
		}
	};
	endPlate(0, p0);
	endPlate(length - p1, length);
	if (beam.along_x)
	{
		// stiffeners with end plates for the secondary beams
		for (const GirderJoint& j : girder_joints[beam.line])
		{
			if (j.x < x0 || j.x > x1)
			{
				continue;
			}
			for (double side : { -1.0, 1.0 })
			{
				if (side < 0 ? j.south : j.north)
				{
					const double x = j.x - x0, y0 = std::min(side * s.tw / 2, side * s.b / 2), y1 = std::max(side * s.tw / 2, side * s.b / 2), e0 = side < 0 ? -s.b / 2 - 25 : s.b / 2;
					bodies.push_back(a.box(x - 8, y0, -s.h + s.tf, x + 8, y1, -s.tf, "steel plate"));
					bodies.push_back(a.box(x - j.width / 2, e0, -500, x + j.width / 2, e0 + 25, 0, "steel plate"));
				}
			}
		}
	}
	PartDef* part = a.part(Kind::BEAM, s.name, beam.secondary ? "secondary beam" : beam.along_x ? "girder" : "column line beam", STEEL, "steel", bodies);
	part->length = length;
	if (part->count == 0)
	{
		part->with({ "Pset_BeamCommon", "Span", Property::LENGTH, std::round(span.to - span.from) })->with({ "Pset_BeamCommon", "FireRating", "R 90" });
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
		const double face = type == End::GIRDER ? GIRDER.b / 2 : 0, column = s.b >= 300 ? 100 : 60;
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
Element Structure::columnConnection(const Frame& node, double r, const PlateGirder& s, const Element& beam)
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

void Structure::edgeBeams(int level)
{
	const Polygon line = offsetPolygon(t.slab[level], { (SLAB_EDGE + BEAM_TIP) / 2 + 5 });
	const double z = steelTop(level);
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
		// on L9 a girder passes between two pieces
		std::vector<double> joints;
		const bool girder = level == L9 && std::abs(p.x - q.x) < 1 && p.x > SETBACK_X && p.x < SETBACK_X + 1000;
		const int pieces = girder ? 2 : static_cast<int>(std::ceil((end - start) / 9000));
		for (int k = 0; k <= pieces; ++k) { joints.push_back(girder && k == 1 ? std::abs(p.y - 31500) : start + (end - start) * k / pieces); }
		for (int k = 0; k < pieces; ++k)
		{
			const double gap = girder ? GIRDER.b / 2 + 10 : 0, s0 = joints[k] + (k > 0 ? gap : 0), s1 = joints[k + 1] - (k + 1 < pieces ? (girder ? gap : 5) : 0);
			PartDef* part = a.part(Kind::EDGE_BEAM, "RHS 300x100x8", "edge beam", STEEL, "steel", { a.extrude(a.hollow(300, 100, 8, 12), Frame{}, s1 - s0) });
			part->length = s1 - s0;
			a.place(part, frameZY({ p.x + direction.x * s0, p.y + direction.y * s0, z - 150 }, direction, { -direction.y, direction.x, 0 }), t.storey[level]);
		}
	}
}

void Structure::columns()
{
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		double z0 = c.post ? steelTop(c.from) - 600 : -55;
		int storey = c.from;
		if (!c.post)
		{
			// base plate on the slab above the basement
			const Tube size = t.columnSize(c, L1);
			const double w = size.diameter / 2 + 130;
			std::vector<Body> bodies = { a.box(-w, -w, 0, w, w, 50) };
			PartDef* plate = a.part(Kind::BASE_PLATE, fmt("Base plate %.0f x %.0f x 50", 2 * w, 2 * w), "on 45 mm grout", STEEL, "steel plate", bodies);
			plate->width = 50;
			const Element base = a.place(plate, frameAt(c.x, c.y, -105), t.storey[L1]);		// the nuts end below the floor covering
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
			a.place(group, frameAt(c.x, c.y, -105), base);
			PartDef* grout = a.part(Kind::INFILL, "Grout", "45 mm below the base plate", "C50/60", "concrete", { a.box(-w, -w, 0, w, w, 45) });
			a.place(grout, frameAt(c.x, c.y, -150), t.storey[L1]);
		}
		for (int level = c.from + 1; level <= c.to; ++level)
		{
			if (!contains(t.slab[level], c.x, c.y))
			{
				continue;		// the lobby is two storeys high
			}
			const bool last = level == c.to;
			const Tube size = t.columnSize(c, c.post ? level : level - 1), next = t.columnSize(c, level);
			const bool transition = !last && next.diameter != size.diameter;
			const double z1 = last ? steelTop(level) : floorLevel(level) + 1000, top = z1 - (transition ? 40 : 0), r = size.diameter / 2;
			const Frame world = frameAt(c.x, c.y, z0);
			std::vector<Body> bodies = { a.extrude(a.ring(size.diameter, size.diameter - 2 * size.thickness), Frame{}, top - z0) };
			if (transition)
			{
				bodies.push_back(a.cylinder({ 0, 0, top - z0 }, { 0, 0, z1 - z0 }, size.diameter, "steel plate"));
			}
			for (int floor = c.from; floor <= level; ++floor)
			{
				const double z = steelTop(floor) - z0;
				if (z < 1 || z > z1 - z0 + 1)
				{
					continue;
				}
				bool connected = false;
				for (const ColumnJoint& joint : column_joints)
				{
					if (joint.column != i || joint.level != floor)
					{
						continue;
					}
					connected = true;
					// fin plate next to the web
					const Frame f = Frame{ { 0, 0, z }, joint.direction, cross({ 0, 0, 1 }, joint.direction), { 0, 0, 1 } };
					const double y0 = joint.section->tw / 2, h = joint.section->h - 170;
					bodies.push_back(a.extrude(a.rectangle(RING + GAP + 130, 12), f.at(r - 5 + (RING + GAP + 130) / 2, y0 + 6, -joint.section->h / 2 - h / 2), h, "steel plate"));
				}
				if (connected)
				{
					for (double ring : { 0.0, -600 + RING_THICKNESS })
					{
						bodies.push_back(a.extrude(a.ring(2 * (r + RING), size.diameter), frameAt(0, 0, z + ring - RING_THICKNESS), RING_THICKNESS, "steel plate"));
					}
				}
			}
			const Element assembly = a.assembly("CA", "Steel assembly", c.post ? "Truss post" : "Composite column", world, t.storey[storey], STEEL_FABRICATION);
			PartDef* tube = a.part(Kind::COLUMN, fmt("CHS %gx%g", size.diameter, size.thickness), "filled with concrete, ring diaphragms at the floor beams", STEEL, "steel", bodies);
			tube->length = z1 - z0;
			if (tube->count == 0)
			{
				tube->with({ "Pset_ColumnCommon", "FireRating", "R 90" })->with({ "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" });
			}
			const Element element = a.place(tube, world, assembly, "Column " + c.axis);
			for (const ColumnJoint& joint : column_joints)
			{
				if (joint.column == i && steelTop(joint.level) > z0 + 1 && steelTop(joint.level) < z1 + 1)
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

void Structure::slab(int level)
{
	const Polygon outline = offsetPolygon(t.slab[level], { SLAB_EDGE });
	std::vector<Rect> cut = { { CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 } };
	if (level <= CORE_2.top)
	{
		cut.push_back({ CORE_2.x0, CORE_2.y0, CORE_2.x1, CORE_2.y1 });
	}
	std::vector<Polygon> voids;
	for (const Rect& r : cut)
	{
		voids.push_back(rect(r.x0, r.y0, r.x1, r.y1));
	}
	const std::vector<Rect> slots = trussSlots(level);
	for (const Region& slot : rectRegion(slots, {}))
	{
		voids.push_back(slot.outline);
	}
	cut.insert(cut.end(), slots.begin(), slots.end());
	std::vector<Vec3> round;
	for (const Column& c : t.columns)
	{
		const bool in_slot = std::any_of(slots.begin(), slots.end(), [&](const Rect& r) { return r.contains(c.x, c.y); });
		if (columnAt(level, c.x, c.y) == &c && c.to > level && !in_slot && contains(outline, c.x, c.y))
		{
			round.push_back({ c.x, c.y, t.columnSize(c, c.post ? level : level - 1).diameter + 4 });
		}
	}
	round.insert(round.end(), SLAB_HOLES.begin(), SLAB_HOLES.end());
	// origin of the slab: top of the concrete
	std::vector<Body> bodies = { a.extrude(a.polygon(outline, voids, round), frameAt(0, 0, -SLAB + DECK), SLAB - DECK) };
	// ribs of the steel deck, from beam to beam
	for (double y = -2100; y < 60000; y += 300)
	{
		Intervals rib = intersect(clipLine(outline, true, y - 70), clipLine(outline, true, y + 70));
		for (const Rect& r : cut)
		{
			if (y + 70 > r.y0 && y - 70 < r.y1)
			{
				subtract(rib, r.x0, r.x1);
			}
		}
		for (const Vec3& r : round)
		{
			const double w = r.z / 2;
			if (y + 70 > r.y - w && y - 70 < r.y + w)
			{
				subtract(rib, r.x - w, r.x + w);
			}
		}
		for (const auto& s : rib)
		{
			bodies.push_back(a.box(s.first, y - 70, -SLAB, s.second, y + 70, -SLAB + DECK, "galvanised"));
		}
	}
	PartDef* part = a.part(level == ROOF ? Kind::ROOF_SLAB : Kind::SLAB, "Composite slab", fmt("%.0f mm: steel deck 60 mm, concrete %.0f mm above it", SLAB, SLAB - DECK), "C30/37", "concrete", bodies);
	part->width = SLAB;
	part->layers = { { "C30/37", SLAB - DECK, "Concrete" }, { "S350GD+Z275", DECK, "Steel deck with concrete ribs" } };
	part->with({ "Pset_SlabCommon", "FireRating", "REI 90" })->with({ "Pset_SlabCommon", "AcousticRating", "Rw 55 dB with raised floor" });
	a.place(part, frameAt(0, 0, slabTop(level)), t.storey[level]);
}

// The north-west corner of the glass box is carried by two trusses, each one storey high
void Structure::trusses()
{
	const double height = storeyHeight(L6), run = 9000, l = std::hypot(run, height), c = run / l, s = height / l;
	const double start = 2000, end = 1330, half = TRUSS_PLATE / 2, plate = 40;		// distance of the end plates of the diagonal from the nodes
	for (int level : { L6, L7 })
	{
		for (int i = 0; i < 2; ++i)
		{
			const double y = i == 0 ? 58500 : 40500, side = i == 0 ? -1 : 1;
			// frame in the plane of the truss: x horizontal towards the middle column, y up, origin on the top of the steel at the lower node
			const Vec3 x_axis = { 0, side, 0 }, y_axis = { 0, 0, 1 };
			const Frame node = { { -1500, y, steelTop(level) }, x_axis, y_axis, cross(x_axis, y_axis) };
			auto at = [&](double along, double across) { return Pt{ along * c - across * s, -300 + along * s + across * c }; };
			const double r_lower = i == 0 ? 203.2 : 254, r_upper = 254;

			const Vec3 axis = node.direction({ c, s, 0 });
			const Pt p0 = at(start, 0);
			const Frame diagonal = frameZX(node.point({ p0.x, p0.y, 0 }), axis, { 1, 0, 0 });
			const double length = l - start - end;
			PartDef* part = a.part(Kind::BRACE, "SHS 250x12", fmt("diagonal of the truss, with end plates 300 x %.0f x %.0f", 2 * half, plate), STEEL, "steel",
				{ a.extrude(a.hollow(250, 250, 12, 18), frameAt(0, 0, plate), length - 2 * plate), a.box(-150, -half, 0, 150, half, plate, "steel plate"), a.box(-150, -half, length - plate, 150, half, length, "steel plate") });
			part->length = length;
			const Element brace = a.place(part, diagonal, t.storey[level]);

			// gusset plates with a plate across their end, bolted to the end plate of the diagonal
			const Pt a0 = at(start - plate, -half), a1 = at(start - plate, half);
			const Polygon lower = { { r_lower, 0 }, { a0.x - 20, 0 }, a0, a1, { r_lower, 420 } };
			const Pt b0 = at(l - end + plate, half), b1 = at(l - end + plate, -half);
			const double top = height - 620;
			const Polygon upper = { { run - r_upper, top }, { b0.x + 10, top }, b0, b1, { run - r_upper, top - 300 } };
			for (const Polygon& outline : { lower, upper })
			{
				PartDef* gusset = a.part(Kind::GUSSET, "Gusset plate 25", "of the truss", STEEL, "steel plate", { a.extrude(a.polygon(outline), frameAt(0, 0, -12.5), 25) });
				gusset->width = 25;
				a.place(gusset, node, t.storey[level]);
			}
			for (double from : { start - plate, l - end })
			{
				const Pt p = at(from, 0);
				PartDef* cross_plate = a.part(Kind::PLATE, fmt("Plate 300x%.0fx%.0f", 2 * half, plate), "across the end of the gusset plate", STEEL, "steel plate", { a.box(-150, -half, 0, 150, half, plate) });
				cross_plate->width = plate;
				a.place(cross_plate, frameZX(node.point({ p.x, p.y, 0 }), axis, { 1, 0, 0 }), brace);
				std::vector<Body> bolts;
				const bool lower_end = from < l / 2;
				for (double u : { -90.0, 90.0 })
				{
					for (double v : { -half + 50, half - 50 })
					{
						bolts.push_back(hexagon(a, { u, v, lower_end ? 2 * plate : plate }, { 0, 0, 26 }, 60));
						bolts.push_back(hexagon(a, { u, v, lower_end ? 0 : -plate }, { 0, 0, -26 }, 60));
					}
				}
				PartDef* group = a.part(Kind::BOLTS, "4 bolts M36 10.9", "end plate of the truss diagonal", "10.9", "bolt", bolts);
				group->diameter = TRUSS_BOLT;
				group->length = 130;
				group->pieces = 4;
				a.place(group, frameZX(node.point({ p.x, p.y, 0 }), axis, { 1, 0, 0 }), brace);
			}
		}
	}
}

void Structure::basement()
{
	const Polygon outer = offsetPolygon(t.glass[B1], { -600 });
	const Pt inner_corner = { outer[8].x, outer[3].y };
	const double top = RAFT_TOP;
	const std::vector<Polygon> pits = { rect(16700, 13700, 19000, 22300), rect(22700, 13700, 25000, 22300) };
	PartDef* tower_raft = a.part(Kind::RAFT, "Raft 1600", "below the tower, 2400 mm below the core with the lift pits", "C35/45", "concrete",
		{ a.extrude(a.polygon({ outer[0], outer[1], outer[2], inner_corner }, pits), frameAt(0, 0, -1600), 1600), a.box(12000, 12000, -2400, 33000, 24000, -1600) });
	PartDef* wing_raft = a.part(Kind::RAFT, "Raft 900", "below the wing", "C35/45", "concrete", { a.extrude(a.polygon({ outer[3], outer[4], outer[5], outer[6], outer[7], outer[8], inner_corner }, { rect(16650, 40650, 19350, 43200) }), frameAt(0, 0, -900), 900), a.box(15650, 39650, -1600, 20350, 44200, -900) });
	tower_raft->width = 1600;
	wing_raft->width = 900;
	for (PartDef* raft : { tower_raft, wing_raft })
	{
		raft->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "120 kg/m3" })->with({ "Reinforcement", "Exposure", "XC2, watertight" });
		a.place(raft, frameAt(0, 0, top), t.storey[B1]);
	}
	const Polygon& face = t.glass[B1];
	const Polygon back = offsetPolygon(face, { 350 });
	const double wall_height = -550 - top;
	for (size_t i = 0; i < face.size(); ++i)
	{
		const size_t j = (i + 1) % face.size();
		PartDef* wall = a.part(Kind::BASEMENT_WALL, "Basement wall 350", "watertight concrete, 120 mm XPS outside", "C35/45", "concrete", { a.extrude(a.polygon({ face[i], face[j], back[j], back[i] }), Frame{}, wall_height) });
		wall->width = 350;
		wall->length = std::hypot(face[j].x - face[i].x, face[j].y - face[i].y);
		wall->height = wall_height;
		a.place(wall, frameAt(0, 0, top), t.storey[B1]);
	}
	PartDef* column = a.part(Kind::COLUMN, "Concrete column 800x800", "below the steel column", "C50/60", "concrete fair-faced", { a.box(-400, -400, 0, 400, 400, wall_height) });
	column->length = wall_height;
	column->with({ "Reinforcement", "Longitudinal", "16 x 28 mm, B500B" })->with({ "Pset_ColumnCommon", "FireRating", "R 90" });
	for (const Column& c : t.columns)
	{
		if (!c.post)
		{
			a.place(column, frameAt(c.x, c.y, top), t.storey[B1], "Column " + c.axis);
		}
	}
	std::vector<Polygon> cores;
	for (const Core& c : { CORE_1, CORE_2 })
	{
		cores.push_back(rect(c.x0, c.y0, c.x1, c.y1));
	}
	PartDef* floor = a.part(Kind::SLAB, "Flat slab 400", "above the basement, shear reinforcement at the columns", "C35/45", "concrete", { a.extrude(a.polygon(face, cores, SLAB_HOLES), frameAt(0, 0, -400), 400) });
	floor->width = 400;
	floor->with({ "Pset_SlabCommon", "FireRating", "REI 90" })->with({ "Reinforcement", "Ratio", "160 kg/m3" });
	a.place(floor, frameAt(0, 0, slabTop(L1)), t.storey[L1]);
}

void Structure::build()
{
	basement();
	for (int level = L2; level <= ROOF; ++level)
	{
		frame(level);
		edgeBeams(level);
		slab(level);
	}
	columns();
	trusses();
}

void buildStructure(Tower& t)
{
	Structure(t).build();
}
