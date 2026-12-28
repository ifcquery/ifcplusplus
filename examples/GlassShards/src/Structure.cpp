#include "GlassShards.h"
#include "Steel.h"

#include <algorithm>

// Composite steel frame of the three shards, of the wings and of the bridges between them, basement, raft and piles

namespace
{
	class Structure : public SteelFrame
	{
	public:
		explicit Structure(GlassShards& shards) : SteelFrame(shards, false, 120), t(shards) { rings_like_flanges = true; }
		void build();

	private:
		void frame(int level);
		std::vector<Opening> webOpenings(int level, const Beam& beam) const override;
		void basement();
		void foundation();
		void groundSlabs();

		GlassShards& t;
	};
}

// The ducts that cross the main ducts pass the girders and secondary beams at half of their height
std::vector<SteelFrame::Opening> Structure::webOpenings(int level, const Beam& beam) const
{
	std::vector<Opening> openings;
	for (const DuctOpening& o : ductOpenings(level)) { if (o.along_x == beam.along_x && o.line == beam.line) { openings.push_back({ o.at, -beam.section->h / 2, WEB_OPENING }); } }
	return openings;
}

void Structure::frame(int level)
{
	// the tips are parallel to the edge of the floor
	auto finishTips = [&](Beam& beam, auto line_at)
	{
		const double half = beam.section->b / 2;
		for (bool last : { false, true })
		{
			Span& s = beam.span;
			if ((last ? s.end : s.start) != End::TIP) { continue; }
			auto edge = [&](double line)
			{
				double best = 1e9;
				for (const auto& i : line_at(line)) { const double at = last ? i.second : i.first; if (std::abs(at - (last ? s.to : s.from)) < std::abs(best - (last ? s.to : s.from))) { best = at; } }
				return best;
			};
			const double middle = edge(beam.line), lower = edge(beam.line - half), upper = edge(beam.line + half);
			double at = middle, skew = (upper - lower) / (2 * half) * (beam.along_x ? 1 : -1);		// y of a beam along y points to -x
			if (std::abs(lower + upper - 2 * middle) > 2) { at = last ? std::min({ lower, middle, upper }) : std::max({ lower, middle, upper }); skew = 0; }		// next to a corner
			(last ? s.to : s.from) = (last ? s.physical1 : s.physical0) = at;
			(last ? s.skew1 : s.skew0) = std::abs(skew) < 1e-6 ? 0 : skew;
		}
	};
	// walls and columns on a line
	auto supportsOn = [&](bool along_x, double line)
	{
		std::vector<Support> supports;
		const Core& c = CORE_1;
		if (along_x ? line > c.y0 && line < c.y1 : line > c.x0 && line < c.x1) { supports.push_back(along_x ? Support{ c.x0, c.x1, End::WALL } : Support{ c.y0, c.y1, End::WALL }); }
		for (const Column& column : t.columns)
		{
			const double at = along_x ? column.x : column.y, r = columnRadius(level, column);
			if ((along_x ? column.y : column.x) == line && columnAt(level, column.x, column.y)) { supports.push_back({ at - r, at + r, End::COLUMN }); }
		}
		return supports;
	};
	auto heavy = [&](double y) { return level == PLANT || (level == NORTH_SHARD.top && y < 5000) || (level == SOUTH_SHARD.top && y > 30800); };		// plant, garden and terrace
	std::vector<Beam> beams;
	struct Line { double x, y0, y1; };
	std::vector<Line> girders;
	beginFloor();

	for (double x : GIRDER_LINES)
	{
		const std::vector<Support> supports = supportsOn(false, x);
		auto line_at = [&](double at) { return t.floorLine(level, false, at, BEAM_TIP); };
		for (const auto& segment : line_at(x))
		{
			if (std::none_of(supports.begin(), supports.end(), [&](const Support& s) { return s.at1 > segment.first && s.at0 < segment.second; })) { continue; }		// this axis belongs to another shard
			for (const Span& s : cutLine(x, segment.first, segment.second, supports, 0))
			{
				const bool cantilever = (s.start == End::TIP || s.end == End::TIP) && s.to - s.from > 2500;
				beams.push_back({ s, false, x, heavy((s.from + s.to) / 2) ? &GIRDER_ROOF : cantilever || level == L2 || s.to - s.from > 6000 ? &GIRDER_HEAVY : &GIRDER });
				finishTips(beams.back(), line_at);
				girders.push_back({ x, s.from, s.to });
			}
		}
	}
	for (const Plate& plate : plates(level))
	{
		const Polygon inside = offsetPolygon(withoutStraightCorners(plate.outline), { BEAM_TIP });
		for (const BeamLine& line : plate.secondaries)
		{
			const double y = line.y;
			auto line_at = [&](double at) { return clipLine(inside, true, at); };
			for (const auto& segment : line_at(y))
			{
				const double from = std::max(segment.first, line.x0), to = std::min(segment.second, line.x1);
				if (to - from < 500) { continue; }
				std::vector<Support> supports;
				for (const Support& s : supportsOn(true, y)) { if (s.at1 > from - 1 && s.at0 < to + 1) { supports.push_back(s); } }
				for (const Line& g : girders)
				{
					if (y > g.y0 && y < g.y1) { supports.push_back({ g.x, g.x, End::GIRDER }); }
				}
				const bool has_column = std::any_of(supports.begin(), supports.end(), [&](const Support& s) { return s.type == End::COLUMN && s.at0 > from && s.at1 < to; });
				const std::vector<Span> spans = cutLine(y, from, to, supports, GIRDER.b / 2 + 25);
				for (size_t i = 0; i < spans.size(); ++i)
				{
					// the beam behind a long cantilever has the same section
					auto cantilever = [&](size_t k) { return k < spans.size() && (spans[k].start == End::TIP || spans[k].end == End::TIP) ? spans[k].to - spans[k].from : 0; };
					const double reach = std::max({ cantilever(i), i > 0 && spans[i].start != End::WALL ? cantilever(i - 1) : 0, spans[i].end != End::WALL ? cantilever(i + 1) : 0 });
					const bool loaded = heavy(y);
					Beam beam = { spans[i], true, y, reach > 3500 ? (loaded ? &CANTILEVER_ROOF : &CANTILEVER) : loaded ? &SECONDARY_ROOF : reach > 2500 || level == L2 ? &SECONDARY_HEAVY : has_column ? &COLUMN_BEAM : &SECONDARY, true };
					finishTips(beam, line_at);
					beams.push_back(beam);
				}
			}
		}
	}
	// the flanges of all beams at a column are as thick as its rings
	auto thicker = [](const PlateGirder* s, double tf) { return s->tf >= tf ? s : s->b > 300 ? (s == &CANTILEVER ? &CANTILEVER_ROOF : &GIRDER_ROOF) : tf > 25 ? &SECONDARY_ROOF : &COLUMN_BEAM; };
	for (bool changed = true; changed;)
	{
		changed = false;
		for (const Column& c : t.columns)
		{
			std::vector<Beam*> here;
			double tf = 0;
			for (Beam& b : beams)
			{
				if (b.line != (b.along_x ? c.y : c.x)) { continue; }
				const double at = b.along_x ? c.x : c.y;
				if ((b.span.start == End::COLUMN && std::abs(b.span.from - at) < 400) || (b.span.end == End::COLUMN && std::abs(b.span.to - at) < 400)) { here.push_back(&b); tf = std::max(tf, b.section->tf); }
			}
			for (Beam* b : here) { if (b->section->tf < tf) { b->section = thicker(b->section, tf); changed = true; } }
		}
	}
	for (const Beam& beam : beams) { if (beam.secondary) { addJoints(beam); } }
	for (const Beam& beam : beams) { placeBeam(level, beam); }
	if (level != PLANT) { return; }
	// the longest cantilevers below the plant: tie bars from the upper flange through the wall of the core
	std::vector<Body> bars = { a.box(-170, LONG_WALL, -200, 170, LONG_WALL + 30, -60) };
	for (double x : { -62.0, 62.0 })
	{
		for (double z : { -165.0, -235.0 }) { bars.push_back(a.cylinder({ x, 25, z }, { x, LONG_WALL, z }, 36)); bars.push_back(hexagon(a, { x, LONG_WALL + 30, z }, { 0, 29, 0 }, 55)); }
	}
	PartDef* tie = a.part(Kind::ANCHORS, "4 tie bars M36 10.9", "from the end plate through the wall of the core, with a plate on the inner side", "10.9", "steel plate", bars);
	tie->diameter = 36;
	tie->length = LONG_WALL + 60;
	tie->pieces = 4;
	tie->clash = Clash::IN_CONCRETE;
	// in the middle a wall stands behind them, there they are anchored in its length
	std::vector<Body> long_bars;
	for (double x : { -62.0, 62.0 }) { for (double z : { -165.0, -235.0 }) { long_bars.push_back(a.cylinder({ x, 25, z }, { x, 1500, z }, 36)); } }
	PartDef* anchor = a.part(Kind::ANCHORS, "4 anchor bars M36 10.9", "from the end plate into the inner wall of the core", "10.9", "steel plate", long_bars);
	anchor->diameter = 36;
	anchor->length = 1500;
	anchor->pieces = 4;
	anchor->clash = Clash::IN_CONCRETE;
	a.place(anchor, frameAt(22575, CORE_1.y0, t.steel(level)), t.storey[level]);
	a.place(anchor, Frame{ { 22575, CORE_1.y1, t.steel(level) }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, t.storey[level]);
	for (double x : { 15000.0, 30000.0 })
	{
		a.place(tie, frameAt(x, CORE_1.y0, t.steel(level)), t.storey[level]);
		a.place(tie, Frame{ { x, CORE_1.y1, t.steel(level) }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, t.storey[level]);
	}
}

void Structure::basement()
{
	const Polygon& face = BASEMENT;
	const Polygon back = offsetPolygon(face, { 400 }), outside = offsetPolygon(face, { -INSULATION });
	const std::vector<Polygon> core = { rect(CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1) };
	std::vector<Vec3> between = SLAB_HOLES;
	between.insert(between.end(), BASEMENT_HOLES.begin(), BASEMENT_HOLES.end());
	for (int level : { B2, B1 })
	{
		const double z = slabTop(level), above = level == B2 ? 350 : 400;		// thickness of the slab above
		// the walls between the slabs: the one of B1 lies between them, the one of L1 covers them
		const double wall_height = level == B2 ? slabTop(B1) - z : slabTop(L1) - above - z, column_height = slabTop(level + 1) - above - z;
		for (size_t i = 0; i < face.size(); ++i)
		{
			const size_t j = (i + 1) % face.size();
			PartDef* wall = a.part(Kind::BASEMENT_WALL, "Basement wall 400", "watertight concrete, 120 mm XPS outside", "C35/45", "concrete", { a.extrude(a.polygon({ face[i], face[j], back[j], back[i] }), Frame{}, wall_height) });
			wall->width = 400;
			wall->length = std::hypot(face[j].x - face[i].x, face[j].y - face[i].y);
			wall->height = wall_height;
			wall->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "130 kg/m3" });
			const Element e = a.place(wall, frameAt(0, 0, z), t.storey[level]);
			// for the pipes from the street
			const Vec3 d = normalized({ face[j].x - face[i].x, face[j].y - face[i].y, 0 }), in = { -d.y, d.x, 0 };
			const Frame start = { { face[i].x, face[i].y, floorLevel(level) }, d, in, { 0, 0, 1 } };
			t.fireWalls.push_back({ level, e, start.at(0, 200, 0), wall->length, 400, 0 });
			const bool outdoors = !contains(t.glass[L1], (face[i].x + face[j].x) / 2 - in.x * 300, (face[i].y + face[j].y) / 2 - in.y * 300);
			const double height = slabTop(level + 1) - z + (level == B1 && outdoors ? 30 : 0);		// up to the drain in front of the facade
			PartDef* insulation = a.part(Kind::INSULATION, "Perimeter insulation 120", "extruded polystyrene, glued, drainage mat outside", "XPS", "insulation", { a.extrude(a.polygon({ outside[i], outside[j], face[j], face[i] }), Frame{}, height) });
			insulation->width = INSULATION;
			insulation->length = wall->length;
			insulation->height = height;
			t.fireWalls.push_back({ level, a.place(insulation, frameAt(0, 0, z), t.storey[level]), start.at(0, -INSULATION / 2, 0), wall->length, INSULATION, 0 });
		}
		const double w = BASEMENT_COLUMN / 2;
		PartDef* column = a.part(Kind::CONCRETE_COLUMN, fmt("Concrete column %.0fx%.0f", 2 * w, 2 * w), "below the steel column", "C50/60", "concrete fair-faced", { a.box(-w, -w, 0, w, w, column_height) });
		column->length = column_height;
		column->with({ "Reinforcement", "Longitudinal", "24 x 32 mm, B500B" })->with({ "Pset_ColumnCommon", "FireRating", "R 120" });
		for (const Column& c : t.columns)
		{
			if (contains(face, c.x, c.y)) { a.place(column, frameAt(c.x, c.y, z), t.storey[level], "Column " + c.axis); }
		}
		PartDef* floor = a.part(Kind::SLAB, fmt("Flat slab %.0f", above), level == B1 ? "above the basement, shear reinforcement at the columns" : "between the basements, shear reinforcement at the columns", "C35/45", "concrete",
			{ a.extrude(a.polygon(level == B1 ? face : back, core, level == B1 ? SLAB_HOLES : between), frameAt(0, 0, -above), above) });
		floor->width = above;
		floor->with({ "Pset_SlabCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Ratio", "160 kg/m3" });
		a.place(floor, frameAt(0, 0, slabTop(level + 1)), t.storey[level + 1]);
	}
}

// Slabs below the wings and below the sharp edges, which stand in front of the basement. The wings have their own piles
void Structure::groundSlabs()
{
	const double x_n = BASEMENT[0].x - INSULATION - 100, x_m = BASEMENT[9].x - INSULATION - 100, x_s = BASEMENT[7].x - INSULATION - 100;		// the insulation is longer at the corners
	const Polygon &n = NORTH_SHARD.outline, &m = MIDDLE.outline, &s = SOUTH_SHARD.outline;
	auto y = [](const Pt& p, const Pt& q, double x) { return p.y + (q.y - p.y) * (x - p.x) / (q.x - p.x); };
	const double x_w = REAR + INSULATION + 380;
	struct Piece { const char* name; Polygon outline; };
	for (const Piece& p : { Piece{ "below the northern wing", { { x_w, y(WING_N[0], WING_N[1], x_w) }, WING_N[1], WING_N[2], { x_w, y(WING_N[3], WING_N[2], x_w) } } }, Piece{ "below the southern wing", { { x_w, WING_S[0].y }, WING_S[1], WING_S[2], { x_w, y(WING_S[3], WING_S[2], x_w) } } },
		Piece{ "below the edge of the northern shard", { n[0], { x_n, y(n[0], n[1], x_n) }, { x_n, n[0].y } } }, Piece{ "below the edge of the middle shard", { m[0], { x_m, y(m[0], m[1], x_m) }, { x_m, y(m[0], m[2], x_m) } } }, Piece{ "below the edge of the southern shard", { s[0], { x_s, s[0].y }, { x_s, y(s[0], s[2], x_s) } } } })
	{
		const bool wing = p.outline.size() == 4;
		PartDef* slab = a.part(Kind::SLAB, fmt("Ground slab %.0f", GROUND_SLAB), p.name, "C30/37", "concrete", { a.extrude(a.polygon(p.outline), frameAt(0, 0, -GROUND_SLAB), GROUND_SLAB) });
		slab->width = GROUND_SLAB;
		slab->with({ "Reinforcement", "Ratio", "120 kg/m3" });
		a.place(slab, frameAt(0, 0, slabTop(L1)), t.storey[L1]);
		PartDef* board = a.part(Kind::INSULATION, "Insulation 140 below the slab", "foam glass, on 50 mm of lean concrete", "Foam glass", "insulation", { a.extrude(a.polygon(p.outline, {}, [&] { std::vector<Vec3> holes; if (wing) { for (const Pt& q : t.wingPiles) { if (contains(p.outline, q.x, q.y)) { holes.push_back({ q.x, q.y, 1.5 * WING_PILE + 4 }); } } } return holes; }()), Frame{}, 140) });
		board->width = 140;
		a.place(board, frameAt(0, 0, slabTop(L1) - GROUND_SLAB - 140), t.storey[L1]);
	}
}

// Raft with a deeper part below the lift pits, on bored piles
void Structure::foundation()
{
	const Polygon outline = offsetPolygon(BASEMENT, { -600 });
	const Rect deep = { 12000, 12000, 33000, 24000 };
	PartDef* raft = a.part(Kind::RAFT, fmt("Raft %.0f", RAFT), fmt("piled raft, %.0f mm below the lift pits", RAFT_DEEP), "C35/45", "concrete",
		{ a.extrude(a.polygon(outline, { rect(16700, 13700, 19000, 22300), rect(22700, 13700, 25000, 22300) }), frameAt(0, 0, -RAFT), RAFT), a.box(deep.x0, deep.y0, -RAFT_DEEP, deep.x1, deep.y1, -RAFT) });
	raft->width = RAFT;
	raft->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "150 kg/m3" })->with({ "Reinforcement", "Exposure", "XC2, watertight" });
	a.place(raft, frameAt(0, 0, RAFT_TOP), t.storey[B2]);

	// 3.6 m between the piles: three diameters
	KindInfo info;
	info.ifcClass = "IfcPile";
	info.predefinedType = "BORED";
	info.markPrefix = "PI";
	info.propertySet = "Pset_PileCommon";
	info.flags = KindInfo::LOAD_BEARING;
	info.quantities = "Qto_PileBaseQuantities";
	info.costGroup = 323;
	const Kind pile = a.addKind(info);
	auto place = [&](const Pt& p, double top, double diameter, double length, const char* longitudinal, int level)
	{
		PartDef* part = a.part(pile, fmt("Bored pile %.0f", diameter), "cased, reinforced over the whole length", "C35/45", "concrete", { a.cylinder({ 0, 0, -length }, { 0, 0, 0 }, diameter) });
		part->length = length;
		part->with({ "Pset_PileCommon", "LoadBearing", true })->with({ "Reinforcement", "Longitudinal", longitudinal });
		a.place(part, frameAt(p.x, p.y, top), t.storey[level]);
	};
	for (int i = 0; i < 6; ++i) { for (int k = 0; k < 4; ++k) { t.piles.push_back({ 13500 + 3600.0 * i, 12600 + 3600.0 * k }); } }		// below the core
	for (const Column& c : t.columns)
	{
		if (!contains(BASEMENT, c.x, c.y)) { t.wingPiles.push_back({ c.x, c.y }); continue; }
		// two piles on both sides of the column, away from those of the core and from the edge
		const bool across = c.axis == "M7" || c.axis == "M8" || c.axis == "S6" || c.axis == "N6";
		if (c.axis == "N2" || c.axis == "S3") { t.piles.push_back({ c.x + 600, c.y }); continue; }		// close to the wall
		for (double side : { -1800.0, 1800.0 }) { t.piles.push_back({ c.x + (across ? 0 : side), c.y + (across ? side : 0) }); }
	}
	for (const Pt& p : t.piles)
	{
		const bool below = deep.contains(p.x, p.y);
		place(p, RAFT_TOP - (below ? RAFT_DEEP : RAFT), PILE, PILE_LENGTH - (below ? RAFT_DEEP - RAFT : 0), "16 x 25 mm, B500B", B2);
	}
	// one pile with a cap below each column of the wings
	PartDef* cap = a.part(Kind::PAD_FOOTING, fmt("Pile cap %.0f", 1.5 * WING_PILE), "on one pile, below the ground slab", "C35/45", "concrete", { a.cylinder({ 0, 0, -800 }, { 0, 0, 0 }, 1.5 * WING_PILE) });
	cap->width = 1.5 * WING_PILE;
	cap->height = 800;
	for (const Pt& p : t.wingPiles)
	{
		const double top = slabTop(L1) - GROUND_SLAB;
		a.place(cap, frameAt(p.x, p.y, top), t.storey[L1]);
		place(p, top - 800, WING_PILE, WING_PILE_LENGTH, "12 x 25 mm, B500B", L1);
	}
}

void Structure::build()
{
	foundation();
	basement();
	groundSlabs();
	std::vector<Rect> roof = ROOF_DUCTS;
	roof.push_back(ROOF_HATCH);
	for (int level = L2; level <= MIDDLE.top; ++level)
	{
		frame(level);
		edgeBeams(level);
		std::vector<Vec3> holes = SLAB_HOLES;
		slab(level, { { CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 } }, level == L2 ? std::vector<Rect>{ MAIN_STAIR } : level == ROOF ? roof : std::vector<Rect>{}, holes);
	}
	columns();
}

void buildStructure(GlassShards& t)
{
	Structure(t).build();
}
