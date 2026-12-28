#include "Tower.h"

// The two concrete cores: walls with their doors and duct openings, floors of the lift lobby and the riser rooms, stairs and lifts

namespace
{
	const double PENTHOUSE = 3600;		// height of core 1 above the roof

	struct Cores
	{
		Tower& t;
		Author& a;

		double wallTop(int level, bool second = false) const { return level == ROOF ? floorLevel(ROOF) + PENTHOUSE : second && level == CORE_2.top ? floorLevel(level) + GARDEN + GARDEN_CORE : slabTop(level + 1); }
		Element wall(int level, const Rect& r, const std::string& name = "Core wall")
		{
			const double z = slabTop(level), height = wallTop(level, r.y0 > CORE_1.y1) - z, thickness = std::min(r.x1 - r.x0, r.y1 - r.y0);
			PartDef* part = a.part(Kind::CORE_WALL, fmt("%s %.0f", name.c_str(), thickness), "shear wall", level < L6 ? "C50/60" : "C35/45", "concrete core", { a.box(0, 0, 0, r.x1 - r.x0, r.y1 - r.y0, height) });
			part->width = thickness;
			part->length = std::max(r.x1 - r.x0, r.y1 - r.y0);
			part->height = height;
			part->with({ "Pset_WallCommon", "FireRating", "REI 90" })->with({ "Reinforcement", "Grade", "B500B" })->with({ "Reinforcement", "Ratio", level < L6 ? "140 kg/m3" : "110 kg/m3" });
			return a.place(part, frameAt(r.x0, r.y0, z), t.storey[level]);
		}
		// door in a wall that runs along y (along_y) or along x
		void door(int level, const Element& wall, double thickness, bool along_y, double x, double y, DoorType type, double width, const std::string& rating)
		{
			const double z = floorLevel(level) + (level == ROOF ? 180 : level == CORE_2.top && y > CORE_1.y1 + 1000 ? GARDEN : 0);		// on the roof: above the gravel
			placeDoor(a, wall, thickness, along_y ? Frame{ { x, y, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } } : frameAt(x, y, z), type, width, 2130, t.storey[level], rating);
		}
		void core1(int level);
		void core2(int level);
		void lift(const Frame& pit, double width, double depth, int from, int to, int car_level, const std::string& name, bool fire_lift)
		{
			placeLift(t, pit, width, depth, { name, fire_lift, wallTop(to, pit.o.y > CORE_1.y1) - 350 - pit.o.z, floorLevel(car_level) - pit.o.z, floorLevel(from + to - car_level) - pit.o.z, t.storey[car_level] });
		}
		void liftDoor(int level, const Element& wall, double thickness, const Frame& at, double width) { placeLiftDoor(a, wall, thickness, at, width, t.storey[level]); }
		void stair(int level, const Frame& corner, int flights, int risers, const std::string& name, double height) { placeStair(a, t.storey[level], corner, 2750, 6000, flights, risers, name, height); }
		void floor(int level, const Rect& r, const std::string& name, double above = 0);
	};
}

void Cores::floor(int level, const Rect& r, const std::string& name, double above)
{
	if (level == B1)
	{
		return;
	}
	const double thickness = 250;
	PartDef* part = a.part(Kind::SLAB, "Core slab 250", name, "C35/45", "concrete", { a.box(0, 0, -thickness, r.x1 - r.x0, r.y1 - r.y0, 0) });
	part->width = thickness;
	part->with({ "Pset_SlabCommon", "FireRating", "REI 90" });
	a.place(part, frameAt(r.x0, r.y0, slabTop(level) + above), t.storey[level]);
}

void Cores::core1(int level)
{
	const Core& c = CORE_1;
	const bool roof = level == ROOF;
	const double z = floorLevel(level);
	const std::string stair_rating = "EI2 30-C5-S200";

	const Element west = wall(level, { c.x0, c.y0, c.x0 + 400, c.y1 });
	const Element east = wall(level, { c.x1 - 400, c.y0, c.x1, c.y1 });
	const Element south = wall(level, { c.x0 + 400, c.y0, c.x1 - 400, c.y0 + 400 });
	const Element north = wall(level, { c.x0 + 400, c.y1 - 400, c.x1 - 400, c.y1 });
	const double y0 = c.y0 + 400, y1 = c.y1 - 400;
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

	// doors: stair 1 and the electrical room in the west, stair 2 in the north, the data room in the south
	door(level, west, 400, true, c.x0 + 200, 14430, DoorType::STEEL, 1010, stair_rating);
	door(level, west, 400, true, c.x0 + 200, 21100, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, north, 400, false, 26600, c.y1 - 200, DoorType::STEEL, 1010, stair_rating);
	door(level, south, 400, false, 26600, c.y0 + 200, DoorType::STEEL, 1010, "EI2 30-C5");
	door(level, east, 400, true, c.x1 - 200, 18000, DoorType::STEEL, 1010, "EI2 90-C5");
	if (!roof)
	{
		// the lift lobby is open to the south and to the north
		for (const auto& [host, y] : { std::make_pair(south, c.y0), std::make_pair(north, c.y1 - 400) })
		{
			a.opening(host, frameAt(19450, y, z), 2800, 400, 2700);
		}
		for (double y : { 13700.0, 16650.0, 19600.0 })
		{
			liftDoor(level, lifts_west, 250, { { 19125, y + 1350, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 1100);
			liftDoor(level, lifts_east, 250, { { 22575, y + 1350, z }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 1100);
		}
	}
	// ducts from the air shafts, pipes from the pipe shaft
	if (level >= L1 && !roof)
	{
		for (const auto& [host, y] : { std::make_pair(south, c.y0), std::make_pair(north, c.y1 - 400) })
		{
			for (double x : { DUCT_OUTLET_SUPPLY, DUCT_OUTLET_EXTRACT })
			{
				a.opening(host, frameAt(x - 330, y, z + mainHeight(level) - 200 + (x == DUCT_OUTLET_SUPPLY ? CROSSING : 0)), 660, 400, 400);
			}
		}
	}
	a.opening(east, frameAt(c.x1 - 400, PIPE_OUTLET_Y - 650, roof ? z + 2500 : z + mainHeight(level) - 120), 400, 1300, 240);
	if (roof)
	{
		// to the air handling units
		for (const auto& [host, y] : { std::make_pair(south, c.y0), std::make_pair(north, c.y1 - 400) })
		{
			a.opening(host, frameAt(DUCT_OUTLET_SUPPLY - 630, y, z + 480), 1260, 400, 840);
			a.opening(host, frameAt(DUCT_OUTLET_EXTRACT - 580, y, z + 1680), 1160, 400, 840);
		}
	}
	else if (level >= L1)
	{
		// cable trays from the data room and from the electrical room
		a.opening(south, frameAt(26400, c.y0, z + mainHeight(level) + 150), 400, 400, 150);
		a.opening(north, frameAt(14800, c.y1 - 400, z + mainHeight(level) + 150), 400, 400, 150);
	}
	// floors
	const std::string name = roof ? "roof of the lift lobby" : "lift lobby";
	floor(level, { 19250, y0, 22450, y1 }, name);
	floor(level, { 13700, 19950, 16450, y1 }, "electrical room");
	floor(level, { 25250, y0, 28000, 16050 }, "data room");
	if (roof)
	{
		PartDef* cover = a.part(Kind::ROOF_SLAB, "Roof slab 250 of the core", "with insulation 200 mm and roof membrane", "C35/45", "concrete",
			{ a.box(-100, -100, 0, c.x1 - c.x0 + 100, c.y1 - c.y0 + 100, 250), a.box(-100, -100, 250, c.x1 - c.x0 + 100, c.y1 - c.y0 + 100, 450, "membrane") });
		cover->width = 250;
		a.place(cover, frameAt(c.x0, c.y0, wallTop(level)), t.storey[level]);
	}

	// stairs. From the ground floor up to the second floor the flights are shorter, the stair turns more often
	if (level < ROOF)
	{
		const int flights = level == L1 || level == L2 ? 4 : 2, risers = level == B1 ? 13 : level == L1 ? 8 : level == L2 ? 7 : 12;
		stair(level, { { 13700, 13700, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, flights, risers, "Stair 1", storeyHeight(level));
		stair(level, { { 28000, y1, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, flights, risers, "Stair 2", storeyHeight(level));
	}
}

void Cores::core2(int level)
{
	// the topmost storey stands in the roof garden, which is higher than the floors in the tower
	const Core& c = CORE_2;
	const double above = level == c.top ? GARDEN : 0, z = floorLevel(level) + above, w = 300;
	const Element west = wall(level, { c.x0, c.y0, c.x0 + w, c.y1 }), east = wall(level, { c.x1 - w, c.y0, c.x1, c.y1 });
	wall(level, { c.x0 + w, c.y0, c.x1 - w, c.y0 + w });
	wall(level, { c.x0 + w, c.y1 - w, c.x1 - w, c.y1 });
	const double x0 = c.x0 + w, x1 = c.x1 - w, y0 = c.y0 + w, y1 = c.y1 - w;
	wall(level, { x0 + 2750, y0, x0 + 3000, y1 });
	wall(level, { x0 + 3000, y0 + 2550, x1, y0 + 2800 });
	door(level, west, w, true, c.x0 + w / 2, y0 + 730, DoorType::STEEL, 1010, "EI2 30-C5-S200");
	liftDoor(level, east, w, { { c.x1 - w / 2, y0 + 1275, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 1100);
	door(level, east, w, true, c.x1 - w / 2, y0 + 3600, DoorType::TIMBER, 1010, "");
	floor(level, { x0 + 3000, y0 + 2800, x1, y1 }, "accessible toilet", above);
	if (level < c.top)
	{
		const int flights = level == L1 || level == L2 ? 4 : 2, risers = level == B1 ? 13 : level == L1 ? 8 : level == L2 ? 7 : 12;
		stair(level, { { x0, y0, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, flights, risers, "Stair 3", storeyHeight(level) + (level + 1 == c.top ? GARDEN : 0));
	}
}

void buildCores(Tower& t)
{
	Cores cores{ t, t.a };
	for (int level = B1; level <= ROOF; ++level)
	{
		cores.core1(level);
		if (level <= CORE_2.top)
		{
			cores.core2(level);
		}
	}
	// roof of core 2, its cover with moss is in RoofGarden.cpp
	const double cx = CORE_2.x1 - CORE_2.x0, cy = CORE_2.y1 - CORE_2.y0;
	PartDef* cover = t.a.part(Kind::ROOF_SLAB, "Roof slab 200 of the core", "with insulation 100 mm", "C35/45", "concrete", { t.a.box(0, 0, 0, cx, cy, 200), t.a.box(0, 0, 200, cx, cy, 300, "membrane") });
	cover->width = 200;
	t.a.place(cover, frameAt(CORE_2.x0, CORE_2.y0, cores.wallTop(L8, true)), t.storey[L8]);

	const double pit = RAFT_TOP - 1400;
	const int car_levels[] = { L1, L7, L11, L3, L9, L1 };
	int i = 0;
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		cores.lift({ { 19000, y, pit }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, B1, L12, car_levels[i], fmt("Lift %d", i + 1), i == 2);
		++i;
	}
	for (double y : { 13700.0, 16650.0, 19600.0 })
	{
		cores.lift({ { 22700, y + 2700, pit }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, 2700, 2300, B1, L12, car_levels[i], fmt("Lift %d", i + 1), false);
		++i;
	}
	cores.lift({ { 19350, 40650, RAFT_TOP - 900 }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, 2550, 2700, B1, L8, L2, "Lift 7", false);
}
