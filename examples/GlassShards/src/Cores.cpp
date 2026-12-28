#include "GlassShards.h"

// The concrete core in the middle shard: two safety stairs, six lifts, shafts and rooms for the distribution. The lift lobby is the vestibule of the
// fire fighting lift: its only doors are the ones of the lifts and the fire doors to both cracks. So there is a way from shard to shard through the core.

namespace
{
	struct Cores
	{
		GlassShards& t;
		Author& a;

		double wallTop(int level) const { return level == CORE_1.top ? floorLevel(level) + CORE_TOP : slabTop(level + 1); }
		Element wall(int level, const Rect& r)
		{
			const double z = slabTop(level), height = wallTop(level) - z, thickness = std::min(r.x1 - r.x0, r.y1 - r.y0);
			PartDef* part = a.part(Kind::CORE_WALL, fmt("Core wall %.0f", thickness), "shear wall", level < L13 ? "C60/75" : "C50/60", "concrete core", { a.box(0, 0, 0, r.x1 - r.x0, r.y1 - r.y0, height) });
			part->width = thickness;
			part->length = std::max(r.x1 - r.x0, r.y1 - r.y0);
			part->height = height;
			part->with({ "Pset_WallCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", level < L13 ? "150 kg/m3" : "110 kg/m3" });
			return a.place(part, frameAt(r.x0, r.y0, z), t.storey[level]);
		}
		// door in a wall that runs along y (along_y) or along x
		void door(int level, const Element& wall, double thickness, bool along_y, double x, double y, DoorType type, double width, const std::string& rating)
		{
			const double z = floorLevel(level);
			placeDoor(a, wall, thickness, along_y ? Frame{ { x, y, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } } : frameAt(x, y, z), type, width, type == DoorType::GLASS_DOUBLE ? 2400 : 2130, t.storey[level], rating);
			t.doors.push_back({ level, x, y, width });
		}
		void floor(int level, const Rect& r, const std::string& name)
		{
			if (level == B2) { return; }		// the raft
			const double thickness = 250;
			PartDef* part = a.part(Kind::SLAB, "Core slab 250", name, "C35/45", "concrete", { a.box(0, 0, -thickness, r.x1 - r.x0, r.y1 - r.y0, 0) });
			part->width = thickness;
			part->with({ "Pset_SlabCommon", "FireRating", "REI 120" });
			a.place(part, frameAt(r.x0, r.y0, slabTop(level)), t.storey[level]);
		}
		void stair(int level, const Frame& corner, const std::string& name)
		{
			placeStair(a, t.storey[level], corner, 2750, 6000, level == L1 ? 4 : 2, level == B1 ? 13 : level == L1 ? 9 : 12, name, storeyHeight(level));
		}
		void core(int level);
		void lifts();
	};
}

void Cores::core(int level)
{
	const Core& c = CORE_1;
	const bool plant = level == PLANT;
	const double z = floorLevel(level), y0 = c.y0 + LONG_WALL, y1 = c.y1 - LONG_WALL;
	const std::string stair_rating = "EI2 30-C5-S200";

	const Element west = wall(level, { c.x0, c.y0, c.x0 + 400, c.y1 });
	const Element east = wall(level, { c.x1 - 400, c.y0, c.x1, c.y1 });
	const Element south = wall(level, { c.x0 + 400, c.y0, c.x1 - 400, y0 });
	const Element north = wall(level, { c.x0 + 400, y1, c.x1 - 400, c.y1 });
	wall(level, { 16450, y0, 16700, y1 });
	const Element lifts_west = wall(level, { 19000, y0, 19250, y1 }), lifts_east = wall(level, { 22450, y0, 22700, y1 });
	wall(level, { 25000, y0, 25250, y1 });
	wall(level, { 28000, y0, 28250, y1 });
	for (double y : { 16400.0, 19350.0 })
	{
		wall(level, { 16700, y, 19000, y + 250 });
		wall(level, { 22700, y, 25000, y + 250 });
	}
	wall(level, { 13700, 16050, 16450, 16300 });
	wall(level, { 25250, 16050, 28000, 16300 });
	wall(level, { 28250, 16600, 31300, 16850 });
	wall(level, { 28250, 19150, 31300, 19400 });

	// doors: stair 1 in the west, stair 2 in the north, the lift lobby in the north and in the south, the electrical and the data room in the south, the pipe shaft in the east
	door(level, west, 400, true, c.x0 + 200, STAIR_1_DOOR, DoorType::STEEL, 1010, stair_rating);
	door(level, south, LONG_WALL, false, ELECTRICAL_DOOR, c.y0 + LONG_WALL / 2, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, north, LONG_WALL, false, STAIR_2_DOOR, c.y1 - LONG_WALL / 2, DoorType::STEEL, 1010, stair_rating);
	door(level, north, LONG_WALL, false, 20850, c.y1 - LONG_WALL / 2, DoorType::GLASS_DOUBLE, 2400, stair_rating);
	door(level, south, LONG_WALL, false, 20850, c.y0 + LONG_WALL / 2, DoorType::GLASS_DOUBLE, 2400, stair_rating);
	door(level, south, LONG_WALL, false, 26600, c.y0 + LONG_WALL / 2, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, east, 400, true, c.x1 - 200, 18000, DoorType::STEEL, 1010, "EI2 90-C5");
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		{ placeLiftDoor(a, lifts_west, 250, { { 19125, y + 1350, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); }		// three lifts go up to the sky lounge, one of them is the fire fighting lift
		if (!plant) { placeLiftDoor(a, lifts_east, 250, { { 22575, y + 1350, z }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); }
	}
	// ducts from the air shafts, pipes from the pipe shaft, cable trays from the electrical room and the data room
	for (const auto& [host, y] : { std::make_pair(south, c.y0), std::make_pair(north, y1) })
	{
		if (plant)
		{
			a.opening(host, frameAt(DUCT_X_1 - 630, y, z + PLANT_DUCT - 420), DUCT_X_2 - DUCT_X_1 + 1260, LONG_WALL, 840);
		}
		else if (level >= L1)
		{
			for (double x : { DUCT_X_1, DUCT_X_2 }) { a.opening(host, frameAt(x - 280, y, z + mainHeight(level) - 200), 560, LONG_WALL, 400); }
		}
	}
	if (plant) { a.opening(lifts_west, frameAt(19000, PRESSURE_DUCTS[2].y - 320, z + LIFT_PRESSURE - 320), 250, 640, 640); }		// air for the fire fighting lift
	// in B2 and in the plant, all pipes leave the shaft in two layers
	a.opening(east, frameAt(c.x1 - 400, PIPE_OUTLET_Y - 650, plant ? z + 2500 : z + mainHeight(level) - (level == B2 ? 150 : 120)), 400, 1300, plant || level == B2 ? 500 : 240);
	// second riser of the sprinklers and first riser of the hose reels
	if (level == B2)
	{
		a.opening(south, frameAt(FIRE_RISER_2.x - 90, c.y0, z + 2660), 180, LONG_WALL, 180);
		a.opening(north, frameAt(WET_RISER_1.x - 70, y1, z + 2680), 140, LONG_WALL, 140);
	}
	a.opening(north, frameAt(LOBBY_SPRINKLERS - 45, y1, z + lobbyPipe(level) - 45), 90, LONG_WALL, 90);
	if (level >= L1)
	{
		a.opening(south, frameAt(FIRE_RISER_2.x - 75, c.y0, z + mainHeight(level) + 155), 150, LONG_WALL, 150);
		a.opening(north, frameAt(WET_RISER_1.x - 45, y1, z + 1105), 90, LONG_WALL, 90);
		a.opening(south, frameAt(26400, c.y0, z + mainHeight(level) + 150), 400, LONG_WALL, 150);
		a.opening(west, frameAt(c.x0, 14400, z + trayHeight(level) - 50), 400, 900, 100);
	}
	floor(level, { 19250, y0, 22450, y1 }, "lift lobby");
	floor(level, { 13700, y0, 16450, 16050 }, "electrical room");
	floor(level, { 25250, y0, 28000, 16050 }, "data room");
	if (plant)
	{
		PartDef* cover = a.part(Kind::ROOF_SLAB, "Roof slab 250 of the core", "with the overpressure vents of the stairs", "C35/45", "concrete", { a.box(0, 0, 0, c.x1 - c.x0, c.y1 - c.y0, CORE_ROOF) });
		cover->width = 250;
		const Element roof = a.place(cover, frameAt(c.x0, c.y0, wallTop(level)), t.storey[level]);
		for (const Pt& p : PRESSURE_DUCTS) { a.opening(roof, frameAt(p.x - PRESSURE_DUCT / 2 - 20, p.y - PRESSURE_DUCT / 2 - 20, wallTop(level)), PRESSURE_DUCT + 40, PRESSURE_DUCT + 40, CORE_ROOF); }
		return;
	}
	stair(level, { { 13700, 16300, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, "Stair 1");
	stair(level, { { 28000, y1, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, "Stair 2");
}

void Cores::lifts()
{
	const double pit = RAFT_TOP - 1400;
	auto lift = [&](const Frame& frame, double width, double depth, int to, int car, const std::string& name, bool fire_lift, const char* speed)
	{
		placeLift(t, frame, width, depth, { name, fire_lift, wallTop(to) + (to == PLANT ? 0 : 2500) - 350 - pit, floorLevel(car) - pit, floorLevel(B2) + floorLevel(to) - floorLevel(car) - pit, t.storey[car], speed });
	};
	const int cars[] = { L1, L12, PLANT, L17, L6, L1 };
	int i = 0;
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		lift({ { 19000, y, pit }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, PLANT, cars[i], fmt("Lift %d", i + 1), i == 2, "4.0 m/s");
		++i;
	}
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		lift({ { 22700, y + 2700, pit }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, L23, cars[i], fmt("Lift %d", i + 1), false, "4.0 m/s");
		++i;
	}
}

void buildCores(GlassShards& t)
{
	Cores cores{ t, t.a };
	for (int level = B2; level <= PLANT; ++level) { cores.core(level); }
	cores.lifts();
}
