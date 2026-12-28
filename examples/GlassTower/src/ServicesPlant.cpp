#include <algorithm>
#include <cstdio>
#include <iostream>
#include <set>
#include <stdexcept>

#include "Facade.h"
#include "TowerServices.h"

// The plant rooms in the basements and below the crown of the high prism, and the pipes of the winter garden

namespace
{
	const double HEATING_PIPES = 3230;							// axis in B2. They pass above the chilled water
	// ways of the pipes from the shaft to the plant rooms in B2: x beside the core, y in front of it. They turn one after the other without crossing each other
	struct Way { const PipeRiser* riser; double x, y; };
	const Way TO_CHILLED = { &RISER_CHILLED, 31850, 12900 }, TO_RETURN = { &RISER_RETURN, 32030, 12720 }, TO_COOLING = { &RISER_COOLING, 32220, 12520 }, TO_COOLING_RETURN = { &RISER_COOLING_RETURN, 32430, 12310 };
	const Way TO_HEATING = { &RISER_HEATING, 32620, 12130 }, TO_HEATING_RETURN = { &RISER_HEATING_RETURN, 32750, 12010 };

	const double STREET = 1500;									// the pipes to the street end here, y
	const Size BASEMENT_FIRE = { 60.3 };							// mains of the sprinklers in the basements
	const double GRID_Y = 24300, GRID_X = 36800;				// their axes

	std::vector<Vec3> fromShaft(const Way& w, double floor)
	{
		const PipeRiser& r = *w.riser;
		const double main = floor + mainHeight(B2);
		return { { r.x, r.y, main + r.size * 0.9 }, { r.x, r.y, main }, { w.x, r.y, main }, { w.x, w.y, main } };
	}
}

// ---- winter garden ------------------------------------------------------------------------------------------------
void TowerServices::winterGarden()
{
	const double zf = z(L18);
	// supply air from the floor below, through the shaft of core 2
	{
		const Branch& b = outlets.at({ &SUPPLY, L17 });
		const Vec3 end = { GARDEN_DUCT.x, 36900, zf + GARDEN_OUTLET };
		PartDef* nozzle = a.part(Kind::DIFFUSER, "Jet nozzle 315", "blows the air along the glass roof, 1400 m3/h, throw 14 m", "Aluminium", "aluminium", { a.cylinder({ 0, 0, 0 }, { 0, 90, 0 }, 315), a.cylinder({ 0, 90, 0 }, { 0, 110, 0 }, 420), a.cylinder({ 0, 110, 0 }, { 0, 190, 0 }, 250), a.cylinder({ 0, 190, 0 }, { 0, 192, 0 }, 210, "black") });
		nozzle->weight = 6;
		net.device(SUPPLY, L18, nozzle, frameAt(end), net.run(SUPPLY, L18, b.tee, { b.end, { GARDEN_DUCT.x, GARDEN_DUCT.y, b.end.z }, { GARDEN_DUCT.x, GARDEN_DUCT.y, end.z }, end }, b.size), end);
	}
	// heating: from the shaft of core 1 through B1 to the shaft of core 2, up to the pavement, then along the glass behind the trench heaters
	const std::vector<FacadeEdge> edges = facadeEdges(LOW_PRISM);
	const Size size = { 28 };
	for (int i = 0; i < 2; ++i)
	{
		const Medium& m = i ? HEATING_RETURN : HEATING;
		const Branch& b = outlets.at({ &m, B1 });
		const double distance = i ? 845 : 775, h = zf - (i ? 115 : 65), x = i ? 32400 : 32520, x_shaft = 31500, y = GARDEN_PIPES[i], leg = size.w * 0.9;
		net.run(m, B1, b.tee, { b.end, { x, b.end.y, b.end.z }, { x, y, b.end.z }, { x_shaft, y, b.end.z }, { x_shaft, y, h - 100 } }, b.size);
		const Polygon line = offsetPolygon(LOW_PRISM, { distance });
		auto corner = [&](size_t k) { const Pt& p = line[k % line.size()]; return Vec3{ p.x, p.y, h }; };
		// the pipe from the shaft meets the first side at a right angle
		const Vec3 in = edges[0].f.y;
		const double s_feed = ((y - in.y * 600) - line[0].y) / edges[0].f.x.y;
		const Vec3 feed = corner(0) + edges[0].f.x * s_feed;
		std::vector<Vec3> turns;		// corners of the pipe between the mains
		auto pipeAlong = [&](size_t e, const Vec3& from, const Vec3& to, bool from_end, const std::vector<const GlassTower::Heater*>& heaters)
		{
			const Vec3 d = edges[e].f.x;
			std::vector<Branch> tees;
			for (const GlassTower::Heater* q : heaters) { tees.push_back({ dot(edges[e].f.point({ (q->from + q->to) / 2 + (i ? 150 : -150), distance, h }) - from, d), -edges[e].f.y, { 15 } }); }
			if (e == 0) { tees.push_back({ dot(feed - from, d), in, size }); }
			net.main(m, L18, from, to, size, tees, e == 0 ? tees.back().at : from_end ? 1e6 : 0);
			for (size_t k = 0; k < heaters.size(); ++k)
			{
				const Vec3 end = tees[k].end - edges[e].f.y * (dot(tees[k].end - edges[e].f.o, edges[e].f.y) - 710);
				net.join(m, L18, net.run(m, L18, tees[k].tee, { tees[k].end, end }, { 15 }), heaters[k]->element, end);
			}
			if (e == 0) { net.run(m, L18, tees.back().tee, { tees.back().end, feed + in * 600, { x_shaft, y, h }, { x_shaft, y, h - 100 } }, size); }
		};
		for (size_t e = 0; e < edges.size(); ++e)
		{
			std::vector<const GlassTower::Heater*> first, second;		// the side to the hall has heaters at both ends only
			for (const GlassTower::Heater& q : t.heaters) { if (q.edge == e) { (e == 4 && q.from > 10000 ? second : first).push_back(&q); } }
			const Vec3 d = edges[e].f.x, from = corner(e) + d * leg, to = corner(e + 1) - d * leg;
			if (e < 4) { pipeAlong(e, from, to, false, first); }
			else
			{
				pipeAlong(e, from, from + d * (first.back()->to - dot(from - edges[e].f.o, d)), false, first);
				pipeAlong(e, to - d * (dot(to - edges[e].f.o, d) - second.front()->from), to, true, second);
			}
			net.run(m, L18, {}, { corner(e) - edges[(e + 4) % 5].f.x * leg, corner(e), from }, size);
		}
	}
}

// ---- basements ----------------------------------------------------------------------------------------------------
void TowerServices::pumps(const Medium& m, const std::string& name, double weight, double size, double y, const std::vector<Branch>& plant_side, const std::vector<Branch>& room_side)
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

void TowerServices::basementPipes()
{
	heatingPlant();
	coolingPlant();
	waterSupply();
	sprinklerCentre();
	// waste water. The toilets in B1 are lower than the sewer: a lifting station with two pumps
	const double collector = z(L1) - 750, low = z(B1) - 750, zf = z(B2);
	wasteWater(L1, L20, collector, z(PLANT) + 650, { { 31790, 23900, collector }, { 36250, 23900, collector }, { 36250, 12300, collector }, { 34600, 12300, collector }, { 34600, STREET, collector } });
	const Vec3 inlet = { 35600, 24100, zf + 900 }, outlet = { 36050, 23900, zf + 900 };
	const Element last = wasteWater(B1, B1, low, z(B1) + 1500, { { 31790, 24100, low }, { inlet.x, inlet.y, low }, inlet });
	KindInfo info;
	info.ifcClass = "IfcPump";
	info.predefinedType = "SUMPPUMP";
	info.markPrefix = "LS";
	info.propertySet = "Pset_PumpTypeCommon";
	info.costGroup = 411;
	info.clash = ClashGroup::SERVICES;
	const Element station = machine(a.addKind(info), B2, Flow::WASTE_WATER, "Lifting station", "for the toilets in B1, closed tank 300 l, two pumps, with check valves", 160, { a.box(-600, -450, 0, 600, 450, 760, "equipment"), a.cylinder({ 0, 100, 760 }, { 0, 100, 900 }, 200, "graphite"), a.cylinder({ 450, -100, 760 }, { 450, -100, 900 }, 140, "graphite"), a.cylinder({ -350, -150, 760 }, { -350, -150, 1100 }, 220, "graphite"), a.cylinder({ -50, -200, 760 }, { -50, -200, 1100 }, 220, "graphite") }, frameAt(35600, 24000, zf));
	net.join(WASTE, B2, station, last, inlet);
	const double x = WASTE_UP.x, y = WASTE_UP.y;
	const Element pressure = net.run(WASTE, B2, {}, { outlet, { outlet.x, outlet.y, zf + 2500 }, { x, outlet.y, zf + 2500 }, { x, y, zf + 2500 }, { x, y, collector }, { 36500, y, collector }, { 36500, 12050, collector }, { 34850, 12050, collector }, { 34850, STREET, collector } }, { 88.9 });
	net.plant(WASTE, pressure);
	PartDef* valve = a.part(Kind::VALVE, "Air admittance valve DN 100", "at the upper end of the stack", "Plastic", "white", { a.cylinder({ 0, 0, 0 }, { 0, 0, 60 }, 125), a.cylinder({ 0, 0, 60 }, { 0, 0, 130 }, 95) });
	for (double ys : { 15100.0, 20900.0 }) { device(B1, Flow::WASTE_WATER, valve, frameAt(31790, ys, z(B1) + 1500)); }
}

// District heating: three heat exchangers, and two pumps for the heating water
void TowerServices::heatingPlant()
{
	const double zf = z(B2), h = zf + HEATING_PIPES, low = zf + 2700, street = z(B1) + 2600, y = 6900, y_pumps = 8300;
	const Size size = { RISER_HEATING.size };
	Floor f;
	f.level = B2;
	std::vector<Element> exchangers;
	const std::vector<double> xs = { 9500, 10750, 12000 }, x_pumps = { 10400, 11600 };
	const std::vector<Body> exchanger = exchangerBody();
	for (double x : xs) { exchangers.push_back(machine(Kind::HEAT_EXCHANGER, B2, Flow::HEATING, "Plate heat exchanger 350 kW", "district heating 110/50, secondary side 55/35", 390, exchanger, frameAt(x, y, zf))); }
	machine(Kind::VESSEL, B2, Flow::HEATING, "Expansion vessel 1000 l", "with pressure maintenance", 260, vesselBody(), frameAt(8700, 8900, zf));

	std::vector<Branch> tees, plant_side;
	for (double x : xs) { tees.push_back({ x + 335 - 9700, DOWN, size }); }
	for (double x : x_pumps) { tees.push_back({ x - 9700, DOWN, size }); }
	net.main(HEATING, B2, { 9700, y + 200, h }, { 12450, y + 200, h }, size, tees, 0);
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
		path.push_back({ 12500, TO_HEATING.y, h });
		path.push_back({ 12500, 9500, h });
		line(HEATING, f, {}, path, WEST, size, room_side, { { x_pumps[0], 9500, h }, { x_pumps[1], 9500, h } });
	}
	pumps(HEATING, "Pump 30 m3/h, heating", 145, size.w, y_pumps, plant_side, room_side);
	std::vector<Branch> back = { { 0, DOWN, size }, { 0, DOWN, size }, { 0, DOWN, size } };
	{
		Path path = raised(TO_HEATING_RETURN), at;
		path.push_back({ 12750, TO_HEATING_RETURN.y, h });
		path.push_back({ 12750, y - 200, h });
		for (double x : xs) { at.push_back({ x + 335, y - 200, h }); }
		line(HEATING_RETURN, f, {}, path, WEST, size, back, at);
	}
	// from the street through B1
	for (bool returns : { false, true })
	{
		const Medium& m = returns ? HEATING_RETURN : HEATING;
		const double x0 = (returns ? HEATING_STREET_RETURN : HEATING_STREET).x, side = returns ? -1 : 1, y_header = y + side * 500, y_down = HEATING_STREET.y;
		net.plant(m, net.run(m, B2, {}, { { x0, STREET, street }, { x0, 2500, street } }, size));
		std::vector<Branch> down = { { 0, DOWN, size }, { 0, DOWN, size }, { 0, DOWN, size } };
		Path at;
		for (double x : xs) { at.push_back({ x + 560, y_header, low }); }
		line(m, f, {}, { { x0, 2500, street }, { x0, y_down, street }, { x0, y_down, low }, { x0, y_header, low } }, WEST, size, down, at);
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

// Two chillers, with two pumps for the chilled water and two for the recooling water
void TowerServices::coolingPlant()
{
	const double zf = z(B2), h = zf + mainHeight(B2), x = 16200, y_pumps = 9600, y_from = 10400;
	Floor f;
	f.level = B2;
	const std::vector<double> ys = { 7300, 4700 };
	std::vector<Element> chillers;
	const std::vector<Body> chiller = chillerBody(), vessel = vesselBody();
	for (double y : ys) { chillers.push_back(machine(Kind::CHILLER, B2, Flow::CHILLED_WATER, "Chiller 450 kW", "water cooled, two circuits, refrigerant R1234ze, SEER 7.4", 3900, chiller, frameAt(x, y, zf), { { "Pset_ChillerTypeCommon", "NominalCapacity", Property::POWER, 450000 } })); }
	for (double xv : { 19900.0, 21300.0 }) { machine(Kind::VESSEL, B2, Flow::CHILLED_WATER, "Buffer vessel 2000 l", "chilled water, insulated", 420, vessel, frameAt(xv, 5700, zf)); }
	struct Line { Way way; double x_in, y_header, x_header; std::vector<double> pumps; const char* name; };
	const std::vector<Line> lines = {
		{ TO_CHILLED, 17360, 8000, 17360, {}, "" },
		{ TO_RETURN, 20350, 8800, 17530, { 20050, 19300 }, "Pump 65 m3/h, chilled water" },
		{ TO_COOLING, 20620, 8500, 17730, {}, "" },
		{ TO_COOLING_RETURN, 22150, 8200, 17940, { 21850, 21000 }, "Pump 80 m3/h, recooling water" } };
	for (const Line& l : lines)
	{
		const Medium& m = *l.way.riser->medium;
		const Size size = { l.way.riser->size };
		const double leg = size.w * 0.9;
		Path path = fromShaft(l.way, zf);
		path.push_back({ l.x_in, l.way.y, h });
		if (l.pumps.empty()) { path.push_back({ l.x_in, l.y_header, h }); }
		else
		{
			path.push_back({ l.x_in, y_from, h });
			std::vector<Branch> room_side = { { 0, DOWN, size }, { 0, DOWN, size } }, plant_side = room_side;
			line(m, f, {}, path, WEST, size, room_side, { { l.pumps[0], y_from, h }, { l.pumps[1], y_from, h } });
			line(m, f, {}, { { l.pumps[0] + 160, l.y_header, h } }, WEST, size, plant_side, { { l.pumps[0], l.y_header, h }, { l.pumps[1], l.y_header, h } }, -(l.x_header + leg));
			pumps(m, l.name, 145, size.w, y_pumps, plant_side, room_side);
			path = { { l.x_header + leg, l.y_header, h } };
		}
		path.push_back({ l.x_header, l.y_header, h });
		std::vector<Branch> down = { { 0, DOWN, size }, { 0, DOWN, size } };
		line(m, f, {}, path, SOUTH, size, down, { { l.x_header, ys[0], h }, { l.x_header, ys[1], h } });
		for (size_t i = 0; i < ys.size(); ++i)
		{
			const Vec3 end = { l.x_header, ys[i], zf + 1950 };
			net.join(m, B2, chillers[i], net.run(m, B2, down[i].tee, { down[i].end, end }, size), end);
		}
	}
}

// Drinking water: the meter in B1. The storeys up to L9 have the pressure of the town main, those above it a booster set
void TowerServices::waterSupply()
{
	const double zf = z(B2), upper = z(B1), h = zf + BASEMENT_WATER, x = WATER_DOWN.x, y = WATER_DOWN.y, leg = RISER_WATER.size * 0.9;
	const Size size = { 76.1 }, riser = { RISER_WATER.size };
	Floor f;
	f.level = B2;
	const Element meter = machine(Kind::VALVE, B1, Flow::COLD_WATER, "Water connection DN 65", "meter, filter and pressure reducer", 90, waterMeterBody(), frameAt(x + 130, 5100, upper).turned(90));
	net.plant(COLD_WATER, net.run(COLD_WATER, B1, {}, { { x, STREET, upper + 2600 }, { x, 2500, upper + 2600 } }, size));
	net.join(COLD_WATER, B1, net.run(COLD_WATER, B1, {}, { { x, 2500, upper + 2600 }, { x, 3700, upper + 2600 }, { x, 3700, upper + 900 }, { x, 4200, upper + 900 } }, size), meter, { x, 4200, upper + 900 });
	net.run(COLD_WATER, B1, meter, { { x, 6000, upper + 900 }, { x, 6200, upper + 900 } }, size);
	std::vector<Branch> tees = { { 0, NORTH, riser }, { 0, NORTH, riser }, { 0, DOWN, riser } };		// lower storeys, fire fighting water, booster set
	line(COLD_WATER, f, {}, { { x, 6200, upper + 900 }, { x, y, upper + 900 }, { x, y, h } }, EAST, size, tees, { { 33700, y, h }, { 34000, y, h }, { 34600, y, h } });
	net.run(COLD_WATER, B2, tees[0].tee, { tees[0].end, { 33700, 11600, h }, { 32880, 11600, h }, { 32880, RISER_WATER.y, h }, { RISER_WATER.x, RISER_WATER.y, h }, { RISER_WATER.x, RISER_WATER.y, h + leg } }, riser);
	std::vector<Body> set = { a.box(-750, -450, 0, 750, 450, 90, "black"), a.cylinder({ -800, -375, 300 }, { 800, -375, 300 }, 76, "stainless"), a.cylinder({ -800, 375, 300 }, { 800, 375, 300 }, 76, "stainless"), a.box(-200, -60, 1250, 200, 60, 1700, "equipment light"), a.box(-30, -30, 1190, 30, 30, 1250, "steel") };
	for (double xp : { -500.0, 0.0, 500.0 }) { for (const Body& b : { a.box(xp - 130, -130, 90, xp + 130, 130, 260, "equipment"), a.cylinder({ xp, 0, 260 }, { xp, 0, 850 }, 190, "stainless"), a.cylinder({ xp, 0, 850 }, { xp, 0, 1190 }, 170, "graphite"), a.cylinder({ xp, -375, 300 }, { xp, -130, 200 }, 54, "stainless"), a.cylinder({ xp, 130, 200 }, { xp, 375, 300 }, 54, "stainless") }) { set.push_back(b); } }
	const Element booster = machine(Kind::PUMP, B2, Flow::COLD_WATER, "Booster set 8 m3/h, 100 m", "drinking water for L10 to L20, three pumps, one of them as reserve", 310, set, frameAt(34225, 8300, zf).turned(90));
	const Vec3 suction = { 34600, 7500, zf + 300 };
	net.join(COLD_WATER, B2, net.run(COLD_WATER, B2, tees[2].tee, { tees[2].end, { 34600, y, zf + 300 }, suction }, riser), booster, suction);
	net.run(COLD_WATER, B2, booster, { { 33850, 9100, zf + 300 }, { 33850, 9500, zf + 300 }, { 33850, 9500, h }, { 33850, 11750, h }, { 33000, 11750, h }, { 33000, RISER_WATER_HIGH.y, h }, { RISER_WATER_HIGH.x, RISER_WATER_HIGH.y, h }, { RISER_WATER_HIGH.x, RISER_WATER_HIGH.y, h + leg } }, riser);

	// fire fighting water: separated from the drinking water by a tank with a free inlet
	const double y_station = 32300, high = zf + mainHeight(B2), low = zf + 2750, shaft = zf + 3415, wet_leg = WET_RISER_SIZE * 0.9, x_wet = 32700;
	const Size wet = { WET_RISER_SIZE };
	const Element station = machine(Kind::PUMP, B2, Flow::SPRINKLER, "Fire fighting water station 36 m3/h", "break tank with free inlet and two pumps, for three hydrants at the same time, on the emergency supply", 640, { a.box(-1000, -450, 0, 1000, 450, 100, "black"), a.box(-950, -430, 100, 250, 430, 1750, "equipment light"), a.box(300, -430, 100, 1000, 430, 1300, "equipment light"), a.box(380, -438, 900, 920, -430, 1240, "screen on"), a.cylinder({ -800, 0, 1750 }, { -800, 0, 1900 }, 120, "stainless"), a.cylinder({ 800, 0, 1300 }, { 800, 0, 1900 }, 120, "pipe sprinkler") }, frameAt(33500, y_station, zf).turned(180));
	const Vec3 in = { 34000 + 300, y_station, zf + 1900 }, out = { x_wet, y_station, zf + 1900 };
	net.join(COLD_WATER, B2, net.run(COLD_WATER, B2, tees[1].tee, { tees[1].end, { 34000, y_station - 400, h }, { in.x, y_station - 400, h }, { in.x, y_station, h }, in }, riser), station, in);
	std::vector<Branch> tee = { { 0, DOWN, wet } };
	line(HYDRANTS, f, {}, { { WET_RISER_1.x, WET_RISER_1.y, low + wet_leg }, { WET_RISER_1.x, WET_RISER_1.y, low }, { WET_RISER_1.x, 23300, low }, { x_wet, 23300, low }, { x_wet, 24750, low }, { x_wet, 24750, high } }, NORTH, wet, tee, { { x_wet, y_station, high } }, WET_RISER_2.y - wet_leg);
	net.join(HYDRANTS, B2, station, net.run(HYDRANTS, B2, tee[0].tee, { tee[0].end, out }, wet), out);
	net.run(HYDRANTS, B2, {}, { { x_wet, WET_RISER_2.y - wet_leg, high }, { x_wet, WET_RISER_2.y, high }, { x_wet, WET_RISER_2.y, shaft }, { WET_RISER_2.x, WET_RISER_2.y, shaft }, { WET_RISER_2.x, WET_RISER_2.y, shaft + wet_leg } }, wet);
}

// Tank and two pumps for the sprinklers, and the pipes to both risers
void TowerServices::sprinklerCentre()
{
	const double zf = z(B2), h = zf + mainHeight(B2), low = zf + 2750, axis = zf + 330, leg = RISER_FIRE_SIZE * 0.9;
	const Size size = { RISER_FIRE_SIZE };
	Floor f;
	f.level = B2;
	const double wx = 1740, wy = 2950, x_tank = 34250, y_tank = 28500;
	std::vector<Body> body = { a.extrude(a.polygon(rect(-wx, -wy, wx, wy), { rect(-wx + 20, -wy + 20, wx - 20, wy - 20) }), frameAt(0, 0, 120), 2700, "galvanised"), a.box(-wx, -wy, 60, wx, wy, 120, "galvanised"), a.box(-wx + 20, -wy + 20, 120, wx - 20, wy - 20, 2650, "water") };
	for (double x : { -wx, -100.0, wx - 200 }) { body.push_back(a.box(x, -wy, 0, x + 200, wy, 60, "black")); }
	for (double y = -2200; y < 2300; y += 1466) { body.push_back(a.box(-wx - 60, y - 40, 120, -wx, y + 40, 2820, "steel")); body.push_back(a.box(wx, y - 40, 120, wx + 60, y + 40, 2820, "steel")); }
	const Element tank = machine(Kind::TANK, B2, Flow::SPRINKLER, "Sprinkler tank 50 m3", "bolted steel panels with lining, 5 mm/min on 144 m2 for 60 minutes and a reserve", 2700, body, frameAt(x_tank, y_tank, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 50 } });
	const std::vector<double> ys = { 34300, 33300 };
	const double x_suction = 34900, x_pump = 35900, x_up = 36500;
	net.run(FIRE_WATER, B2, tank, { { x_suction, y_tank + wy, axis }, { x_suction, 32000, axis } }, size);
	std::vector<Branch> suction, pressure;
	for (double y : ys) { suction.push_back({ y - 32000, EAST, size }); pressure.push_back({ 34500 - y, DOWN, size }); }
	net.main(FIRE_WATER, B2, { x_suction, 32000, axis }, { x_suction, 34500, axis }, size, suction, 0);
	net.main(FIRE_WATER, B2, { x_up, 34500, h }, { x_up, 32900 + leg, h }, size, pressure, 0);
	const std::vector<Body> pump = pumpBody();
	for (size_t i = 0; i < ys.size(); ++i)
	{
		const Element p = machine(Kind::PUMP, B2, Flow::SPRINKLER, "Sprinkler pump 1500 l/min, 11 bar", "vertical inline, 45 kW, on the emergency supply, one of two as reserve", 380, pump, frameAt(x_pump, ys[i], zf));
		const Vec3 in = { x_pump - 260, ys[i], axis }, out = { x_pump + 260, ys[i], axis };
		net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, suction[i].tee, { suction[i].end, in }, size), p, in);
		net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, p, { out, { x_up, ys[i], axis }, pressure[i].end }, size), pressure[i].tee, pressure[i].end);
	}
	std::vector<Branch> to_second = { { 0, SOUTH, size } }, to_basement = { { 0, UP, { 60.3 } } };
	const double x1 = 33050, x2 = 33400, y = 32900, y1 = RISER_FIRE.y;
	line(FIRE_WATER, f, {}, { { x_up, y + leg, h }, { x_up, y, h } }, WEST, size, to_second, { { x2, y, h } }, -(x1 + leg));
	line(FIRE_WATER, f, {}, { { x1 + leg, y, h }, { x1, y, h } }, SOUTH, size, to_basement, { { x1, GRID_Y, h } }, -(y1 + leg));
	net.run(FIRE_WATER, B2, {}, { { x1, y1 + leg, h }, { x1, y1, h }, { RISER_FIRE.x, y1, h }, { RISER_FIRE.x, y1, h + leg } }, size);
	net.run(FIRE_WATER, B2, to_second[0].tee, { to_second[0].end, { x2, 24750, h }, { x2, 24750, low }, { x2, 12600, low }, { FIRE_RISER_2.x, 12600, low }, { FIRE_RISER_2.x, FIRE_RISER_2.y, low }, { FIRE_RISER_2.x, FIRE_RISER_2.y, low + leg } }, size);
	outlets[{ &FIRE_WATER, B2 }] = to_basement[0];
}

void TowerServices::electricalPlant()
{
	const double zf = z(B1);
	switchboard(B1, "Low voltage switchboard", "8 fields, 3 x 1600 A, with couplings", 8, 3400, frameAt(20900, 4350, zf).turned(180));
	switchboard(B1, "Medium voltage switchgear", "4 fields, 20 kV, SF6 free", 4, 1500, frameAt(13700, 10250, zf));
	const std::vector<Body> transformer = transformerBody();
	for (double x : { 15000.0, 17800.0, 20600.0 }) { machine(Kind::TRANSFORMER, B1, Flow::ELECTRICAL, "Transformer 1000 kVA", "cast resin, 20 / 0.4 kV, one of three as reserve", 2300, transformer, frameAt(x, 7300, zf), { { "Pset_TransformerTypeCommon", "MaximumApparentPower", Property::POWER, 1000000 } }); }
	machine(Kind::GENERATOR, B1, Flow::ELECTRICAL, "Emergency generator 630 kVA", "diesel engine with silencer, for the fire fighting lift, the overpressure of the stairs, smoke extraction and the pumps of the fire protection", 4600, generatorBody(), frameAt(27000, 5100, zf));
	machine(Kind::TANK, B1, Flow::ELECTRICAL, "Fuel tank 1000 l", "double-walled, for 8 hours", 310, { a.box(-700, -450, 80, 700, 450, 1250, "equipment"), a.box(-700, -450, 0, -600, 450, 80, "black"), a.box(600, -450, 0, 700, 450, 80, "black"), a.cylinder({ 350, 0, 1250 }, { 350, 0, 1330 }, 160, "steel") }, frameAt(24200, 5000, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 1 } });
	switchboard(B1, "Central battery", "emergency lighting, 3 hours, 216 V", 3, 1900, frameAt(23000, 10250, zf));
	switchboard(B1, "Data and telecommunications connection", "two providers with separate fibre cables", 2, 420, frameAt(11600, 9600, zf));
	for (int level : { B2, B1 }) { doors(level); }
}

std::vector<TowerServices::Spot> TowerServices::headsAlong(int level, const Vec3& from, const Vec3& d, double reach, double height, const Path& blocked) const
{
	const double spacing = 3000, step = 10;
	auto roomAt = [&](const Vec3& p)
	{
		if (level == B1 && WC_BLOCK.contains(p.x, p.y)) { return -1; }
		const bool lobby = p.x > 19250 && p.x < 22450 && p.y > CORE_1.y0 && p.y < CORE_1.y1;
		for (const Core* c : { &CORE_1, &CORE_2 }) { if (p.x > c->x0 && p.x < c->x1 && p.y > c->y0 && p.y < c->y1 && !lobby) { return -1; } }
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

void TowerServices::basementLine(Floor& f, const Element& from, const Path& path, const Vec3& d, double reach, std::vector<Branch>* more, const Path& more_at, Size size)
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
		const double x = heads[i].x + d.y * 250, y = heads[i].y + (heads[i].x == LOBBY_SPRINKLERS ? 700 : d.x * 250);
		if (std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - x) < BASEMENT_COLUMN / 2 + 100 && std::abs(c.y - y) < BASEMENT_COLUMN / 2 + 100; })) { device(f.level, Flow::FIRE_ALARM, smokeDetector(), frameAt(x, y, z(f.level) + ceiling)); }
	}
}

// A main along the corridor in the north and one in the east, lines below the slab from them into all rooms
void TowerServices::basementSprinklers()
{
	const Size main_size = BASEMENT_FIRE;
	const double leg = main_size.w * 0.9, x0 = SPRINKLERS_UP.x, h2 = z(B2) + 3300;
	for (int level : { B2, B1 })
	{
		const bool lower = level == B2;
		Floor f;
		f.level = level;
		const double h = z(level) + (lower ? 3300 : 3500), up = h + 130, wall_s = 11300, wall_n = 25287.5;
		// main in the north, from the east to the west
		struct Line { double x; bool north; double end; Size size; };
		const std::vector<Line> lines = { { 7700, false, wall_s, BRANCH_FIRE }, { 10000, false, wall_s, BRANCH_FIRE }, { 12300, false, 13300, BRANCH_FIRE }, { LOBBY_SPRINKLERS, false, 13900, BRANCH_FIRE },
			{ 8500, true, 46000, BRANCH_FIRE }, { 11700, true, 46000, BRANCH_FIRE }, { 15000, true, 46000, BRANCH_FIRE }, { 18300, true, 46000, BRANCH_FIRE }, { 21500, true, 46000, BRANCH_FIRE }, { 24500, true, 46000, main_size },
			{ 27600, true, CORE_2.y0, BRANCH_FIRE }, { 30600, true, CORE_2.y0, BRANCH_FIRE }, { 33300, true, 35762, BRANCH_FIRE }, { 35420, true, 35762, BRANCH_FIRE } };
		std::vector<Branch> tees;
		Path at;
		for (const Line& l : lines) { tees.push_back({ 0, UP, l.size }); at.push_back({ l.x, GRID_Y, h }); }
		tees.push_back({ 0, SOUTH, main_size });
		at.push_back({ GRID_X, GRID_Y, h });
		const double start = x0 - leg;
		if (lower)
		{
			const Branch& b = outlets.at({ &FIRE_WATER, B2 });
			tees.push_back({ 0, DOWN, main_size });
			at.push_back({ b.end.x, GRID_Y, h });
			basementLine(f, {}, { { start, GRID_Y, h } }, WEST, start - 7600, &tees, at, main_size);
			net.join(FIRE_WATER, B2, net.run(FIRE_WATER, B2, b.tee, { b.end, tees.back().end }, main_size), tees.back().tee, tees.back().end);
		}
		else { basementLine(f, {}, { { start, GRID_Y, h2 }, { x0, GRID_Y, h2 }, { x0, SPRINKLERS_UP.y, h2 }, { x0, SPRINKLERS_UP.y, h }, { x0, GRID_Y, h } }, WEST, x0 - 7600, &tees, at, main_size); }
		for (size_t i = 0; i < lines.size(); ++i)
		{
			const Line& l = lines[i];
			const bool behind_core = l.size.w > 50;
			std::vector<Branch> row = { { 0, EAST, BRANCH_FIRE } };
			const Path place = { { l.x, 37500, up } };
			basementLine(f, tees[i].tee, { tees[i].end, { l.x, GRID_Y, up } }, l.north ? NORTH : SOUTH, std::abs(l.end - GRID_Y), behind_core ? &row : nullptr, behind_core ? place : Path{}, l.size);
			if (!behind_core) { continue; }
			std::vector<Branch> to_north;
			Path from_row;
			for (double x : { 27800.0, 30500.0, 33700.0, 36900.0 }) { to_north.push_back({ 0, NORTH, BRANCH_FIRE }); from_row.push_back({ x, 37500, up }); }
			basementLine(f, row[0].tee, { row[0].end }, EAST, 12700, &to_north, from_row);
			for (const Branch& b : to_north) { basementLine(f, b.tee, { b.end }, NORTH, 11000); }
		}
		// main in the east, with rows to both sides
		const Branch& east = tees[lines.size()];
		struct Row { double y; bool to_east; double end; };
		std::vector<Row> rows = { { 12300, false, 5000 }, { 9600, true, 44000 }, { 12150, true, 44000 }, { 15350, true, 44000 }, { 18550, true, 44000 }, { 21750, true, 44000 } };
		if (lower) { for (double y : { 15500.0, 18700.0, 21900.0 }) { rows.push_back({ y, false, CORE_1.x1 }); } }		// the toilets are in B1
		std::vector<Branch> to_rows;
		at.clear();
		for (const Row& r : rows) { to_rows.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ GRID_X, r.y, h }); }
		const double y_last = 9150, y_first = 5400, x_link = 34800;
		line(FIRE_WATER, f, east.tee, { east.end }, SOUTH, main_size, to_rows, at, -(y_last + leg));
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const Row& r = rows[i];
			basementLine(f, to_rows[i].tee, { to_rows[i].end, { GRID_X, r.y, up } }, r.to_east ? EAST : WEST, std::abs(r.end - GRID_X));
		}
		std::vector<Branch> link = { { 0, SOUTH, main_size } }, into = { { 0, NORTH, main_size } };
		basementLine(f, {}, { { GRID_X, y_last + leg, h }, { GRID_X, y_last, h }, { GRID_X, y_last, up } }, WEST, 32000, &link, { { x_link, y_last, up } }, main_size);
		basementLine(f, {}, { { 35950, y_first, up } }, WEST, 30000, &into, { { x_link, y_first, up } }, main_size);
		net.join(FIRE_WATER, level, net.run(FIRE_WATER, level, link[0].tee, { link[0].end, into[0].end }, main_size), into[0].tee, into[0].end);
	}
}

// ---- plant below the crown ----------------------------------------------------------------------------------------
void TowerServices::plantFloor()
{
	const double zf = z(PLANT), top = zf - 10;		// on the slabs of the roof
	// two air handling units, the first one for the high prism, the second one for the low prism and the hall
	const double l = 9600, y1 = 10200, x2 = 10900, y2 = 21200, wide = 1314;
	Element units[2];
	for (bool north : { false, true })
	{
		int count = 0;
		for (const CeilingDevice& d : t.devices) { if (d.type == InCeiling::SUPPLY) { count += (d.level < L18 && d.y > GAP_1) == north; } }
		const double flow = std::ceil((count * 90 + (north ? 1400 : 0)) / 1000.0);
		units[north] = machine(Kind::AIR_HANDLER, PLANT, Flow::SUPPLY_AIR, fmt("Air handling unit %.0f 000 m3/h", flow), "filters ISO ePM1 60 %, rotary heat recovery 80 %, heating and cooling coils, EC fans", 7800, airHandlerBody(l), north ? frameAt(x2, y2, top).turned(90) : frameAt(28000, y1, top), { { "Pset_UnitaryEquipmentTypeAirHandler", "DualDeck", false } });
		a.assign(t.system(Flow::EXTRACT_AIR, PLANT), units[north]);
		for (const Medium* m : { &SUPPLY, &EXTRACT })
		{
			const bool supply = m == &SUPPLY;
			const Branch& b = (supply ? supplyOutlet : extractOutlet).at({ north, PLANT });
			Path path = { b.end };
			if (!north) { path.push_back({ b.end.x, y1, b.end.z }); path.push_back({ 28000, y1, b.end.z }); }
			else
			{
				const double h = zf + (supply ? PLANT_SUPPLY : PLANT_EXTRACT)[0], y_corner = 23700, y_down = supply ? 22620 : 21790;
				for (const Vec3& p : { Vec3{ b.end.x, y_corner, b.end.z }, Vec3{ x2, y_corner, b.end.z }, Vec3{ x2, y_down, b.end.z }, Vec3{ x2, y_down, h }, Vec3{ x2, y2, h } }) { path.push_back(p); }
			}
			net.join(*m, PLANT, units[north], net.run(*m, PLANT, b.tee, path, b.size), path.back());
		}
	}
	// chilled water and heating to the coils of both units
	int i = 0;
	Floor f;
	f.level = PLANT;
	for (const PipeRiser* r : { &RISER_CHILLED, &RISER_RETURN, &RISER_HEATING, &RISER_HEATING_RETURN })
	{
		const Medium& m = *r->medium;
		const Branch& b = outlets.at({ &m, PLANT });
		const double xs[] = { 32050, 32240, 32470, 32640 }, ys[] = { 12150, 11980, 11850, 11740 }, xe[] = { 24000, 24300, 25000, 25250 };
		const double h = zf + 2880, h_unit = top + 900, x_down = 12700, leg = r->size * 0.9, x = xs[i], y = ys[i];
		const Size size = { r->size };
		std::vector<Branch> down = { { 0, DOWN, size } };
		line(m, f, b.tee, { b.end, { r->x, r->y, h }, { x, r->y, h }, { x, y, h } }, WEST, size, down, { { xe[i], y, h } }, -(x_down + leg));
		const Vec3 first = { xe[i], y1 + wide, h_unit }, second = { x2 + wide, y, h_unit };
		net.join(m, PLANT, net.run(m, PLANT, down[0].tee, { down[0].end, { xe[i], y, h_unit }, first }, size), units[0], first);
		net.join(m, PLANT, net.run(m, PLANT, {}, { { x_down + leg, y, h }, { x_down, y, h }, { x_down, y, h_unit }, second }, size), units[1], second);
		++i;
	}
	// dry coolers in the south, where the crown is open to the wind
	const std::vector<Body> body = coolerBody();
	std::vector<Element> coolers;
	const std::vector<double> xc = { 32500, 24500, 16500 };
	const double yc = 6200;
	for (double x : xc) { coolers.push_back(machine(Kind::DRY_COOLER, PLANT, Flow::CHILLED_WATER, "Dry cooler 560 kW", "5 fans, adiabatic pre-cooling, 45 dB(A) in 10 m, one of three as reserve", 1650, body, frameAt(x, yc, top).turned(90))); }
	for (const PipeRiser* r : { &RISER_COOLING, &RISER_COOLING_RETURN })
	{
		const bool first = r == &RISER_COOLING;
		const Medium& m = *r->medium;
		const Branch& b = outlets.at({ &m, PLANT });
		const double x = first ? 33450 : 33700, y = first ? 8150 : 7800, high = zf + 2600, h = top + (first ? 1500 : 1100);
		const Size size = { r->size };
		std::vector<Branch> tees;
		Path at;
		for (double xk : xc) { tees.push_back({ 0, SOUTH, size }); at.push_back({ xk + (first ? 500 : -500), y, h }); }
		line(m, f, b.tee, { b.end, { r->x, r->y, high }, { x, r->y, high }, { x, y, high }, { x, y, h } }, WEST, size, tees, at);
		for (size_t k = 0; k < xc.size(); ++k)
		{
			const Vec3 end = { at[k].x, yc + 1110, h };
			net.join(m, PLANT, net.run(m, PLANT, tees[k].tee, { tees[k].end, end }, size), coolers[k], end);
		}
	}
	toiletExhaust(B1, L20, zf + 900);

	// overpressure of the stairs and of the fire fighting lift, on the roof of the core
	KindInfo info;
	info.ifcClass = "IfcFan";
	info.predefinedType = "CENTRIFUGALBACKWARDINCLINEDCURVED";
	info.markPrefix = "FN";
	info.propertySet = "Pset_FanTypeCommon";
	info.costGroup = 431;
	info.clash = ClashGroup::SERVICES;
	const Kind fan = a.addKind(info);
	const char* const names[] = { "stair 1", "stair 2", "fire fighting lift" };
	const double roof = zf + CORE_TOP + CORE_ROOF, half = PRESSURE_DUCT / 2;
	for (size_t k = 0; k < PRESSURE_DUCTS.size(); ++k)
	{
		std::vector<Body> b = { a.extrude(a.polygon(rect(-half, -half, half, half), { rect(-half + 2, -half + 2, half - 2, half - 2) }), frameAt(0, 0, -CORE_ROOF), CORE_ROOF + 250, "duct"), a.box(-900, -550, 250, 900, 550, 1350, "equipment light"), a.box(-940, -590, 1350, 940, 590, 1390, "galvanised"), a.box(-860, -554, 330, -100, -550, 1270, "equipment"), a.box(100, -554, 330, 860, -550, 1270, "equipment") };
		for (double x : { -800.0, 800.0 }) { b.push_back(a.box(x - 60, -500, 0, x + 60, 500, 250, "steel")); }
		for (int s = 0; s < 6; ++s) { b.push_back(a.box(900, -450, 380 + s * 145.0, 960, 450, 460 + s * 145.0, "galvanised")); }
		machine(fan, PLANT, Flow::SUPPLY_AIR, fmt("Pressurisation fan 15 000 m3/h, %s", names[k]), "keeps 50 Pa with closed doors, on the emergency supply. The air flows from the stair through the vestibule to the hall", 420, b, frameAt(PRESSURE_DUCTS[k].x, PRESSURE_DUCTS[k].y, roof));
	}
	// inverters of the solar cells in the crown, on the wall of the core
	const int inverters = static_cast<int>(std::ceil(t.solar.power / 25));
	for (int k = 0; k < inverters; ++k) { machine(Kind::BOARD, PLANT, Flow::ELECTRICAL, "Solar inverter 25 kW", "three-phase, IP 66, for the solar cells in the glass of the crown", 38, { a.box(-260, 20, 0, 260, 250, 680, "equipment light"), a.box(-150, 0, 430, 150, 20, 560, "glass dark"), a.box(-200, 250, 100, 200, 270, 580, "galvanised") }, frameAt(14000 + 900.0 * k, CORE_1.y0 - 270, zf + 1100)); }
	PartDef* drain = a.part(Kind::ROOF_DRAIN, "Roof drain DN 80", "siphonic, with leaf guard", "1.4301", "stainless", { a.cylinder({ 0, 0, 0 }, { 0, 0, 20 }, 340), a.cylinder({ 0, 0, 20 }, { 0, 0, 90 }, 220) });
	drain->weight = 6;
	for (const Pt& p : offsetPolygon(HIGH_PRISM, { 1300 })) { device(PLANT, Flow::RAINWATER, drain, frameAt(p.x, p.y, top)); }
	doors(PLANT);
}

// ---- check of the sprinklers ---------------------------------------------------------------------------------------
// The longest distance from a point of a room to the next sprinkler without a wall between them. Rooms without a fire load and the rooms below the glass roofs have none
void TowerServices::checkSprinklers()
{
	const std::set<std::string> without = { "Stair 1", "Stair 2", "Vestibule of stair 1", "Vestibule of stair 2", "Air shaft south", "Air shaft north", "Pipe shaft", "Riser shaft", "Installation shaft", "Toilets women", "Toilets men", "Accessible toilet", "Electrical room", "Data room", "Electrical room low prism", "Winter garden" };
	const double step = 150, reach = 4500;
	std::map<int, std::string> names;
	for (const auto& [id, space] : a.spaces()) { names[id] = space.info.name; }
	using Line = std::pair<Pt, Pt>;
	std::map<int, std::vector<Line> > walls;
	for (const Building::Partition& w : t.partitions) { walls[w.level].push_back({ w.from, w.to }); }
	for (const FireWall& w : t.fireWalls) { const Vec3 end = w.frame.at(w.length, 0, 0).o; walls[w.level].push_back({ { w.frame.o.x, w.frame.o.y }, { end.x, end.y } }); }
	for (int level = B2; level < PLANT; ++level) { for (const Core* c : { &CORE_1, &CORE_2 }) { if (level <= c->top) { const Polygon p = rect(c->x0 + 150, c->y0 + 150, c->x1 - 150, c->y1 - 150); for (int i = 0; i < 4; ++i) { walls[level].push_back({ p[i], p[(i + 1) % 4] }); } } } }
	auto side = [](const Pt& p, const Pt& q, const Pt& r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x) > 0; };
	for (const RoomArea& r : t.rooms)
	{
		if (without.count(names[r.space]) || r.level == PLANT) { continue; }
		Rect box = bounds(r.region.outline);
		if (r.level == L18) { box.y1 = std::min(box.y1, GAP_0); }		// the glass roof begins here
		std::vector<Line> near;
		for (const Line& w : walls[r.level]) { if (std::max(w.first.x, w.second.x) > box.x0 - reach && std::min(w.first.x, w.second.x) < box.x1 + reach && std::max(w.first.y, w.second.y) > box.y0 - reach && std::min(w.first.y, w.second.y) < box.y1 + reach) { near.push_back(w); } }
		GlassTower::Sprinklers s = { r.level, names[r.space], 0, 1e9, 0, 0, {} };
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
				if (y > GAP_0 - 340 && y < GAP_0) { continue; }		// the space of the blinds between a vestibule and the glass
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
