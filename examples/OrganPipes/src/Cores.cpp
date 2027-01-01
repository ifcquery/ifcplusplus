#include "OrganPipes.h"

// The concrete cores. The main core has two safety stairs and four lifts: two go from the southern lobby up to the highest storey, one of them is the fire fighting
// lift. The other two serve the storeys up to L20 from the northern lobby. Each arm of the building has a smaller core with a safety stair, a lift and a shaft.

namespace
{
	const std::string STAIR_DOOR = "EI2 30-C5-S200", SHAFT_DOOR = "EI2 90-C5";

	struct Cores
	{
		OrganPipes& t;
		Author& a;

		double wallTop(int level, int top) const { return slabTop(level + 1) - (level == top ? plateBelow(level + 1) : 0); }
		Element wall(int level, const Rect& r, int top)
		{
			const double z = level == B1 ? RAFT_TOP : slabTop(level), height = wallTop(level, top) - z, thickness = std::min(r.x1 - r.x0, r.y1 - r.y0);
			PartDef* part = a.part(Kind::CORE_WALL, fmt("Core wall %.0f", thickness), "shear wall", "C50/60", "concrete core", { a.box(0, 0, 0, r.x1 - r.x0, r.y1 - r.y0, height) });
			part->width = thickness;
			part->length = std::max(r.x1 - r.x0, r.y1 - r.y0);
			part->height = height;
			part->with({ "Pset_WallCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", "120 kg/m3" });
			return a.place(part, frameAt(r.x0, r.y0, z), t.storey[level]);
		}
		// door in the middle of the wall r, 'at': its place along the wall
		void door(int level, const Element& wall, const Rect& r, double at, DoorType type, double width, const std::string& rating)
		{
			const bool along_y = r.y1 - r.y0 > r.x1 - r.x0;
			const double x = along_y ? (r.x0 + r.x1) / 2 : at, y = along_y ? at : (r.y0 + r.y1) / 2, z = floorLevel(level);
			placeDoor(a, wall, along_y ? r.x1 - r.x0 : r.y1 - r.y0, along_y ? Frame{ { x, y, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } } : frameAt(x, y, z), type, width, type == DoorType::GLASS_DOUBLE ? 2400 : 2130, t.storey[level], rating);
			t.doors.push_back({ level, x, y, width });
		}
		void floor(int level, const Rect& r, const std::string& name)
		{
			if (level == B1) { return; }		// the raft
			PartDef* part = a.part(Kind::SLAB, "Core slab 250", name, "C35/45", "concrete", { a.box(0, 0, -250, r.x1 - r.x0, r.y1 - r.y0, 0) });
			part->width = 250;
			part->with({ "Pset_SlabCommon", "FireRating", "REI 120" });
			a.place(part, frameAt(r.x0, r.y0, slabTop(level)), t.storey[level]);
		}
		void stair(int level, const Frame& corner, double length, const std::string& name)
		{
			placeStair(a, t.storey[level], corner, 2750, length, level == L1 || level == B1 ? 4 : 2, level == B1 ? 7 : level == L1 ? 9 : 12, name, storeyHeight(level));
		}
		void mainCore(int level);
		void sideCore(int level, bool south);
		void lifts();
	};
}

void Cores::mainCore(int level)
{
	const int top = CORES[0].top;
	const double z = floorLevel(level);
	auto put = [&](const Rect& r) { return wall(level, r, top); };
	const Rect south = { 27475, 20000, 38525, 20400 }, lifts = { 30475, 17100, 35525, 17350 }, north = { 30475, 11850, 35525, 12250 };
	put({ 27075, 13600, 27475, 20400 });
	put({ 38525, 13600, 38925, 20400 });
	put({ 27475, 13600, 30075, 14000 });
	put({ 35925, 13600, 38525, 14000 });
	const Element s = put(south), n = put(north), l = put(lifts);
	// beside the stairs: 250 mm thick between stair and lobby, 400 mm at the northern lifts
	put({ 30225, 14000, 30475, 20000 });
	put({ 35525, 14000, 35775, 20000 });
	put({ 30075, 11850, 30475, 14000 });
	put({ 35525, 11850, 35925, 14000 });
	put({ 30475, 14550, 35525, 14800 });
	put({ 32875, 14800, 33125, 17100 });
	put({ 32875, 12250, 33125, 14550 });
	door(level, s, south, 28050, DoorType::STEEL, 1010, STAIR_DOOR);
	door(level, s, south, 36950, DoorType::STEEL, 1010, STAIR_DOOR);
	door(level, s, south, 32450, DoorType::GLASS_DOUBLE, 1800, STAIR_DOOR);
	for (double x : { 31675.0, 34325.0 }) { if (level < top || x < 32000) { placeLiftDoor(a, l, 250, { { x, 17225, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); } }
	if (level <= LOW_LIFTS) { for (double x : { 31675.0, 34325.0 }) { placeLiftDoor(a, n, 400, { { x, 12050, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); } }
	if (level > LOW_LIFTS + 1)
	{
		// above the lower lifts there are two rooms for the distribution
		door(level, n, north, 31675, DoorType::STEEL, 1010, SHAFT_DOOR);
		door(level, n, north, 34325, DoorType::STEEL, 1010, SHAFT_DOOR);
		floor(level, { 30475, 12250, 32875, 14550 }, "electrical room");
		floor(level, { 33125, 12250, 35525, 14550 }, "data room");
	}
	floor(level, { 30475, 17350, 35525, 20000 }, "lift lobby");
	if (level == top) { return; }
	stair(level, { { 30225, 20000, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, 6000, "Stair 1");
	stair(level, { { 38525, 20000, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, 6000, "Stair 2");
}

void Cores::sideCore(int level, bool south)
{
	const int top = CORES[south ? 2 : 1].top;
	const double z = floorLevel(level);
	auto at = [&](double x0, double y0, double x1, double y1) { const double u = mirroredY(south, y0), v = mirroredY(south, y1); return Rect{ x0, std::min(u, v), x1, std::max(u, v) }; };
	auto put = [&](const Rect& r) { return wall(level, r, top); };
	const Rect west = at(18365, -900, 18765, 5300), front = at(18765, 4900, 26235, 5300), middle = at(18765, 2250, 26235, 2500), lift = at(21065, 2500, 21315, 4900);
	const Element w = put(west), f = put(front), m = put(middle), l = put(lift);
	put(at(26235, -900, 26635, 5300));
	put(at(18765, -900, 26235, -500));
	put(at(23535, 2500, 23785, 4900));
	put(at(20265, -500, 20515, 2250));
	door(level, w, west, mirroredY(south, 900), DoorType::STEEL, 1010, SHAFT_DOOR);
	door(level, f, front, 22425, DoorType::GLASS_DOUBLE, 1600, STAIR_DOOR);
	door(level, f, front, 24350, DoorType::STEEL, 1010, STAIR_DOOR);
	door(level, m, middle, 25600, DoorType::STEEL, 1010, STAIR_DOOR);
	placeLiftDoor(a, l, 250, { { 21190, mirroredY(south, 3700), z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]);
	floor(level, at(21315, 2500, 23535, 4900), "lift lobby");
	floor(level, at(23785, 2500, 26235, 4900), "vestibule");
	floor(level, at(18765, -500, 20265, 2250), "shaft with floors, openings closed after the installation");
	if (level == top) { return; }
	stair(level, { { 26235, south ? 31750.0 : -500.0, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 5720, south ? "Stair 4" : "Stair 3");
}

void Cores::lifts()
{
	const double pit = RAFT_TOP - 1400;
	auto lift = [&](const Frame& frame, int to, double shaft_top, int car, const std::string& name, bool fire_lift, const char* speed)
	{
		placeLift(t, frame, 2400, 2300, { name, fire_lift, shaft_top - 350 - pit, floorLevel(car) - pit, floorLevel(B1) + floorLevel(to) - floorLevel(car) - pit, t.storey[car], speed });
	};
	const double main_top = wallTop(L24, L24), low_top = slabTop(L22) - 250;
	const Frame up = { {}, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
	auto turned = [&](double x, double y) { Frame f = up; f.o = { x, y, pit }; return f; };
	lift(turned(32875, 17100), L24, main_top, L23, "Lift 1", true, "4.0 m/s");
	lift(turned(35525, 17100), L23, main_top, L1, "Lift 2", false, "4.0 m/s");
	lift(frameAt(30475, 12250, pit), LOW_LIFTS, low_top, L6 + 6, "Lift 3", false, "3.0 m/s");
	lift(frameAt(33125, 12250, pit), LOW_LIFTS, low_top, L3, "Lift 4", false, "3.0 m/s");
	for (bool south : { false, true })
	{
		const CoreBlock& c = CORES[south ? 2 : 1];
		lift({ { 21065, south ? 29100.0 : 2500.0, pit }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, c.top, wallTop(c.top, c.top), south ? L1 : L5, south ? "Lift 6" : "Lift 5", false, "2.5 m/s");
	}
}

void buildCores(OrganPipes& t)
{
	Cores cores{ t, t.a };
	for (int level = B1; level <= L24; ++level)
	{
		cores.mainCore(level);
		for (bool south : { false, true }) { if (level <= CORES[south ? 2 : 1].top) { cores.sideCore(level, south); } }
	}
	cores.lifts();
}
