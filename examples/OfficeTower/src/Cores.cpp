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
			placeDoor(t, wall, thickness, along_y ? Frame{ { x, y, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } } : frameAt(x, y, z), type, width, 2130, t.storey[level], rating);
		}
		void core1(int level);
		void core2(int level);
		void lift(const Frame& pit, double width, double depth, int from, int to, int car_level, const std::string& name, bool fire_lift);
		void liftDoor(int level, const Element& wall, double thickness, const Frame& at, double width);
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

void Cores::liftDoor(int level, const Element& wall, double thickness, const Frame& at, double width)
{
	// centre opening panels on the shaft side, stainless steel frame around the opening. y points into the shaft
	const double h = 2200, w = width / 2, d = thickness / 2, f = 60;
	std::vector<Body> bodies = { a.box(-w - f, -d - 15, 0, -w, d, h + f), a.box(w, -d - 15, 0, w + f, d, h + f), a.box(-w, -d - 15, h, w, d, h + f), a.box(-w - f, d - 80, -20, w + f, d, 0) };
	for (double side : { -1.0, 1.0 })
	{
		const double x0 = side < 0 ? -w : 1.5, x1 = side < 0 ? -1.5 : w;
		bodies.push_back(a.box(x0, d - 45, 5, x1, d - 15, h, "chrome"));
	}
	bodies.push_back(a.box(w + f, -d - 15, 1000, w + f + 90, -d, 1250, "black"));				// call button
	bodies.push_back(a.box(w + f + 25, -d - 18, 1150, w + f + 65, -d - 15, 1190, "led"));
	PartDef* part = a.part(Kind::LIFT_DOOR, fmt("Lift door %.0f x %.0f", width, h), "centre opening, two leaves, EI 60", "1.4301", "stainless", bodies);
	part->width = width;
	part->height = h;
	part->operation = "DOUBLE_DOOR_SLIDING";
	part->with({ "Pset_DoorCommon", "FireRating", "EI 60" });
	const Element opening = a.opening(wall, at.at(-w - f, -d, -20), width + 2 * f, thickness, h + f + 20);
	a.fill(opening, a.place(part, at, t.storey[level]));
}

// One lift: car, counterweight and rails. 'pit': on the pit floor in the corner of the shaft, x along the door side, y away from the door
void Cores::lift(const Frame& pit, double width, double depth, int from, int to, int car_level, const std::string& name, bool fire_lift)
{
	const double car_w = std::min(2000.0, width - 500), car_d = depth - 700, car_h = 2400, x0 = (width - car_w) / 2, y0 = 30, z = 0, t_wall = 30;
	std::vector<Body> car = {
		a.box(x0, y0, z - 60, x0 + car_w, y0 + car_d, z, "graphite"), a.box(x0, y0, z + car_h, x0 + car_w, y0 + car_d, z + car_h + 60, "stainless"),
		a.box(x0, y0 + 80, z, x0 + t_wall, y0 + car_d, z + car_h, "stainless"), a.box(x0 + car_w - t_wall, y0 + 80, z, x0 + car_w, y0 + car_d, z + car_h, "stainless"),
		a.box(x0 + t_wall, y0 + car_d - t_wall, z, x0 + car_w - t_wall, y0 + car_d, z + car_h, "oak"),
		a.box(x0 + 200, y0 + 300, z + car_h - 12, x0 + car_w - 200, y0 + car_d - 300, z + car_h, "light white"),
		a.box(x0 + t_wall, y0 + car_d - t_wall - 6, z + 1000, x0 + car_w - t_wall, y0 + car_d - t_wall, z + 2100, "mirror"),
		a.tube({ { x0 + 200, y0 + car_d - 85, z + 900 }, { x0 + car_w - 200, y0 + car_d - 85, z + 900 } }, 19, "stainless"),
		a.box(x0, y0, z, x0 + car_w / 2 - 552, y0 + 60, z + car_h, "stainless"), a.box(x0 + car_w / 2 + 552, y0, z, x0 + car_w, y0 + 60, z + car_h, "stainless") };
	PartDef* part = a.part(Kind::LIFT, fire_lift ? "Fire fighting and goods lift" : "Passenger lift", fmt("machine room less, car %.0f x %.0f mm, %s", car_w, car_d, fire_lift ? "1600 kg, 2.5 m/s" : "1275 kg, 17 persons, 2.5 m/s"), "1.4301", "stainless", car);
	part->weight = 1700;
	part->with({ "Pset_TransportElementElevator", "FireFightingLift", fire_lift })->with({ "Pset_TransportElementElevator", "ClearWidth", Property::LENGTH, car_w - 60 })->with({ "Pset_TransportElementElevator", "ClearDepth", Property::LENGTH, car_d - 90 })
		->with({ "Pset_TransportElementCommon", "CapacityPeople", Property::INTEGER, fire_lift ? 21.0 : 17.0 });
	const Element element = a.place(part, pit.at(0, 0, floorLevel(car_level) - pit.o.z), t.storey[car_level], name);
	a.assign(t.system(Flow::CONVEYING, ROOF), element);
	const double height = wallTop(to, pit.o.y > CORE_1.y1) - 350 - pit.o.z;
	auto rail = [&](double x, double y, double side)
	{
		const Polygon section = { { 0, -45 }, { 12, -45 }, { 12, -5 }, { 62, -5 }, { 62, 5 }, { 12, 5 }, { 12, 45 }, { 0, 45 } };
		return a.extrude(a.polygon(section), side > 0 ? frameAt(x, y, 0) : frameAt(x, y, 0).turned(180), height);
	};
	PartDef* rails = a.part(Kind::GUIDE_RAIL, "Guide rails T90", "for the car and the counterweight", "S235", "steel",
		{ rail(20, y0 + car_d / 2, 1), rail(width - 20, y0 + car_d / 2, -1), rail(width / 2 - 780, depth - 130, 1), rail(width / 2 + 780, depth - 130, -1) });
	rails->length = height;
	a.place(rails, pit, element);
	PartDef* counterweight = a.part(Kind::GUIDE_RAIL, "Counterweight", "steel plates in a frame", "S235", "graphite", { a.box(-690, -90, 0, 690, 90, 3200), a.box(-700, -95, 1200, 700, -90, 1400, "red") });
	a.place(counterweight, pit.at(width / 2, depth - 130, floorLevel(from + to - car_level) - pit.o.z), element);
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
		placeStair(t, level, { { 13700, 13700, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, 2750, 6000, flights, risers, "Stair 1");
		placeStair(t, level, { { 28000, y1, z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, 2750, 6000, flights, risers, "Stair 2");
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
		placeStair(t, level, { { x0, y0, z }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, 2750, 6000, flights, risers, "Stair 3", level + 1 == c.top ? storeyHeight(level) + GARDEN : 0);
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
