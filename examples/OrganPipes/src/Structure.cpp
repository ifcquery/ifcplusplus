#include "OrganPipes.h"

#include <algorithm>

// Flat slabs on round composite columns, the basement below the inner pipes with its raft and piles, and the outer pipes on piles of their own

namespace
{
	const double CAP = OUTER_PILE + 300, CAP_HEIGHT = 1000;		// of the piles below the outer pipes

	struct Structure
	{
		OrganPipes& t;
		Author& a;

		void plate(int level);
		void columns();
		void basement();
		void foundation();
	};

	Polygon corners(const Rect& r) { return rect(r.x0, r.y0, r.x1, r.y1); }
}

// Slab that carries the floor of this level
void Structure::plate(int level)
{
	const bool ground = level == L1;
	const double thickness = plateBelow(level);
	std::vector<Polygon> voids;
	for (const Region& r : rectRegion(coresAt(level), {})) { voids.push_back(r.outline); }
	if (level == ROOF) { voids.push_back(corners(ROOF_HATCH)); }
	PartDef* part = a.part(level == ROOF ? Kind::ROOF_SLAB : Kind::SLAB, fmt("Flat slab %.0f", thickness), ground ? "above the basement, and as a ground slab below the outer pipes" : "reinforced concrete, shear reinforcement at the columns", ground ? "C35/45" : "C40/50", "concrete fair-faced",
		{ a.extrude(a.polygon(ground ? t.slab[level] : offsetPolygon(t.slab[level], { SLAB_EDGE }), voids), frameAt(0, 0, -thickness), thickness) });
	part->width = thickness;
	part->with({ "Pset_SlabCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", ground ? "150 kg/m3" : "140 kg/m3" });
	a.place(part, frameAt(0, 0, slabTop(level)), t.storey[level]);
}

void Structure::columns()
{
	for (const Column& c : t.columns)
	{
		for (int level = c.from; level < c.to; ++level)
		{
			const Tube size = t.columnSize(c, level);
			const double z = slabTop(level), l = slabTop(level + 1) - plateBelow(level + 1) - z, plate = 30, w = size.diameter / 2 + 40;
			const Element assembly = a.assembly("CA", "Steel assembly", "Composite column", frameAt(c.x, c.y, z), t.storey[level], STEEL_FABRICATION);
			PartDef* tube = a.part(Kind::COLUMN, fmt("CHS %gx%g", size.diameter, size.thickness), "filled with concrete, plates at both ends", "S355J2", "white", { a.extrude(a.ring(size.diameter, size.diameter - 2 * size.thickness), frameAt(0, 0, plate), l - 2 * plate), a.cylinder({ 0, 0, 0 }, { 0, 0, plate }, 2 * w), a.cylinder({ 0, 0, l - plate }, { 0, 0, l }, 2 * w) });
			tube->length = l;
			if (tube->count == 0) { tube->with({ "Pset_ColumnCommon", "FireRating", "R 120" })->with({ "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" }); }
			a.place(tube, frameAt(c.x, c.y, z), assembly, "Column " + c.axis);
			PartDef* infill = a.part(Kind::INFILL, fmt("Concrete infill %g mm", size.diameter - 2 * size.thickness), "self-compacting concrete, reinforcement 3 %", "C50/60", "concrete", { a.cylinder({ 0, 0, 0 }, { 0, 0, l - 2 * plate }, size.diameter - 2 * size.thickness) });
			infill->length = l - 2 * plate;
			a.place(infill, frameAt(c.x, c.y, z + plate), assembly);
		}
	}
}

void Structure::basement()
{
	const Polygon back = offsetPolygon(BASEMENT, { BASEMENT_WALL }), outside = offsetPolygon(BASEMENT, { -INSULATION });
	const double height = slabTop(L1) - GROUND_PLATE - RAFT_TOP;
	for (size_t i = 0; i < BASEMENT.size(); ++i)
	{
		const size_t j = (i + 1) % BASEMENT.size();
		PartDef* wall = a.part(Kind::BASEMENT_WALL, fmt("Basement wall %.0f", BASEMENT_WALL), "watertight concrete, carries the columns above it", "C50/60", "concrete", { a.extrude(a.polygon({ BASEMENT[i], BASEMENT[j], back[j], back[i] }), Frame{}, height) });
		wall->width = BASEMENT_WALL;
		wall->length = std::hypot(BASEMENT[j].x - BASEMENT[i].x, BASEMENT[j].y - BASEMENT[i].y);
		wall->height = height;
		wall->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "130 kg/m3" });
		a.place(wall, frameAt(0, 0, RAFT_TOP), t.storey[B1]);
		PartDef* insulation = a.part(Kind::INSULATION, "Perimeter insulation 120", "extruded polystyrene, glued, drainage mat outside", "XPS", "insulation", { a.extrude(a.polygon({ outside[i], outside[j], BASEMENT[j], BASEMENT[i] }), Frame{}, height) });
		insulation->width = INSULATION;
		insulation->length = wall->length;
		insulation->height = height;
		a.place(insulation, frameAt(0, 0, RAFT_TOP), t.storey[B1]);
	}
	PartDef* column = a.part(Kind::CONCRETE_COLUMN, "Concrete column 700", "below the composite column", "C50/60", "concrete fair-faced", { a.cylinder({ 0, 0, 0 }, { 0, 0, height }, 700) });
	column->length = height;
	column->with({ "Reinforcement", "Longitudinal", "16 x 28 mm, B500B" })->with({ "Pset_ColumnCommon", "FireRating", "R 120" });
	for (const Column& c : t.columns) { if (c.from == L1 && contains(BASEMENT, c.x, c.y) && behind(BASEMENT, c.x, c.y) > BASEMENT_WALL) { a.place(column, frameAt(c.x, c.y, RAFT_TOP), t.storey[B1], "Column " + c.axis); } }

	// below the outer pipes
	Polygon around = offsetPolygon(BASEMENT, { -INSULATION });
	std::reverse(around.begin(), around.end());
	std::vector<Vec3> caps;
	for (const Pt& p : t.outer_piles) { caps.push_back({ p.x, p.y, CAP + 4 }); }
	PartDef* board = a.part(Kind::INSULATION, "Insulation 140 below the slab", "foam glass, on 50 mm of lean concrete", "Foam glass", "insulation", { a.extrude(a.polygon(t.slab[L1], { around }, caps), Frame{}, 140) });
	board->width = 140;
	a.place(board, frameAt(0, 0, slabTop(L1) - GROUND_PLATE - 140), t.storey[L1]);
}

// Raft with deeper parts below the lift pits, on bored piles. The outer pipes stand on one pile below each column
void Structure::foundation()
{
	const std::vector<Rect> pits = { { 30475, 12250, 35525, 17100 }, { 18765, 2500, 21065, 4900 }, { 18765, 29100, 21065, 31500 } };
	std::vector<Polygon> voids;
	std::vector<Body> bodies;
	std::vector<Rect> deep;
	for (const Rect& p : pits)
	{
		voids.push_back(corners(p));
		deep.push_back({ p.x0 - 600, p.y0 - 600, p.x1 + 600, p.y1 + 600 });
		const Rect& d = deep.back();
		bodies.push_back(a.box(d.x0, d.y0, -RAFT_DEEP, d.x1, d.y1, -RAFT));
	}
	bodies.insert(bodies.begin(), a.extrude(a.polygon(offsetPolygon(BASEMENT, { -300 }), voids), frameAt(0, 0, -RAFT), RAFT));
	PartDef* raft = a.part(Kind::RAFT, fmt("Raft %.0f", RAFT), fmt("piled raft, %.0f mm below the lift pits", RAFT_DEEP), "C35/45", "concrete", bodies);
	raft->width = RAFT;
	raft->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "150 kg/m3" })->with({ "Reinforcement", "Exposure", "XC2, watertight" });
	a.place(raft, frameAt(0, 0, RAFT_TOP), t.storey[B1]);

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
		PartDef* part = a.part(pile, fmt("Bored pile %.0f", diameter), level == B1 ? "below the raft, reinforced over the whole length" : "below a column of the outer pipes, cased, reinforced over the whole length", "C35/45", "concrete", { a.cylinder({ 0, 0, -length }, { 0, 0, 0 }, diameter) });
		part->length = length;
		part->with({ "Pset_PileCommon", "LoadBearing", true })->with({ "Reinforcement", "Longitudinal", longitudinal });
		a.place(part, frameAt(p.x, p.y, top), t.storey[level]);
	};
	for (const Pt& p : t.piles)
	{
		const bool below = std::any_of(deep.begin(), deep.end(), [&](const Rect& r) { return p.x > r.x0 - PILE / 2 && p.x < r.x1 + PILE / 2 && p.y > r.y0 - PILE / 2 && p.y < r.y1 + PILE / 2; });
		place(p, RAFT_TOP - (below ? RAFT_DEEP : RAFT), PILE, PILE_LENGTH, "16 x 25 mm, B500B", B1);
	}
	PartDef* cap = a.part(Kind::PAD_FOOTING, fmt("Pile cap %.0f", CAP), "on one pile, below the ground slab", "C35/45", "concrete", { a.cylinder({ 0, 0, -CAP_HEIGHT }, { 0, 0, 0 }, CAP) });
	cap->width = CAP;
	cap->height = CAP_HEIGHT;
	for (const Pt& p : t.outer_piles)
	{
		const double top = slabTop(L1) - GROUND_PLATE;
		a.place(cap, frameAt(p.x, p.y, top), t.storey[L1]);
		place(p, top - CAP_HEIGHT, OUTER_PILE, OUTER_PILE_LENGTH, "16 x 25 mm, B500B", L1);
	}
}

void buildStructure(OrganPipes& t)
{
	// piles: a grid of three diameters below the raft, one pile below each column outside
	const double pitch = 3 * PILE;
	const Rect b = bounds(BASEMENT);
	for (double x = b.x0 + 1000; x < b.x1; x += pitch) { for (double y = b.y0 + 1000; y < b.y1; y += pitch) { if (contains(BASEMENT, x, y) && behind(BASEMENT, x, y) > PILE / 2 - 200) { t.piles.push_back({ x, y }); } } }
	for (const Column& c : t.columns) { if (!contains(BASEMENT, c.x, c.y)) { t.outer_piles.push_back({ c.x, c.y }); } }
	Structure structure{ t, t.a };
	structure.foundation();
	structure.basement();
	for (int level = L1; level <= ROOF; ++level) { structure.plate(level); }
	structure.columns();
}
