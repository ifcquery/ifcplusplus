#include "GlassTower.h"

// The two concrete cores. Core 1: two safety stairs, six lifts, shafts and rooms for the distribution. Core 2: the lifts to the winter garden.
// The lift lobby is the vestibule of the fire fighting lift: its only doors are the ones of the lifts and the fire doors to the hall in the north.

namespace
{
	struct Cores
	{
		GlassTower& t;
		Author& a;

		double wallTop(int level, bool second) const { return level == PLANT ? floorLevel(PLANT) + CORE_TOP : second && level == CORE_2.top ? floorLevel(level) + CORE_TOP_2 : slabTop(level + 1); }
		Element wall(int level, const Rect& r)
		{
			const double z = slabTop(level), height = wallTop(level, r.y0 > CORE_1.y1) - z, thickness = std::min(r.x1 - r.x0, r.y1 - r.y0);
			PartDef* part = a.part(Kind::CORE_WALL, fmt("Core wall %.0f", thickness), "shear wall", level < L10 ? "C50/60" : "C35/45", "concrete core", { a.box(0, 0, 0, r.x1 - r.x0, r.y1 - r.y0, height) });
			part->width = thickness;
			part->length = std::max(r.x1 - r.x0, r.y1 - r.y0);
			part->height = height;
			part->with({ "Pset_WallCommon", "FireRating", "REI 120" })->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", level < L10 ? "150 kg/m3" : "110 kg/m3" });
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
		void core1(int level);
		void core2(int level);
		void lifts();
	};
}

void Cores::core1(int level)
{
	const Core& c = CORE_1;
	const bool plant = level == PLANT;
	const double z = floorLevel(level), y0 = c.y0 + 400, y1 = c.y1 - 400;
	const std::string stair_rating = "EI2 30-C5-S200";

	const Element west = wall(level, { c.x0, c.y0, c.x0 + 400, c.y1 });
	const Element east = wall(level, { c.x1 - 400, c.y0, c.x1, c.y1 });
	const Element south = wall(level, { c.x0 + 400, c.y0, c.x1 - 400, c.y0 + 400 });
	const Element north = wall(level, { c.x0 + 400, c.y1 - 400, c.x1 - 400, c.y1 });
	wall(level, { 16450, y0, 16700, y1 });
	const Element lifts_west = wall(level, { 19000, y0, 19250, y1 }), lifts_east = wall(level, { 22450, y0, 22700, y1 });
	wall(level, { 25000, y0, 25250, y1 });
	wall(level, { 28000, y0, 28250, y1 });
	for (double y : { 16400.0, 19350.0 })
	{
		wall(level, { 16700, y, 19000, y + 250 });
		wall(level, { 22700, y, 25000, y + 250 });
	}
	wall(level, { 13700, 19700, 16450, 19950 });
	wall(level, { 25250, 16050, 28000, 16300 });
	wall(level, { 28250, 16600, 31300, 16850 });
	wall(level, { 28250, 19150, 31300, 19400 });

	// doors: stair 1 and the electrical room in the west, stair 2 and the lift lobby in the north, the data room in the south, the pipe shaft in the east
	door(level, west, 400, true, c.x0 + 200, 14430, DoorType::STEEL, 1010, stair_rating);
	door(level, west, 400, true, c.x0 + 200, 21100, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, north, 400, false, 26600, c.y1 - 200, DoorType::STEEL, 1010, stair_rating);
	door(level, north, 400, false, 20850, c.y1 - 200, DoorType::GLASS_DOUBLE, 2400, stair_rating);
	door(level, south, 400, false, 26600, c.y0 + 200, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, east, 400, true, c.x1 - 200, 18000, DoorType::STEEL, 1010, "EI2 90-C5");
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		if (!plant || y > 19000) { placeLiftDoor(a, lifts_west, 250, { { 19125, y + 1350, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); }		// the fire fighting lift goes up to the plant
		if (!plant) { placeLiftDoor(a, lifts_east, 250, { { 22575, y + 1350, z }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 1100, t.storey[level]); }
	}
	// ducts from the air shafts, pipes from the pipe shaft, cable trays from the electrical room and the data room
	for (const auto& [host, y] : { std::make_pair(south, c.y0), std::make_pair(north, c.y1 - 400) })
	{
		const bool crossing = host.id == south.id;		// in the north the ducts turn without crossing each other
		if (plant)
		{
			// in the north the ducts pass above the doors
			a.opening(host, frameAt(DUCT_OUTLET_SUPPLY - 630, y, z + PLANT_SUPPLY[!crossing] - 420), 1260, 400, 840);
			a.opening(host, frameAt(DUCT_OUTLET_EXTRACT - 580, y, z + PLANT_EXTRACT[!crossing] - 420), 1160, 400, 840);
		}
		else if (level >= L1 && (crossing || level < L18))
		{
			for (double x : { DUCT_OUTLET_SUPPLY, DUCT_OUTLET_EXTRACT })
			{
				a.opening(host, frameAt(x - 330, y, z + mainHeight(level) - 200 + (crossing && x == DUCT_OUTLET_SUPPLY ? CROSSING : 0)), 660, 400, 400);
			}
		}
	}
	// in B2 and in the plant, all pipes leave the shaft in two layers
	a.opening(east, frameAt(c.x1 - 400, PIPE_OUTLET_Y - 650, plant ? z + 2500 : z + mainHeight(level) - (level == B2 ? 150 : 120)), 400, 1300, plant || level == B2 ? 500 : 240);
	// second riser of the sprinklers and first riser of the hose reels
	if (level == B2)
	{
		a.opening(south, frameAt(FIRE_RISER_2.x - 90, c.y0, z + 2660), 180, 400, 180);
		a.opening(north, frameAt(WET_RISER_1.x - 70, c.y1 - 400, z + 2680), 140, 400, 140);
	}
	if (!plant) { a.opening(north, frameAt(LOBBY_SPRINKLERS - 45, c.y1 - 400, z + lobbyPipe(level) - 45), 90, 400, 90); }
	if (level > B2 && !plant)
	{
		if (level >= L1) { a.opening(south, frameAt(FIRE_RISER_2.x - 75, c.y0, z + mainHeight(level) + 155), 150, 400, 150); }
		if (level >= L1) { a.opening(north, frameAt(WET_RISER_1.x - 45, c.y1 - 400, z + 1105), 90, 400, 90); }
	}
	if (level >= L1 && !plant)
	{
		a.opening(south, frameAt(26400, c.y0, z + mainHeight(level) + 150), 400, 400, 150);
		a.opening(north, frameAt(14800, c.y1 - 400, z + mainHeight(level) + 150), 400, 400, 150);
	}
	floor(level, { 19250, y0, 22450, y1 }, "lift lobby");
	floor(level, { 13700, 19950, 16450, y1 }, "electrical room");
	floor(level, { 25250, y0, 28000, 16050 }, "data room");
	if (plant)
	{
		PartDef* cover = a.part(Kind::ROOF_SLAB, "Roof slab 250 of the core", "below the glass crown", "C35/45", "concrete", { a.box(0, 0, 0, c.x1 - c.x0, c.y1 - c.y0, CORE_ROOF) });
		cover->width = 250;
		const Element roof = a.place(cover, frameAt(c.x0, c.y0, wallTop(level, false)), t.storey[level]);
		for (const Pt& p : PRESSURE_DUCTS) { a.opening(roof, frameAt(p.x - PRESSURE_DUCT / 2 - 20, p.y - PRESSURE_DUCT / 2 - 20, wallTop(level, false)), PRESSURE_DUCT + 40, PRESSURE_DUCT + 40, CORE_ROOF); }
		return;
	}
	stair(level, { { 13700, 13700, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, "Stair 1");
	stair(level, { { 28000, y1, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, "Stair 2");
}

void Cores::core2(int level)
{
	const Core& c = CORE_2;
	const double z = floorLevel(level), w = 300, x0 = c.x0 + w, x1 = c.x1 - w, y0 = c.y0 + w, y1 = c.y1 - w;
	const Element west = wall(level, { c.x0, c.y0, x0, c.y1 }), east = wall(level, { x1, c.y0, c.x1, c.y1 });
	const Element south = wall(level, { x0, c.y0, x1, y0 });
	const Element north = wall(level, { x0, y1, x1, c.y1 });
	wall(level, { 28975, y0, 29225, 32600 });
	wall(level, { x0, 32600, x1, 32850 });
	wall(level, { 28975, 32850, 29225, y1 });
	if (level <= L2 || level == L18)
	{
		for (double x : { (x0 + 28975) / 2, (29225 + x1) / 2 }) { placeLiftDoor(a, south, w, frameAt(x, c.y0 + w / 2, z), 1100, t.storey[level]); }
	}
	// distribution of the low prism in the west, shaft with the second riser of the sprinklers in the east
	door(level, west, w, true, c.x0 + w / 2, 34430, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, east, w, true, c.x1 - w / 2, 34430, DoorType::STEEL, 1010, "EI2 90-C5");
	floor(level, { x0, 32850, 28975, y1 }, "electrical room");
	if (level == B2) { a.opening(east, frameAt(x1, WET_RISER_2.y - 60, z + 3350), w, 450, 130); }		// pipes from the sprinkler centre
	if (level >= L1) { a.opening(east, frameAt(x1, WET_RISER_2.y - 45, z + 1105), w, 90, 90); }		// hose reel
	if (level >= L1 && level < L18) { a.opening(west, frameAt(c.x0, 35430, z + mainHeight(level) + 30), w, 340, 90); }	// cable tray
	if (level == L17 || level == L18) { a.opening(north, frameAt(GARDEN_DUCT.x - 185, y1, (level == L17 ? steelTop(L18) - 300 : z + GARDEN_OUTLET) - 185), 370, w, 370); }		// supply air of the winter garden
	if (level == L18) { a.opening(east, frameAt(x1, GARDEN_PIPES[1] - 60, z - 140), w, 240, 100); }		// heating of the winter garden, below the pavement
	if (level == B1) { a.opening(east, frameAt(x1, GARDEN_PIPES[1] - 60, z + 3330), w, 240, 100); }
	if (level == c.top)
	{
		PartDef* cover = a.part(Kind::ROOF_SLAB, "Roof slab 200 of the core", "below the glass crown", "C35/45", "concrete", { a.box(0, 0, 0, c.x1 - c.x0, c.y1 - c.y0, CORE_ROOF_2) });
		cover->width = 200;
		a.place(cover, frameAt(c.x0, c.y0, wallTop(level, true)), t.storey[level]);
	}
}

void Cores::lifts()
{
	const double pit = RAFT_TOP - 1400;
	auto lift = [&](const Frame& frame, double width, double depth, int to, int car, const std::string& name, bool fire_lift, const char* speed)
	{
		const bool second = frame.o.y > CORE_1.y1;
		placeLift(t, frame, width, depth, { name, fire_lift, wallTop(second ? L18 : fire_lift ? PLANT : L20, second) + (second || fire_lift ? 0 : 2500) - 350 - pit, floorLevel(car) - pit, floorLevel(B2) + floorLevel(to) - floorLevel(car) - pit, t.storey[car], speed });
	};
	const int cars[] = { L1, L9, PLANT, L14, L5, L1 };
	int i = 0;
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		lift({ { 19000, y, pit }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, i == 2 ? PLANT : L20, cars[i], fmt("Lift %d", i + 1), i == 2, "4.0 m/s");
		++i;
	}
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		lift({ { 22700, y + 2700, pit }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, L20, cars[i], fmt("Lift %d", i + 1), false, "4.0 m/s");
		++i;
	}
	lift(frameAt(26250, 30000, pit), 2725, 2600, L18, L1, "Lift 7", false, "2.5 m/s");
	lift(frameAt(29225, 30000, pit), 2725, 2600, L18, L18, "Lift 8", false, "2.5 m/s");
}

void buildCores(GlassTower& t)
{
	Cores cores{ t, t.a };
	for (int level = B2; level <= PLANT; ++level)
	{
		cores.core1(level);
		if (level <= CORE_2.top) { cores.core2(level); }
	}
	cores.lifts();
}
