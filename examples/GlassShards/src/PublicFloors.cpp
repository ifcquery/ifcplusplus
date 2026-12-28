#include "FitOut.h"
#include "Plants.h"

#include <algorithm>
#include <iostream>

// Ground floor, conference floor, cafeteria, sky lounge, basements and the furniture of the terraces

// Wall between the southern shard and its wing
const double WING_WALL = 31589;

// ---- ground floor -------------------------------------------------------------------------------------------------
// Stone or screed on the slab. The screed ends at the base plates of the columns
void FitOut::stoneFloor(int level, const Polygon& limit, const std::vector<Rect>& rects, const std::string& material, const std::string& style, const std::vector<Rect>& voids)
{
	std::vector<Rect> holes = voids;
	holes.push_back({ CORE_1.x0 - 3, CORE_1.y0 - 3, CORE_1.x1 + 3, CORE_1.y1 + 3 });
	if (level != B2) { holes.push_back({ CORE_1.x1, WC_BLOCK.y0 - 3, WC_BLOCK.x1 + 3, WC_BLOCK.y1 + 3 }); }
	const std::vector<Region> whole = inside(limit, rects, holes);
	std::vector<Column> round;
	for (const Column& c : t.columns)
	{
		const double plate = level < L1 ? BASEMENT_COLUMN / 2 + 5 : t.columnSize(c, L1).diameter / 2 + 145;
		bool within = level >= L1;
		for (const Region& r : whole) { if (contains(r.outline, c.x, c.y)) { within = within && free(r.outline, c.x, c.y, plate + 10); } }
		if (within) { round.push_back(c); }
		else { holes.push_back({ c.x - plate, c.y - plate, c.x + plate, c.y + plate }); }
	}
	for (Region& r : inside(limit, rects, holes))
	{
		if (level >= L1) { aroundEdgePlates(level, r.outline, 310); }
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

void FitOut::tables(int level, const Rect& r, double step, const std::string& top, bool south)
{
	int row = 0;
	for (double y = r.y0; y <= r.y1; y += step, ++row)
	{
		for (double x = r.x0 + (row % 2) * step / 2; x <= r.x1; x += step)
		{
			const double yy = south ? 36000 - y : y;
			const int turn = random.below(90), seats = 2 + 2 * random.below(2);
			if (fits(at(level, x, yy), -1050, -1050, 1050, 1050)) { table(level, at(level, x, yy, turn), top, seats); }
		}
	}
}

// Two flights side by side with a landing between them. The upper one ends at the girder in front of the hall
void FitOut::foldedStair(int level)
{
	const Rect& s = MAIN_STAIR;
	const int n = 17;
	const double height = z(L2) - z(level), riser = height / (2 * n), going = 280, run = (n - 1) * going, width = 2060, plate = 380, end = s.x1 - 10, slope = riser / going, landing = end - run - (s.x0 + 10);
	const Element stair = a.group(Kind::MAIN_STAIR, "Main stair", fmt("two flights with %d risers %.1f mm, going %.0f mm, clear width %.1f m", n, riser, going, (width - 200) / 1000), frameAt(s.x0, s.y0, z(level)), t.storey[level]);
	std::vector<Body> steps;
	for (int i = 0; i < n - 1; ++i)
	{
		steps.push_back(a.box(i * going - 20, 40, (i + 1) * riser - 50, (i + 1) * going, width - 40, (i + 1) * riser, "oak"));
		steps.push_back(a.box(i * going, 40, (i + 1) * riser - 62, (i + 1) * going, width - 40, (i + 1) * riser - 50, "dark frame"));
		steps.push_back(a.box(i * going, 40, i * riser, i * going + 8, width - 40, (i + 1) * riser - 62, "dark frame"));
		steps.push_back(a.box(i * going + 30, 100, (i + 1) * riser - 68, i * going + 45, width - 100, (i + 1) * riser - 62, "led"));
	}
	PartDef* flight = a.part(Kind::STAIR_FLIGHT, "Flight of the main stair", "oak treads 50 mm on folded steel plates, light below each tread", "Oak", "oak", steps);
	flight->risers = n; flight->riser = riser; flight->tread = going; flight->length = run;
	const Frame xz = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	const Polygon side = { { 0, 0 }, { (plate - riser) / slope, 0 }, { run, run * slope + riser - plate }, { run, run * slope + riser + 60 }, { 0, riser + 60 } };		// it stands on the floor
	PartDef* stringer = a.part(Kind::STRINGER, "Stringer 380 x 40", "flat steel, welded", "S355J2", "dark frame", { a.extrude(a.polygon(side), xz, 40) });
	stringer->length = run / std::cos(std::atan(slope));
	std::vector<Body> glass;
	for (int i = 0; i < 4; ++i)
	{
		const double u0 = i * run / 4 + 5, u1 = (i + 1) * run / 4 - 5;
		glass.push_back(a.extrude(a.polygon({ { u0, u0 * slope + riser + 60 }, { u1, u1 * slope + riser + 60 }, { u1, u1 * slope + riser + 1000 }, { u0, u0 * slope + riser + 1000 } }), xz, 16, "glass balustrade"));
	}
	glass.push_back(a.tube({ { 20, -8, 20 * slope + riser + 1010 }, { run - 30, -8, (run - 30) * slope + riser + 1010 } }, 21, "bronze"));
	PartDef* railing = a.part(Kind::RAILING, "Glass balustrade of the stair", "laminated glass 2 x 8 mm, handrail 42 mm", "Laminated glass", "glass balustrade", glass);
	railing->length = run; railing->height = 1000;
	const Frame first = frameAt(end, s.y0 + 40 + width, z(level)).turned(180), second = frameAt(end - run, s.y1 - 40 - width, z(level) + n * riser);
	for (const Frame& f0 : { first, second })
	{
		a.place(flight, f0, stair);
		a.place(stringer, f0.at(0, 40, 0), stair);
		a.place(stringer, f0.at(0, width, 0), stair);
		a.place(railing, f0.at(0, 28, 0), stair);
		a.place(railing, f0.at(0, width - 12, 0), stair);
	}
	const double depth = s.y1 - s.y0 - 80;
	PartDef* deck = a.part(Kind::LANDING, "Landing of the main stair", "steel frame with oak floor", "S355J2", "oak", { a.box(0, 0, -50, landing - 2, depth, 0, "oak"), a.box(0, 0, -320, landing - 2, depth, -50, "dark frame") });
	deck->width = 320;
	const Frame middle = frameAt(s.x0 + 10, s.y0 + 40, z(level) + n * riser);
	a.place(deck, middle, stair);
	auto rail = [&](double l) { PartDef* r = a.part(Kind::RAILING, "Glass balustrade", "laminated glass 2 x 8 mm, clamped at the side, handrail 42 mm", "Laminated glass", "glass balustrade", { a.box(4, 0, 2, l - 4, 16, 1000, "glass balustrade"), a.tube({ { 2, 8, 1010 }, { l - 2, 8, 1010 } }, 21, "bronze") }); r->length = l; return r; };
	a.place(rail(landing - 60), middle.at(50, 12, 0), stair);
	a.place(rail(landing - 60), middle.at(50, depth - 28, 0), stair);
	a.place(rail(depth - 60), middle.at(40, 30, 0).turned(90), stair);
	PartDef* post = a.part(Kind::COLUMN, "Post CHS 168.3x10", "below the landing of the main stair", "S355J2", "dark frame", { a.extrude(a.ring(168.3, 148.3), Frame{}, n * riser - 320), a.box(-160, -160, 0, 160, 160, 20) });
	post->length = n * riser - 320;
	for (double y : { 500.0, depth - 500 }) { a.place(post, frameAt(middle.o.x + landing / 2, middle.o.y + y, z(level)), stair); }
}

void FitOut::groundFloor()
{
	const int level = L1;
	const double height = ceilingHeight(level), n_wall = SIDE_N.y(290), s_wall = SIDE_S.y(290), exit_y = STAIR_1_EXIT, exit_x = 15100, exit2_x = 25000, exit2_y = 26000, exit2_bridge = 28650, east = 31605, shop_y = 22500;
	const Polygon m = limit(MIDDLE_PART, 300);
	const Vec3 X = { 1, 0, 0 }, Y = { 0, 1, 0 };
	coreRooms(level);
	sanitaryRooms(level);
	// ---- rooms
	auto add_room = [&](const std::string& name, const std::string& use, int persons, const Polygon& limit, const std::vector<Rect>& rects, bool open)
	{
		for (const Region& r : inside(limit, rects, closed[level])) { room(level, name, use, r, persons, 0, open); persons = 0; }
	};
	auto whole_room = [&](const std::string& name, const std::string& use, const Polygon& p, bool open) { room(level, name, use, Region{ p, {} }, 0, 0, open); };
	add_room("Exit of stair 1", "Circulation", 0, m, { { HALL_WEST + 62.5, -INF, 13300, exit_y - 62.5 }, { 13300, -INF, exit_x - 35, 13100 } }, false);
	whole_room("Exit of stair 1", "Circulation", between(SIDE_N, FRONT_0 + 300, exit_x - 35, 300, 255), false);
	add_room("Exit of stair 2", "Circulation", 0, m, { { exit2_x + 35, 22900, east - 62.5, exit2_y - 35 }, { exit2_bridge + 35, exit2_y - 35, east - 62.5, INF } }, false);
	whole_room("Exit of stair 2", "Circulation", between(SIDE_S, exit2_bridge + 35, REAR_1 - 300, 300, 255), false);
	add_room("Lounge", "Public area", 20, m, { { -INF, -INF, HALL_WEST - 62.5, INF }, { HALL_WEST - 62.5, exit_y + 62.5, HALL_WEST, INF } }, true);
	add_room("Entrance hall", "Circulation", 40, m, { { HALL_WEST, exit_y + 62.5, 13300, INF }, { 13300, 22900, exit2_x - 35, INF }, { exit2_x - 35, exit2_y + 35, exit2_bridge - 35, INF } }, true);
	whole_room("Entrance hall", "Circulation", between(SIDE_S, FRONT_0 + 300, exit2_bridge - 35, 300, 255), true);
	add_room("Northern hall", "Circulation", 20, m, { { exit_x + 35, -INF, INF, 13300 }, { WC_BLOCK.x1, 13300, INF, shop_y - 62.5 } }, true);
	whole_room("Northern hall", "Circulation", between(SIDE_N, exit_x + 35, REAR_1 - 300, 300, 255), true);
	add_room("Shop", "Shop", 6, m, { { east + 62.5, 22900, INF, INF }, { WC_BLOCK.x1, shop_y + 62.5, INF, 22900 } }, true);
	const FacadeEdge &wing_upper = facadeAt(level, { 39500, -5000 }, Y), &wing_lower = facadeAt(level, { 39500, -5000 }, -Y);
	const double k0 = jointNear(wing_upper, 38900), k1 = jointNear(wing_lower, k0), ky = -5500;
	add_room("Restaurant", "Restaurant", 90, limit(NORTHERN, 300), { { -INF, -INF, INF, INF } }, true);
	add_room("Restaurant", "Restaurant", 40, limit(WING_NORTH, 300), { { -INF, ky, k0 - 62.5, INF }, { -INF, -INF, k1 - 62.5, ky } }, true);
	add_room("Kitchen", "Kitchen", 8, limit(WING_NORTH, 300), { { k0 + 62.5, ky, INF, INF }, { k1 + 62.5, -INF, INF, ky } }, false);
	add_room("Gallery", "Exhibition", 60, limit(SOUTHERN, 300), { { -INF, -INF, INF, INF } }, true);
	add_room("Book shop", "Shop", 12, limit(WING_SOUTH, 300), { { 31655, -INF, INF, INF } }, true);
	place();

	// ---- walls
	fireWall(level, { HALL_WEST, exit_y + 62.5 }, { HALL_WEST, -1e6 }, WallType::FIRE, {}, true);
	fireWall(level, { 13300, exit_y }, { HALL_WEST + 62.5, exit_y }, WallType::FIRE, { { 960, DoorType::GLASS, FIRE_DOOR, 1110 } });
	fireWall(level, { exit_x, 13100 }, { exit_x, n_wall + 35 }, WallType::FIRE_GLASS, { { 2500, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } }, false, { { 1500, 1e5 } });
	fireWall(level, { 13640, n_wall }, { REAR - BRIDGE_END, n_wall }, WallType::FIRE_GLASS, { { 5860, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 }, { 13360, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } }, false, { { -1, 280 }, { 2450, 15280 }, { 17380, 1e5 } });
	fireWall(level, { 13640, s_wall }, { 31370, s_wall }, WallType::FIRE_GLASS, { { 1360, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 }, { 7360, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 }, { 16360, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, false, { { -1, 280 }, { 2450, 15280 }, { 17380, 1e5 } });
	fireWall(level, { exit2_x, 22900 }, { exit2_x, exit2_y + 35 }, WallType::FIRE_GLASS);
	fireWall(level, { exit2_x + 35, exit2_y }, { exit2_bridge + 35, exit2_y }, WallType::FIRE_GLASS, { { 1800, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1810 } });
	fireWall(level, { exit2_bridge, exit2_y + 35 }, { exit2_bridge, s_wall - 35 }, WallType::FIRE_GLASS, {}, false, { { 1250, 1750 }, { s_wall - exit2_y - 370, 1e5 } });
	fireWall(level, { east, 22900 }, { east, 1e6 }, WallType::FIRE, {}, true);
	auto returnPanel = [&](double x0, double y0, double x1, double y1)		// between a fire wall and the mullion behind which it ends
	{
		PartDef* part = a.part(Kind::PARTITION, "Facade connection 60", "sound and fire insulated panel between a wall and a mullion", "Gypsum board", "dark frame", { a.box(0, 0, 0, x1 - x0, y1 - y0, height - 2) });
		part->length = y1 - y0;
		part->width = x1 - x0;
		part->height = height - 2;
		a.place(part, frameAt(x0, y0, z(level)), t.storey[level]);
	};
	returnPanel(13640, n_wall + 37, 13692, 3763);
	returnPanel(31245, n_wall + 37, 31303, 3988);
	returnPanel(13640, 31897, 13692, s_wall - 37);
	returnPanel(31312, 31897, 31370, s_wall - 37);
	wallToGlass(level, { WC_BLOCK.x1 + 2, shop_y }, X, WallType::GLASS, { { 850, DoorType::GLASS, "" } });
	wallToGlass(level, { k0, ky + 63 }, Y, WallType::PLASTER, { { 2000, DoorType::TIMBER_DOUBLE, "", 1610 } });
	wallToGlass(level, { k1, ky - 63 }, -Y, WallType::PLASTER);
	wall(level, { std::min(k0, k1) - 62.5, ky }, { std::max(k0, k1) + 62.5, ky }, WallType::PLASTER);
	wallToGlass(level, { WING_WALL, 35800 }, -Y, WallType::GLASS, { { 1900, DoorType::GLASS_DOUBLE, "", 1610 } });
	wallToGlass(level, { WING_WALL, 35800 }, Y, WallType::GLASS);

	// ---- floors
	const Polygon mf = limit(MIDDLE_PART, 310);
	stoneFloor(level, mf, { { -INF, -INF, INF, 13097 }, { -INF, 13097, 13297, INF }, { 13297, 22903, INF, INF }, { CORE_1.x1 + 3, 13097, INF, 22903 } }, "Granite", "granite mid");
	stoneFloor(level, between(SIDE_N, FRONT_0 + 310, REAR_1 - 310, 310, 290), { { -INF, -INF, INF, INF } }, "Granite", "granite mid");
	stoneFloor(level, between(SIDE_S, FRONT_0 + 310, REAR_1 - 310, 310, 290), { { -INF, -INF, INF, INF } }, "Granite", "granite mid");
	stoneFloor(level, limit(NORTHERN, 310), { { -INF, -INF, INF, n_wall } }, "Terrazzo", "terrazzo");
	const double kf = k1 > k0 ? -64 : 64, kw = 64;		// both floors end at the walls of the kitchen
	stoneFloor(level, limit(WING_NORTH, 310), { { REAR - 310, ky + kf, k0 - kw, INF }, { REAR - 310, -INF, k1 - kw, ky + kf } }, "Terrazzo", "terrazzo");
	stoneFloor(level, limit(WING_NORTH, 310), { { k0 + kw, ky - kf, INF, INF }, { k1 + kw, -INF, INF, ky - kf } }, "Ceramic", "tile dark");
	stoneFloor(level, limit(SOUTHERN, 310), { { -INF, s_wall, INF, INF } }, "Oak", "oak");
	stoneFloor(level, limit(WING_SOUTH, 310), { { REAR - 310, -INF, INF, INF } }, "Oak", "oak");

	// ---- ceilings, all at the same height
	shardCeiling(level, SIDE_N);
	shardCeiling(level, SIDE_S);
	wingCeiling(level);
	middleCeiling(level);
	const Polygon area = limit(MIDDLE_PART, FACADE_GAP), inner = offsetPolygon(MIDDLE.outline, { FACADE_GAP + STRIP });
	const Rect& s = MAIN_STAIR;
	rafts(level, clipRect(inner, { -INF, -INF, s.x0 - 18, INF }), 16500);
	for (bool upper : { false, true })
	{
		const double y = upper ? s.y1 + 700 : s.y0 - 700;
		for (double x : { 3000.0, 6300.0 }) { if (contains(offsetPolygon(inner, { 60 }), x, y)) { add(level, InCeiling::SPRINKLER, x, y); } }
		for (double x : { 4600.0, 7600.0 }) { if (contains(offsetPolygon(inner, { 110 }), x, y)) { add(level, InCeiling::LIGHT, x, y); } }
		panels(level, clipRect(inner, upper ? Rect{ s.x0 - 16, s.y1 + 18, 8230, INF } : Rect{ s.x0 - 16, -INF, 8230, s.y0 - 18 }), whole(), height, false);
	}
	add(level, InCeiling::SPRINKLER, 7550, 18000);
	panels(level, rect(s.x1 + 18, s.y0 - 16, 8230, s.y1 + 16), whole(), height, false);
	// lining of the opening above the main stair
	auto lining = [&](const Frame& f0, double l)
	{
		const double top = slabTop(L2) - 2;
		PartDef* board = a.part(Kind::WALL_LINING, "Lining of the stair opening", "plasterboard on the edge of the floor", "Gypsum board", "white", { a.box(0, 2, 0, l, 17, top - height + 20) });
		board->width = 15;
		a.place(board, f0, t.storey[level]);
	};
	lining(frameAt(s.x0, s.y0, height - 20), s.x1 - s.x0);
	lining(frameAt(s.x1, s.y1, height - 20).turned(180), s.x1 - s.x0);
	lining(frameAt(s.x1, s.y0 + 19, height - 20).turned(90), 17990 - s.y0 - 19);
	lining(frameAt(s.x0, s.y1 - 19, height - 20).turned(-90), s.y1 - s.y0 - 38);
	// hall
	auto part = [&](double x0, double y0, double x1, double y1) { return clipRect(area, { x0, y0, x1, y1 }); };
	auto lamps = [&](double y, std::initializer_list<double> xs) { for (double x : xs) { add(level, InCeiling::LIGHT, x, y); } };
	auto heads = [&](double y, std::initializer_list<double> xs) { for (double x : xs) { add(level, InCeiling::SPRINKLER, x, y); } };
	auto air = [&](AirOutlet::Where where, double x0, double x1) { for (const AirOutlet& o : airOutlets(level)) { if (o.where == where && o.x > x0 && o.x < x1) { add(level, InCeiling::SUPPLY, o.x, o.y); } } };
	auto fascia = [&](const Pt& from, const Pt& to)		// at the glass roofs, below the edge beams. The ceiling is on the left side
	{
		const double l = std::hypot(to.x - from.x, to.y - from.y);
		const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
		PartDef* board = a.part(Kind::CEILING, "Bulkhead", "vertical plasterboard at the edge of the ceiling below the glass roof", "Gypsum board", "white", { a.box(0, -16, -20, l, -1, t.steel(L2) - z(level) - EDGE_BEAM - 5 - height) });
		board->width = 15;
		a.place(board, Frame{ { from.x, from.y, z(level) + height }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, t.storey[level]);
	};
	heads(HALL_SPRINKLER, { 12000, 14300 });
	lamps(HALL_SPRINKLER, { 13200 });
	panels(level, part(HALL_WEST + 66, -INF, exit_x - 38, 13090), whole(), height, false);
	for (double y : { 14420.0, 16500.0 }) { add(level, InCeiling::SPRINKLER, 12300, y); }
	for (double y : { 13600.0, 15460.0, 17500.0 }) { add(level, InCeiling::LIGHT, 12300, y); }
	panels(level, rect(HALL_WEST + 66, 13093, 13290, exit_y - 66), whole(), height, false);
	const Grid grid = { 750, 1500, 13090, 1310 };
	air(AirOutlet::HALL_N, 0, INF);
	heads(HALL_SPRINKLER, { 16400, 18600, 21000, 24000, 27000 });
	heads(9815, { 24000, 27000 });
	lamps(HALL_SPRINKLER, { 19500, 22500, 25500 });
	lamps(11125, { 19500, 22500, 25500 });
	panels(level, part(exit_x + 38, -INF, 28000, 13090), grid, height, true);
	for (double y : { HALL_SPRINKLER, 9815.0 }) { add(level, InCeiling::SPRINKLER, 29850, y); }
	add(level, InCeiling::EXTRACT, DUCT_X_2, 9815);
	lamps(11125, { 28750, 30500 });
	lamps(8505, { 30500 });
	panels(level, part(28000, -INF, 31000, 13090), { 28000, 1500, 13090, 1310 }, height, true);
	panels(level, part(31003, -INF, 31703, 13090), whole(), height, false);
	for (double y : { HALL_SPRINKLER, 9000.0 }) { heads(y, { 33000, 36965 }); }
	lamps(HALL_SPRINKLER, { 34000, 35500 });
	lamps(10600, { 33000, 35500, 37000 });
	panels(level, part(31703, -INF, INF, 13290), whole(), height, false);
	for (double y : { 15000.0, 18000.0, 21000.0 }) { add(level, InCeiling::SPRINKLER, 36965, y); }
	for (double y : { 14200.0, 16300.0, 22000.0 }) { add(level, InCeiling::LIGHT, 36965, y); }
	add(level, InCeiling::SUPPLY, 36750, 19900);
	panels(level, rect(WC_BLOCK.x1 + 10, 13293, 37820, shop_y - 53), { WC_BLOCK.x1 + 10, 37820 - WC_BLOCK.x1 - 10, 13293, (22707.0 - 13293) / 5 }, height, true);
	heads(27000, { 33300 });
	heads(27150, { 36500 });
	heads(24750, { 33300, 36300 });
	lamps(25600, { 32600, 34800, 37000 });
	lamps(28400, { 34800, 37000 });
	panels(level, part(east + 66, 22910, INF, INF), whole(), height, false);
	panels(level, rect(WC_BLOCK.x1 + 10, shop_y + 53, 37820, 22907), whole(), height, false);
	for (double y : { 19550.0, 21580.0 }) { add(level, InCeiling::SPRINKLER, 12300, y); }
	for (double y : { 18700.0, 20620.0, 22450.0 }) { add(level, InCeiling::LIGHT, 12300, y); }
	panels(level, rect(HALL_WEST - 60, exit_y + 66, 13290, 22907), whole(), height, false);
	const double y_s = 36000 - HALL_SPRINKLER;
	air(AirOutlet::HALL_S, 0, exit2_x);
	heads(y_s, { 12000, 15000, 18000, 20900, 23500 });
	lamps(y_s, { 13500, 16500, 19500, 22500 });
	lamps(24875, { 19500, 22500 });
	panels(level, part(HALL_WEST - 60, 22910, exit2_x - 38, INF), { 750, 1500, 22910, 1310 }, height, true);
	add(level, InCeiling::LIGHT, 26300, 26450);
	add(level, InCeiling::SPRINKLER, 27100, 26300);
	panels(level, part(exit2_x - 35, exit2_y + 38, exit2_bridge - 38, INF), whole(), height, false);
	air(AirOutlet::HALL_S, exit2_x, INF);
	heads(y_s, { 26500, 29850 });
	lamps(y_s, { 25600, 28400, 31000 });
	add(level, InCeiling::EXTRACT, DUCT_X_1, 24700);
	panels(level, rect(exit2_x + 38, 22910, east - 66, exit2_y - 38), whole(), height, false);
	add(level, InCeiling::SPRINKLER, 29850, 26185);
	panels(level, part(exit2_bridge + 38, exit2_y - 35, east - 66, INF), whole(), height, false);
	// bridges
	struct Bridge { const Side& s; double x0, x1; };
	for (const Bridge& b : { Bridge{ SIDE_N, FRONT_0 + FACADE_GAP, exit_x - 38 }, { SIDE_N, exit_x + 38, FRONT_1 - FACADE_GAP }, { SIDE_N, REAR_0 + FACADE_GAP, REAR_1 - FACADE_GAP }, { SIDE_S, FRONT_0 + FACADE_GAP, FRONT_1 - FACADE_GAP }, { SIDE_S, exit2_bridge + 38, REAR_1 - FACADE_GAP } })
	{
		const Polygon p = between(b.s, b.x0, b.x1, FACADE_GAP, 252);
		const double line = b.x0 > 20000 ? 29850 : b.x0 > exit_x ? 15810 : 14415;
		for (int i = 0; i < 6; ++i)
		{
			const double y = b.s.y(252 - 700 - 1400 * i);
			if (free(p, line, y, 110)) { add(level, i % 2 == 0 ? InCeiling::SPRINKLER : InCeiling::LIGHT, line, y); }
		}
		panels(level, p, whole(), height, false);
	}
	for (const Side& side : { SIDE_N, SIDE_S })
	{
		// edges of the ceilings below the glass roofs
		const Polygon p = between(side, FRONT_1 - FACADE_GAP, side.south ? exit2_bridge - 38 : REAR_0 + FACADE_GAP, FACADE_GAP, 252);
		side.south ? fascia(p[1], { p[0].x + 8, p[0].y + 8 * 12000 / 52650.0 }) : fascia({ p[3].x + 8, p[3].y - 8 * 12000 / 52650.0 }, p[2]);
		if (side.south) { fascia({ p[0].x, p[0].y + 40 }, p[3]); }
		else { fascia({ p[2].x, p[2].y - 40 }, p[1]); fascia(p[0], { p[3].x, p[3].y - 40 }); }
	}

	// ---- hall and lounge
	foldedStair(level);
	std::vector<Polygon> areas = { limit(MIDDLE_PART, 370), limit(NORTHERN, 370), limit(SOUTHERN, 370), limit(WING_NORTH, 370), limit(WING_SOUTH, 370) };
	for (const Side& side : { SIDE_N, SIDE_S }) { areas.push_back(between(side, FRONT_0 + 370, REAR_1 - 370, 370, 400)); }
	closed[level].push_back({ s.x0 - 100, s.y0 - 100, s.x1 + 1700, s.y1 + 100 });
	beginFurniture(level, areas);
	const Frame desk = at(level, 21000, 28300, -90);
	block(Rect{ 19200, 25600, 22800, 31000 });
	put(f.receptionDesk(), level, desk);
	for (double y : { 27550.0, 29150.0 }) { put(f.taskChair(), level, at(level, 21950, y, 90 + random.between(-15, 15))); }
	auto bench = [&](double x, double y, double angle) { tryPut(f.bench(2200), level, at(level, x, y, angle), -1150, -400, 1150, 400); };
	auto plant = [&](double x, double y) { const int kind = random.below(3); tryPut(f.plant(kind), level, at(level, x, y), -420, -420, 420, 420); };
	for (double x : { 19000.0, 22500.0, 26000.0 }) { bench(x, 9200 - (x - 19000) * 0.228, -12.8); bench(x, 28900 + (x - 19000) * 0.12, 0); }
	for (const Pt& p : { Pt{ 17300, 10000 }, { 20700, 9100 }, { 24300, 8200 }, { 27600, 7600 }, { 18000, 4600 }, { 24000, 4600 }, { 17300, 27400 }, { 20600, 28800 }, { 24300, 29300 }, { 27400, 30800 }, { 17300, 31000 }, { 13900, 24000 } }) { plant(p.x, p.y); }
	for (const Pt& p : { Pt{ 33900, 10900 }, Pt{ 34500, 9000 } }) { if (fits(at(level, p.x, p.y), -1800, -1320, 1800, 1400)) { lounge(level, at(level, p.x, p.y), 1); } }
	const FacadeEdge &west_n = facadeAt(level, { 0, 17000 }, -Y), &west_s = facadeAt(level, { 0, 19000 }, Y);
	auto s_of = [](const FacadeEdge& e, double x) { return (x - e.f.o.x) / e.f.x.x; };
	auto fill = [&](const FacadeEdge& e, double x0, double x1, int variant) { const double u = s_of(e, x0), v = s_of(e, x1); seats(level, e, std::min(u, v), std::max(u, v), variant); };
	fill(west_n, -8000, 10500, 0);
	fill(west_s, -8000, 10500, 0);
	// shop
	put(f.counter(2400, 700, 1100, "oak", "white"), level, at(level, 34000, 23800));
	block(Rect{ 32700, 22900, 35300, 24800 });
	for (double y : { 25900.0, 27700.0 }) { for (double x : { 33600.0, 36200.0 }) { if (fits(at(level, x, y), -1200, -500, 1200, 500)) { put(f.bookShelf(1800, 300 + static_cast<int>(x + y) % 7), level, at(level, x, y - 175)); put(f.bookShelf(1800, 310 + static_cast<int>(x + y) % 5), level, at(level, x, y + 175, 180)); } } }
	// ---- restaurant: bar between the columns, tables along the glass
	{
		const Frame bar = at(level, 25800, 900);
		fits(bar, -3000, -2900, 3000, 700);
		put(f.pantry(4800), level, bar);
		put(f.counter(4800, 800, 1100, "oak", "granite polished"), level, bar.at(0, -1750, 0));
		for (double u : { -1500.0, -600.0 }) { put(f.coffeeMachine(), level, bar.at(u, -1700, 1100).turned(180)); }
		for (double u : { -1900.0, -700.0, 500.0, 1700.0 })
		{
			put(f.stool(740, "leather"), level, bar.at(u, -2500, 0));
		}
		for (double u : { -1050.0, 450.0, 1950.0 }) { a.assign(t.system(Flow::LIGHTING, level), put(f.pendant(2100), level, bar.at(u, -1750, height))); }
		block(SIDE_N.rect(13000, 31000, 0, 1500));		// way along the hall
		tables(level, { 3000, -8000, 37600, 1400 }, 2350, "oak");
		// kitchen
		for (double x : { 42300.0, 45600.0 })
		{
			for (double y : { -9300.0, -7400.0 }) { if (fits(at(level, x, y), -1300, -450, 1300, 450)) { put(f.counter(2400, 800, 900, "stainless", "stainless"), level, at(level, x, y)); } }
		}
		if (fits(at(level, 43500, -4400, -13), -2700, -900, 2700, 450)) { put(f.pantry(4800), level, at(level, 43500, -4400, -13)); }
		for (double y : { -6400.0, -5200.0 }) { if (fits(at(level, 40200, y, 90), -500, -300, 500, 300)) { put(f.locker(2), level, at(level, 40200, y, 90)); } }
	}
	// ---- gallery: movable boards, and a model of the three shards
	const char* const pictures[] = { "fabric petrol", "fabric rust", "fabric mustard", "graphite", "leaf dark", "limestone" };
	int number = 0;
	for (const auto& [px, py, angle] : { std::make_tuple(11500.0, 34000.0, 0.0), std::make_tuple(18500.0, 35600.0, 20.0), std::make_tuple(18800.0, 38000.0, 20.0), std::make_tuple(25500.0, 36200.0, 90.0), std::make_tuple(26800.0, 39700.0, 20.0) })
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
		if (fits(at(level, px, py, angle), -1600, -300, 1600, 300)) { put(a.part(Kind::FURNITURE, "Exhibition board", "3.0 x 2.6 m, movable", "Gypsum board", "white", board), level, at(level, px, py, angle)); }
	}
	{
		auto scaled = [](const Polygon& p) { Polygon q; for (const Pt& v : p) { q.push_back({ std::round((v.x - 14000) / 10) / 10, std::round((v.y - 18000) / 10) / 10 }); } return q; };
		std::vector<Body> bodies = { a.box(-300, -290, 0, 270, 290, 880, "white"), a.box(-330, -320, 880, 300, 320, 900, "oak") };
		for (const Shard* shard : { &NORTH_SHARD, &MIDDLE, &SOUTH_SHARD }) { bodies.push_back(a.extrude(a.polygon(scaled(shard->outline)), frameAt(0, 0, 900), std::round(floorLevel(shard->top) / 100), "glass dark")); }
		PartDef* model = a.part(Kind::FURNITURE, "Model of the shards 1:100", "acrylic glass on an oak plinth", "Oak", "oak", bodies);
		tryPut(model, level, at(level, 13500, 36000), -900, -900, 900, 900);
	}
	for (const Pt& p : { Pt{ 9500, 34300 }, { 21800, 40800 }, { 29000, 42500 }, { 30500, 36000 }, { 20500, 33200 } }) { plant(p.x, p.y); }
	bench(23800, 34600, 0);
	bench(28800, 35800, 90);
	// book shop
	for (double x : { 34400.0, 37300.0, 40200.0 }) { for (double y : { 36100.0, 33300.0 }) { if (fits(at(level, x, y), -1250, -650, 1250, 650)) { put(f.bookShelf(1800, 320 + static_cast<int>(x) % 7), level, at(level, x, y - 175)); put(f.bookShelf(1800, 330 + static_cast<int>(x) % 5), level, at(level, x, y + 175, 180)); } } }
	tryPut(f.counter(2400, 700, 1100, "oak", "white"), level, at(level, 42500, 36300, -90), -1300, -900, 1300, 900);
	plant(32700, 38500);
	plant(43500, 32700);
}

// ---- conference floor ---------------------------------------------------------------------------------------------
void FitOut::conferenceFloor()
{
	const int level = L2;
	const double front = ZONE + 50;
	hall(level);
	sharpEnd(level, "Foyer", "Foyer", 40);
	closed[level].push_back(MAIN_STAIR);
	struct Group { Side s; std::vector<double> joints; };
	std::vector<Group> groups = { { SIDE_N, {} }, { SIDE_S, {} } };
	int number = 1;
	for (Group& g : groups)
	{
		const Side& s = g.s;
		const FacadeEdge& glass = facadeAt(level, { 20000, s.y(3000) }, { 0, s.out(), 0 });
		g.joints = { jointNear(glass, s.south ? 16800 : 15950) };
		for (int more : { 4, 8 }) { g.joints.push_back(jointNear(glass, g.joints[0], more)); }
		for (size_t i = 0; i < 2; ++i)
		{
			const Rect r = s.rect(g.joints[i] + 50, g.joints[i + 1] - 50, front + 25, INF);
			room(level, fmt("Conference room %d", number++), "Conference", inside(limit(s.south ? SOUTHERN : NORTHERN, 300), { r }, {}).front(), 12, 0, true);
			closed[level].push_back(s.rect(g.joints[i] - 50, g.joints[i + 1] + 50, front - 25, INF));
		}
		openRoom(level, s.south ? SOUTHERN : NORTHERN, s.south ? "Foyer south" : "Foyer north", "Foyer", 40, { { -INF, -INF, INF, INF } }, 0, true);
	}
	openRoom(level, WING_NORTH, "Foyer north", "Foyer", 40, { { -INF, -INF, INF, INF } }, 0, true);
	openRoom(level, WING_SOUTH, "Auditorium", "Conference", 60, { { 31655, -INF, INF, INF } }, 0, true);
	place();
	for (const Group& g : groups)
	{
		const Side& s = g.s;
		const Polygon floor = limit(s.south ? SOUTHERN : NORTHERN, SLAB_EDGE + 6);
		raisedFloor(level, floor, { s.rect(-INF, INF, 0, ZONE) }, "carpet sand");
		raisedFloor(level, floor, { s.rect(-INF, INF, ZONE, INF) }, "carpet blue");
		raisedFloor(level, limit(s.south ? WING_SOUTH : WING_NORTH, SLAB_EDGE + 6), { { -INF, -INF, INF, INF } }, "carpet blue");
		shardCeiling(level, s);
		for (double x : g.joints) { wallToGlass(level, { x, s.y(front + 26) }, { 0, s.out(), 0 }, WallType::ACOUSTIC); }
		for (size_t i = 0; i < 2; ++i)
		{
			const double x0 = g.joints[i], x1 = g.joints[i + 1], w = x1 - x0;
			wall(level, { x0 - (i == 0 ? 50 : 0), s.y(front) }, { x1 + (i == 1 ? 50 : 0), s.y(front) }, WallType::GLASS, { { w - 1200, DoorType::GLASS_DOUBLE, "", 1610 } });
			const bool large = i == 1 && !s.south;		// a column stands in the southern room
			const Frame desk = at(level, (x0 + x1) / 2 + (s.south && i == 1 ? 350 : -250), s.y(front + (i == 0 ? 1650 : 2300)));
			put(f.table(large ? 3600 : 3000, 1200, 740, i ? "oak" : "white", true), level, desk);
			chairs(level, desk, large ? 3300 : 2700, 1200, i ? "leather" : "fabric petrol", true);
			put(f.display(2000, 1500), level, at(level, x0 + 52, s.y(front + 1500), 90));
		}
	}
	wingCeiling(level);
	const double low = SIDE_S.y(ZONE);		// its first part is below the lower ceiling
	wallToGlass(level, { WING_WALL, low }, { 0, -1, 0 }, WallType::ACOUSTIC, { { 1600, DoorType::TIMBER_DOUBLE, "", 1610 } }, SPINE - 2);
	wall_notches = { { -1, SPINE - 2, 19, 2 * STOREY } };
	wallToGlass(level, { WING_WALL, low }, { 0, 1, 0 }, WallType::ACOUSTIC);
	wall_notches.clear();
	// ---- at the end of the main stair
	const Rect& s = MAIN_STAIR;
	const double half = 17990;
	PartDef* profile = a.part(Kind::WALL_LINING, "Edge profile", "steel plate at the edge of the raised floor", "S355J2", "dark frame", { a.box(-7, 0, -BUILD_UP + 2, -1, s.y1 - half, 0) });
	profile->width = 6;
	a.place(profile, frameAt(s.x1, half, z(level)), t.storey[level]);
	balustrade(level, { s.x1, s.y0 }, { s.x0 + 2, s.y0 });
	balustrade(level, { s.x0, s.y0 - 60 }, { s.x0, s.y1 + 60 });
	balustrade(level, { s.x0 + 2, s.y1 }, { s.x1, s.y1 });
	balustrade(level, { s.x1, half }, { s.x1, s.y0 });

	// ---- furniture
	closed[level].push_back({ s.x0 - 100, s.y0 - 100, s.x1 + 1700, s.y1 + 100 });
	beginFurniture(level, parts(level, 370));
	const Frame counter = at(level, 27500, SIDE_N.y(front + 1900));
	if (fits(counter, -100, -1500, 3300, 1300)) { put(f.pantry(3000), level, counter.at(1650, 900, 0)); put(f.counter(3000, 700, 1100, "oak", "granite polished"), level, counter.at(1650, -900, 0)); }
	for (const Side& side : { SIDE_N, SIDE_S }) { block(side.rect(side.start() - 3000, REAR, 2600, 3750)); for (double x : { FRONT_0, REAR_0 }) { block(side.rect(x, x + 3000, -20000, 2600)); } }
	auto s_of = [](const FacadeEdge& e, double x) { return (x - e.f.o.x) / e.f.x.x; };
	auto fill = [&](const FacadeEdge& e, double x0, double x1, int variant) { const double u = s_of(e, x0), v = s_of(e, x1); seats(level, e, std::min(u, v), std::max(u, v), variant); };
	fill(facadeAt(level, { 0, 17000 }, { 0, -1, 0 }), -9000, 11000, 0);
	fill(facadeAt(level, { 0, 19000 }, { 0, 1, 0 }), -9000, 11000, 2);
	fill(facadeAt(level, { 20000, 0 }, { 0, -1, 0 }), -3000, 14500, 1);
	fill(facadeAt(level, { 40000, -8000 }, { 0, -1, 0 }), 28000, 45500, 0);
	fill(facadeAt(level, { 40000, -4000 }, { 0, 1, 0 }), 32000, 48000, 1);
	fill(facadeAt(level, { 20000, 33000 }, { 0, 1, 0 }), 5000, 17500, 1);
	for (const Side& side : { SIDE_N, SIDE_S }) { for (double x = 2000; x < 31000; x += 500) { if (fits(at(level, x, side.y(1400)), -1500, -900, 1500, 900)) { highTable(level, at(level, x, side.y(1400)), false); } } }
	// auditorium: rows with the view to the screen in the east
	int persons = 0;
	for (int row = 0; row < 9; ++row)
	{
		for (int i = 0; i < 13; ++i)
		{
			const Frame seat = at(level, 40300 - 950.0 * row, 32750 + 600.0 * i, -90);
			if (i == 4 || !fits(seat, -290, -400, 290, 400)) { continue; }
			put(f.visitorChair("fabric petrol"), level, seat);
			++persons;
		}
	}
	tryPut(f.lectern(), level, at(level, 42300, 36800, 90), -400, -400, 400, 400);
	put(f.display(3600, 1500), level, at(level, 44500 - 460, 34900, -90));
	std::printf("Conference floor: %d seats in the auditorium\n", persons);
}

// ---- cafeteria beside the terrace on the southern shard -----------------------------------------------------------
void FitOut::cafeteria()
{
	const int level = L18;
	hall(level);
	sharpEnd(level, "Cafeteria", "Cafe", 60);
	shard(level, SIDE_N, 2);
	place();
	beginFurniture(level, parts(level, 370));
	block(SIDE_N.rect(SIDE_N.start() - 3000, REAR, 2600, 3750));
	for (double x : { FRONT_0, REAR_0 }) { block(SIDE_N.rect(x, x + 3000, -20000, 1700)); block(Rect{ x, 22900, x + 3000, 27800 }); }
	block(Rect{ HALL_WEST, VESTIBULE_1.y1, 13300, 26000 });
	block(Rect{ WC_BLOCK.x1, 10000, 37800, 26000 });
	block(Rect{ HALL_WEST - 1700, 18700, HALL_WEST, 23700 });
	const Frame bar = at(level, 9000, 17500, 90);
	fits(bar, -2600, -1900, 2600, 1100);
	put(f.pantry(4200), level, at(level, HALL_WEST - 80 - 360, 15700, -90));
	block(Rect{ HALL_WEST - 900, 13500, HALL_WEST, 17900 });
	put(f.counter(4200, 800, 1100, "oak", "granite polished"), level, at(level, 9000, 15900, -90));
	block(Rect{ 8400, 13700, 9600, 18100 });
	for (double y : { 14800.0, 15700.0 }) { put(f.coffeeMachine(), level, at(level, 9050, y, 90).at(0, 0, 1100)); }
	for (double y : { 14700.0, 15500.0, 16300.0, 17100.0 }) { put(f.stool(740, "leather"), level, at(level, 8250, y)); }
	block(Rect{ 7700, 14000, 8500, 17700 });
	tables(level, { -9000, 15000, 11000, 22500 }, 2300, "oak");
	tables(level, { 17500, 24600, 27500, 27000 }, 2300, "oak");
	auto s_of = [](const FacadeEdge& e, double x) { return (x - e.f.o.x) / e.f.x.x; };
	const FacadeEdge& glass = facadeAt(level, { 20000, 0 }, { 0, -1, 0 });
	for (double distance : { 2150.0, 5800.0, 9400.0 }) { desks(level, glass, std::min(s_of(glass, 9000), s_of(glass, 31000)), std::max(s_of(glass, 9000), s_of(glass, 31000)), distance); }
	seats(level, glass, std::min(s_of(glass, -3000), s_of(glass, 31000)), std::max(s_of(glass, -3000), s_of(glass, 31000)), 1);
}

// ---- highest storey: sky lounge in the sharp end, plant behind it -------------------------------------------------
void FitOut::skyLounge()
{
	const int level = PLANT;
	const Vec3 Y = { 0, 1, 0 };
	const double n_x = jointNear(facadeAt(level, { 22500, 12000 }, -Y), 22800), s_x = jointNear(facadeAt(level, { 24000, 24000 }, Y), 24200);
	coreRooms(level);
	vestibule(level, VESTIBULE_1);
	vestibule(level, VESTIBULE_2);
	closed[level].push_back({ CORE_1.x1, 17000, 31950, 19000 });
	openRoom(level, MIDDLE_PART, "Sky lounge", "Public area", 80, { { -INF, -INF, 13300, INF }, { 13300, -INF, n_x - 75, 13100 }, { 13300, 22900, VESTIBULE_2.x0, VESTIBULE_2.y1 }, { 13300, VESTIBULE_2.y1, s_x - 75, INF } }, 0, true);
	closed[level].pop_back();
	const Polygon m = limit(MIDDLE_PART, 300);
	for (const Region& r : inside(m, { { n_x + 75, -INF, INF, 13100 }, { CORE_1.x1, 13100, INF, 22900 }, { VESTIBULE_2.x1, 22900, INF, INF }, { s_x + 75, VESTIBULE_2.y1, VESTIBULE_2.x1, INF } }, closed[level])) { room(level, "Ventilation plant", "Technical room", r, 0, 3150); }
	place();
	fireWall(level, { n_x, 13100 }, { n_x, -1e6 }, WallType::FIRE_120, { { 1300, DoorType::STEEL, "EI2 90-C5", 1010 } }, true);
	fireWall(level, { s_x, VESTIBULE_2.y1 }, { s_x, 1e6 }, WallType::FIRE_120, { { 650, DoorType::STEEL, "EI2 90-C5", 1010 } }, true);
	const Polygon floor = limit(MIDDLE_PART, SLAB_EDGE + 6);
	raisedFloor(level, floor, { { -INF, -INF, CORE_1.x0, INF }, { CORE_1.x0, -INF, n_x, CORE_1.y0 }, { CORE_1.x0, CORE_1.y1, VESTIBULE_2.x0, VESTIBULE_2.y1 }, { CORE_1.x0, VESTIBULE_2.y1, s_x, INF } }, "terrazzo");
	std::vector<Rect> pipes;
	for (const Vec3& h : SLAB_HOLES) { pipes.push_back({ h.x - h.z / 2 - 5, h.y - h.z / 2 - 5, h.x + h.z / 2 + 5, h.y + h.z / 2 + 5 }); }
	stoneFloor(level, limit(MIDDLE_PART, 310), { { n_x, -INF, INF, CORE_1.y0 }, { CORE_1.x1, CORE_1.y0, INF, CORE_1.y1 }, { VESTIBULE_2.x0, CORE_1.y1, INF, VESTIBULE_2.y1 }, { s_x, VESTIBULE_2.y1, INF, INF } }, "Screed", "screed", pipes);
	// ---- ceilings
	middleCeiling(level);
	const Polygon area = limit(MIDDLE_PART, FACADE_GAP);
	const double west = HALL_WEST - 44, y_s = 36000 - HALL_SPRINKLER;
	for (double x : { 13000.0, 15700.0, 18400.0, 21000.0 })
	{
		for (double y : { HALL_SPRINKLER, y_s }) { add(level, InCeiling::SPRINKLER, x, y); }
	}
	for (double x : { 14300.0, 17000.0, 19700.0 }) { add(level, InCeiling::LIGHT, x, HALL_SPRINKLER); add(level, InCeiling::LIGHT, x, 11500); }
	add(level, InCeiling::SUPPLY, LOUNGE_AIR, HALL_AIR);
	add(level, InCeiling::SPRINKLER, 22000, 10600);
	const std::vector<CeilingDevice> all = planned;
	planned.clear();
	auto only = [&](const Rect& r) { planned.clear(); for (const CeilingDevice& d : all) { if (r.contains(d.x, d.y)) { planned.push_back(d); } } };
	const Rect north = { west, 0, n_x - 80, 13090 };
	only(north);
	panels(level, clipRect(area, north), whole(), SPINE, false);
	const Rect ends = bounds(clipRect(area, { west - 2, 0, west - 1, 40000 }));
	bulkhead(level, { west - 2, 13090 }, { west - 2, ends.y0 });
	bulkhead(level, { west - 2, ends.y1 }, { west - 2, VESTIBULE_1.y1 + 2 });
	const Rect south = { west, 22910, VESTIBULE_2.x0 - 3, VESTIBULE_2.y1 }, rest = { west, VESTIBULE_2.y1 + 3, s_x - 80, 40000 };
	planned = {};
	for (const CeilingDevice& d : all) { if (d.y > 22000 && south.contains(d.x, d.y)) { planned.push_back(d); } }
	add(level, InCeiling::SPRINKLER, 23050, y_s);
	for (double x : { 14300.0, 17000.0, 19700.0, 22300.0 }) { add(level, InCeiling::LIGHT, x, y_s); }
	add(level, InCeiling::EXTRACT, LOUNGE_AIR, 23150);
	panels(level, clipRect(area, south), whole(), SPINE, false);
	add(level, InCeiling::SPRINKLER, 22600, 25650);
	panels(level, clipRect(area, rest), whole(), SPINE, false);
	add(level, InCeiling::SPRINKLER, 13000, 21555);
	for (double y : { 21200.0, 22500.0 }) { add(level, InCeiling::LIGHT, 12300, y); }
	panels(level, rect(west, VESTIBULE_1.y1 + 3, 13290, 22907), whole(), SPINE, false);
	// lamps in the plant, below the beams
	for (const Pt& p : { Pt{ 24300, 11800 }, { 27300, 11800 }, { 32000, 9000 }, { 32550, 13600 }, { 34500, 16500 }, { 34500, 19500 }, { 32550, 22400 }, { 27300, 27000 }, { 30300, 27000 }, { 32300, 27000 } }) { tubeLight(level, p.x, p.y, z(level) + 3148); }
	for (double y : { 9000.0, 13600.0, 16500.0, 19500.0, 22400.0, 27000.0 }) { tubeLight(level, 36800, y, z(level) + 3148); }
	// ---- furniture
	beginFurniture(level, { limit(MIDDLE_PART, 370) });
	block(Rect{ n_x - 80, 0, 40000, 13100 });
	block(Rect{ s_x - 80, 22900, 40000, 40000 });
	block(Rect{ HALL_WEST, VESTIBULE_1.y1, 13300, 24300 });
	block(Rect{ 18600, 22900, 25000, 26500 });
	const Frame bar = at(level, HALL_WEST - 560, 15900, -90);
	put(f.pantry(4200), level, bar);
	put(f.counter(4200, 800, 1100, "oak", "granite polished"), level, bar.at(0, -1700, 0));
	block(Rect{ 8000, 13600, HALL_WEST, 18100 });
	for (double u : { -1500.0, -500.0, 500.0, 1500.0 })
	{
		put(f.stool(740, "leather"), level, bar.at(u, -2450, 0));
	}
	put(f.coffeeMachine(), level, bar.at(1100, -1650, 1100).turned(180));
	const FacadeEdge &edge_n = facadeAt(level, { 0, 17000 }, -Y), &edge_s = facadeAt(level, { 0, 19000 }, Y);
	auto s_of = [](const FacadeEdge& e, double x) { return (x - e.f.o.x) / e.f.x.x; };
	auto fill = [&](const FacadeEdge& e, double x0, double x1, int variant) { const double u = s_of(e, x0), v = s_of(e, x1); seats(level, e, std::min(u, v), std::max(u, v), variant); };
	fill(edge_n, -9500, 21500, 0);
	fill(edge_s, -9500, 23000, 0);
	tables(level, { -9000, 16500, 10000, 19800 }, 2300, "oak");
}

// ---- basements ----------------------------------------------------------------------------------------------------
std::vector<Polygon> FitOut::basementParts(double distance)
{
	const double n = NORTH_SHARD.outline[0].y, s = SOUTH_SHARD.outline[0].y;
	std::vector<Polygon> parts = { { BASEMENT[0], BASEMENT[1], { REAR, n }, BASEMENT[11] }, { BASEMENT[11], { REAR, n }, { REAR, s }, BASEMENT[8], BASEMENT[9], BASEMENT[10] }, { BASEMENT[2], BASEMENT[3], BASEMENT[4], BASEMENT[5] }, { BASEMENT[8], { REAR, s }, BASEMENT[6], BASEMENT[7] } };
	for (Polygon& p : parts)
	{
		const Polygon whole = p;
		for (size_t i = 0; i < whole.size(); ++i)
		{
			const Pt &u = whole[i], &v = whole[(i + 1) % whole.size()];
			const double l = std::hypot(v.x - u.x, v.y - u.y), dx = (v.x - u.x) / l, dy = (v.y - u.y) / l;
			for (size_t k = 0; k < BASEMENT.size(); ++k)
			{
				const Pt &a = BASEMENT[k], &b = BASEMENT[(k + 1) % BASEMENT.size()];
				auto off = [&](const Pt& q) { return std::abs((q.x - u.x) * dy - (q.y - u.y) * dx); };
				auto along = [&](const Pt& q) { return (q.x - u.x) * dx + (q.y - u.y) * dy; };
				if (off(a) > 1 || off(b) > 1 || std::max(along(a), along(b)) < l / 2 || std::min(along(a), along(b)) > l / 2) { continue; }		// not the short pieces of wall at the corners of the rear part
				p = clip(p, { u.x - dy * distance, u.y + dx * distance }, { v.x - dy * distance, v.y + dx * distance }, true);
			}
		}
	}
	return parts;
}

void FitOut::basement(int level)
{
	const bool lower = level == B2;
	const double h = slabTop(level + 1) - (lower ? 350 : 400) - z(level) - 2, half = 87.5, inner = 402;
	const double wall_n = NORTH_SHARD.outline[0].y, wall_s = SOUTH_SHARD.outline[0].y, way_n = 10600, way_s = 25400, way_w = 10800, rear = REAR + 100, rear_n = lower ? 13000 : WC_BLOCK.y0 - half, rear_s = 22787.5;
	enum { BELOW_N, BELOW_M, BELOW_REAR, BELOW_S };
	coreRooms(level);
	if (!lower) { sanitaryRooms(level); }
	const Rect corner_n = { REAR - inner - 3, 0, REAR + 100, 4915 }, corner_s = { REAR - inner - 3, 31284, REAR + 100, 36000 };		// the basement walls at the corners of the rear part
	for (const Rect& r : { corner_n, corner_s }) { closed[level].push_back(r); }
	const std::vector<Polygon> limits = basementParts(inner + 3);
	auto add_room = [&](const char* name, const char* use, int part, const Rect& r) { for (const Region& q : inside(limits[part], { r }, closed[level])) { room(level, name, use, q, 0, h); } };
	const double n0 = 11250, n1 = 26250, m0 = 11250, m1 = 21000, s0 = 15000, s1 = 24000;
	const char* const technical = "Technical room", * const storage = "Storage";
	add_room(lower ? "Storage of the tenants" : "Data connection", lower ? storage : technical, BELOW_N, { -INF, -INF, n0 - half, wall_n - half });
	add_room(lower ? "Archive" : "Main electrical room", lower ? storage : technical, BELOW_N, { n0 + half, -INF, n1 - half, wall_n - half });
	add_room(lower ? "Archive" : "Emergency power", lower ? storage : technical, BELOW_N, { n1 + half, -INF, INF, wall_n - half });
	add_room(lower ? "Storage" : "Batteries", lower ? storage : technical, BELOW_M, { -INF, wall_n + half, m0 - half, way_n - half });
	add_room(lower ? "Heating plant" : "Heating connection", technical, BELOW_M, { m0 + half, wall_n + half, m1 - half, way_n - half });
	add_room(lower ? "Cooling plant" : "Workshop", technical, BELOW_M, { m1 + half, wall_n + half, rear - half, way_n - half });
	add_room(lower ? "Storage" : "Changing room", lower ? storage : "Changing room", BELOW_M, { -INF, way_n + half, way_w - half, way_s - half });
	add_room("Storage", storage, BELOW_M, { -INF, way_s + half, s0 - half, wall_s - half });
	add_room("Storage", storage, BELOW_M, { s0 + half, way_s + half, s1 - half, wall_s - half });
	add_room(lower ? "Storage" : "Cleaning equipment", storage, BELOW_M, { s1 + half, way_s + half, rear - half, wall_s - half });
	add_room(lower ? "Pressure boosting" : "Water connection", technical, BELOW_REAR, { rear + half, -INF, INF, rear_n - half });
	add_room(lower ? "Sprinkler centre" : "Waste collection", lower ? technical : storage, BELOW_REAR, { rear + half, rear_s + half, INF, INF });
	add_room(lower ? "Storage" : "Corridor of the toilets", lower ? storage : "Circulation", BELOW_REAR, { CORE_1.x1, rear_n + half, INF, rear_s - half });
	add_room(lower ? "Storage of the tenants" : "Bicycle parking", lower ? storage : "Bicycle parking", BELOW_S, { -INF, wall_s + half, INF, INF });
	add_room("Basement corridor", "Circulation", BELOW_M, { way_w + half, way_n + half, rear - half, way_s - half });
	place();

	// ---- floors
	std::vector<Rect> pipes;
	if (!lower) { for (const Vec3& p : BASEMENT_HOLES) { pipes.push_back({ p.x - p.z / 2, p.y - p.z / 2, p.x + p.z / 2, p.y + p.z / 2 }); } }
	for (const Polygon& p : basementParts(inner)) { stoneFloor(level, p, { { -INF, -INF, corner_n.x0 + 3, INF }, { corner_n.x0 + 3, corner_n.y1, INF, corner_s.y0 } }, "Screed", "screed", pipes); }

	// ---- walls of masonry. They end at the slanting basement walls
	const std::string fire = "EI2 90-C5";
	auto build = [&](const Pt& from, const Pt& to, const std::vector<DoorAt>& doors, const Cut* cut)
	{
		const Element e = wall(level, from, to, WallType::MASONRY, doors, h, cut);
		const double l = std::hypot(to.x - from.x, to.y - from.y);
		const Vec3 d = { (to.x - from.x) / l, (to.y - from.y) / l, 0 };
		if (e.valid()) { t.fireWalls.push_back({ level, e, Frame{ { from.x, from.y, z(level) }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, l, 2 * half, 0 }); }		// for the pipes
	};
	auto masonry = [&](const Pt& from, const Pt& to, const std::vector<DoorAt>& doors = {}) { build(from, to, doors, nullptr); };
	auto toWall = [&](const Pt& from, const Vec3& direction, const std::vector<DoorAt>& doors = {})
	{
		const FacadeEdge& e = facadeAt(level, from, direction);
		const Pt to = meet(e, from, direction, inner);
		const Cut cut = { { to.x, to.y, 0 }, -e.f.y };
		build(from, to, doors, std::abs(dot(direction, e.f.x)) > 0.002 ? &cut : nullptr);
	};
	const Vec3 X = { 1, 0, 0 }, Y = { 0, 1, 0 };
	masonry({ n0, wall_n }, { n1, wall_n }, { { 1750, DoorType::STEEL, fire, 1510 } });
	toWall({ n0, wall_n }, -X, { { 5000, DoorType::STEEL, fire, 1010 } });
	masonry({ n1, wall_n }, { REAR - inner, wall_n }, { { 1500, DoorType::STEEL, fire, 1510 } });
	for (double x : { n0, n1 }) { toWall({ x, wall_n - half }, -Y); }
	masonry({ way_w - half, way_n }, { rear - half, way_n }, { { 5500, DoorType::STEEL, fire, 1510 }, { 13500, DoorType::STEEL, fire, 2010 } });
	toWall({ way_w - half, way_n }, -X, { { 2500, DoorType::STEEL, fire, 1010 } });
	masonry({ m0, wall_n + half }, { m0, way_n - half }, { { 5200, DoorType::STEEL, fire, 1010 } });
	masonry({ m1, wall_n + half }, { m1, way_n - half }, { { 1400, DoorType::STEEL, fire, 1010 } });
	masonry({ way_w, way_n + half }, { way_w, way_s - half }, { { 2000, DoorType::STEEL, fire, 1010 }, { 12600, DoorType::STEEL, fire, 1010 } });
	masonry({ way_w - half, way_s }, { rear - half, way_s }, { { 2500, DoorType::STEEL, fire, 1010 }, { 8500, DoorType::STEEL, fire, 1510 }, { 17500, DoorType::STEEL, fire, 1510 } });
	toWall({ way_w - half, way_s }, -X);
	for (double x : { s0, s1 }) { masonry({ x, way_s + half }, { x, wall_s - half }, x == s0 ? std::vector<DoorAt>{} : std::vector<DoorAt>{ { 2000, DoorType::STEEL, fire, 1010 } }); }
	masonry({ 8000, wall_s }, { REAR - inner, wall_s }, { { 11500, DoorType::STEEL, fire, 2010 }, { 20500, DoorType::STEEL, fire, 1010 } });
	toWall({ 8000, wall_s }, -X);
	toWall({ rear, CORE_1.y0 }, -Y, { { 1200, DoorType::STEEL, fire, 1010 } });
	toWall({ rear, CORE_1.y1 }, Y, { { 1300, DoorType::STEEL, fire, 1010 } });
	toWall({ lower ? rear + half : CORE_1.x1, rear_n }, X, { { lower ? 1200.0 : 5300.0, DoorType::STEEL, fire, 1010 } });
	toWall({ CORE_1.x1, rear_s }, X, { { 5300, DoorType::STEEL, fire, 1010 } });

	// ---- lamps on a grid in each room
	for (const RoomArea& r : std::vector<RoomArea>(t.rooms))
	{
		const Rect box = bounds(r.region.outline);
		if (r.level != level || box.x1 - box.x0 < 2700 || (box.x0 > CORE_1.x0 && box.x1 < WC_BLOCK.x1 + 1 && box.y0 > CORE_1.y0 && box.y1 < CORE_1.y1)) { continue; }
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
	const std::vector<Polygon> free_parts = basementParts(inner + 50);
	beginFurniture(level, free_parts);
	for (const Column& c : t.columns) { if (contains(BASEMENT, c.x, c.y)) { block(Rect{ c.x - 500, c.y - 500, c.x + 500, c.y + 500 }); } }
	auto shelves = [&](const Rect& r, int seed)
	{
		for (double y = r.y0; y < r.y1; y += 2300)
		{
			for (double x = r.x0 + 1850; x < r.x1 - 1800; x += 3700)
			{
				if (!fits(at(level, x, y), -1840, -420, 1840, 420)) { continue; }
				++seed;
				put(f.bookShelf(3600, 950 + seed % 3), level, at(level, x, y - 175));
				put(f.bookShelf(3600, 950 + (seed + 1) % 3), level, at(level, x, y + 175, 180));
			}
		}
	};
	if (lower)
	{
		shelves({ -600, -4500, 11100, 3000 }, 0);
		shelves({ 11400, -6000, 26000, 3000 }, 1);
		shelves({ 26500, -7000, 31000, 3000 }, 2);
		shelves({ -3500, 5200, 11000, 10000 }, 0);
		shelves({ -8500, 12500, 10600, 24600 }, 1);
		shelves({ 3000, 26600, 14800, 31000 }, 2);
		shelves({ 15200, 26600, 23800, 31000 }, 0);
		shelves({ 7000, 33000, 31000, 43500 }, 1);
		return;
	}
	shelves({ 3000, 26600, 14800, 31000 }, 2);
	shelves({ 15200, 26600, 23800, 31000 }, 0);
	block(SIDE_S.rect(18000, 21000, 0, 1700));
	for (int row = 0; row < 6; ++row)
	{
		for (int i = 0; i < 14; ++i)
		{
			const double x = 9500 + row * 3900.0, y = 33100 + 900.0 * i;
			if (fits(at(level, x, y, 90), -440, -1000, 440, 1000)) { put(f.bicycleStand(), level, at(level, x, y, 90)); }
		}
	}
	// showers, lockers and benches of the changing room
	for (double y : { 14000.0, 15100.0, 16200.0 }) { const Element e = put(f.shower(), level, at(level, way_w - half - 480, y)); block(Rect{ way_w - half - 1000, y - 550, way_w, y + 550 }); a.assign(t.system(Flow::HOT_WATER, level), e); a.assign(t.system(Flow::WASTE_WATER, level), e); }
	for (double x : { -4000.0, 0.0, 4000.0 })
	{
		for (double y : { 13000.0, 16500.0, 20500.0 })
		{
			if (!fits(at(level, x, y), -1650, -1250, 1650, 550)) { continue; }
			put(f.locker(8), level, at(level, x, y - 5));
			put(f.locker(8), level, at(level, x, y + 510 - 5, 180));
			put(f.bench(2200), level, at(level, x, y - 900));
		}
	}
	for (const Pt& p : { Pt{ 33000, 26500 }, { 34500, 26500 }, { 36500, 27500 }, { 33000, 28500 }, { 34500, 28500 } }) { tryPut(f.wasteContainer(), level, at(level, p.x, p.y), -700, -600, 700, 600); }
}

// ---- terraces -----------------------------------------------------------------------------------------------------
void placePlanter(GlassShards& t, Plants& flora, const Frame& place, int variant, bool tree, In where)
{
	Author& a = t.a;
	const double w = 1390, d = 715, h = 480;
	PartDef* shell = a.part(Kind::PLANTER, "Planter 2.8 x 1.4 m", "steel sheet 5 mm, powder coated, on pads", "S235", "graphite", { a.extrude(a.polygon(rect(-w, -d, w, d), { rect(-w + 5, -d + 5, w - 5, d - 5) }), frameAt(0, 0, 20), h - 20), a.box(-w + 5, -d + 5, 20, w - 5, d - 5, 26), a.box(-w + 100, -d + 60, 0, -w + 200, d - 60, 20, "black"), a.box(w - 200, -d + 60, 0, w - 100, d - 60, 20, "black") });
	shell->length = 2 * w;
	shell->width = 2 * d;
	shell->height = h;
	a.place(shell, place, where);
	a.place(a.part(Kind::SOIL, "Light substrate 380", "1100 kg/m3 when wet", "Substrate", "soil", { a.box(-w + 7, -d + 7, 28, w - 7, d - 7, h - 70) }), place, where);
	for (double u : { -683.0, 683.0 }) { a.place(flora.planting(variant % 8), place.at(u, 0, h - 70), where); variant += 3; }
	if (tree) { a.place(flora.maple(variant % 3), place.at(0, 0, h - 70).turned(50.0 * variant), where); }
}

void FitOut::terraceFurniture()
{
	Plants flora(a);
	auto inside = [](const Polygon& p, double x, double y, double r) { for (double u : { -r, r }) { for (double v : { -r, r }) { if (!contains(p, x + u, y + v)) { return false; } } } return true; };
	// ---- garden on the northern shard
	{
		const int level = NORTH_SHARD.top;
		const double soil = z(level) + BED - 60;
		beginFurniture(level, { offsetPolygon(NORTH_SHARD.outline, { TERRACE_EDGE + 60 }) });
		int n = 0;
		for (const Polygon& bed : gardenBeds())
		{
			block(bed);
			const Polygon net = offsetPolygon(bed, { 130 });
			const Rect box = bounds(net);
			const double step = 1350;
			std::vector<Pt> trees;
			for (double x = box.x0 + 700; x < box.x1; x += step)
			{
				for (double y = box.y1 - 680; y > box.y0; y -= step)
				{
					if (inside(net, x, y, 675)) { put(flora.planting(n % 8), level, frameAt(x, y, soil).turned(90 * (n % 4))); n += 3; }
					else if (inside(net, x, y, 330)) { put(flora.azalea(n % 3), level, frameAt(x, y, soil).turned(37.0 * n)); ++n; }
					if (inside(net, x, y, 1300) && std::none_of(trees.begin(), trees.end(), [&](const Pt& p) { return std::hypot(p.x - x, p.y - y) < 4600; }))
					{
						trees.push_back({ x, y });
						put(flora.maple(n % 3), level, frameAt(x, y, soil).turned(61.0 * n));
					}
				}
			}
		}
		for (double x : { 1500.0, 6000.0, 17900.0, 27000.0 }) { tryPut(flora.seat(2400), level, at(level, x, 3960 - TERRACE_EDGE - 420), -1250, -250, 1250, 250); }
		tables(level, { 9800, -4000, 14300, 3300 }, 2300, "oak");
	}
	// ---- terrace of the cafeteria, and the roofs of the wings with trees in boxes
	auto box = [&](int level, double x, double y, double angle, int variant, bool tree)
	{
		const Frame place = at(level, x, y, angle);
		if (fits(place, -1390, -715, 1390, 715)) { placePlanter(t, flora, place, variant, tree, t.storey[level]); }
	};
	{
		const int level = SOUTH_SHARD.top;
		beginFurniture(level, { offsetPolygon(SOUTH_SHARD.outline, { TERRACE_EDGE + 60 }) });
		const FacadeEdge glass = facadeEdges(SOUTH_SHARD.outline)[2];		// along the river
		int n = 1;
		for (double s : { 4500.0, 9000.0, 13500.0, 18000.0, 22500.0 }) { const Frame p = along(level, glass, s, TERRACE_EDGE + 850); box(level, p.o.x, p.o.y, std::atan2(p.x.y, p.x.x) * 180 / PI, n, n % 2 == 1); ++n; }
		tables(level, { 6000, 32300, 30800, 43500 }, 2500, "oak");
	}
	for (int level : { WING_N_ROOF, WING_S_ROOF })
	{
		const bool north = level == WING_N_ROOF;
		const Polygon& roof = north ? WING_N : WING_S;
		beginFurniture(level, { offsetPolygon(roof, { 420 }) });
		int n = level;
		const double angle = north ? -13.1 : 0;
		for (double x : { 35500.0, 39500.0, 43500.0 })
		{
			for (double side : { -1.0, 1.0 })
			{
				const double y = north ? -5000 - (x - 38500) * 0.235 + side * 2300 : 34900 + side * 1450;
				box(level, x, y, angle, n, n % 2 == 1 && (north || side > 0));		// the crowns do not reach the glass
				++n;
				tryPut(flora.seat(2400), level, at(level, x + (north ? 300 : 0), y - side * 1150, angle), -1250, -200, 1250, 200);
			}
		}
	}
}

// ---- each point of a floor belongs to exactly one room, or lies in a wall ------------------------------------------
void FitOut::checkRooms() const
{
	for (int level = B2; level <= PLANT; ++level)
	{
		std::vector<Polygon> areas = level < L1 ? std::vector<Polygon>{ offsetPolygon(BASEMENT, { 420 }) } : parts(level, 320);
		std::vector<const Region*> rooms;
		for (const RoomArea& r : t.rooms) { if (r.level == level) { rooms.push_back(&r.region); } }
		if (rooms.empty()) { continue; }
		auto number = [&](double x, double y)
		{
			int n = 0;
			for (const Region* r : rooms) { n += contains(r->outline, x, y) && std::none_of(r->voids.begin(), r->voids.end(), [&](const Polygon& v) { return contains(v, x, y); }); }
			return n;
		};
		const double step = 100;
		int twice = 0, none = 0;
		Pt example = {};
		for (double x = -14500 + 31; x < 50000; x += step)
		{
			for (double y = -14000 + 37; y < 45000; y += step)
			{
				const bool shafts = (x > 16600 && x < 19100 && y > 13100 && y < 22900) || (x > 22600 && x < 25100 && y > 13100 && y < 22900);
				if (shafts || std::none_of(areas.begin(), areas.end(), [&](const Polygon& p) { return contains(p, x, y); }) || (level == L2 && MAIN_STAIR.contains(x, y))) { continue; }
				const int n = number(x, y);
				if (n > 1) { ++twice; example = { x, y }; }
				if (n > 0) { continue; }
				bool beside = false;
				for (int i = 0; i < 8 && !beside; ++i) { for (double wall : { 120.0, 230.0, 340.0, 450.0 }) { beside = beside || number(x + wall * std::cos(i * PI / 4), y + wall * std::sin(i * PI / 4)) > 0; } }		// also in the corners of the thickest walls
				if (!beside) { ++none; example = { x, y }; }
			}
		}
		if (twice > 0 || none > 0)
		{
			std::printf("Rooms on %s: %.2f m2 without a room, %.2f m2 in two rooms, for example at %.0f, %.0f\n", t.levelName(level).c_str(), none * step * step / 1e6, twice * step * step / 1e6, example.x, example.y);
		}
	}
}
