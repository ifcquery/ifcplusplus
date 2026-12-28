#include "GlassTower.h"
#include "Steel.h"

#include <algorithm>

// Composite steel frame of both prisms and of the bridges between them, basement, raft and piles

namespace
{
	class Structure : public SteelFrame
	{
	public:
		explicit Structure(GlassTower& tower) : SteelFrame(tower, false, 120), t(tower) { rings_like_flanges = true; }
		void build();

	private:
		void frame(int level);
		std::vector<Opening> webOpenings(int level, const Beam& beam) const override;
		void basement();
		void foundation();

		GlassTower& t;
	};
}

std::vector<SteelFrame::Opening> Structure::webOpenings(int, const Beam& beam) const
{
	std::vector<Opening> openings;
	if (beam.along_x ? beam.line < 23000 : beam.line < 37000 && beam.span.to > LOW_DUCT_LINES[0] + 500)
	{
		for (double at : beam.along_x ? DUCT_LINES : LOW_DUCT_LINES) { openings.push_back({ at == LOW_DUCT_LINES[2] && beam.line > 26000 ? EAST_ROW : at, -beam.section->h / 2, WEB_OPENING }); }
	}
	else if (beam.along_x && beam.line > 30000 && beam.line < 43000) { openings.push_back({ EAST_DUCT, -beam.section->h / 2, WEB_OPENING }); }
	return openings;
}

void Structure::frame(int level)
{
	const Polygon inside = offsetPolygon(t.slab[level], { BEAM_TIP });
	std::vector<Core> cores = { CORE_1 };
	if (level <= CORE_2.top) { cores.push_back(CORE_2); }
	// the tips are parallel to the edge of the floor
	auto finishTips = [&](Beam& beam)
	{
		const double half = beam.section->b / 2;
		for (bool last : { false, true })
		{
			Span& s = beam.span;
			if ((last ? s.end : s.start) != End::TIP) { continue; }
			auto edge = [&](double line)
			{
				double best = 1e9;
				for (const auto& i : clipLine(inside, beam.along_x, line)) { const double at = last ? i.second : i.first; if (std::abs(at - (last ? s.to : s.from)) < std::abs(best - (last ? s.to : s.from))) { best = at; } }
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
		for (const Core& c : cores)
		{
			if (along_x ? line > c.y0 && line < c.y1 : line > c.x0 && line < c.x1) { supports.push_back(along_x ? Support{ c.x0, c.x1, End::WALL } : Support{ c.y0, c.y1, End::WALL }); }
		}
		for (const Column& c : t.columns)
		{
			const double at = along_x ? c.x : c.y, r = columnRadius(level, c);
			if ((along_x ? c.y : c.x) == line && columnAt(level, c.x, c.y)) { supports.push_back({ at - r, at + r, End::COLUMN }); }
		}
		return supports;
	};
	std::vector<Beam> beams;
	struct Line { double x, y0, y1; };
	std::vector<Line> girders;
	beginFloor();

	std::vector<double> girder_lines = GIRDER_LINES;
	if (level == PLANT) { girder_lines.insert(girder_lines.end(), CROWN_BRACKETS.begin(), CROWN_BRACKETS.end()); }
	for (double x : girder_lines)
	{
		const bool bracket = std::find(CROWN_BRACKETS.begin(), CROWN_BRACKETS.end(), x) != CROWN_BRACKETS.end();
		const std::vector<Support> supports = supportsOn(false, x);
		for (const auto& segment : clipLine(inside, false, x))
		{
			if (std::none_of(supports.begin(), supports.end(), [&](const Support& s) { return s.at1 > segment.first && s.at0 < segment.second; })) { continue; }		// this axis belongs to the other prism
			for (const Span& s : cutLine(x, segment.first, segment.second, supports, 0))
			{
				if (bracket && s.to < CORE_1.y1) { continue; }
				const bool cantilever = (s.start == End::TIP || s.end == End::TIP) && s.to - s.from > 2500;
				beams.push_back({ s, false, x, level == PLANT || (level == L18 && s.to > GAP_1) ? &GIRDER_CROWN : cantilever || level == L2 ? &GIRDER_HEAVY : &GIRDER });
				finishTips(beams.back());
				const Span& tip = beams.back().span;
				if ((tip.skew0 != 0 || tip.skew1 != 0) && std::none_of(SECONDARY_LINES.begin(), SECONDARY_LINES.end(), [&](double y) { return y > tip.from + 500 && y < tip.to - 500; }))
				{
					beams.pop_back();		// carries nothing: the edge beam spans from one secondary beam to the next one
					continue;
				}
				girders.push_back({ x, s.from, s.to });
			}
		}
	}
	for (double y : SECONDARY_LINES)
	{
		for (const auto& segment : clipLine(inside, true, y))
		{
			std::vector<Support> supports = supportsOn(true, y);
			for (const Line& g : girders)
			{
				if (y > g.y0 && y < g.y1) { supports.push_back({ g.x, g.x, End::GIRDER }); }
			}
			const bool has_column = std::any_of(supports.begin(), supports.end(), [&](const Support& s) { return s.type == End::COLUMN && s.at0 > segment.first && s.at1 < segment.second; });
			const std::vector<Span> spans = cutLine(y, segment.first, segment.second, supports, GIRDER.b / 2 + 25);
			for (size_t i = 0; i < spans.size(); ++i)
			{
				// the beam behind a long cantilever has the same section
				auto cantilever = [&](size_t k) { return k < spans.size() && (spans[k].start == End::TIP || spans[k].end == End::TIP) ? spans[k].to - spans[k].from : 0; };
				const double reach = std::max({ cantilever(i), i > 0 && spans[i].start != End::WALL ? cantilever(i - 1) : 0, spans[i].end != End::WALL ? cantilever(i + 1) : 0 });
				const bool crown = level == PLANT || (level == L18 && y > GAP_0);
				Beam beam = { spans[i], true, y, reach > 4000 ? (crown ? &CANTILEVER_CROWN : &CANTILEVER) : crown ? &SECONDARY_CROWN : reach > 2500 || level == L2 ? &SECONDARY_HEAVY : has_column ? &COLUMN_BEAM : &SECONDARY, true };
				finishTips(beam);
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

void Structure::basement()
{
	const Polygon& face = t.glass[B1];
	const Polygon back = offsetPolygon(face, { 400 }), outside = offsetPolygon(face, { -INSULATION });
	std::vector<Polygon> cores;
	for (const Core& c : { CORE_1, CORE_2 }) { cores.push_back(rect(c.x0, c.y0, c.x1, c.y1)); }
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
			const double height = slabTop(level + 1) - z + (level == B1 ? 30 : 0);		// up to the drain in front of the facade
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
			a.place(column, frameAt(c.x, c.y, z), t.storey[level], "Column " + c.axis);
		}
		PartDef* floor = a.part(Kind::SLAB, fmt("Flat slab %.0f", above), level == B1 ? "above the basement, shear reinforcement at the columns" : "between the basements, shear reinforcement at the columns", "C35/45", "concrete",
			{ a.extrude(a.polygon(level == B1 ? face : back, cores, level == B1 ? SLAB_HOLES : between), frameAt(0, 0, -above), above) });
		floor->width = above;
		floor->with({ "Pset_SlabCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Ratio", "160 kg/m3" });
		a.place(floor, frameAt(0, 0, slabTop(level + 1)), t.storey[level + 1]);
	}
}

// Raft with deeper parts below the lift pits, on bored piles
void Structure::foundation()
{
	const Polygon outline = offsetPolygon(t.glass[B1], { -600 });
	const std::vector<Rect> deep = { { 12000, 12000, 33000, 24000 }, { 24950, 28700, 33250, 34400 } };
	std::vector<Body> bodies = { a.extrude(a.polygon(outline, { rect(16700, 13700, 19000, 22300), rect(22700, 13700, 25000, 22300), rect(26250, 30000, 28975, 32600), rect(29225, 30000, 31950, 32600) }), frameAt(0, 0, -RAFT), RAFT) };
	for (const Rect& r : deep) { bodies.push_back(a.box(r.x0, r.y0, -RAFT_DEEP, r.x1, r.y1, -RAFT)); }
	PartDef* raft = a.part(Kind::RAFT, fmt("Raft %.0f", RAFT), fmt("piled raft, %.0f mm below the lift pits", RAFT_DEEP), "C35/45", "concrete", bodies);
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
	for (int i = 0; i < 6; ++i) { for (int k = 0; k < 4; ++k) { t.piles.push_back({ 13500 + 3600.0 * i, 12600 + 3600.0 * k }); } }		// core 1
	for (double x : { 26100.0, 32100.0 }) { for (double y : { 30000.0, 33600.0 }) { t.piles.push_back({ x, y }); } }							// core 2
	for (const Column& c : t.columns)
	{
		// two piles on both sides of the column, away from those of the core and from the edge
		const bool across = c.axis == "A2" || c.axis == "A3" || c.axis == "F2" || c.axis == "F3" || c.axis == "E5" || c.axis == "E7";
		for (double side : { -1800.0, 1800.0 }) { t.piles.push_back({ c.x + (across ? 0 : side), c.y + (across ? side : 0) }); }
	}
	for (const Pt& p : t.piles)
	{
		const bool below = std::any_of(deep.begin(), deep.end(), [&](const Rect& r) { return r.contains(p.x, p.y); });
		const double top = RAFT_TOP - (below ? RAFT_DEEP : RAFT), length = PILE_LENGTH - (below ? RAFT_DEEP - RAFT : 0);
		PartDef* part = a.part(pile, fmt("Bored pile %.0f", PILE), "cased, reinforced over the whole length", "C35/45", "concrete", { a.cylinder({ 0, 0, -length }, { 0, 0, 0 }, PILE) });
		part->length = length;
		part->with({ "Pset_PileCommon", "LoadBearing", true })->with({ "Reinforcement", "Longitudinal", "16 x 25 mm, B500B" });
		a.place(part, frameAt(p.x, p.y, top), t.storey[B2]);
	}
}

void Structure::build()
{
	foundation();
	basement();
	for (int level = L2; level <= PLANT; ++level)
	{
		frame(level);
		edgeBeams(level);
		std::vector<Rect> cores = { { CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 } };
		if (level <= CORE_2.top) { cores.push_back({ CORE_2.x0, CORE_2.y0, CORE_2.x1, CORE_2.y1 }); }
		slab(level, cores, level == L2 ? std::vector<Rect>{ MAIN_STAIR } : std::vector<Rect>{}, SLAB_HOLES);
	}
	columns();
}

void buildStructure(GlassTower& t)
{
	Structure(t).build();
}
