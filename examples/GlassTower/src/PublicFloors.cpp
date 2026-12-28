#include "FitOut.h"
#include "Plants.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

// Ground floor, conference floor, winter garden, basements and the floor below the high crown

// ---- ground floor -------------------------------------------------------------------------------------------------
// Stone or screed on the slab. The screed ends at the base plates of the columns
void FitOut::stoneFloor(int level, const std::vector<Rect>& rects, const std::string& material, const std::string& style, const std::vector<Rect>& voids)
{
	const double distance = level < L1 ? 402 : 310;
	std::vector<Rect> holes = voids;
	holes.push_back({ CORE_1.x0 - 3, CORE_1.y0 - 3, (level == B2 ? CORE_1.x1 : TOILETS.x1) + 3, CORE_1.y1 + 3 });
	holes.push_back({ CORE_2.x0 - 3, CORE_2.y0 - 3, CORE_2.x1 + 3, CORE_2.y1 + 3 });
	const std::vector<Region> whole = inside(level, rects, holes, distance);
	std::vector<Column> round;
	for (const Column& c : t.columns)
	{
		const double plate = level < L1 ? BASEMENT_COLUMN / 2 + 5 : t.columnSize(c, L1).diameter / 2 + 145;
		bool within = level >= L1;
		for (const Region& r : whole) { if (contains(r.outline, c.x, c.y)) { within = within && free(r.outline, c.x, c.y, plate + 10); } }
		if (within) { round.push_back(c); }
		else { holes.push_back({ c.x - plate, c.y - plate, c.x + plate, c.y + plate }); }
	}
	for (Region& r : inside(level, rects, holes, distance))
	{
		std::vector<Polygon> surface = r.voids;
		for (const Column& c : round)
		{
			if (!contains(r.outline, c.x, c.y)) { continue; }
			const double radius = t.columnSize(c, L1).diameter / 2;
			surface.push_back(moved(regularPolygon(radius + 14, 32), -c.x, -c.y));
			r.voids.push_back(rect(c.x - radius - 145, c.y - radius - 145, c.x + radius + 145, c.y + radius + 145));
		}
		solidFloor(level, r, material, style, level < L1 ? 10 : 25, surface);
	}
}

void FitOut::groundFloor()
{
	const int level = L1;
	const FacadeEdge &west = high[2], &east = high[5];
	const std::vector<FacadeEdge> both = facadeEdges(t.glass[level]);
	const double exit_0 = joint(west, 8), exit_1 = joint(west, 6), goods = joint(low[0], 5), goods_x = BRIDGE_1 + MULLION / 2, height = ceilingHeight(level), cafe = 25000, end = HALL_LOW - 35;
	coreRooms(level);
	sanitaryRooms(level);
	auto closedRoom = [&](const std::string& name, const std::string& use, const Rect& r, int persons, bool open)
	{
		room(level, name, use, inside(level, { r }, {}, 300).front(), persons, 0, open);
		closed[level].push_back({ r.x0 - 60, r.y0 - 60, r.x1 + 60, r.y1 + 60 });
	};
	closedRoom("Exit of stair 1", "Circulation", { -INF, exit_0 + 62.5, 13300, exit_1 - 62.5 }, 0, false);
	closedRoom("Lounge", "Public area", { -INF, exit_1 + 62.5, HALL_WEST - 35, MIDDLE }, 10, true);
	closedRoom("Post and deliveries", "Service", { goods_x + 62.5, GAP_1, INF, goods - 62.5 }, 1, false);
	openRoom(level, "Entrance hall", "Circulation", 40, { { HALL_WEST + 35, exit_1 + 62.5, 13300, 22700 }, { HALL_WEST + 35, 22700, TOILETS.x1, GAP_0 - 300 }, { TOILETS.x1, EAST_DOOR + 35, INF, GAP_0 - 300 }, { BRIDGE_0 + 300, GAP_0 - 300, BRIDGE_1 - 300, end } }, {}, 0, true);
	openRoom(level, "Foyer", "Public area", 30, { { -INF, -INF, cafe, 13300 } }, {}, 0, true);
	openRoom(level, "Cafe", "Cafe", 70, { { cafe, -INF, INF, 13300 }, { TOILETS.x1, 13300, INF, EAST_DOOR - 35 } }, {}, 0, true);
	openRoom(level, "Gallery", "Exhibition", 60, { { -INF, HALL_LOW + 35, goods_x - 62.5, INF }, { goods_x - 62.5, goods + 62.5, INF, INF } }, {}, 0, true);
	place();

	// ---- walls
	fireWall(level, { HALL_WEST, exit_1 + 62.5 }, { HALL_WEST, GAP_0 }, WallType::FIRE_GLASS, { { 2600, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, &high[1]);
	fireWall(level, { 13300, exit_1 }, { -INF, exit_1 }, WallType::FIRE, { { 1020, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, &west);
	fireWall(level, { 13425, exit_0 }, { -INF, exit_0 }, WallType::FIRE, { { 1145, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, &west);
	fireWall(level, { 13362.5, 13300 }, { 13362.5, exit_0 + 62.5 }, WallType::FIRE);
	fireWall(level, { TOILETS.x1, EAST_DOOR }, { INF, EAST_DOOR }, WallType::FIRE_GLASS, { { 2700, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } }, &east);
	fireWall(level, { BRIDGE_0 + BRIDGE_END, HALL_LOW }, { BRIDGE_1 - BRIDGE_END, HALL_LOW }, WallType::FIRE_GLASS, { { 3003, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 }, { 16503, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } });
	fireWall(level, { goods_x, CORE_2.y0 }, { goods_x, GAP_1 }, WallType::FIRE, { { 630, DoorType::STEEL, "EI2 30-C5" } }, &both[3]);
	fireWall(level, { CORE_2.x1, goods }, { INF, goods }, WallType::FIRE, {}, &low[0]);

	// ---- floors
	stoneFloor(level, { { HALL_WEST, exit_1, 13300, 22700 }, { -INF, 22700, HALL_WEST, MIDDLE - 1000 }, { -INF, exit_1, HALL_WEST, 22700 }, { HALL_WEST, 22700, TOILETS.x1, GAP_0 - 320 }, { TOILETS.x1, EAST_DOOR, INF, GAP_0 - 320 } }, "Granite", "granite mid");
	stoneFloor(level, { { BRIDGE_0 + 310, GAP_0 - 320, BRIDGE_1 - 310, HALL_LOW } }, "Granite", "granite mid");
	stoneFloor(level, { { -INF, -INF, INF, 13297 }, { -INF, 13297, 13297, exit_1 }, { TOILETS.x1, 13297, INF, EAST_DOOR } }, "Terrazzo", "terrazzo");
	stoneFloor(level, { { BRIDGE_0 + 310, HALL_LOW, BRIDGE_1 - 310, GAP_1 + 310 } }, "Oak", "oak");
	stoneFloor(level, { { -INF, GAP_1 + 310, goods_x, INF }, { goods_x, goods, INF, INF } }, "Oak", "oak");
	stoneFloor(level, { { goods_x, GAP_1 + 310, INF, goods } }, "Screed", "screed");

	// ---- ceilings, all at the same height
	const double step = STRIP + FACADE_GAP, joint_y = GAP_0 - FACADE_GAP;
	const Rect& s = MAIN_STAIR;
	for (const Rect& r : { Rect{ -INF, -INF, s.x0 - 18, LOW_ZONE - 18 }, Rect{ s.x1 + 18, -INF, INF, LOW_ZONE - 18 }, Rect{ s.x0 - 18, s.y1 + 18, s.x1 + 18, LOW_ZONE - 18 } }) { rafts(level, area(level, r, step), false); }
	for (double x : { 15000.0, 18000.0, 21000.0 }) { add(level, InCeiling::SPRINKLER, x, STAIR_SPRINKLERS, height); }
	panels(level, area(level, { s.x0 - 16, -INF, s.x1 + 16, s.y0 - 18 }, step), { 0, INF, 0, INF }, height, false);
	for (double x : { 7500.0, 10500.0 }) { add(level, InCeiling::SPRINKLER, x, headLine(level), height); }
	for (double x : { 9000.0, 12000.0 }) { add(level, InCeiling::EXTRACT, x, 12200, height); add(level, InCeiling::LIGHT, x == 9000 ? 8100 : x, 10670, height); }
	const Grid zone = { 750, 1500, LOW_ZONE, 1742.5 };
	panels(level, rect(LOW_ZONE_WEST, LOW_ZONE, 13430, exit_0 - 66), zone, height, true);
	for (double x : { 15000.0, 18000.0, 21000.0, 24000.0, 27000.0, 30000.0, 33000.0, 36000.0 }) { add(level, InCeiling::SPRINKLER, x, headLine(level), height); }
	for (double x : { 16500.0, 19500.0, 22500.0, 25500.0, 28500.0, 31500.0, 34500.0 }) { add(level, InCeiling::LIGHT, x, 10670, height); add(level, InCeiling::EXTRACT, x, 12200, height); }
	panels(level, rect(13433, LOW_ZONE, LOW_ZONE_EAST, 13285), zone, height, true);
	const Grid whole = { 0, INF, 0, INF };
	panels(level, area(level, { -INF, LOW_ZONE - 16, LOW_ZONE_WEST - 3, exit_0 - 66 }, step), whole, height, false);
	add(level, InCeiling::SPRINKLER, 39350, 13000, height);
	add(level, InCeiling::SUPPLY, 39300, 13900, height);
	panels(level, area(level, { LOW_ZONE_EAST + 3, LOW_ZONE - 16, INF, EAST_DOOR - 66 }, step), whole, height, false);
	add(level, InCeiling::LIGHT, 36900, 14050, height);
	add(level, InCeiling::SPRINKLER, 36770, 14500, height);
	panels(level, rect(TOILETS.x1 + 5, 13302, LOW_ZONE_EAST, EAST_DOOR - 66), whole, height, false);
	for (double x : { 7750.0, 10850.0 }) { add(level, InCeiling::SPRINKLER, x, (exit_0 + exit_1) / 2, height); add(level, InCeiling::LIGHT, x + 1500, (exit_0 + exit_1) / 2, height); }
	panels(level, area(level, { -INF, exit_0 + 66, 13290, exit_1 - 66 }, FACADE_GAP), whole, height, false);
	rafts(level, area(level, { -INF, exit_1 + 66, HALL_WEST - 66, INF }, step), false);
	strips(level, true, { 1, 2 }, { -INF, exit_1 + 66, HALL_WEST - 66, INF });
	strips(level, true, { 2, 3, 4, 5 }, { -INF, -INF, INF, exit_0 - 66 });
	strips(level, true, { 5 }, { -INF, exit_0 - 66, INF, EAST_DOOR - 66 });
	strips(level, true, { 5, 0 }, { -INF, EAST_DOOR + 66, INF, 22707 });
	rafts(level, area(level, { TOILETS.x1 + 5, EAST_DOOR + 66, INF, 22690 }, step), false);
	for (double x : { 15000.0, 18000.0, 21000.0, 24000.0, 27000.0, 30000.0 }) { add(level, InCeiling::SPRINKLER, x, 27230, height); add(level, InCeiling::LIGHT, x, 25600, height); }
	for (double x : { 13700.0, 16500.0, 19500.0, 22500.0, 25500.0, 28500.0, 31300.0 }) { add(level, InCeiling::LIGHT, x, 27230, height); }
	for (double x : { 25500.0, 28500.0 }) { add(level, InCeiling::EXTRACT, x, 26200, height); }
	panels(level, rect(BRIDGE_0 + FACADE_GAP, joint_y, BRIDGE_1 - FACADE_GAP, HALL_LOW - 65), { 750, 1500, joint_y, (HALL_LOW - 65 - joint_y) / 2 }, height, true);
	for (double x : { 12000.0, 15000.0, 18000.0, 21000.0, 24000.0, 27000.0, 30000.0, 33000.0, 36000.0 }) { add(level, InCeiling::SPRINKLER, x, 23740, height); add(level, InCeiling::LIGHT, x + 1300, 23740, height); }
	add(level, InCeiling::SPRINKLER, 38500, 23740, height);
	panels(level, area(level, { HALL_WEST + 66, 22710, INF, joint_y }, FACADE_GAP), { 750, 1500, 22710, joint_y - 22710 }, height, true);
	add(level, InCeiling::SPRINKLER, 12300, 18650, height);
	for (double y : { 17300.0, 21600.0 }) { add(level, InCeiling::LIGHT, 12300, y, height); }
	panels(level, rect(HALL_WEST + 66, exit_1 + 66, 13290, 22707), { HALL_WEST + 66, 1974, exit_1 + 66, (22707 - exit_1 - 66) / 3 }, height, true);
	ceilingC(level, 9, 0);
	// lining of the opening above the main stair
	auto lining = [&](const Frame& f, double l, double before, double after)		// shorter beside the heads of the columns
	{
		const double top = slabTop(L2) - 2, head = steelTop(L2) - 620;
		PartDef* board = a.part(Kind::WALL_LINING, "Lining of the stair opening", "plasterboard on the edge of the floor", "Gypsum board", "white", { a.box(0, 2, 0, l, 17, head - height + 20), a.box(before, 2, head - height + 20, l - after, 17, top - height + 20) });
		board->width = 15;
		a.place(board, f, t.storey[level]);
	};
	lining(frameAt(s.x0, s.y0, height - 20), s.x1 - s.x0, 145, 145);
	lining(frameAt(s.x1, s.y1, height - 20).turned(180), s.x1 - s.x0, 0, 0);
	lining(frameAt(s.x1, s.y0 + 19, height - 20).turned(90), s.y1 - s.y0 - 38, 400, 0);

	// ---- hall
	{
		const double going = 280, landing = 1800;
		const int n = 17;
		mainStair(level, frameAt(s.x0 + 10 + 2 * (n - 1) * going + landing, 7350, 0).turned(180), z(L2), n, going, landing, 2400);
	}
	put(f.receptionDesk(), level, at(level, 39650, 18450, -90));
	for (double y : { 17700.0, 19300.0 }) { put(f.taskChair(), level, at(level, 40600, y, 90 + random.between(-15, 15))); }
	put(f.bench(2200), level, at(level, 33500, 24250, 180));
	put(f.bench(2200), level, at(level, 28500, 23100));
	plants(level, { { 36650, 24300 }, { 31500, 23200 }, { 11800, 24300 } });
	// lounge
	lounge(level, at(level, 8700, 18350, 0), 1);
	put(f.armchair("fabric petrol"), level, at(level, 7900, 24000, 150));
	put(f.armchair("fabric petrol"), level, at(level, 10100, 24050, 210));
	put(f.roundTable(450, 520, "oak"), level, at(level, 9000, 23600));
	plants(level, { { 7100, 21300 }, { 10600, 22600 } });
	// foyer
	lounge(level, along(level, high[3], 4300, 1900), 2);
	put(f.bookShelf(3600, 901), level, at(level, 16400, 13300 - 175));
	put(f.bookShelf(3600, 902), level, at(level, 20100, 13300 - 175));
	put(f.bench(2200), level, at(level, 18200, 9300));
	put(f.pouf("fabric mustard"), level, at(level, 16300, 11700));
	put(f.pouf("fabric rust"), level, at(level, 17100, 11900));
	put(f.pouf("fabric petrol"), level, at(level, 19900, 11800));
	plants(level, { { 12400, 3900 }, { 7000, 11700 }, { 23600, 12700 }, { 20800, 3900 } });
	// cafe
	put(f.pantry(4800), level, at(level, 29900, 13300 - 360));
	put(f.counter(4800, 800, 1100, "oak", "granite polished"), level, at(level, 29900, 11100));
	for (double x : { 28400.0, 29300.0 }) { put(f.coffeeMachine(), level, at(level, x, 11150, 180).at(0, 0, 1100)); }
	for (double x : { 28000.0, 29200.0, 30400.0, 31600.0 })
	{
		put(f.stool(740, "leather"), level, at(level, x, 10350));
		a.assign(t.system(Flow::LIGHTING, level), put(f.pendant(2100), level, at(level, x, 11100).at(0, 0, height)));
	}
	for (int i = 0; i < 6; ++i)
	{
		for (int j = 0; j < 4; ++j)
		{
			const double x = 26900 + i * 2250.0, y = 4600 + j * 2150.0 + (i % 2) * 700;
			const Polygon free_area = t.interior(level, 1350);
			if (!contains(free_area, x, y) || y > 9500 || (x < 30200 && y < 5800) || std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - x, c.y - y) < 1500; })) { continue; }
			const Frame table = at(level, x, y, random.below(90));
			put(f.roundTable(800, 740, "oak"), level, table);
			const std::string colour = fabric();
			const int seats = 2 + 2 * random.below(2);
			for (int k = 0; k < seats; ++k) { put(f.visitorChair(colour), level, table.turned(360.0 * k / seats).at(0, -690, 0).turned(random.between(-12, 12))); }
		}
	}
	table(level, along(level, east, 10700, 1500), "oak", 3);
	plants(level, { { 25500, 12600 }, { 33200, 12700 }, { 36700, 14300 }, { 34500, 4100 } });

	// ---- gallery: boards parallel to the river, and a model of the tower
	const FacadeEdge& river = low[2];
	const char* const pictures[] = { "fabric petrol", "fabric rust", "fabric mustard", "graphite", "leaf dark", "limestone" };
	int number = 0;
	for (const Pt& p : { Pt{ 12600, 3600 }, Pt{ 21500, 3900 }, Pt{ 17500, 6700 }, Pt{ 6000, 6300 } })
	{
		std::vector<Body> board = { a.box(-1500, -60, 0, 1500, 60, 2600), a.box(-1510, -70, 0, 1510, 70, 60, "dark frame") };
		for (double side : { -1.0, 1.0 })
		{
			for (int i = 0; i < 2; ++i)
			{
				const double x = i == 0 ? -720 : 720, w = 450 + 60 * ((number + i) % 3), h = 380 + 70 * ((number + 2 * i) % 3), y0 = side < 0 ? -85 : 60;
				board.push_back(a.box(x - w, y0, 1550 - h, x + w, y0 + 25, 1550 + h, "dark frame"));
				board.push_back(a.box(x - w + 60, side < 0 ? -87 : 85, 1550 - h + 60, x + w - 60, side < 0 ? -85 : 87, 1550 + h - 60, pictures[(number + i + (side > 0 ? 3 : 0)) % 6]));
			}
		}
		++number;
		put(a.part(Kind::FURNITURE, "Exhibition board", "3.0 x 2.6 m, movable", "Gypsum board", "white", board), level, along(level, river, p.x, p.y));
	}
	{
		// scale 1:100, both roofs cut as in the real crowns
		auto scaled = [](const Polygon& p) { Polygon q; for (const Pt& v : p) { q.push_back({ std::round((v.x - 24000) / 10) / 10, std::round((v.y - 26000) / 10) / 10 }); } return q; };
		const double base = 900;
		Body first = a.extrude(a.polygon(scaled(HIGH_PRISM)), frameAt(0, 0, base), 1100, "glass dark"), second = a.extrude(a.polygon(scaled(LOW_PRISM)), frameAt(0, 0, base), 1100, "glass dark");
		first.cuts.push_back({ { 0, 0, base + highRoof(24000) / 100 }, normalized({ 0.40, 0, 1 }) });
		second.cuts.push_back({ { 0, 0, base + lowRoof(26000) / 100 }, normalized({ 0, -0.65, 1 }) });
		PartDef* model = a.part(Kind::FURNITURE, "Model of the tower 1:100", "acrylic glass on an oak plinth", "Oak", "oak", { a.box(-420, -420, 0, 420, 420, 880, "white"), a.box(-450, -450, 880, 450, 450, 900, "oak"), first, second, a.box(-105, -20, base, 90, 25, base + 700, "glass dark") });
		put(model, level, at(level, 11600, 30300));
	}
	for (double s0 : { 9500.0, 15500.0 }) { put(f.bench(2200), level, along(level, river, s0, 1500)); }
	put(f.bench(2200), level, at(level, 24600, 33500, 90));
	put(f.counter(2400, 700, 1100, "oak", "white"), level, at(level, 28500, 37800, 180));
	highTable(level, at(level, 35200, 38900, 90), false);
	highTable(level, along(level, river, 7600, 3400), false);
	plants(level, { { 8100, 29000 }, { 24100, 40700 }, { 32300, 46600 }, { 36300, 36500 }, { 26700, 37300 } });
	// deliveries
	put(f.locker(7), level, at(level, 33750, goods - 62.5 - 260));
	put(f.table(1800, 800, 900, "white", false), level, at(level, 33300, 31400, 90));
	put(f.bookShelf(2700, 903), level, at(level, 36600, 31900, -90));
}

// ---- conference floor ---------------------------------------------------------------------------------------------
void FitOut::conferenceFloor()
{
	const int level = L2;
	const FacadeEdge &west = high[2], &south = high[4], &east = high[5], &corner = low[1], &river = low[2];
	const double front = joint(east, 5), second = 30750, catering = joint(west, 3), hall_y = joint(river, 8, false), seminar_x = joint(river, 5, false), seminar_y = joint(low[0], 5), y0 = HALL_LOW + 35;
	hall(level);
	sharedRooms(level);
	auto closedRoom = [&](const std::string& name, const std::string& use, const std::vector<Rect>& r, int persons)
	{
		room(level, name, use, inside(level, r, {}, 300).front(), persons, 0, use == "Conference");
		for (const Rect& part : r) { closed[level].push_back({ part.x0 - 25, part.y0 - 25, part.x1 + 25, part.y1 + 25 }); }
	};
	closedRoom("Conference room 1", "Conference", { { UNITS + 50, -INF, second - 50, front - 25 } }, 12);
	closedRoom("Conference room 2", "Conference", { { second + 50, -INF, INF, front - 25 } }, 14);
	closedRoom("Catering", "Kitchen", { { -INF, catering + 50, HALL_WEST - 62.5, MIDDLE } }, 3);
	closedRoom("Auditorium", "Conference", { { -INF, y0, hall_y - 50, INF } }, 78);
	closedRoom("Seminar room", "Conference", { { seminar_x + 50, CORE_2.y1, INF, INF }, { CORE_2.x1, seminar_y + 50, INF, CORE_2.y1 + 1 } }, 20);
	closed[level].push_back(MAIN_STAIR);
	openRoom(level, "Foyer", "Foyer", 80, { { -INF, -INF, INF, 13300 }, { -INF, 13300, HALL_WEST - 75, MIDDLE }, { TOILETS.x1, 13300, INF, EAST_DOOR - 62.5 } }, {}, 0, true);
	openRoom(level, "Foyer of the auditorium", "Foyer", 20, { { hall_y + 50, y0, INF, INF } }, {}, 0, true);
	place();

	// ---- walls
	const Vec3 X = { 1, 0, 0 }, Y = { 0, 1, 0 };
	wallToGlass(level, { UNITS, front - 26 }, -Y, WallType::ACOUSTIC, south);
	wallToGlass(level, { second, front - 26 }, -Y, WallType::ACOUSTIC, south);
	wallToGlass(level, { UNITS - 50, front }, X, WallType::GLASS, east, { { 1600, DoorType::GLASS_DOUBLE, "", 1610 }, { 7600, DoorType::GLASS_DOUBLE, "", 1610 } });
	wallToGlass(level, { HALL_WEST - 62.5, catering }, -X, WallType::ACOUSTIC, west, { { 800, DoorType::TIMBER, "" } });
	wallToGlass(level, { hall_y, y0 + 1 }, Y, WallType::ACOUSTIC, river, { { 11900, DoorType::TIMBER_DOUBLE, "", 1610 } });
	wallToGlass(level, { seminar_x, CORE_2.y1 }, Y, WallType::ACOUSTIC, river, { { 1500, DoorType::TIMBER_DOUBLE, "", 1610 } });
	wallToGlass(level, { CORE_2.x1, seminar_y }, X, WallType::ACOUSTIC, low[0], { { 1100, DoorType::TIMBER, "" } });
	// ---- floors and ceilings
	raisedFloor(level, { { -INF, -INF, INF, LOW_ZONE }, { -INF, LOW_ZONE, HALL_WEST, MIDDLE } }, "carpet blue");
	raisedFloor(level, { { HALL_WEST, LOW_ZONE, INF, 13300 }, { TOILETS.x1, 13300, INF, EAST_DOOR } }, "carpet sand");
	floorC(level, "carpet blue");
	ceilingA(level, UNITS - 2);
	ceilingB(level, UNITS + 2);
	ceilingC(level, 9, 0);
	// at the end of the main stair
	const Rect& s = MAIN_STAIR;
	PartDef* profile = a.part(Kind::WALL_LINING, "Edge profile", "steel plate at the edge of the raised floor", "S355J2", "dark frame", { a.box(0, 0, -BUILD_UP + 2, 6, s.y1 - s.y0, 0) });
	profile->width = 6;
	a.place(profile, frameAt(s.x0 + 1, s.y0, z(level)), t.storey[level]);
	balustrade(level, { s.x1, s.y0 }, { s.x0 + 8, s.y0 });
	balustrade(level, { s.x0 + 8, s.y1 }, { s.x1, s.y1 });
	balustrade(level, { s.x1, s.y1 }, { s.x1, s.y0 });

	// ---- conference rooms
	const Frame first = at(level, 27750, 6500, 90), other = at(level, 34100, 7150);
	put(f.table(4000, 1300, 740, "oak", true), level, first);
	chairs(level, first, 3700, 1300, "leather", true);
	put(f.display(2200, 1500), level, at(level, UNITS + 51, 6500, 90));
	put(f.cabinet(2, 760, "oak", false), level, at(level, 29800, front - 280));
	put(f.table(3600, 1300, 740, "white", true), level, other);
	chairs(level, other, 3300, 1300, "fabric petrol", true);
	put(f.display(2200, 1500), level, at(level, second + 51, 7100, 90));
	plants(level, { { 25400, 4100 }, { 34700, 4000 } });
	// ---- foyer
	lounge(level, along(level, high[3], 4300, 1750), 1);
	put(f.pantry(4200), level, at(level, 16600, 13300 - 360));
	put(f.counter(4200, 700, 1100, "oak", "granite polished"), level, at(level, 16600, 11300));
	put(f.coffeeMachine(), level, at(level, 17800, 11350, 180).at(0, 0, 1100));
	for (const Pt& p : { Pt{ 12000, 9900 }, Pt{ 21500, 9300 } }) { highTable(level, at(level, p.x, p.y), p.y < 9500); }
	highTable(level, at(level, 8400, 17300, 90), true);
	put(f.locker(10), level, at(level, 22500, 13300 - 255));
	put(f.locker(7), level, at(level, 29300, 13300 - 255));
	put(f.bench(2200), level, at(level, 34000, 13300 - 340));
	put(f.armchair("fabric rust"), level, along(level, east, 9900, 1000).turned(-120));
	put(f.armchair("fabric rust"), level, along(level, east, 12200, 1000).turned(120));
	put(f.roundTable(450, 520, "oak"), level, along(level, east, 11050, 850));
	plants(level, { { 7300, 13900 }, { 12200, 3900 }, { 23900, 3900 }, { 24100, 8900 }, { 7000, 19900 } });
	// catering
	put(f.pantry(3600), level, at(level, 9150, GAP_0 - 710));
	put(f.counter(1800, 700, 900, "white", "white"), level, at(level, 7500, 22000, 90));
	// ---- auditorium: rows with the view to the screen in the east
	const Polygon seats = t.interior(level, 1100);
	int persons = 0;
	for (int row = 0; row < 10; ++row)
	{
		for (int i = 0; i < 18; ++i)
		{
			const double x = 19300 - 1000.0 * row, y = 30500 + 600.0 * i;
			if ((i > 4 && i < 7) || !contains(seats, x, y) || y > 40000 || std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - x, c.y - y) < 850; })) { continue; }
			put(f.visitorChair("fabric petrol"), level, at(level, x, y, -90));
			++persons;
		}
	}
	put(f.display(4600, 1480), level, at(level, hall_y - 51, 33700, -90));
	put(f.lectern(), level, at(level, 21500, 37000, 90));
	plants(level, { { 21900, 30100 }, { 8300, 29500 } });
	// ---- seminar room
	for (double x : { 29400.0, 31700.0, 34000.0 })
	{
		for (double y : { 38000.0, 40100.0, 42200.0 })
		{
			if (y > 41000 && x > 31000) { continue; }		// column and lounge
			const Frame desk = at(level, x, y, 90);
			put(f.table(1800, 700, 740, "white", false), level, desk);
			for (double u : { -430.0, 430.0 }) { put(f.visitorChair("fabric mustard"), level, desk.at(u, -560 - random.between(0, 60), 0).turned(random.between(-6, 6))); }
		}
	}
	put(f.display(2200, 1500), level, at(level, seminar_x + 51, 40400, 90));
	put(f.lectern(), level, at(level, seminar_x + 900, 42600, -90));
	lounge(level, along(level, corner, 4300, 1900), 0);
	// ---- in front of the auditorium
	table(level, at(level, 35000, 30300), "white", 4);
	table(level, at(level, 34900, 33700), "white", 4);
	put(f.bench(2200), level, along(level, river, 9900, 1200));
	plants(level, { { 33200, 34900 }, { 35700, 28950 }, { 25300, 41600 } });
	std::printf("Conference floor: %d seats in the auditorium\n", persons);
}

// ---- winter garden ------------------------------------------------------------------------------------------------
void FitOut::winterGarden()
{
	const int level = L18, storey = t.storey[level];
	const FacadeEdge &corner = low[1], &river = low[2];
	const double zf = z(level), edge = 725;		// of the pavement: behind the steel posts
	Plants p(a);
	openRoom(level, "Winter garden", "Winter garden", 60, { { -INF, HALL_LOW + 35, INF, INF } }, {}, 3800, true);

	// ---- glazed wall to the hall, below the lower rail of the glass above the roof of the hall
	{
		const double x0 = BRIDGE_0 + BRIDGE_END, l = BRIDGE_1 - BRIDGE_END - x0, height = 3600, top = 3846;
		wall(level, { x0, HALL_LOW }, { x0 + l, HALL_LOW }, WallType::FIRE_GLASS, { { 17250 - x0, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 }, { 29250 - x0, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } }, height);
		std::vector<Rect> notches;		// brackets of the gutter
		for (double x = BRIDGE_0 + 3000; x < BRIDGE_1 - 1500; x += 3000) { notches.push_back({ x - x0 - 14, -1, x - x0 + 14, top }); }
		std::vector<Body> bodies;
		for (const Region& r : rectRegion({ { 0, 0, l, top - height - 2 } }, notches)) { bodies.push_back(a.extrude(a.polygon(r.outline), Frame{ { 0, 35, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, 70)); }
		PartDef* panel = a.part(Kind::PARTITION, "Panel above the glazing", "fire-resistant boards between two steel sheets, joints with intumescent sealant, EI 30", "Gypsum board", "dark frame", bodies);
		panel->length = l;
		panel->width = 70;
		panel->height = top - height - 2;
		panel->with({ "Pset_WallCommon", "FireRating", "EI 30" });
		a.place(panel, frameAt(x0, HALL_LOW, zf + height + 2), storey);
		// the ceiling of the hall ends at the glass roof
		PartDef* board = a.part(Kind::CEILING, "Bulkhead", "vertical plasterboard at the side of the lower ceiling", "Gypsum board", "white", { a.box(0, 1, 0, BRIDGE_1 - BRIDGE_0 - 2 * FACADE_GAP, 16, 740) });
		board->width = 15;
		a.place(board, frameAt(BRIDGE_0 + FACADE_GAP, GAP_0 - FACADE_GAP, zf + SPINE), storey);
		for (double x : { 15000.0, 19500.0, 24000.0, 28500.0 }) { put(f.bench(2200), level, at(level, x, 25600)); }
	}

	// ---- beds: a bed in the west, and the large one below the high side of the roof
	const Polygon inner = offsetPolygon(LOW_PRISM, { GARDEN_PATH + edge });
	const Polygon beds[] = { clipRect(inner, { -INF, 30900, 19300, INF }), clipRect(inner, { 22950, 38300, INF, 43400 }) };		// the columns stand on the path
	std::vector<Rect> plates;
	for (const Column& c : t.columns) { if (c.to == level && c.y > GAP_1) { plates.push_back({ c.x - 255, c.y - 255, c.x + 255, c.y + 255 }); } }
	auto isFree = [&](double x, double y, double r) { return std::none_of(plates.begin(), plates.end(), [&](const Rect& q) { return x > q.x0 - r && x < q.x1 + r && y > q.y0 - r && y < q.y1 + r; }); };
	std::vector<Polygon> holes;
	for (const Polygon& bed : beds)
	{
		const double kerb = 120, high = 420;
		const Polygon soil = offsetPolygon(bed, { kerb }), outer = offsetPolygon(bed, { 3 });
		std::vector<Polygon> columns;
		for (const Rect& r : plates) { if (free(soil, r.x0 + 255, r.y0 + 255, 255 + 20)) { columns.push_back(rect(r.x0, r.y0, r.x1, r.y1)); } }
		PartDef* rim = a.part(Kind::PLANTER, "Edge of the bed", "limestone 120 mm, seat height 420 mm", "Limestone", "limestone", { a.extrude(a.polygon(outer, { soil }), frameAt(0, 0, -BUILD_UP), BUILD_UP + high) });
		a.place(rim, frameAt(0, 0, zf), storey);
		PartDef* earth = a.part(Kind::SOIL, "Light substrate 480", "1100 kg/m3 when wet, on a drainage board with a root barrier", "Substrate", "soil", { a.extrude(a.polygon(offsetPolygon(soil, { 3 }), columns), frameAt(0, 0, -BUILD_UP), BUILD_UP + high - 60) });
		a.place(earth, frameAt(0, 0, zf), storey);
		holes.push_back(bed);
		const Polygon green = offsetPolygon(soil, { 700 });
		const Rect box = bounds(green);
		for (double x = box.x0 + 100; x < box.x1; x += 1350)
		{
			for (double y = box.y0 + 100; y < box.y1; y += 1350)
			{
				if (contains(green, x, y) && isFree(x, y, 650)) { const double turn = 90 * random.below(4); put(p.planting(random.below(4)), level, at(level, x, y, turn).at(0, 0, high - 60)); }
			}
		}
	}
	struct Wood { double x, y; int kind; };		// 0: tall tree, 1: small tree, 2: maple
	for (const Wood& w : { Wood{ 28700, 41000, 0 }, Wood{ 33000, 41000, 1 }, Wood{ 27700, 39900, 2 }, Wood{ 16500, 33200, 1 }, Wood{ 18000, 32300, 2 } })
	{
		put(w.kind == 0 ? p.tree(10) : w.kind == 1 ? p.tree(w.x > 20000 ? 1 : 0) : p.maple(static_cast<int>(w.x / 1000) % 3), level, at(level, w.x, w.y, random.between(0, 360)).at(0, 0, 360));
	}

	// ---- pavement on pedestals
	auto paving = [&](const Polygon& outline, const std::vector<Polygon>& voids)
	{
		PartDef* stone = a.part(Kind::FLOORING, "Pavement on pedestals", "limestone slabs 900 x 450 x 40 mm, open joints, floor drains below", "Limestone", "granite light", { a.extrude(a.polygon(outline, voids), frameAt(0, 0, -40), 40) });
		stone->width = 40;
		stone->with({ "Pset_CoveringCommon", "FlammabilityRating", "A1fl" });
		a.place(stone, frameAt(0, 0, zf), storey);
	};
	// in stripes across the building: a column or core lies in one stripe only
	const Polygon ground = offsetPolygon(LOW_PRISM, { edge });
	const double x_core0 = CORE_2.x0 - 3, x_core1 = CORE_2.x1 + 3;
	for (const Rect& stripe : { Rect{ -INF, -INF, 20400, INF }, Rect{ 20400, -INF, x_core0, 37300 }, Rect{ x_core0, -INF, x_core1, CORE_2.y0 - 3 }, Rect{ x_core0, CORE_2.y1 + 3, x_core1, 37300 }, Rect{ x_core1, -INF, INF, 37300 }, Rect{ 20400, 37300, INF, INF } })
	{
		const Polygon outline = clipRect(ground, stripe);
		std::vector<Polygon> voids;
		for (const Polygon& bed : holes) { const Rect b = bounds(bed); if (contains(outline, (b.x0 + b.x1) / 2, b.y0 + 300)) { voids.push_back(bed); } }
		for (const Rect& r : plates) { if (contains(outline, r.x0 + 255, r.y0 + 255) && std::none_of(holes.begin(), holes.end(), [&](const Polygon& bed) { return contains(bed, r.x0 + 255, r.y0 + 255); })) { voids.push_back(rect(r.x0, r.y0, r.x1, r.y1)); } }
		paving(outline, voids);
	}
	{
		std::vector<Rect> posts;
		for (double x = LOW_PRISM[4].x + 3000; x < LOW_PRISM[0].x - 100; x += 3000) { posts.push_back({ x - 160, HALL_LOW + 100, x + 160, GAP_1 + edge + 1 }); }
		for (const Region& r : rectRegion({ { BRIDGE_0 + 420, HALL_LOW, BRIDGE_1 - 420, GAP_1 + edge } }, posts)) { paving(r.outline, r.voids); }
	}
	// grilles of the trench heaters between the steel posts
	for (size_t i = 0; i < low.size(); ++i)
	{
		const FacadeEdge& e = low[i];
		for (int k = 0; k < e.units; k += 2)
		{
			const int next = std::min(k + 2, e.units);
			auto margin = [](double turn) { return std::max(760.0, 712 * std::tan(turn / 2) + 10); };
			const double s0 = k == 0 ? margin(e.turn0) : k * e.module() + 160, s1 = next == e.units ? e.length - margin(e.turn1) : next * e.module() - 160;
			if (i == 4 && s1 > BRIDGE_0 - LOW_PRISM[4].x && s0 < BRIDGE_1 - LOW_PRISM[4].x) { continue; }		// open to the hall
			if (s1 - s0 < 400) { continue; }
			std::vector<Body> bodies = { a.box(0, 0, -130, s1 - s0, 380, -126, "galvanised"), a.box(0, 0, -126, s1 - s0, 4, 0, "galvanised"), a.box(0, 376, -126, s1 - s0, 380, 0, "galvanised"), a.box(40, 120, -110, s1 - s0 - 40, 260, -50, "aluminium") };
			const int bars = static_cast<int>((s1 - s0) / 60);
			for (int b = 0; b < bars; ++b) { bodies.push_back(a.box((b + 0.5) * (s1 - s0) / bars - 8, 4, -14, (b + 0.5) * (s1 - s0) / bars + 8, 376, 0, "aluminium")); }
			PartDef* heater = a.part(Kind::HEAT_EXCHANGER, "Trench heater", "convector below a roll-up grille, against condensation on the glass, 480 W/m", "Aluminium", "aluminium", bodies);
			heater->length = s1 - s0;
			const Element placed = a.place(heater, e.f.at(s0, 330, zf), t.where(level, 20000, 30000));
			a.assign(t.system(Flow::HEATING, level), placed);
			t.heaters.push_back({ placed, i, s0, s1 });
		}
	}

	// ---- cafe bar beside core 2, tables and benches
	const Frame bar = at(level, CORE_2.x0 - 360, 31600, -90);
	put(f.pantry(3000), level, bar);
	put(f.counter(3600, 700, 1100, "oak", "granite polished"), level, bar.at(0, -1600, 0));
	put(f.coffeeMachine(), level, bar.at(900, -1550, 1100).turned(180));
	for (double x : { -1200.0, -300.0, 600.0, 1400.0 }) { put(f.stool(740, "leather"), level, bar.at(x, -2350, 0)); }
	for (const Pt& q : { Pt{ 20700, 30800 }, Pt{ 20800, 33300 }, Pt{ 21000, 35600 }, Pt{ 23900, 36300 }, Pt{ 34300, 30200 }, Pt{ 34300, 34600 } }) { table(level, at(level, q.x, q.y, random.below(60)), "oak", 4); }
	for (double s0 : { 4800.0, 10500.0, 17500.0, 23500.0 }) { put(f.bench(2200), level, along(level, river, s0, edge + 500).turned(180)); }
	put(f.bench(2200), level, along(level, corner, 4500, edge + 500).turned(180));
	PartDef* spot = a.part(Kind::LIGHT_POINT, "Garden spotlight", "LED 9 W, on the edge of the bed, 2700 K", "Aluminium", "dark frame", { a.cylinder({ 0, 0, 0 }, { 0, 0, 160 }, 16), a.cylinder({ 0, 0, 160 }, { 40, 0, 280 }, 70), a.cylinder({ 40, 0, 280 }, { 41, 0, 283 }, 60, "led") });
	spot->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "FREESTANDING" });
	for (const Polygon& bed : beds)
	{
		const Polygon middle = offsetPolygon(bed, { 60 });
		for (size_t i = 0; i < middle.size(); ++i)
		{
			const Pt &p0 = middle[i], &p1 = middle[(i + 1) % middle.size()];
			const double l = std::hypot(p1.x - p0.x, p1.y - p0.y), turn = std::atan2(p1.y - p0.y, p1.x - p0.x) * 180 / PI + 90;
			for (double at_edge = 1000; at_edge < l - 500; at_edge += 2600) { a.assign(t.system(Flow::LIGHTING, level), put(spot, level, at(level, p0.x + (p1.x - p0.x) * at_edge / l, p0.y + (p1.y - p0.y) * at_edge / l, turn).at(0, 0, 420))); }
		}
	}
}

// ---- basements ----------------------------------------------------------------------------------------------------
void FitOut::basement(int level)
{
	const bool lower = level == B2;
	const double h = slabTop(level + 1) - (lower ? 350 : 400) - z(level) - 2, half = 87.5, column = BASEMENT_COLUMN / 2, inner = 402;
	const double wall_y = 11212.5, wall_w = 11212.5, wall_e = 38190, wall_n = 25200, goods = 35850;
	coreRooms(level);
	if (!lower) { sanitaryRooms(level); }
	auto add_room = [&](const std::string& name, const std::string& use, const std::vector<Rect>& r)
	{
		for (const Region& part : inside(level, r, closed[level], inner + 3)) { room(level, name, use, part, 0, h); }
		for (const Rect& part : r) { closed[level].push_back({ part.x0 - 2 * half, part.y0 - 2 * half, part.x1 + 2 * half, part.y1 + 2 * half }); }
	};
	const double lines[] = { -INF, 13500, 22500, 31500, INF };
	const char* const names[2][4] = { { "Data connection", "Main electrical room", "Emergency power", "Water connection" }, { "Heating plant", "Cooling plant", "Workshop", "Pressure boosting" } };
	for (int i = 0; i < 4; ++i) { add_room(names[lower][i], "Technical room", { { lines[i] + half, -INF, lines[i + 1] - half, wall_y - half } }); }
	add_room(lower ? "Archive" : "Changing room", lower ? "Storage" : "Changing room", { { -INF, wall_y + half, wall_w - half, wall_n - half } });
	add_room("Storage", "Storage", { { wall_e + half, wall_y + half, INF, wall_n - half } });
	add_room(lower ? "Sprinkler centre" : "Waste collection", lower ? "Technical room" : "Storage", { { CORE_2.x1, wall_n + half, INF, goods - half } });
	const double fold = 28022;		// y of the corner of the wall between the prisms, on the inside
	const std::vector<Rect> corridor = { { wall_w + half, wall_y + half, wall_e - half, wall_n - half } };
	for (const Region& part : inside(level, corridor, closed[level], inner + 3)) { room(level, "Basement corridor", "Circulation", part, 0, h); }
	const std::vector<Rect> hall = { { -INF, wall_n + half, INF, fold }, { -INF, fold, INF, INF } };
	for (const Region& part : inside(level, hall, closed[level], inner + 3)) { room(level, lower ? "Storage of the tenants" : "Bicycle parking", lower ? "Storage" : "Bicycle parking", part, 0, h); }
	place();

	std::vector<Rect> pipes;
	if (!lower) { for (const Vec3& p : BASEMENT_HOLES) { pipes.push_back({ p.x - p.z / 2, p.y - p.z / 2, p.x + p.z / 2, p.y + p.z / 2 }); } }
	for (const Rect& r : { Rect{ -INF, -INF, INF, GAP_0 }, Rect{ -INF, GAP_0, INF, fold }, Rect{ -INF, fold, INF, INF } }) { stoneFloor(level, { r }, "Screed", "screed", pipes); }

	// ---- walls of masonry. They end at the columns and at the slanting basement walls
	const std::string fire = "EI2 90-C5";
	auto build = [&](const Pt& from, const Pt& to, const std::vector<DoorAt>& doors, const Cut* cut)
	{
		const Element e = wall(level, from, to, WallType::MASONRY, doors, h, cut);
		const double l = std::hypot(to.x - from.x, to.y - from.y);
		const Vec3 d = { (to.x - from.x) / l, (to.y - from.y) / l, 0 };
		if (e.valid()) { t.fireWalls.push_back({ level, e, Frame{ { from.x, from.y, z(level) }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, l, 2 * half, 0 }); }		// for the pipes
	};
	auto masonry = [&](const Pt& from, const Pt& to, const std::vector<DoorAt>& doors = {}) { build(from, to, doors, nullptr); };
	auto toFacade = [&](const Pt& from, const Vec3& direction, const FacadeEdge& e, const std::vector<DoorAt>& doors = {})
	{
		const Pt to = meet(e, from, direction, inner);
		const Cut cut = { { to.x, to.y, 0 }, -e.f.y };
		build(from, to, doors, std::abs(dot(direction, e.f.x)) > 0.002 ? &cut : nullptr);
	};
	const std::vector<FacadeEdge> outer = facadeEdges(t.glass[level]);
	const Vec3 X = { 1, 0, 0 }, Y = { 0, 1, 0 };
	for (double x : { 13500.0, 22500.0, 31500.0 })
	{
		masonry({ x, 4500 + column + 2 }, { x, wall_y - half });
		toFacade({ x, 4500 - column - 2 }, -Y, high[4]);
	}
	toFacade({ 22500, wall_y }, -X, high[2], { { 4500, DoorType::STEEL, fire, 2010 }, { 10200, DoorType::STEEL, fire, 1510 } });
	toFacade({ 22500, wall_y }, X, high[5], { { 4500, DoorType::STEEL, fire, 2010 }, { 13000, DoorType::STEEL, fire, 1510 } });
	masonry({ wall_w, wall_y + half }, { wall_w, wall_n - half }, { { 6300, DoorType::STEEL, "EI2 30-C5" } });
	toFacade({ wall_e, wall_y + half }, Y, high[0], { { 4500, DoorType::STEEL, "EI2 30-C5" } });
	toFacade({ 22500, wall_n }, -X, outer[6], { { 4850, DoorType::STEEL, fire, 2010 } });
	toFacade({ 22500, wall_n }, X, outer[1], { { 5650, DoorType::STEEL, fire, 1510 } });
	masonry({ CORE_2.x1 - half, CORE_2.y0 }, { CORE_2.x1 - half, wall_n + half });
	toFacade({ CORE_2.x1, goods }, X, low[0], { { 1700, DoorType::STEEL, fire, 1510 } });

	// ---- lamps on a grid in each room
	for (const RoomArea& r : std::vector<RoomArea>(t.rooms))
	{
		const Rect box = bounds(r.region.outline);
		if (r.level != level || box.x1 - box.x0 < 2700 || (box.x0 > CORE_1.x0 && box.x1 < TOILETS.x1 + 1 && box.y0 > CORE_1.y0 && box.y1 < CORE_1.y1)) { continue; }
		const int nx = std::max(1, static_cast<int>(std::lround((box.x1 - box.x0) / 4200))), ny = std::max(1, static_cast<int>(std::lround((box.y1 - box.y0) / 3600)));
		for (int i = 0; i < nx; ++i)
		{
			for (int j = 0; j < ny; ++j)
			{
				const double x = box.x0 + (i + 0.5) * (box.x1 - box.x0) / nx, y = box.y0 + (j + 0.5) * (box.y1 - box.y0) / ny;
				auto within = [&](double u, double v) { return contains(r.region.outline, u, v) && std::none_of(r.region.voids.begin(), r.region.voids.end(), [&](const Polygon& q) { return contains(q, u, v); }); };
				if (!within(x - 850, y) || !within(x + 850, y) || !within(x, y) || std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - x) < 1300 && std::abs(c.y - y) < 550; })) { continue; }
				tubeLight(level, x, y, z(level) + h + 2);
			}
		}
	}
	// ---- equipment of the rooms
	auto isFree = [&](double x, double y, double dx, double dy) { return std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - x) < dx + column && std::abs(c.y - y) < dy + column; }); };
	auto shelves = [&](const Rect& r, int seed)
	{
		const Polygon space = t.interior(level, inner + 50);
		for (double x = r.x0 + 1850; x < r.x1 - 1800; x += 3700)
		{
			for (double y = r.y0; y < r.y1; y += 2300)
			{
				if (!isFree(x, y, 1850, 400) || !contains(space, x - 1810, y - 370) || !contains(space, x + 1810, y - 370) || !contains(space, x + 1810, y + 370) || !contains(space, x - 1810, y + 370)) { continue; }
				++seed;
				put(f.bookShelf(3600, 950 + seed % 3), level, at(level, x, y - 175));
				put(f.bookShelf(3600, 950 + (seed + 1) % 3), level, at(level, x, y + 175, 180));
			}
		}
	};
	if (lower)
	{
		shelves({ 6400, 12600, 10900, 24500 }, 0);
		shelves({ 8000, 30600, 24500, 46000 }, 1);
		shelves({ 26300, 38700, 37500, 48000 }, 2);
		return;
	}
	const Polygon space = t.interior(level, inner + 950);
	for (int row = 0; row < 5; ++row)
	{
		for (int i = 0; i < 22; ++i)
		{
			const double x = (row < 4 ? 10500 : 27900) + (row % 4) * 3900.0, y = (row < 4 ? 28000 : 38400) + 900.0 * i;
			if (contains(space, x - 100, y) && contains(space, x + 100, y) && x > 8000 && isFree(x, y, 1050, 500) && y < 47000) { put(f.bicycleStand(), level, at(level, x, y, 90)); }
		}
	}
	// showers on the wall to the corridor, lockers and benches
	for (double y : { 12200.0, 13300.0, 14400.0 }) { const Element e = put(f.shower(), level, at(level, wall_w - half - 480, y)); a.assign(t.system(Flow::HOT_WATER, level), e); a.assign(t.system(Flow::WASTE_WATER, level), e); }
	put(f.locker(8), level, at(level, 8100, 11300 + 260, 180));
	for (double y : { 19500.0, 20000.0 }) { put(f.locker(8), level, at(level, 8500, y + (y < 19800 ? 0 : 20), y < 19800 ? 0 : 180)); }
	for (double y : { 14900.0, 17200.0, 21300.0 }) { put(f.bench(2200), level, at(level, 8200, y)); }
	for (const Pt& p : { Pt{ 33000, 29300 }, Pt{ 34500, 29300 }, Pt{ 34600, 31200 }, Pt{ 34600, 32500 } }) { put(f.wasteContainer(), level, at(level, p.x, p.y)); }
}

// ---- floor of the plant below the high crown ----------------------------------------------------------------------
void FitOut::plantFloor()
{
	const int level = PLANT;
	coreRooms(level);
	openRoom(level, "Plant below the crown", "Technical room", 0, { { -INF, -INF, INF, MIDDLE } }, {}, 4400);
	place();
	std::vector<Polygon> voids = { rect(CORE_1.x0 - 3, CORE_1.y0 - 3, CORE_1.x1 + 3, CORE_1.y1 + 3) };
	for (const Column& c : t.columns) { if (c.to == level) { voids.push_back(rect(c.x - 260, c.y - 260, c.x + 260, c.y + 260)); } }
	for (const Vec3& h : SLAB_HOLES) { voids.push_back(regularPolygon(h.z / 2 + 5, 24)); for (Pt& p : voids.back()) { p.x += h.x; p.y += h.y; } }
	const Profile* outline = a.polygon(offsetPolygon(HIGH_PRISM, { 740 }), voids);
	// the crown is open to the wind and the rain: this is the roof of the heated storeys
	PartDef* roof = a.part(Kind::ROOFING, "Roof build-up 140", "foam glass 100 mm in bitumen, two layers of bitumen membrane, protection layer, concrete slabs 30 mm. Drained in the channel along the glass", "Foam glass", "concrete outside",
		{ a.extrude(outline, frameAt(0, 0, 0), 102, "insulation"), a.extrude(outline, frameAt(0, 0, 102), 8, "black"), a.extrude(outline, frameAt(0, 0, 110), 30, "concrete outside") });
	roof->width = 140;
	roof->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.35 });
	a.place(roof, frameAt(0, 0, slabTop(level)), t.storey[level]);
}

// ---- each point of a floor belongs to exactly one room, or lies in a wall ------------------------------------------
void FitOut::checkRooms() const
{
	for (int level = B2; level <= PLANT; ++level)
	{
		const Polygon limit = t.interior(level, level < L1 ? 420 : 320);
		const Rect box = bounds(limit);
		std::vector<const Region*> rooms;
		for (const RoomArea& r : t.rooms) { if (r.level == level) { rooms.push_back(&r.region); } }
		auto number = [&](double x, double y)
		{
			int n = 0;
			for (const Region* r : rooms) { n += contains(r->outline, x, y) && std::none_of(r->voids.begin(), r->voids.end(), [&](const Polygon& v) { return contains(v, x, y); }); }
			return n;
		};
		const double step = 100;
		int points = 0, twice = 0, none = 0;
		Pt example = {};
		for (double x = box.x0 + 31; x < box.x1; x += step)
		{
			for (double y = box.y0 + 37; y < box.y1; y += step)
			{
				const bool shafts = (x > 16600 && x < 19100 && y > 13600 && y < 22400) || (x > 22600 && x < 25100 && y > 13600 && y < 22400) || (level <= CORE_2.top && x > 26250 && x < 31950 && y > 30000 && y < 32600);
				if (shafts || !contains(limit, x, y) || (level == L2 && MAIN_STAIR.contains(x, y))) { continue; }
				++points;
				const int n = number(x, y);
				if (n > 1) { ++twice; example = { x, y }; }
				if (n > 0) { continue; }
				bool beside = false;
				for (int i = 0; i < 8 && !beside; ++i) { for (double wall : { 120.0, 230.0, 340.0 }) { beside = beside || number(x + wall * std::cos(i * PI / 4), y + wall * std::sin(i * PI / 4)) > 0; } }		// also in the corners of the thickest walls
				if (!beside) { ++none; example = { x, y }; }
			}
		}
		if (twice > 0 || none > 0)
		{
			std::printf("Rooms on %s: %.2f m2 without a room, %.2f m2 in two rooms, for example at %.0f, %.0f\n", t.levelName(level).c_str(), none * step * step / 1e6, twice * step * step / 1e6, example.x, example.y);
		}
	}
}
