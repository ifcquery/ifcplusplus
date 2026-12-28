#include <algorithm>
#include <cstdio>
#include <iostream>
#include <set>

#include "ShardServices.h"

// The highest storey with the sky lounge and the air handling, the roof, and the plant rooms in the basements

namespace
{
	const double YARD = 39500;				// the pipes to the yard between the existing blocks end here, x
	const double GRID_Y = 24980, GRID_X = 36800;	// mains of the sprinklers in the basements, in the south and in the east
	const Size BASEMENT_FIRE = { 60.3 };
	const double HEATING_PIPES = 3230;		// axis in B2. They pass above the chilled water
	// ways of the pipes from the shaft to the plant rooms in B2: x beside the core, y in front of it. They turn one after the other without crossing each other
	struct Way { const PipeRiser* riser; double x, y; };
	const Way TO_CHILLED = { &RISER_CHILLED, 31850, 12780 }, TO_RETURN = { &RISER_RETURN, 32030, 12600 }, TO_HEATING = { &RISER_HEATING, 32620, 12430 }, TO_HEATING_RETURN = { &RISER_HEATING_RETURN, 32750, 12310 };

	std::vector<Vec3> fromShaft(const Way& w, double floor)
	{
		const PipeRiser& r = *w.riser;
		const double main = floor + mainHeight(B2);
		return { { r.x, r.y, main + r.size * 0.9 }, { r.x, r.y, main }, { w.x, r.y, main }, { w.x, w.y, main } };
	}
	// air handling units behind the core, seen in the northern half of the plant: the end with the pipes, the length
	const double UNIT_X = 34200, UNIT_Y = 15700, UNIT_LENGTH = 8000, UNIT_SIDE = UNIT_X - 1312;
}

// ---- highest storey -----------------------------------------------------------------------------------------------
// The two units stand behind the core. The first one supplies the northern shard and the middle one, the second one the southern shard and the rooms in the south.
// The lounge gets its supply air from the first one, its extract air goes to the second one
void ShardServices::highestStorey()
{
	Floor f = begin(PLANT);
	const double zf = z(PLANT), h = zf + PLANT_DUCT, roof = z(ROOF);
	const Size round = { 200 }, fire = { 60.3 };
	Element units[2];
	Branch lounge[2];
	KindInfo info;
	info.ifcClass = "IfcAirTerminal";
	info.predefinedType = "LOUVRE";
	info.markPrefix = "RH";
	info.propertySet = "Pset_AirTerminalTypeCommon";
	info.costGroup = 431;
	info.clash = ClashGroup::SERVICES;
	const Kind hood = a.addKind(info);
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		int count = 0;
		for (const CeilingDevice& d : t.devices) { if (d.type == InCeiling::SUPPLY) { count += (d.y > 23000 || (d.x > 36000 && d.y > 14000)) == s.south; } }
		units[s.south] = machine(Kind::AIR_HANDLER, PLANT, Flow::SUPPLY_AIR, fmt("Air handling unit %.0f 000 m3/h", std::ceil(count * 90 / 1000.0)), "filters ISO ePM1 60 %, rotary heat recovery 80 %, heating and cooling coils, EC fans", 6900, airHandlerBody(UNIT_LENGTH), frameAt(UNIT_X, s.core(UNIT_Y), zf).turned(s.south ? -90 : 90), { { "Pset_UnitaryEquipmentTypeAirHandler", "DualDeck", false } });
		a.assign(t.system(Flow::EXTRACT_AIR, PLANT), units[s.south]);
		const double leg = PLANT_MAIN.w / 2 + 30;
		for (bool outer : { true, false })		// the duct that turns further away from the core
		{
			const Medium& m = outer != s.south ? SUPPLY : EXTRACT;
			const double x = outer ? DUCT_X_1 : DUCT_X_2, y = s.core(outer ? 10100 : 11700), y_shaft = s.core(14280);
			const Vec3 at_unit = { UNIT_SIDE, y, h }, in = s.south ? SOUTH : NORTH;		// in: to the core
			net.run(m, PLANT, units[s.south], { at_unit, { x, y, h }, Vec3{ x, y, h } + in * leg }, PLANT_MAIN);
			std::vector<Branch> tee;
			Path at;
			if (outer) { tee.push_back({ 0, UP, round }); at.push_back({ x, s.core(12850), h }); }
			line(m, f, {}, { Vec3{ x, y, h } + in * leg }, in, PLANT_MAIN, tee, at, y_shaft * in.y);
			if (outer) { lounge[s.south] = tee[0]; }
		}
		// outside air and exhaust air through the roof. The hoods are lower than its edge
		for (bool exhaust : { false, true })
		{
			const Rect& r = ROOF_DUCTS[2 * s.south + exhaust];
			const double w = r.x1 - r.x0 - 100, l = r.y1 - r.y0 - 100, down = roof - zf - 2910;
			auto ring = [&](double outside, double inside) { return a.polygon(rect(-w / 2 - outside, -l / 2 - outside, w / 2 + outside, l / 2 + outside), { rect(-w / 2 - inside, -l / 2 - inside, w / 2 + inside, l / 2 + inside) }); };
			std::vector<Body> b = { a.extrude(ring(0, -2), frameAt(0, 0, -down), down + 160, "duct"), a.extrude(ring(120, 0), frameAt(0, 0, 0), 160, "galvanised"), a.box(-w / 2 - 170, -l / 2 - 170, 640, w / 2 + 170, l / 2 + 170, 700, "galvanised") };
			for (int i = 0; i < 6; ++i) { b.push_back(a.extrude(ring(130, 90), frameAt(0, 0, 185 + i * 75.0), 30, "equipment light")); }
			for (double x : { -1.0, 1.0 }) { for (double y : { -1.0, 1.0 }) { b.push_back(a.box(x * (w / 2 + 60) - 25, y * (l / 2 + 60) - 25, 160, x * (w / 2 + 60) + 25, y * (l / 2 + 60) + 25, 640, "galvanised")); } }
			const Element e = machine(hood, PLANT, exhaust ? Flow::EXTRACT_AIR : Flow::SUPPLY_AIR, fmt(exhaust ? "Exhaust air hood %.0fx%.0f" : "Outside air hood %.0fx%.0f", w, l), "with louvres, bird screen and insulated duct to the unit, lower than the edge of the roof", 310, b, frameAt((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, roof));
			const Vec3 on_unit = { (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, zf + 2910 };
			a.connect(t.system(exhaust ? Flow::EXTRACT_AIR : Flow::SUPPLY_AIR, PLANT), exhaust ? units[s.south] : e, exhaust ? e : units[s.south], on_unit);
		}
	}
	// ---- lounge: air
	for (bool supply : { true, false })
	{
		const Medium& m = supply ? SUPPLY : EXTRACT;
		const Branch& b = lounge[!supply];
		double x_wall = VESTIBULE_2.x0 + 75;
		if (supply) { for (const FireWall& w : t.fireWalls) { if (w.level == PLANT && std::abs(w.frame.o.y - CORE_1.y0) < 1 && w.frame.x.y < -0.9) { x_wall = w.frame.o.x; } } }
		const double y = b.end.y;
		Vec3 end;
		const Element in_wall = damper(m, f, round, net.run(m, PLANT, b.tee, { b.end, { b.end.x, y, f.duct }, { x_wall + 210, y, f.duct } }, round), { x_wall, y, f.duct }, WEST, end, 210);
		middleAir(f, in_wall, end, supply);
	}
	// ---- chilled water and heating to the coils of both units, and chilled water to the lounge
	const double high = zf + 2880, lower = zf + 2650, above = zf + 3040, coil = zf + 900;
	struct Coil { const PipeRiser* riser; double x, y, x_coil; };
	const Coil coils[] = { { &RISER_CHILLED, 31960, 15900, 33200 }, { &RISER_RETURN, 32150, 16100, 33500 }, { &RISER_HEATING, 32300, 16260, 34200 }, { &RISER_HEATING_RETURN, 32430, 16400, 34500 } };
	for (int i = 0; i < 4; ++i)
	{
		const Coil& c = coils[i];
		const Medium& m = *c.riser->medium;
		const Branch& b = outlets.at({ &m, PLANT });
		const Size size = { c.riser->size };
		const double leg = size.w * 0.9;
		std::vector<Branch> tees = { { 0, DOWN, size } };
		Path at = { { c.x, i < 2 ? 17100.0 : 17500.0, high } };
		if (i < 2) { tees.push_back({ 0, UP, MAIN_CHILLED }); at.push_back({ c.x, 16700, high }); }
		line(m, f, b.tee, { b.end, { c.riser->x, c.riser->y, high }, { c.x, c.riser->y, high } }, SOUTH, size, tees, at, -(c.y + leg));
		const Vec3 first = { c.x_coil, UNIT_Y, coil }, second = { c.x_coil, 36000 - UNIT_Y, coil };
		net.join(m, PLANT, net.run(m, PLANT, {}, { { c.x, c.y + leg, high }, { c.x, c.y, high }, { c.x_coil, c.y, high }, { c.x_coil, c.y, coil }, first }, size), units[0], first);
		const double y = 36000 - c.y;
		net.join(m, PLANT, net.run(m, PLANT, tees[0].tee, { tees[0].end, { c.x, at[0].y, lower }, { c.x, y, lower }, { c.x_coil, y, lower }, { c.x_coil, y, coil }, second }, size), units[1], second);
		if (i > 1) { continue; }
		const bool flow = i == 0;
		const double y_way = flow ? 12250 : 12100, x_down = flow ? 28480 : 28300, y_hall = flow ? 12750 : 12600;
		middleChilled(f, flow, tees[1].tee, { tees[1].end, { c.x, 16700, above }, { c.x, y_way, above }, { x_down, y_way, above }, { x_down, y_way, f.low }, { x_down, y_hall, f.low } });
	}
	// ---- sprinklers: from the second riser to the lounge in the north, over the plant, and from there to the lounge in the south
	const double y_n = HALL_SPRINKLER, y_s = 36000 - y_n, x_down = 27800, over = zf + 2955;
	auto plant_head = [&](double x, double y, double height) { Spot s; s.level = PLANT; s.type = InCeiling::SPRINKLER; s.x = x; s.y = y; s.z = height; s.served = true; t.devices.push_back({ PLANT, InCeiling::SPRINKLER, x, y, height - zf }); f.spots.push_back(s); return s; };
	auto plant_heads = [&](const std::vector<Pt>& places) { std::vector<Spot> spots; for (const Pt& p : places) { spots.push_back(plant_head(p.x, p.y, over - 80)); } return spots; };
	{
		const Branch& r = secondRiser.at(PLANT);
		std::vector<Branch> main = { { 0, UP, MAIN_FIRE }, { 0, NORTH, MAIN_FIRE } };
		std::vector<Spot> row = heads(f, 11900, 22100, 10500, y_n + 1);
		for (const Pt& p : { Pt{ 24500, 11200 }, { 27200, 11000 } }) { row.push_back(plant_head(p.x, p.y, f.ceiling)); }
		sprinklers(f, {}, { { x_down + 100, y_n, f.low } }, WEST, row, &main, { { x_down, y_n, f.low }, { 12300, y_n, f.low } }, -11950, MAIN_FIRE);
		const double leg = MAIN_FIRE.w * 0.9;
		net.run(FIRE_WATER, PLANT, r.tee, { r.end, { r.end.x, y_n, r.end.z }, { x_down, y_n, r.end.z }, { x_down, y_n, r.end.z - leg } }, MAIN_FIRE);
		std::vector<Branch> east = { { 0, EAST, fire } };
		line(FIRE_WATER, f, {}, { { x_down, y_n, r.end.z - leg } }, DOWN, MAIN_FIRE, east, { { x_down, y_n, over } }, -main[0].end.z);
		middleSprinklers(f, main[1]);
		// main in the east
		std::vector<Branch> rows = { { 0, WEST, fire }, { 0, WEST, fire }, { 0, WEST, BRANCH_FIRE }, { 0, WEST, BRANCH_FIRE }, { 0, WEST, BRANCH_FIRE }, { 0, WEST, BRANCH_FIRE } };
		const double x = 36500, y_rows[] = { y_n, y_s, 8300, 17000, 19000, 27700 };
		Path at;
		for (double y : y_rows) { at.push_back({ x, y, over }); }
		sprinklers(f, {}, { { x, 7400, over } }, NORTH, plant_heads({ { x, 7600 }, { x, 10500 }, { x, 14300 }, { x, 18000 }, { x, 21700 }, { x, 25500 }, { x, 28400 } }), &rows, at, 28600, fire);
		std::vector<Branch> beside = { { 0, SOUTH, BRANCH_FIRE } };
		sprinklers(f, east[0].tee, { east[0].end }, EAST, plant_heads({ { 30300, y_n }, { 32300, y_n } }), &beside, { { 29850, y_n, over } }, rows[0].end.x, fire);
		sprinklers(f, beside[0].tee, { beside[0].end }, SOUTH, plant_heads({ { 29850, 9200 } }));
		for (int i = 2; i < 6; ++i) { sprinklers(f, rows[i].tee, { rows[i].end }, WEST, plant_heads({ { i == 2 || i == 5 ? 32300.0 : 33000.0, y_rows[i] } })); }
		const double x_lounge = 23440, small = fire.w * 0.9;
		std::vector<Branch> to_south = { { 0, NORTH, BRANCH_FIRE }, { 0, NORTH, BRANCH_FIRE } };
		sprinklers(f, rows[1].tee, { rows[1].end }, WEST, plant_heads({ { 32300, y_s }, { 30300, y_s } }), &to_south, { { 29850, y_s, over }, { 26500, y_s, over } }, -(x_lounge + small), fire);
		sprinklers(f, to_south[0].tee, { to_south[0].end }, NORTH, plant_heads({ { 29850, 26800 } }));
		sprinklers(f, to_south[1].tee, { to_south[1].end }, NORTH, plant_heads({ { 26500, 26400 } }));
		std::vector<Branch> more = { { 0, SOUTH, BRANCH_FIRE }, { 0, SOUTH, BRANCH_FIRE } };
		sprinklers(f, {}, { { x_lounge + small, y_s, over }, { x_lounge, y_s, over }, { x_lounge, y_s, f.low } }, WEST, heads(f, 11900, 23200, y_s - 1, 25700), &more, { { LOBBY_SPRINKLERS, y_s, f.low }, { 12300, y_s, f.low } }, -1e9, fire);
		sprinklers(f, more[0].tee, { more[0].end }, SOUTH, heads(f, LOBBY_SPRINKLERS - 1, LOBBY_SPRINKLERS + 1, CORE_1.y0, CORE_1.y1));
		sprinklers(f, more[1].tee, { more[1].end }, SOUTH, heads(f, 12900, 13100, 18000, 22600));
	}
	// smoke detectors below the slab above the plant
	for (const Pt& p : { Pt{ 25500, 10400 }, { 29300, 10400 }, { 34500, 12600 }, { 37000, 12600 }, { 35000, 18000 }, { 34500, 23300 }, { 37000, 23300 }, { 27500, 25800 }, { 30300, 25800 } }) { device(PLANT, Flow::FIRE_ALARM, smokeDetector(), frameAt(p.x, p.y, steelTop(ROOF))); }
	end(f);
}

// ---- roof ---------------------------------------------------------------------------------------------------------
void ShardServices::roof()
{
	const double zf = z(PLANT), top = z(ROOF);
	toiletExhaust(B1, L23, top + 150);
	// overpressure of the stairs and of the fire fighting lift. The fans hang below the roof of the core, the inlets are flat
	KindInfo info;
	info.ifcClass = "IfcFan";
	info.predefinedType = "CENTRIFUGALBACKWARDINCLINEDCURVED";
	info.markPrefix = "FN";
	info.propertySet = "Pset_FanTypeCommon";
	info.costGroup = 431;
	info.clash = ClashGroup::SERVICES;
	const Kind fan = a.addKind(info);
	const char* const names[] = { "stair 1", "stair 2", "fire fighting lift" };
	const double below = zf + CORE_TOP, half = PRESSURE_DUCT / 2;
	for (size_t k = 0; k < PRESSURE_DUCTS.size(); ++k)
	{
		const Pt& p = PRESSURE_DUCTS[k];
		std::vector<Body> b = { a.extrude(a.polygon(rect(-half, -half, half, half), { rect(-half + 2, -half + 2, half - 2, half - 2) }), frameAt(0, 0, -250), CORE_ROOF + 310, "duct"), a.box(-900, -550, -1350, 900, 550, -250, "equipment light"), a.box(-860, -554, -1270, -100, -550, -330, "equipment"), a.box(100, -554, -1270, 860, -550, -330, "equipment") };
		for (int s = 0; s < 8; ++s) { b.push_back(a.box(-half + 4, -half + 30 + s * 85.0, CORE_ROOF + 40, half - 4, -half + 60 + s * 85.0, CORE_ROOF + 60, "galvanised")); }		// grating
		for (double x : { -800.0, 800.0 }) { for (double y : { -450.0, 450.0 }) { b.push_back(a.cylinder({ x, y, -250 }, { x, y, 0 }, 16, "steel")); } }
		if (k == 2)
		{
			const double to_lift = p.x - 19000, axis = LIFT_PRESSURE - CORE_TOP;
			b.push_back(a.extrude(a.polygon(rect(-310, -310, 310, 310), { rect(-308, -308, 308, 308) }), Frame{ { -to_lift, 0, axis }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, to_lift - 900, "duct"));
		}
		else { for (int s = 0; s < 6; ++s) { b.push_back(a.box(900, -450, -1220 + s * 145.0, 960, 450, -1140 + s * 145.0, "galvanised")); } }
		machine(fan, PLANT, Flow::SUPPLY_AIR, fmt("Pressurisation fan 15 000 m3/h, %s", names[k]), "keeps 50 Pa with closed doors, on the emergency supply. The air flows from the stair through the vestibule to the hall", 420, b, frameAt(p.x, p.y, below));
	}
	// photovoltaics: rows of modules on ballasted frames, lower than the edge of the roof
	const double tilt = 10 * PI / 180, w = 1134, l = 1762, peak = 440;
	PartDef* module = a.part(Kind::SOLAR_PANEL, "Solar module 440 Wp", "glass-glass, 1762 x 1134 mm, on a ballasted frame, 10 degrees", "Glass", "solar",
		{ a.extrude(a.rectangle(l - 60, w - 60), Frame{ { 0, 0, 210 }, { 1, 0, 0 }, { 0, std::cos(tilt), std::sin(tilt) }, { 0, -std::sin(tilt), std::cos(tilt) } }, 32, "solar"),
			a.extrude(a.polygon(rect(-l / 2, -w / 2, l / 2, w / 2), { rect(-l / 2 + 30, -w / 2 + 30, l / 2 - 30, w / 2 - 30) }), Frame{ { 0, 0, 205 }, { 1, 0, 0 }, { 0, std::cos(tilt), std::sin(tilt) }, { 0, -std::sin(tilt), std::cos(tilt) } }, 40, "galvanised"),
			a.box(-700, -500, 0, -500, 500, 90, "concrete"), a.box(500, -500, 0, 700, 500, 90, "concrete") });
	module->weight = 48;
	module->with({ "Photovoltaics", "PeakPower", Property::POWER, peak });
	std::vector<Rect> blocked = { { CORE_1.x0 - 1200, CORE_1.y0 - 1200, CORE_1.x1 + 900, CORE_1.y1 + 1200 }, { ROOF_HATCH.x0 - 700, ROOF_HATCH.y0 - 1000, ROOF_HATCH.x1 + 700, ROOF_HATCH.y1 + 1000 }, { X_EXHAUST - 700, 17300, X_EXHAUST + 700, 18700 } };
	for (const Rect& r : ROOF_DUCTS) { blocked.push_back({ r.x0 - 700, r.y0 - 700, r.x1 + 700, r.y1 + 700 }); }
	const Polygon area = offsetPolygon(MIDDLE.outline, { 1300 });
	for (double y = 18000 - 6 * 1650; y < 29500; y += 1650)
	{
		for (double x = -12000; x < 37500; x += 1790)
		{
			const Rect here = { x - l / 2, y - w / 2, x + l / 2, y + w / 2 };
			if (std::any_of(blocked.begin(), blocked.end(), [&](const Rect& r) { return r.overlaps(here); })) { continue; }
			bool inside = true;
			for (double u : { here.x0, here.x1 }) { for (double v : { here.y0, here.y1 }) { inside = inside && contains(area, u, v); } }
			if (!inside) { continue; }
			device(ROOF, Flow::ELECTRICAL, module, frameAt(x, y, top));
			++t.solar.modules;
			t.solar.area += w * l / 1e6;
			t.solar.power += peak / 1000;
		}
	}
	const int inverters = static_cast<int>(std::ceil(t.solar.power / 25));
	for (int k = 0; k < inverters; ++k) { machine(Kind::BOARD, PLANT, Flow::ELECTRICAL, "Solar inverter 25 kW", "three-phase, IP 66, for the solar modules on the roof", 38, { a.box(-260, 20, 0, 260, 250, 680, "equipment light"), a.box(-150, 0, 430, 150, 20, 560, "glass dark"), a.box(-200, 250, 100, 200, 270, 580, "galvanised") }, frameAt(23500 + 800.0 * k, CORE_1.y0 - 270, zf + 1100)); }
	PartDef* drain = a.part(Kind::ROOF_DRAIN, "Roof drain DN 80", "siphonic, with leaf guard", "1.4301", "stainless", { a.cylinder({ 0, 0, 0 }, { 0, 0, 20 }, 340), a.cylinder({ 0, 0, 20 }, { 0, 0, 90 }, 220) });
	drain->weight = 6;
	for (const Pt& p : { Pt{ -8000, 18000 }, { 12000, 13200 }, { 12000, 22800 }, { 37000, 7600 }, { 37000, 28400 }, { 37000, 18000 } }) { device(ROOF, Flow::RAINWATER, drain, frameAt(p.x, p.y, top)); }
}

// ---- basements ----------------------------------------------------------------------------------------------------
void ShardServices::pumps(const Medium& m, const std::string& name, double weight, double size, double y, const std::vector<Branch>& plant_side, const std::vector<Branch>& room_side)
{
	const double floor = z(B2), h = floor + 330;
	const std::vector<Body> body = pumpBody();
	for (size_t i = 0; i < plant_side.size(); ++i)
	{
		const Branch &p = plant_side[i], &r = room_side[i];
		const double side = p.end.y > y ? 260 : -260;
		const Element pump = machine(Kind::PUMP, B2, m.flow, name, "vertical inline, speed controlled, one of two is in operation", weight, body, frameAt(p.end.x, y, floor).turned(90));
		const Vec3 at_plant = { p.end.x, y + side, h }, at_room = { p.end.x, y - side, h };
		net.join(m, B2, net.run(m, B2, p.tee, { p.end, { p.end.x, p.end.y, h }, at_plant }, { size }), pump, at_plant);
		net.join(m, B2, pump, net.run(m, B2, r.tee, { r.end, { r.end.x, r.end.y, h }, at_room }, { size }), at_room);
	}
}

void ShardServices::basementPipes()
{
	heatingPlant();
	coolingPlant();
	waterSupply();
	sprinklerCentre();
	// waste water. The toilets in B1 are lower than the sewer: a lifting station with two pumps
	const double collector = z(L1) - 750, low = z(B1) - 750, zf = z(B2), y_out = 23650;
	wasteWater(L1, L23, collector, z(ROOF) + 300, { { 31790, y_out, collector }, { YARD, y_out, collector } });
	const Pt at = { 36600, 21300 };
	const Vec3 inlet = { at.x, at.y + 100, zf + 900 }, outlet = { at.x + 450, at.y - 100, zf + 900 };
	const Element last = wasteWater(B1, B1, low, z(B1) + 1500, { { 31790, y_out, low }, { at.x, y_out, low }, { inlet.x, inlet.y, low }, inlet });
	KindInfo info;
	info.ifcClass = "IfcPump";
	info.predefinedType = "SUMPPUMP";
	info.markPrefix = "LS";
	info.propertySet = "Pset_PumpTypeCommon";
	info.costGroup = 411;
	info.clash = ClashGroup::SERVICES;
	const Element station = machine(a.addKind(info), B2, Flow::WASTE_WATER, "Lifting station", "for the toilets in B1, closed tank 300 l, two pumps, with check valves", 160, { a.box(-600, -450, 0, 600, 450, 760, "equipment"), a.cylinder({ 0, 100, 760 }, { 0, 100, 900 }, 200, "graphite"), a.cylinder({ 450, -100, 760 }, { 450, -100, 900 }, 140, "graphite"), a.cylinder({ -350, -150, 760 }, { -350, -150, 1100 }, 220, "graphite"), a.cylinder({ -50, -200, 760 }, { -50, -200, 1100 }, 220, "graphite") }, frameAt(at.x, at.y, zf));
	net.join(WASTE, B2, station, last, inlet);
	const double x = WASTE_UP.x, y = WASTE_UP.y;
	net.plant(WASTE, net.run(WASTE, B2, {}, { outlet, { outlet.x, outlet.y, zf + 2500 }, { x, outlet.y, zf + 2500 }, { x, y, zf + 2500 }, { x, y, collector }, { YARD, y, collector } }, { 88.9 }));
	PartDef* valve = a.part(Kind::VALVE, "Air admittance valve DN 100", "at the upper end of the stack", "Plastic", "white", { a.cylinder({ 0, 0, 0 }, { 0, 0, 60 }, 125), a.cylinder({ 0, 0, 60 }, { 0, 0, 130 }, 95) });
	for (double ys : { 15100.0, 20900.0 }) { device(B1, Flow::WASTE_WATER, valve, frameAt(31790, ys, z(B1) + 1500)); }
}

// District heating: three heat exchangers, and two pumps for the heating water
void ShardServices::heatingPlant()
{
	const double zf = z(B2), h = zf + HEATING_PIPES, low = zf + 2700, street = z(B1) + 2900, y = 6900, y_pumps = 8300;
	const Size size = { RISER_HEATING.size };
	Floor f;
	f.level = B2;
	std::vector<Element> exchangers;
	const std::vector<double> xs = { 13000, 14250, 15500 }, x_pumps = { 13900, 15100 };
	const std::vector<Body> exchanger = exchangerBody();
	for (double x : xs) { exchangers.push_back(machine(Kind::HEAT_EXCHANGER, B2, Flow::HEATING, "Plate heat exchanger 350 kW", "district heating 110/50, secondary side 55/35", 390, exchanger, frameAt(x, y, zf))); }
	machine(Kind::VESSEL, B2, Flow::HEATING, "Expansion vessel 1000 l", "with pressure maintenance", 260, vesselBody(), frameAt(12200, 9200, zf));

	std::vector<Branch> tees, plant_side;
	const double x0 = 13200;
	for (double x : xs) { tees.push_back({ x + 335 - x0, DOWN, size }); }
	for (double x : x_pumps) { tees.push_back({ x - x0, DOWN, size }); }
	net.main(HEATING, B2, { x0, y + 200, h }, { 15950, y + 200, h }, size, tees, 0);
	plant_side.assign(tees.begin() + 3, tees.end());
	auto raised = [&](const Way& w)		// above the other pipes
	{
		Path path = fromShaft(w, zf);
		const Vec3 p = path.back();
		path.back() = { p.x, w.riser->y, h };
		path.push_back({ p.x, p.y, h });
		return path;
	};
	std::vector<Branch> room_side = { { 0, DOWN, size }, { 0, DOWN, size } };
	{
		Path path = raised(TO_HEATING);
		path.push_back({ 16000, TO_HEATING.y, h });
		path.push_back({ 16000, 9500, h });
		line(HEATING, f, {}, path, WEST, size, room_side, { { x_pumps[0], 9500, h }, { x_pumps[1], 9500, h } });
	}
	pumps(HEATING, "Pump 30 m3/h, heating", 145, size.w, y_pumps, plant_side, room_side);
	std::vector<Branch> back = { { 0, DOWN, size }, { 0, DOWN, size }, { 0, DOWN, size } };
	{
		Path path = raised(TO_HEATING_RETURN), at;
		path.push_back({ 16250, TO_HEATING_RETURN.y, h });
		path.push_back({ 16250, y - 200, h });
		for (double x : xs) { at.push_back({ x + 335, y - 200, h }); }
		line(HEATING_RETURN, f, {}, path, WEST, size, back, at);
	}
	// from the yard through B1
	for (bool returns : { false, true })
	{
		const Medium& m = returns ? HEATING_RETURN : HEATING;
		const double x_down = (returns ? HEATING_STREET_RETURN : HEATING_STREET).x, side = returns ? -1 : 1, y_header = y + side * 500, y_down = HEATING_STREET.y, y_yard = returns ? 7850 : 7600;
		net.plant(m, net.run(m, B2, {}, { { YARD, y_yard, street }, { 38600, y_yard, street } }, size));
		std::vector<Branch> down = { { 0, DOWN, size }, { 0, DOWN, size }, { 0, DOWN, size } };
		Path at;
		for (double x : xs) { at.push_back({ x + 560, y_header, low }); }
		line(m, f, {}, { { 38600, y_yard, street }, { x_down, y_yard, street }, { x_down, y_down, street }, { x_down, y_down, low }, { x_down, y_header, low } }, WEST, size, down, at);
		for (size_t i = 0; i < xs.size(); ++i)
		{
			const double x = xs[i] + 560, ys = y + side * 200;
			const Vec3 end = { xs[i] + 420, ys, zf + 400 };
			net.join(m, B2, net.run(m, B2, down[i].tee, { down[i].end, { x, y_header, end.z }, { x, ys, end.z }, end }, size), exchangers[i], end);
			const Branch& up = returns ? back[i] : tees[i];
			const Vec3 top = { xs[i] + 335, ys, zf + 1244.5 };
			net.join(m, B2, exchangers[i], net.run(m, B2, up.tee, { up.end, top }, size), top);
		}
	}
}

// Two chillers, cooled by ground water from wells in the yard, with two pumps for the chilled water
void ShardServices::coolingPlant()
{
	const double zf = z(B2), h = zf + mainHeight(B2), x = 24200, y_pumps = 9600, y_from = 10400;
	Floor f;
	f.level = B2;
	const Size size = { RISER_CHILLED.size };
	const double leg = size.w * 0.9;
	const std::vector<double> ys = { 7300, 4850 };
	std::vector<Element> chillers;
	const std::vector<Body> chiller = chillerBody(), vessel = vesselBody();
	for (double y : ys) { chillers.push_back(machine(Kind::CHILLER, B2, Flow::CHILLED_WATER, "Chiller 450 kW", "cooled by ground water, two circuits, refrigerant R1234ze, SEER 9.1", 3900, chiller, frameAt(x, y, zf), { { "Pset_ChillerTypeCommon", "NominalCapacity", Property::POWER, 450000 } })); }
	for (double xv : { 27900.0, 29300.0 }) { machine(Kind::VESSEL, B2, Flow::CHILLED_WATER, "Buffer vessel 2000 l", "chilled water, insulated", 420, vessel, frameAt(xv, 5700, zf)); }
	auto header = [&](const Medium& m, const Element& from, const Path& path, double x_header, bool supplies)
	{
		std::vector<Branch> down = { { 0, DOWN, size }, { 0, DOWN, size } };
		line(m, f, from, path, SOUTH, size, down, { { x_header, ys[0], h }, { x_header, ys[1], h } });
		for (size_t i = 0; i < ys.size(); ++i)
		{
			const Vec3 end = { x_header, ys[i], zf + 1950 };
			const Element pipe = net.run(m, B2, down[i].tee, { down[i].end, end }, size);
			supplies ? net.join(m, B2, chillers[i], pipe, end) : net.join(m, B2, pipe, chillers[i], end);
		}
	};
	{
		Path path = fromShaft(TO_CHILLED, zf);
		path.push_back({ 25360, TO_CHILLED.y, h });
		path.push_back({ 25360, 8000, h });
		header(CHILLED, {}, path, 25360, true);
	}
	{
		const std::vector<double> x_pumps = { 28050, 27300 };
		const double x_in = 28350, x_header = 25530, y_header = 8800;
		Path path = fromShaft(TO_RETURN, zf);
		path.push_back({ x_in, TO_RETURN.y, h });
		path.push_back({ x_in, y_from, h });
		std::vector<Branch> room_side = { { 0, DOWN, size }, { 0, DOWN, size } }, plant_side = room_side;
		line(CHILLED_RETURN, f, {}, path, WEST, size, room_side, { { x_pumps[0], y_from, h }, { x_pumps[1], y_from, h } });
		line(CHILLED_RETURN, f, {}, { { x_pumps[0] + 160, y_header, h } }, WEST, size, plant_side, { { x_pumps[0], y_header, h }, { x_pumps[1], y_header, h } }, -(x_header + leg));
		pumps(CHILLED_RETURN, "Pump 65 m3/h, chilled water", 145, size.w, y_pumps, plant_side, room_side);
		header(CHILLED_RETURN, {}, { { x_header + leg, y_header, h }, { x_header, y_header, h } }, x_header, true);
	}
	for (bool returns : { false, true })
	{
		const Medium& m = returns ? COOLING_RETURN : COOLING;
		const double y = returns ? 8200 : 8500, x_header = returns ? 25940 : 25730;
		const Element from_well = net.run(m, B2, {}, { { YARD, y, h }, { 38600, y, h } }, size);
		net.plant(m, from_well);
		header(m, from_well, { { 38600, y, h }, { x_header, y, h } }, x_header, false);
	}
}

// Drinking water: the meter in B1. The storeys up to L11 have the pressure of the town main, those above it a booster set
void ShardServices::waterSupply()
{
	const double zf = z(B2), upper = z(B1), h = zf + BASEMENT_WATER, x = WATER_DOWN.x, y = WATER_DOWN.y, leg = RISER_WATER.size * 0.9;
	const Size size = { 76.1 }, riser = { RISER_WATER.size };
	Floor f;
	f.level = B2;
	const Element meter = machine(Kind::VALVE, B1, Flow::COLD_WATER, "Water connection DN 65", "meter, filter and pressure reducer", 90, waterMeterBody(), frameAt(35400, y - 130, upper));
	const Vec3 in_meter = { 36300, y, upper + 900 }, out_meter = { 34500, y, upper + 900 };
	net.plant(COLD_WATER, net.run(COLD_WATER, B1, {}, { { YARD, y, upper + 2600 }, { 38600, y, upper + 2600 } }, size));
	net.join(COLD_WATER, B1, net.run(COLD_WATER, B1, {}, { { 38600, y, upper + 2600 }, { 36900, y, upper + 2600 }, { 36900, y, upper + 900 }, in_meter }, size), meter, in_meter);
	const Vec3 behind = { 34300, y, upper + 900 };
	net.run(COLD_WATER, B1, meter, { out_meter, behind }, size);
	std::vector<Branch> tees = { { 0, NORTH, riser }, { 0, NORTH, riser }, { 0, DOWN, riser } };		// lower storeys, fire fighting water, booster set
	line(COLD_WATER, f, {}, { behind, { x, y, upper + 900 }, { x, y, h } }, EAST, size, tees, { { 33700, y, h }, { 34000, y, h }, { 34600, y, h } });
	net.run(COLD_WATER, B2, tees[0].tee, { tees[0].end, { 33700, 11600, h }, { 32880, 11600, h }, { 32880, RISER_WATER.y, h }, { RISER_WATER.x, RISER_WATER.y, h }, { RISER_WATER.x, RISER_WATER.y, h + leg } }, riser);
	std::vector<Body> set = { a.box(-750, -450, 0, 750, 450, 90, "black"), a.cylinder({ -800, -375, 300 }, { 800, -375, 300 }, 76, "stainless"), a.cylinder({ -800, 375, 300 }, { 800, 375, 300 }, 76, "stainless"), a.box(-200, -60, 1250, 200, 60, 1700, "equipment light"), a.box(-30, -30, 1190, 30, 30, 1250, "steel") };
	for (double xp : { -500.0, 0.0, 500.0 }) { for (const Body& b : { a.box(xp - 130, -130, 90, xp + 130, 130, 260, "equipment"), a.cylinder({ xp, 0, 260 }, { xp, 0, 850 }, 190, "stainless"), a.cylinder({ xp, 0, 850 }, { xp, 0, 1190 }, 170, "graphite"), a.cylinder({ xp, -375, 300 }, { xp, -130, 200 }, 54, "stainless"), a.cylinder({ xp, 130, 200 }, { xp, 375, 300 }, 54, "stainless") }) { set.push_back(b); } }
	const Element booster = machine(Kind::PUMP, B2, Flow::COLD_WATER, "Booster set 8 m3/h, 120 m", "drinking water for L12 to L23, three pumps, one of them as reserve", 310, set, frameAt(34225, 8300, zf).turned(90));
	const Vec3 suction = { 34600, 7500, zf + 300 };
	net.join(COLD_WATER, B2, net.run(COLD_WATER, B2, tees[2].tee, { tees[2].end, { 34600, y, zf + 300 }, suction }, riser), booster, suction);
	net.run(COLD_WATER, B2, booster, { { 33850, 9100, zf + 300 }, { 33850, 9500, zf + 300 }, { 33850, 9500, h }, { 33850, 11750, h }, { 33000, 11750, h }, { 33000, RISER_WATER_HIGH.y, h }, { RISER_WATER_HIGH.x, RISER_WATER_HIGH.y, h }, { RISER_WATER_HIGH.x, RISER_WATER_HIGH.y, h + leg } }, riser);

	// fire fighting water: separated from the drinking water by a tank with a free inlet
	const double y_station = 24200, low = zf + 2750, wet_leg = WET_RISER_SIZE * 0.9;
	const Element station = machine(Kind::PUMP, B2, Flow::SPRINKLER, "Fire fighting water station 36 m3/h", "break tank with free inlet and two pumps, for three hydrants at the same time, on the emergency supply", 640, { a.box(-1000, -450, 0, 1000, 450, 100, "black"), a.box(-950, -430, 100, 250, 430, 1750, "equipment light"), a.box(300, -430, 100, 1000, 430, 1300, "equipment light"), a.box(380, -438, 900, 920, -430, 1240, "screen on"), a.cylinder({ -800, 0, 1750 }, { -800, 0, 1900 }, 120, "stainless"), a.cylinder({ 800, 0, 1300 }, { 800, 0, 1900 }, 120, "pipe sprinkler") }, frameAt(34300, y_station, zf).turned(180));
	const Vec3 in = { 35100, y_station, zf + 1900 }, out = { 33500, y_station, zf + 1900 };
	net.join(COLD_WATER, B2, net.run(COLD_WATER, B2, tees[1].tee, { tees[1].end, { 34000, 23000, h }, { in.x, 23000, h }, { in.x, y_station, h }, in }, riser), station, in);
	net.run(HYDRANTS, B2, station, { out, { out.x, y_station, low }, { out.x, 23300, low }, { WET_RISER_1.x, 23300, low }, { WET_RISER_1.x, WET_RISER_1.y, low }, { WET_RISER_1.x, WET_RISER_1.y, low + wet_leg } }, { WET_RISER_SIZE });
}

// Tank and two pumps for the sprinklers, and the pipes to both risers
void ShardServices::sprinklerCentre()
{
	const double zf = z(B2), h = zf + mainHeight(B2), low = zf + 2750, axis = zf + 330, leg = RISER_FIRE_SIZE * 0.9;
	const Size size = { RISER_FIRE_SIZE };
	Floor f;
	f.level = B2;
	const double wx = 1900, wy = 2450, x_tank = 35700, y_tank = 27150;
	std::vector<Body> body = { a.extrude(a.polygon(rect(-wx, -wy, wx, wy), { rect(-wx + 20, -wy + 20, wx - 20, wy - 20) }), frameAt(0, 0, 120), 2700, "galvanised"), a.box(-wx, -wy, 60, wx, wy, 120, "galvanised"), a.box(-wx + 20, -wy + 20, 120, wx - 20, wy - 20, 2650, "water") };
	for (double x : { -wx, -100.0, wx - 200 }) { body.push_back(a.box(x, -wy, 0, x + 200, wy, 60, "black")); }
	for (double y = -2200; y < 2300; y += 1466) { body.push_back(a.box(-wx - 60, y - 40, 120, -wx, y + 40, 2820, "steel")); body.push_back(a.box(wx, y - 40, 120, wx + 40, y + 40, 2820, "steel")); }
	const Element tank = machine(Kind::TANK, B2, Flow::SPRINKLER, "Sprinkler tank 45 m3", "bolted steel panels with lining, 5 mm/min on 144 m2 for 60 minutes", 2500, body, frameAt(x_tank, y_tank, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 45 } });
	const std::vector<double> ys = { 28616, 27150 };
	const double x_pump = 32900, x_up = 32300, x_second = 33750;
	std::vector<Branch> tees = { { 0, DOWN, size }, { 0, DOWN, size }, { 0, EAST, size }, { 0, UP, BASEMENT_FIRE } };		// pumps, second riser, basements
	line(FIRE_WATER, f, {}, { { x_up, 28800, h } }, SOUTH, size, tees, { { x_up, ys[0], h }, { x_up, ys[1], h }, { x_up, 26000, h }, { x_up, GRID_Y, h } }, -(RISER_FIRE.y + leg));
	const std::vector<Body> pump = pumpBody();
	for (size_t i = 0; i < ys.size(); ++i)
	{
		const Element p = machine(Kind::PUMP, B2, Flow::SPRINKLER, "Sprinkler pump 1500 l/min, 12 bar", "vertical inline, 45 kW, on the emergency supply, one of two as reserve", 380, pump, frameAt(x_pump, ys[i], zf));
		const Vec3 in = { x_pump + 260, ys[i], axis }, out = { x_pump - 260, ys[i], axis };
		net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, tank, { { x_tank - wx, ys[i], axis }, in }, size), p, in);
		net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, p, { out, { x_up, ys[i], axis }, tees[i].end }, size), tees[i].tee, tees[i].end);
	}
	net.run(FIRE_WATER, B2, {}, { { x_up, RISER_FIRE.y + leg, h }, { x_up, RISER_FIRE.y, h }, { RISER_FIRE.x, RISER_FIRE.y, h }, { RISER_FIRE.x, RISER_FIRE.y, h + leg } }, size);
	net.run(FIRE_WATER, B2, tees[2].tee, { tees[2].end, { x_second, 26000, h }, { x_second, 24300, h }, { x_second, 24300, low }, { x_second, 12600, low }, { FIRE_RISER_2.x, 12600, low }, { FIRE_RISER_2.x, FIRE_RISER_2.y, low }, { FIRE_RISER_2.x, FIRE_RISER_2.y, low + leg } }, size);
	outlets[{ &FIRE_WATER, B2 }] = tees[3];
}

void ShardServices::electricalPlant()
{
	const double zf = z(B1);
	switchboard(B1, "Low voltage switchboard", "8 fields, 3 x 1600 A, with couplings", 8, 3400, frameAt(15600, 3022, zf));
	switchboard(B1, "Medium voltage switchgear", "3 fields, 20 kV, SF6 free", 3, 1150, frameAt(23300, 3022, zf));
	const std::vector<Body> transformer = transformerBody();
	for (double x : { 16600.0, 18800.0, 21000.0 }) { machine(Kind::TRANSFORMER, B1, Flow::ELECTRICAL, "Transformer 1000 kVA", "cast resin, 20 / 0.4 kV, one of three as reserve", 2300, transformer, frameAt(x, -1500, zf), { { "Pset_TransformerTypeCommon", "MaximumApparentPower", Property::POWER, 1000000 } }); }
	machine(Kind::GENERATOR, B1, Flow::ELECTRICAL, "Emergency generator 630 kVA", "diesel engine with silencer, for the fire fighting lift, the overpressure of the stairs, smoke extraction and the pumps of the fire protection", 4600, generatorBody(), frameAt(28200, -1500, zf).turned(-90));
	machine(Kind::TANK, B1, Flow::ELECTRICAL, "Fuel tank 1000 l", "double-walled, for 8 hours", 310, { a.box(-700, -450, 80, 700, 450, 1250, "equipment"), a.box(-700, -450, 0, -600, 450, 80, "black"), a.box(600, -450, 0, 700, 450, 80, "black"), a.cylinder({ 350, 0, 1250 }, { 350, 0, 1330 }, 160, "steel") }, frameAt(28100, -5000, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 1 } });
	switchboard(B1, "Central battery", "emergency lighting, 3 hours, 216 V", 3, 1900, frameAt(4800, 9660, zf));
	switchboard(B1, "Data and telecommunications connection", "two providers with separate fibre cables", 2, 420, frameAt(9000, 3022, zf));
	for (int level : { B2, B1 }) { doors(level); }
}

std::vector<ShardServices::Spot> ShardServices::headsAlong(int level, const Vec3& from, const Vec3& d, double reach, double height, const Path& blocked) const
{
	const double spacing = 3000, step = 10;
	auto roomAt = [&](const Vec3& p)
	{
		if (level == B1 && WC_BLOCK.contains(p.x, p.y)) { return -1; }
		const bool lobby = p.x > 19250 && p.x < 22450 && p.y > CORE_1.y0 && p.y < CORE_1.y1;
		if (p.x > CORE_1.x0 && p.x < CORE_1.x1 && p.y > CORE_1.y0 && p.y < CORE_1.y1 && !lobby) { return -1; }
		for (const RoomArea& r : t.rooms) { if (r.level == level && contains(r.region.outline, p.x, p.y) && std::none_of(r.region.voids.begin(), r.region.voids.end(), [&](const Polygon& v) { return contains(v, p.x, p.y); })) { return r.space; } }
		return -1;
	};
	std::vector<Spot> heads;
	double start = 0;
	int room = -1;
	for (double s = 0; s <= reach + step; s += step)
	{
		const int here = s > reach ? -1 : roomAt(from + d * s);
		if (here == room) { continue; }
		const double l = s - start;
		if (room >= 0 && l > 500)
		{
			int n = static_cast<int>(std::ceil(l / spacing));
			if (n > 1 && l / n < 2000) { --n; }
			for (int i = 0; i < n; ++i)
			{
				double at = start + (i + 0.5) * l / n;
				for (const Vec3& b : blocked) { if (std::abs(dot(b - from, d) - at) < 90 && length(b - from - d * dot(b - from, d)) < 1) { at = dot(b - from, d) + 100; } }
				const Vec3 p = from + d * at;
				Spot head;
				head.level = level;
				head.type = InCeiling::SPRINKLER;
				head.x = p.x;
				head.y = p.y;
				head.z = height;
				// the next one in the same room is at least 2 m away
				if (std::none_of(t.devices.begin(), t.devices.end(), [&](const CeilingDevice& q) { return q.level == level && q.type == InCeiling::SPRINKLER && std::hypot(q.x - p.x, q.y - p.y) < 2000 && t.where(level, q.x, q.y) == t.where(level, p.x, p.y); })) { heads.push_back(head); }
			}
		}
		room = here;
		start = s;
	}
	return heads;
}

void ShardServices::basementLine(Floor& f, const Element& from, const Path& path, const Vec3& d, double reach, std::vector<Branch>* more, const Path& more_at, Size size)
{
	const Vec3& start = path.back();
	const std::vector<Spot> heads = headsAlong(f.level, start, d, reach, start.z - (size.w > 50 ? 100 : 80), more_at);
	sprinklers(f, from, path, d, heads, more, more_at, -1e9, size);
	const double ceiling = f.level == B2 ? 3550 : 3950;
	for (const Spot& s : heads)
	{
		t.devices.push_back({ f.level, InCeiling::SPRINKLER, s.x, s.y, s.z - z(f.level) });
		f.spots.push_back(s);
	}
	for (size_t i = 0; i < heads.size(); i += 2)
	{
		double x = heads[i].x + d.y * 250, y = heads[i].y + (heads[i].x == LOBBY_SPRINKLERS ? 700 : d.x * 250);
		const int room = t.where(f.level, heads[i].x, heads[i].y);
		if (t.where(f.level, x + 100, y) != room || t.where(f.level, x - 100, y) != room) { x = heads[i].x - d.y * 250; y = heads[i].y - d.x * 250; }		// on the other side of the pipe
		if (std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - x) < BASEMENT_COLUMN / 2 + 100 && std::abs(c.y - y) < BASEMENT_COLUMN / 2 + 100; })) { device(f.level, Flow::FIRE_ALARM, smokeDetector(), frameAt(x, y, z(f.level) + ceiling)); }
	}
}

// One main along the southern corridor, one behind the core and one along the northern corridor. Lines below the slab lead from them into all rooms
void ShardServices::basementSprinklers()
{
	const Size main_size = BASEMENT_FIRE;
	const double leg = main_size.w * 0.9, x0 = SPRINKLERS_UP.x, h2 = z(B2) + 3310;
	for (int level : { B2, B1 })
	{
		const bool lower = level == B2;
		Floor f;
		f.level = level;
		const double h = z(level) + (lower ? 3310 : 3500), up = h + 130;
		struct Line { double x; bool south; };
		const double X_WEST = -1000, y_west = 16800;		// the sharp end has a main of its own
		std::vector<Line> lines;
		for (double x : { -300.0, 2800.0, 5900.0, 9000.0, 12000.0, 14100.0, 16550.0, 19500.0, 23200.0, 25700.0, 28300.0, 30900.0, 33300.0, 36500.0 }) { lines.push_back({ x, true }); }
		for (double x : { X_WEST, 2000.0, 5000.0, 8200.0, 10300.0, 12300.0, LOBBY_SPRINKLERS }) { lines.push_back({ x, false }); }
		std::vector<Branch> tees;
		Path at;
		for (const Line& l : lines) { tees.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ l.x, GRID_Y, h }); }
		tees.push_back({ 0, SOUTH, main_size });
		at.push_back({ GRID_X, GRID_Y, h });
		const double start = x0 - leg, west = -1750;
		if (lower)
		{
			const Branch& b = outlets.at({ &FIRE_WATER, B2 });
			tees.push_back({ 0, DOWN, main_size });
			at.push_back({ b.end.x, GRID_Y, h });
			basementLine(f, {}, { { start, GRID_Y, h } }, WEST, start - west, &tees, at, main_size);
			net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, b.tee, { b.end, tees.back().end }, main_size), tees.back().tee, tees.back().end);
		}
		else { basementLine(f, {}, { { start, GRID_Y, h2 }, { x0, GRID_Y, h2 }, { x0, SPRINKLERS_UP.y, h2 }, { x0, SPRINKLERS_UP.y, h }, { x0, GRID_Y, h } }, WEST, x0 - west, &tees, at, main_size); }
		for (size_t i = 0; i < lines.size(); ++i)
		{
			const Line& l = lines[i];
			const double end = l.south ? 46000 : l.x == LOBBY_SPRINKLERS ? 13900 : -9000;
			if (l.x == X_WEST)
			{
				std::vector<Branch> row = { { 0, WEST, BRANCH_FIRE } }, across = { { 0, NORTH, BRANCH_FIRE }, { 0, SOUTH, BRANCH_FIRE }, { 0, NORTH, BRANCH_FIRE }, { 0, SOUTH, BRANCH_FIRE } };
				basementLine(f, tees[i].tee, { tees[i].end, { l.x, GRID_Y, up } }, SOUTH, GRID_Y + 9000, &row, { { l.x, y_west, up } });
				basementLine(f, row[0].tee, { row[0].end }, WEST, 9000, &across, { { -3500, y_west, up }, { -3900, y_west, up }, { -6300, y_west, up }, { -6700, y_west, up } });
				for (const Branch& b : across) { basementLine(f, b.tee, { b.end }, b.direction, 15000); }
				continue;
			}
			basementLine(f, tees[i].tee, { tees[i].end, { l.x, GRID_Y, up } }, l.south ? NORTH : SOUTH, std::abs(end - GRID_Y));
		}
		// main behind the core
		const Branch& behind = tees[lines.size()];
		std::vector<double> rows;
		if (lower) { rows = { 15500, 18700, 21900 }; }		// the toilets are in B1
		std::vector<Branch> to_rows = { { 0, WEST, main_size } };
		at = { { GRID_X, 12580, h } };
		for (double y : rows) { to_rows.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ GRID_X, y, h }); }
		basementLine(f, behind.tee, { behind.end }, SOUTH, behind.end.y - 6500, &to_rows, at, main_size);
		for (size_t i = 0; i < rows.size(); ++i) { basementLine(f, to_rows[i + 1].tee, { to_rows[i + 1].end, { GRID_X, rows[i], up } }, WEST, GRID_X - 31800); }
		// main along the northern corridor
		const double y_north = 11900, x_turn = 34900;
		const std::vector<double> xs = { 33250, 30700, 27800, 25400, 23200, 20000, 17200, 14300 };
		std::vector<Branch> to_north;
		at.clear();
		for (double x : xs) { to_north.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ x, y_north, h }); }
		basementLine(f, to_rows[0].tee, { to_rows[0].end, { x_turn, 12580, h }, { x_turn, y_north, h } }, WEST, x_turn - 14000, &to_north, at, main_size);
		for (size_t i = 0; i < xs.size(); ++i) { basementLine(f, to_north[i].tee, { to_north[i].end, { xs[i], y_north, up } }, SOUTH, y_north + 9000); }
	}
}

// ---- check of the sprinklers ---------------------------------------------------------------------------------------
// The longest distance from a point of a room to the next sprinkler without a wall between them. Rooms without a fire load have none
void ShardServices::checkSprinklers()
{
	const std::set<std::string> without = { "Stair 1", "Stair 2", "Vestibule of stair 1", "Vestibule of stair 2", "Air shaft south", "Air shaft north", "Pipe shaft", "Toilets women", "Toilets men", "Accessible toilet", "Installation shaft", "Electrical room", "Data room" };
	const double step = 150, reach = 4500;
	std::map<int, std::string> names;
	for (const auto& [id, space] : a.spaces()) { names[id] = space.info.name; }
	using Line = std::pair<Pt, Pt>;
	std::map<int, std::vector<Line> > walls;
	for (const Building::Partition& w : t.partitions) { walls[w.level].push_back({ w.from, w.to }); }
	for (const FireWall& w : t.fireWalls) { const Vec3 end = w.frame.at(w.length, 0, 0).o; walls[w.level].push_back({ { w.frame.o.x, w.frame.o.y }, { end.x, end.y } }); }
	for (int level = B2; level <= PLANT; ++level) { const Polygon p = rect(CORE_1.x0 + 150, CORE_1.y0 + 150, CORE_1.x1 - 150, CORE_1.y1 - 150); for (int i = 0; i < 4; ++i) { walls[level].push_back({ p[i], p[(i + 1) % 4] }); } }
	auto side = [](const Pt& p, const Pt& q, const Pt& r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x) > 0; };
	for (const RoomArea& r : t.rooms)
	{
		if (without.count(names[r.space])) { continue; }
		const Rect box = bounds(r.region.outline);
		std::vector<Line> near;
		for (const Line& w : walls[r.level]) { if (std::max(w.first.x, w.second.x) > box.x0 - reach && std::min(w.first.x, w.second.x) < box.x1 + reach && std::max(w.first.y, w.second.y) > box.y0 - reach && std::min(w.first.y, w.second.y) < box.y1 + reach) { near.push_back(w); } }
		GlassShards::Sprinklers s = { r.level, names[r.space], 0, 1e9, 0, 0, {} };
		std::vector<Pt> heads;
		for (const CeilingDevice& d : t.devices)
		{
			if (d.level != r.level || d.type != InCeiling::SPRINKLER || d.x < box.x0 - reach || d.x > box.x1 + reach || d.y < box.y0 - reach || d.y > box.y1 + reach) { continue; }
			if (t.where(r.level, d.x, d.y) == r.space) { for (const Pt& p : heads) { if (t.where(r.level, p.x, p.y) == r.space) { s.spacing = std::min(s.spacing, std::hypot(p.x - d.x, p.y - d.y)); } } ++s.heads; }
			heads.push_back({ d.x, d.y });
		}
		for (double x = box.x0 + step / 2; x < box.x1; x += step)
		{
			for (double y = box.y0 + step / 2; y < box.y1; y += step)
			{
				const Pt p = { x, y };
				// below the glass roofs and the main stair, open up to the next ceiling
				auto open = [&](double u, double v) { return (r.level == L1 && MAIN_STAIR.contains(u, v)) || std::any_of(t.voids[r.level + 1].begin(), t.voids[r.level + 1].end(), [&](const Polygon& q) { return contains(q, u, v); }); };
				bool below_opening = open(x, y);
				for (double u : { -450.0, 0.0, 450.0 }) { for (double v : { -450.0, 0.0, 450.0 }) { below_opening = below_opening || open(x + u, y + v); } }
				if (below_opening) { continue; }
				if (!contains(r.region.outline, x, y) || std::any_of(r.region.voids.begin(), r.region.voids.end(), [&](const Polygon& v) { return contains(v, x, y); })) { continue; }
				s.area += step * step / 1e6;
				double best = reach;
				for (const Pt& h : heads)
				{
					const double l = std::hypot(h.x - x, h.y - y);
					if (l < best && std::none_of(near.begin(), near.end(), [&](const Line& w) { return side(p, h, w.first) != side(p, h, w.second) && side(w.first, w.second, p) != side(w.first, w.second, h); })) { best = l; }
				}
				if (best > s.distance) { s.distance = best; s.at = p; }
			}
		}
		t.sprinklers.push_back(s);
	}
}
