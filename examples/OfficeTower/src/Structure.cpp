#include "Steel.h"
#include "Tower.h"

#include <algorithm>
#include <stdexcept>

// Steel frame with composite floors: columns, girders, secondary beams with their connections, slabs, trusses, basement and raft.
// The lines of the grid are cut with the outline of each floor. Every end of a beam is a cantilever tip or has a support.

namespace
{
	const char* STEEL = "S355J2";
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
	class Structure : public SteelFrame
	{
	public:
		explicit Structure(Tower& tower) : SteelFrame(tower, true), t(tower) {}
		void build();

	private:
		void frame(int level);
		std::vector<Opening> webOpenings(int level, const Beam& beam) const override;
		double edgeGap(int level, const Pt& p, const Pt& q) const override;
		void trusses();
		void basement();

		Tower& t;
	};
}

// round openings for the ducts: the main ducts of the wing pass the secondary beams, all others the girders
std::vector<SteelFrame::Opening> Structure::webOpenings(int, const Beam& beam) const
{
	std::vector<Opening> openings;
	if (beam.along_x ? beam.line < 36000 : beam.line < 25000)
	{
		for (double at : beam.along_x ? DUCT_LINES : WING_DUCT_LINES) { openings.push_back({ at, beam.along_x ? -beam.section->h / 2 : -250, beam.along_x ? WEB_OPENING : WEB_OPENING_SECONDARY }); }
	}
	return openings;
}

// on L9 a girder passes between two pieces of the edge beam
double Structure::edgeGap(int level, const Pt& p, const Pt& q) const
{
	return level == L9 && std::abs(p.x - q.x) < 1 && p.x > SETBACK_X && p.x < SETBACK_X + 1000 ? std::abs(p.y - 31500) : 0;
}

void Structure::frame(int level)
{
	const Polygon inside = offsetPolygon(t.slab[level], { BEAM_TIP });
	std::vector<Core> cores = { CORE_1 };
	if (level <= CORE_2.top)
	{
		cores.push_back(CORE_2);
	}
	auto radius = [&](const Column& c) { return columnRadius(level, c); };
	// the beams end at right angles, also at the slanting edge of the wing
	auto clip = [&](bool along_x, double line, double width) { return intersect(clipLine(inside, along_x, line - width / 2), clipLine(inside, along_x, line + width / 2)); };
	std::vector<Beam> beams;
	struct Line { double y, x0, x1; };
	std::vector<Line> girder_lines;
	beginFloor();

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
				addJoints(beam);
				beams.push_back(beam);
			}
		}
	}
	for (const Beam& beam : beams)
	{
		placeBeam(level, beam);
	}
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
		std::vector<Rect> cores = { { CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 } };
		if (level <= CORE_2.top) { cores.push_back({ CORE_2.x0, CORE_2.y0, CORE_2.x1, CORE_2.y1 }); }
		slab(level, cores, trussSlots(level), SLAB_HOLES);
	}
	columns();
	trusses();
}

void buildStructure(Tower& t)
{
	Structure(t).build();
}
