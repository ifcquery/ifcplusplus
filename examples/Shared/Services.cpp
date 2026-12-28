#include "Services.h"

#include <algorithm>
#include <stdexcept>

Element BuildingServices::machine(Kind kind, int level, Flow flow, const std::string& name, const std::string& description, double weight, const std::vector<Body>& bodies, const Frame& at, const std::vector<Property>& properties)
{
	PartDef* part = a.part(kind, name, description, "Equipment", "equipment", bodies);
	part->weight = weight;
	for (const Property& p : properties)
	{
		part->with(p);
	}
	return device(level, flow, part, at);
}

// ---- devices ------------------------------------------------------------------------------------------------------
PartDef* BuildingServices::sprinkler()
{
	PartDef* part = a.part(Kind::SPRINKLER, "Sprinkler K80, pendent", "quick response, 68 degrees, with rosette", "CuZn", "chrome", { a.cylinder({ 0, 0, -5 }, { 0, 0, 0 }, 72, "white"), a.cylinder({ 0, 0, -38 }, { 0, 0, -5 }, 14), a.cylinder({ 0, 0, -42 }, { 0, 0, -38 }, 30), a.cylinder({ 4, 0, -30 }, { 4, 0, -8 }, 4, "red") });
	part->weight = 0.12;
	part->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "ActivationTemperature", Property::TEMPERATURE, 68 })->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "CoverageArea", Property::AREA, 9 })->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "SprinklerType", "PENDENT" });
	return part;
}

PartDef* BuildingServices::diffuser()
{
	PartDef* part = a.part(Kind::DIFFUSER, "Swirl diffuser 340", "with plenum box, supply air 60 - 120 m3/h", "S235", "white", { a.box(-170, -170, -8, 170, 170, 0), a.box(-150, -150, 0, 150, 150, 45), a.box(-200, -200, 45, 200, 200, 245, "duct"), a.cylinder({ 0, 0, -10 }, { 0, 0, -8 }, 260, "graphite") });
	part->weight = 9;
	part->with({ "Pset_AirTerminalTypeCommon", "AirFlowrateRange", Property::FLOW, 90.0 / 3600 });
	return part;
}

PartDef* BuildingServices::extractGrille(double height)
{
	PartDef* grille = a.part(Kind::GRILLE, "Extract air grille 450 x 250", "aluminium, 180 m3/h, with silencer", "Aluminium", "white", { a.extrude(a.polygon(rect(-225, -125, 225, 125), { rect(-195, -95, 195, 95) }), frameAt(0, 0, -8), 8), a.box(-200, -100, 0, 200, 100, height, "duct extract") });
	grille->weight = 4;
	return grille;
}

PartDef* BuildingServices::fireDamper(Size size)
{
	const double x = size.w / 2, h = size.h / 2;
	PartDef* part = a.part(Kind::FIRE_DAMPER, fmt("Fire damper %.0f x %.0f", size.w, size.h), "EI 90 S, with motor and release at 72 degrees", "S250GD", "galvanised", { a.box(-x, 0, -h, x, 500, h), a.box(-x - 20, 0, -h - 20, x + 20, 25, h + 20), a.box(-x - 20, 475, -h - 20, x + 20, 500, h + 20), a.box(x, 40, -60, x + 60, 200, 60, "red") });
	part->weight = 24 * (size.w + size.h) / 800;
	part->with({ "Pset_DamperTypeCommon", "Operation", "AUTOMATIC" })->with({ "Pset_DamperTypeFireDamper", "FireResistanceRating", "EI 90 S" });
	return part;
}

PartDef* BuildingServices::ledPanel()
{
	PartDef* panel = a.part(Kind::LIGHT, "LED panel 1200 x 300", "surface mounted, 32 W, 4200 lm, 4000 K, dimmed by daylight, UGR < 19", "Aluminium", "white", { a.extrude(a.polygon(rect(-150, -600, 150, 600), { rect(-142, -592, 142, 592) }), frameAt(0, 0, -14), 14), a.box(-142, -592, -10, 142, 592, 0, "light white") });
	panel->weight = 3.2;
	panel->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 32 })->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SURFACE" })->with({ "Pset_LightFixtureTypeCommon", "NumberOfSources", Property::INTEGER, 1 });
	return panel;
}

PartDef* BuildingServices::smokeDetector()
{
	PartDef* detector = a.part(Kind::SMOKE_DETECTOR, "Smoke detector", "optical, addressable, with base", "Plastic", "white", { a.cylinder({ 0, 0, -18 }, { 0, 0, 0 }, 110), a.cylinder({ 0, 0, -45 }, { 0, 0, -18 }, 80), a.cylinder({ 28, 0, -47 }, { 28, 0, -45 }, 5, "red") });
	detector->weight = 0.2;
	return detector;
}

PartDef* BuildingServices::loudspeaker()
{
	PartDef* speaker = a.part(Kind::SPEAKER, "Ceiling loudspeaker", "voice alarm, 6 W, EN 54-24", "Plastic", "white", { a.cylinder({ 0, 0, -12 }, { 0, 0, 0 }, 190), a.cylinder({ 0, 0, -14 }, { 0, 0, -12 }, 150, "graphite") });
	speaker->weight = 0.9;
	return speaker;
}

PartDef* BuildingServices::accessPoint()
{
	PartDef* access = a.part(Kind::ACCESS_POINT, "WLAN access point", "Wi-Fi 7, supplied through the data cable", "Plastic", "white", { a.extrude(a.roundedRectangle(220, 220, 40), frameAt(0, 0, -32), 32), a.cylinder({ 0, 60, -34 }, { 0, 60, -32 }, 10, "led") });
	access->weight = 0.8;
	return access;
}

PartDef* BuildingServices::exitSign()
{
	PartDef* sign = a.part(Kind::EXIT_SIGN, "Exit sign", "LED, 1 h with battery, recognition distance 30 m", "Plastic", "sign green", { a.box(-200, -28, 0, 200, 0, 170, "white"), a.box(-192, -31, 8, 192, -28, 162, "sign green"), a.box(-150, -33, 65, 40, -31, 105, "light white"), a.box(60, -33, 40, 110, -31, 130, "light white") });
	sign->weight = 1.1;
	return sign;
}

PartDef* BuildingServices::callPoint()
{
	PartDef* call = a.part(Kind::CALL_POINT, "Manual call point", "red, with glass, EN 54-11", "Plastic", "red", { a.box(-50, -45, -50, 50, 0, 50), a.box(-30, -47, -25, 30, -45, 25, "white") });
	call->weight = 0.2;
	return call;
}

PartDef* BuildingServices::hoseReel()
{
	PartDef* reel = a.part(Kind::HOSE_REEL, "Hose reel with extinguisher", "hose 30 m, DN 25, cabinet 700 x 900 mm", "S235", "red", { a.box(-350, -230, -450, 350, 0, 450, "white"), a.box(-330, -236, -430, 330, -230, 430, "red"), a.box(250, -250, -40, 270, -236, 40, "chrome") });
	reel->weight = 38;
	return reel;
}

void BuildingServices::hoses(int level, double height, double x0, double y0, bool along_y, const std::vector<Raft>& rafts, bool return_first, double above)
{
	const double r = BRANCH_CHILLED.w / 2;
	for (const Raft& raft : rafts)
	{
		const double side = along_y ? (raft.x > x0 ? 1 : -1) : (raft.y > y0 ? 1 : -1), along = along_y ? 1 : side;
		PartDef* hose = a.part(Kind::PIPE, side > 0 ? "Flexible hoses 15, right" : "Flexible hoses 15, left", "two stainless steel hoses with quick couplings", "1.4301", "stainless", [&]
		{
			std::vector<Body> b;
			for (int i = 0; i < 2; ++i)
			{
				const double start = side * ((i == 0 ? -40 : 40) + side * (r + 1)), v = along * (300 + 120.0 * i + (along_y && side < 0 ? 60 : 0));		// the hoses to both sides do not meet
				const bool far_pipe = start * side < 0;		// passes above the nearer pipe
				if (far_pipe) { b.push_back(a.tube({ { side * -40, v, r + 8 }, { side * -40, v, r + 45 }, { side * 175, v, r + 45 }, { side * 235, v, -20 }, { side * 235, v, -above } }, 7)); }
				else { b.push_back(a.tube({ { side * (40 + r + 1), v, 0 }, { side * 160, v, 0 }, { side * 235, v, -30 }, { side * 235, v, -above } }, 7)); }
			}
			return b;
		}());
		hose->length = 600;
		hose->weight = 0.6;
		const Frame at = along_y ? frameAt(x0, raft.y, height) : Frame{ { raft.x, y0, height }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
		const Element e = device(level, Flow::CHILLED_WATER, hose, at);
		const double far_hose = along_y && side < 0 ? 360 : 300, near_hose = far_hose + 120;
		net.attach(return_first ? CHILLED_RETURN : CHILLED, level, at.point({ -40, along * (side > 0 ? far_hose : near_hose), 0 }), e);
		net.attach(return_first ? CHILLED : CHILLED_RETURN, level, at.point({ 40, along * (side > 0 ? near_hose : far_hose), 0 }), e);
	}
}

// Distribution boards and data racks
void BuildingServices::distributionRooms(int level, double wall)
{
	const double zf = z(level);
	auto cabinet = [&](double w, double d, double h, const std::string& front) { return std::vector<Body>{ a.box(-w / 2, 0, 100, w / 2, d, h, "equipment light"), a.box(-w / 2 + 15, -6, 120, w / 2 - 15, 0, h - 20, front), a.box(-w / 2 + 30, 40, 0, w / 2 - 30, d - 20, 100, "black"), a.box(w / 2 - 90, -22, 950, w / 2 - 70, -6, 1150, "black") }; };
	const Frame board = frameAt(14600, wall - 410, zf);
	Element last = machine(Kind::BOARD, level, Flow::ELECTRICAL, "Floor distribution board", "3 x 63 A, 72 modules, with meters", 180, cabinet(800, 400, 2000, "equipment light"), board);
	machine(Kind::BOARD, level, Flow::LIGHTING, "Lighting control panel", "KNX and emergency lighting", 120, cabinet(600, 400, 2000, "equipment light"), board.at(760, 0, 0));
	a.assign(t.system(Flow::FIRE_ALARM, level), last);
	for (double y : { 14860.0, 15640.0 })
	{
		machine(Kind::RACK, level, Flow::DATA, "Data rack 42 HE", "19 inch, 800 x 1000 mm, two switches 48 ports, patch panels", 260, cabinet(760, 980, 2050, "glass dark"), Frame{ { 26500 - 260, y, zf }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } });
	}
}

Element BuildingServices::switchboard(int level, const std::string& name, const std::string& description, int fields, double weight, const Frame& at)
{
	std::vector<Body> b = { a.box(0, 40, 0, fields * 800.0, 780, 100, "black"), a.box(0, 0, 100, fields * 800.0, 800, 2200, "equipment light") };
	for (int i = 0; i < fields; ++i)
	{
		b.push_back(a.box(i * 800.0 + 12, -8, 120, i * 800.0 + 788, 0, 1500, "equipment light"));
		b.push_back(a.box(i * 800.0 + 12, -8, 1515, i * 800.0 + 788, 0, 2180, "equipment light"));
		b.push_back(a.box(i * 800.0 + 250, -14, 1650, i * 800.0 + 550, -8, 1900, "glass dark"));
		b.push_back(a.box(i * 800.0 + 700, -26, 750, i * 800.0 + 725, -8, 950, "black"));
	}
	return machine(Kind::SWITCHBOARD, level, Flow::ELECTRICAL, name, description, weight, b, at);
}

// ---- toilets ------------------------------------------------------------------------------------------------------
void BuildingServices::sanitary(int level, const Branch& outlet)
{
	const double zf = z(level);
	// cold water: from the shaft along the wall of the core, then down behind the installation walls
	const Size size = { 22 };
	const double x = X_COLD_WATER, y = outlet.end.y, top = outlet.end.z;
	std::vector<Branch> tee = { { 200, WEST, size }, { 320, EAST, { 15 } } };
	net.main(COLD_WATER, level, { x, y - 200, top }, { x, y + 200, top }, size, tee, 200);
	net.join(COLD_WATER, level, net.run(COLD_WATER, level, outlet.tee, { outlet.end, tee[0].end }, size), tee[0].tee, tee[0].end);
	// taps in the low walls, from 'start' along x
	auto row = [&](const Vec3& start, double x_end, const Vec3& direction, const std::vector<std::pair<double, Element> >& devices)
	{
		std::vector<Branch> taps;
		for (const auto& device : devices) { taps.push_back({ device.first - start.x, direction, { 15 } }); }
		const Element last = net.main(COLD_WATER, level, start, { x_end, start.y, start.z }, size, taps, 0);
		for (size_t i = 0; i < taps.size(); ++i) { net.join(COLD_WATER, level, taps[i].tee, devices[i].second, taps[i].end); }
		return last;
	};
	// wash table of the accessible toilet, on the other side of the wall of the shaft
	const SanitaryDevice& basin = sanitaryAt(level, 33751, 17400);
	const Vec3 at_basin = { 33750, basin.y + 60, zf + 640 };
	net.join(COLD_WATER, level, net.run(COLD_WATER, level, tee[1].tee, { tee[1].end, { 31900, y + 120, top }, { 31900, y + 120, zf + 2500 }, { 33450, y + 120, zf + 2500 }, { 33450, y + 120, at_basin.z }, { 33450, at_basin.y, at_basin.z }, at_basin }, { 15 }), basin.element, at_basin);
	for (bool north : { false, true })
	{
		const double y0 = y + (north ? 200 : -200), y1 = north ? Y_PIPES_MEN : 16600, y2 = mirrored(north, 13750);
		double start = 16500;
		if (north)
		{
			// down behind the wash tables of the men's room, with a branch to them and to the accessible toilet on the other side of the wall
			std::vector<Branch> down = { { top - 100 - zf - 900, NORTH, size }, { top - 100 - zf - 640, EAST, size } };
			net.run(COLD_WATER, level, {}, { { x, y0, top }, { x, y1, top }, { x, y1, top - 100 } }, size);
			net.main(COLD_WATER, level, { x, y1, top - 100 }, { x, y1, zf + 590 }, size, down, 0);
			start = down[0].end.y;
			const SanitaryDevice &table = sanitaryAt(level, 34250, 19391), &toilet = sanitaryAt(level, 34800, 19112);
			row(down[1].end, toilet.x - 30, NORTH, basins(table));
			const Vec3 end = { toilet.x, 19126, zf + 900 };
			net.join(COLD_WATER, level, net.run(COLD_WATER, level, {}, { { toilet.x - 30, y1, zf + 640 }, { toilet.x, y1, zf + 640 }, { toilet.x, y1, end.z }, end }, size), toilet.element, end);
		}
		else
		{
			net.run(COLD_WATER, level, {}, { { x, y0, top }, { x, y1, top }, { x, y1, zf + 900 }, { x, start, zf + 900 } }, size);
		}
		std::vector<Branch> taps;
		std::vector<Element> devices;
		for (const SanitaryDevice& d : t.sanitary)
		{
			if (d.level == level && std::abs(d.x - 31900) < 20 && (d.y > 18000) == north)
			{
				const bool stack = std::abs(d.y - 15100) < 50 || std::abs(d.y - 20900) < 50;
				taps.push_back({ std::abs(d.y + (stack ? 120 : 0) - start), EAST, { 15 } });		// beside the stack of the waste water
				devices.push_back(d.element);
			}
		}
		net.main(COLD_WATER, level, { x, start, zf + 900 }, { x, y2, zf + 900 }, size, taps, 0);
		for (size_t i = 0; i < taps.size(); ++i) { net.join(COLD_WATER, level, taps[i].tee, devices[i], taps[i].end); }
		// to the wash tables of the women's room, or to the urinals
		const double along = north ? Y_PIPES_URINALS : Y_PIPES_WOMEN, height = zf + (north ? 1265 : 640);
		net.run(COLD_WATER, level, {}, { { x, y2, zf + 900 }, { x, along, zf + 900 }, { x, along, height }, { 31900, along, height } }, size);
		const std::vector<std::pair<double, Element> > devices_in_row = north ? urinals(level) : basins(sanitaryAt(level, 34500, 13566));
		row({ 31900, along, height }, devices_in_row.back().first + 40, north ? SOUTH : NORTH, devices_in_row);
	}
}

const SanitaryDevice& BuildingServices::sanitaryAt(int level, double x, double y) const
{
	for (const SanitaryDevice& d : t.sanitary) { if (d.level == level && std::abs(d.x - x) < 5 && std::abs(d.y - y) < 5) { return d; } }
	throw std::runtime_error(fmt("no sanitary device at %.0f %.0f on level %d", x, y, level));
}

// Where the pipes of a wash table end, x
std::vector<std::pair<double, Element> > BuildingServices::basins(const SanitaryDevice& table) const
{
	return { { table.x - table.spread, table.element }, { table.x + table.spread, table.element } };
}

std::vector<std::pair<double, Element> > BuildingServices::urinals(int level) const
{
	std::vector<std::pair<double, Element> > list;
	for (double x : { 33800.0, 34550.0, 35300.0 }) { list.emplace_back(x, sanitaryAt(level, x, 22434).element); }
	return list;
}

void BuildingServices::toiletExhaust(int first, int last, double fan)
{
	std::vector<Branch> exhaust;
	const double z0 = z(first) + 2600;
	for (int level = first; level <= last; ++level)
	{
		exhaust.push_back({ z(level) + 2860 - z0, SOUTH, { 160 }, true });
	}
	const Element top = net.main(EXTRACT, last + 1, { X_EXHAUST, 18000, z0 }, { X_EXHAUST, 18000, fan }, { 300 }, exhaust, 1e6);
	for (int level = first; level <= last; ++level)
	{
		const Branch& b = exhaust[level - first];
		for (bool north : { false, true })
		{
			const Vec3 start = north ? b.end2 : b.end, end = { X_EXHAUST, north ? 22300.0 : 14100.0, start.z };
			std::vector<Branch> valves;
			for (double y : EXHAUST_VALVES)
			{
				if ((y > 18000) == north) { valves.push_back({ std::abs(y - start.y), DOWN, { 125 } }); }
			}
			net.main(EXTRACT, level, start, end, { 160 }, valves, 0);
			for (const Branch& v : valves)
			{
				const double h = v.end.z - z(level) - 2700;
				PartDef* valve = a.part(Kind::GRILLE, "Exhaust valve 125", "steel, white, 60 m3/h", "S235", "white", { a.cylinder({ 0, 0, 0 }, { 0, 0, h }, 125, "duct"), a.extrude(a.ring(165, 120), frameAt(0, 0, -8), 8), a.cylinder({ 0, 0, -14 }, { 0, 0, 0 }, 95) });
				valve->weight = 0.8;
				net.device(EXTRACT, level, valve, frameAt(v.end.x, v.end.y, z(level) + 2700), v.tee, v.end);
			}
		}
	}
	const Element unit = machine(Kind::AIR_HANDLER, last + 1, Flow::EXTRACT_AIR, "Roof fan 4000 m3/h", "exhaust air of the toilets, EC motor 1.1 kW", 85, { a.cylinder({ 0, 0, 0 }, { 0, 0, 80 }, 420, "galvanised"), a.cylinder({ 0, 0, 80 }, { 0, 0, 420 }, 620, "equipment light"), a.cylinder({ 0, 0, 420 }, { 0, 0, 480 }, 760, "equipment") }, frameAt(X_EXHAUST, 18000, fan));
	net.join(EXTRACT, last + 1, unit, top, { X_EXHAUST, 18000, fan });
}

Element BuildingServices::wasteWater(int first, int last_level, double collector, double top, const std::vector<Vec3>& path)
{
	std::vector<Branch> into = { { 15100 - 14900 + 200, UP, { 110 } }, { 20900 - 14900 + 200, UP, { 110 } } };
	const Element last = net.main(WASTE, last_level + 1, { 31790, 14700, collector }, { 31790, 23500, collector }, { 160 }, into, 1e6);
	std::vector<Vec3> route = { { 31790, 23500, collector } };
	route.insert(route.end(), path.begin(), path.end());
	const Element sewer = net.run(WASTE, last_level + 1, last, route, { 160 });
	net.plant(WASTE, sewer);
	for (int i = 0; i < 2; ++i)
	{
		const double y = i == 0 ? 15100 : 20900, z0 = into[i].end.z;
		std::vector<Branch> floors;		// to both sides, and to the toilet in front of the stack
		for (int level = first; level <= last_level; ++level) { floors.push_back({ z(level) + 220 - z0, SOUTH, { 90 }, true }); }
		for (int level = first; level <= last_level; ++level) { floors.push_back({ z(level) + 95 - z0, EAST, { 90 } }); }
		net.main(WASTE, last_level + 1, { 31790, y, z0 }, { 31790, y, top }, { 110 }, floors, 0);
		for (int level = first; level <= last_level; ++level)
		{
			const Branch& b = floors[level - first];
			for (bool north : { false, true })
			{
				const Vec3 start = north ? b.end2 : b.end;
				// the pipes in the low walls begin behind the last toilet
				const double end = i == 0 ? (north ? 16250 : Y_PIPES_WOMEN - 45) : (north ? Y_PIPES_URINALS + 45 : 18990);
				std::vector<Branch> toilets;
				if (i == 0 && !north) { toilets.push_back({ start.y - Y_PIPES_WOMEN, EAST, { 50 } }); }
				if (i == 1 && north) { toilets.push_back({ Y_PIPES_URINALS - start.y, EAST, { 50 } }); }
				if (i == 1 && !north) { toilets.push_back({ start.y - Y_PIPES_MEN, EAST, { 90 } }); toilets.push_back({ start.y - 19040, EAST, { 50 } }); }
				const size_t first_toilet = toilets.size();
				std::vector<Element> devices;
				for (const SanitaryDevice& d : t.sanitary)
				{
					if (d.level != level || std::abs(d.x - 31900) > 20) { continue; }
					if (d.y > std::min(start.y, end) && d.y < std::max(start.y, end)) { toilets.push_back({ std::abs(d.y - start.y), EAST, { 90 } }); devices.push_back(d.element); }
					if (!north && std::abs(d.y - y) < 50) { const Branch& m = floors[last_level - first + 1 + level - first]; net.join(WASTE, level, m.tee, d.element, m.end); }
				}
				net.main(WASTE, level, start, { 31790, end, start.z }, { 90 }, toilets, 0);
				for (size_t k = 0; k < devices.size(); ++k) { net.join(WASTE, level, toilets[first_toilet + k].tee, devices[k], toilets[first_toilet + k].end); }
				if (first_toilet == 0) { continue; }
				const Vec3 from = toilets[0].end;
				auto row = [&](double x_end, Size size, double height, const std::vector<std::pair<double, Element> >& outlets)
				{
					std::vector<Branch> up;
					for (const auto& outlet : outlets) { up.push_back({ outlet.first - from.x, UP, { 40 } }); }
					net.main(WASTE, level, from, { x_end, from.y, from.z }, size, up, 0);
					for (size_t k = 0; k < up.size(); ++k)
					{
						const Vec3 end_up = { up[k].end.x, from.y, z(level) + height };
						net.join(WASTE, level, net.run(WASTE, level, up[k].tee, { up[k].end, end_up }, { 40 }), outlets[k].second, end_up);
					}
				};
				if (i == 0) { const auto outlets = basins(sanitaryAt(level, 34500, 13566)); row(outlets.back().first + 60, { 50 }, 560, outlets); }
				else if (north) { const auto outlets = urinals(level); row(outlets.back().first + 60, { 50 }, 600, outlets); }
				else
				{
					// wash tables, the accessible toilet on the other side of the wall, and its wash table through the shaft
					const SanitaryDevice &toilet = sanitaryAt(level, 34800, 19112), &basin = sanitaryAt(level, 33751, 17400);
					row(toilet.x - 90, { 90 }, 560, basins(sanitaryAt(level, 34250, 19391)));
					const Vec3 at_toilet = { toilet.x, 19126, from.z }, at_basin = { 33750, basin.y, z(level) + 560 };
					net.join(WASTE, level, net.run(WASTE, level, {}, { { toilet.x - 90, from.y, from.z }, { toilet.x, from.y, from.z }, at_toilet }, { 90 }), toilet.element, at_toilet);
					net.join(WASTE, level, net.run(WASTE, level, toilets[1].tee, { toilets[1].end, { 33520, toilets[1].end.y, from.z }, { 33520, basin.y, from.z }, { 33520, basin.y, at_basin.z }, at_basin }, { 50 }), basin.element, at_basin);
				}
			}
		}
	}
	return sewer;
}

// ---- machines -----------------------------------------------------------------------------------------------------
std::vector<Body> BuildingServices::chillerBody()
{
	auto feet = [&](std::vector<Body>& b, double w, double d) { for (double x : { -w, w }) { for (double y : { -d, d }) { b.push_back(a.box(x - 60, y - 60, 0, x + 60, y + 60, 120, "black")); } } };
	std::vector<Body> chiller = { a.box(-2000, -650, 120, 1950, 650, 260, "graphite"), a.cylinder({ -1800, -330, 620 }, { 1800, -330, 620 }, 620, "pipe chilled"), a.cylinder({ -1800, 330, 620 }, { 1800, 330, 620 }, 560, "equipment"), a.cylinder({ -900, 0, 1350 }, { 500, 0, 1350 }, 620, "equipment light"), a.cylinder({ 500, 0, 1350 }, { 900, 0, 1350 }, 480, "equipment"), a.box(1050, -620, 260, 1950, 620, 1950, "equipment light"), a.box(1100, -626, 1300, 1400, -620, 1600, "screen on"), a.tube({ { -700, -330, 900 }, { -700, -330, 1100 }, { -700, -150, 1250 } }, 90, "pipe chilled") };
	feet(chiller, 1850, 500);
	return chiller;
}

std::vector<Body> BuildingServices::exchangerBody()
{
	std::vector<Body> exchanger = { a.box(-250, -400, 100, -210, 400, 1500, "equipment"), a.box(-210, -320, 160, 210, 320, 1440, "stainless"), a.box(210, -400, 100, 250, 400, 1500, "equipment"), a.cylinder({ 250, 200, 400 }, { 420, 200, 400 }, 89, "pipe heating"), a.cylinder({ 250, -200, 400 }, { 420, -200, 400 }, 89, "pipe heating return"), a.cylinder({ 250, 200, 1200 }, { 420, 200, 1200 }, 89, "pipe heating"), a.cylinder({ 250, -200, 1200 }, { 420, -200, 1200 }, 89, "pipe heating return"), a.box(-250, -400, 0, -190, 400, 100, "black"), a.box(190, -400, 0, 250, 400, 100, "black") };
	return exchanger;
}

std::vector<Body> BuildingServices::pumpBody()
{
	std::vector<Body> pump = { a.box(-250, -250, 0, 250, 250, 80, "concrete"), a.cylinder({ -260, 0, 330 }, { 260, 0, 330 }, 140, "equipment"), a.cylinder({ 0, 0, 80 }, { 0, 0, 520 }, 300, "equipment"), a.cylinder({ 0, 0, 520 }, { 0, 0, 1000 }, 240, "graphite"), a.box(-90, -220, 640, 90, -110, 860, "equipment light") };
	return pump;
}

std::vector<Body> BuildingServices::vesselBody()
{
	std::vector<Body> vessel = { a.cylinder({ 0, 0, 180 }, { 0, 0, 2300 }, 1100, "equipment light"), a.mesh([] { Mesh m = cushion(1090, 1090, 360, 2, 20, 8); m.place(frameAt(0, 0, 2300)); return m; }(), "equipment light"), a.cylinder({ -350, 0, 0 }, { -350, 0, 200 }, 90, "black"), a.cylinder({ 350, 0, 0 }, { 350, 0, 200 }, 90, "black"), a.cylinder({ 0, 350, 0 }, { 0, 350, 200 }, 90, "black"), a.cylinder({ 0, -350, 0 }, { 0, -350, 200 }, 90, "black") };
	return vessel;
}

std::vector<Body> BuildingServices::transformerBody()
{
	std::vector<Body> transformer = { a.box(-850, -500, 80, 850, 500, 200, "graphite"), a.box(-850, -480, 1500, 850, 480, 1650, "graphite") };
	for (double x : { -550.0, 0.0, 550.0 }) { transformer.push_back(a.cylinder({ x, 0, 200 }, { x, 0, 1500 }, 480, "corten")); transformer.push_back(a.cylinder({ x, 0, 1650 }, { x, 0, 1850 }, 90, "white")); }
	for (double x : { -700.0, 700.0 }) { transformer.push_back(a.box(x - 100, -480, 0, x + 100, 480, 80, "black")); }
	return transformer;
}

std::vector<Body> BuildingServices::generatorBody()
{
	std::vector<Body> generator = { a.box(-1700, -550, 0, 1700, 550, 350, "black"), a.box(-1500, -480, 350, 300, 480, 1500, "pipe sprinkler"), a.cylinder({ 300, 0, 900 }, { 1300, 0, 900 }, 850, "equipment"), a.box(-1690, -500, 420, -1500, 500, 1650, "graphite"), a.box(600, -350, 1330, 1100, 350, 1900, "equipment light"), a.tube({ { -500, 0, 1500 }, { -500, 0, 2350 }, { -500, 1500, 2350 } }, 110, "stainless"), a.cylinder({ -500, 1500, 2350 }, { -500, 2700, 2350 }, 480, "stainless") };
	return generator;
}

std::vector<Body> BuildingServices::waterMeterBody()
{
	std::vector<Body> filter = { a.box(-900, 0, 0, 900, 250, 60, "black"), a.cylinder({ -900, 130, 900 }, { 900, 130, 900 }, 76, "pipe water"), a.cylinder({ -300, 130, 620 }, { -300, 130, 1050 }, 180, "stainless"), a.cylinder({ 250, 130, 820 }, { 250, 130, 980 }, 200, "pipe chilled"), a.box(-860, 100, 60, -820, 160, 870, "galvanised"), a.box(820, 100, 60, 860, 160, 870, "galvanised") };
	return filter;
}

std::vector<Body> BuildingServices::airHandlerBody(double length)
{
	const double l = length, w = 1300, h = 2850;
	std::vector<Body> b = { a.box(-l, -w, 150, 0, w, h, "equipment light"), a.box(-l - 40, -w - 40, h, 40, w + 40, h + 60, "galvanised"), a.box(-l, -w + 60, 0, 0, -w + 180, 150, "steel"), a.box(-l, w - 180, 0, 0, w - 60, 150, "steel") };
	for (int i = 0; i < static_cast<int>(length / 1600); ++i)
	{
		for (double s : { -1.0, 1.0 })
		{
			for (double z0 : { 220.0, 1540.0 })
			{
				b.push_back(a.box(-l + i * 1600 + 40, s < 0 ? -w - 12 : w, z0, -l + i * 1600 + 1560, s < 0 ? -w : w + 12, z0 + 1240, "equipment"));
				b.push_back(a.box(-l + i * 1600 + 1440, s < 0 ? -w - 45 : w + 12, z0 + 560, -l + i * 1600 + 1470, s < 0 ? -w - 12 : w + 45, z0 + 720, "black"));
			}
		}
	}
	for (int i = 0; i < 9; ++i) { b.push_back(a.box(-l - 60, -w + 120, 420 + i * 240.0, -l, w - 120, 560 + i * 240.0, "galvanised")); }
	return b;
}

std::vector<Body> BuildingServices::coolerBody()
{
	std::vector<Body> cooler = { a.box(-1100, -3600, 500, 1100, 3600, 620, "steel"), a.box(-1100, -3600, 620, 1100, 3600, 1750, "equipment light"), a.box(-1110, -3500, 680, -1100, 3500, 1690, "graphite"), a.box(1100, -3500, 680, 1110, 3500, 1690, "graphite") };
	for (double y : { -3400.0, 0.0, 3400.0 }) { for (double x : { -900.0, 900.0 }) { cooler.push_back(a.box(x - 60, y - 60, 0, x + 60, y + 60, 500, "steel")); } }
	for (int i = 0; i < 5; ++i) { cooler.push_back(a.extrude(a.ring(1240, 1160), frameAt(0, -2840 + i * 1420.0, 1750), 180, "equipment")); cooler.push_back(a.cylinder({ 0, -2840 + i * 1420.0, 1800 }, { 0, -2840 + i * 1420.0, 1830 }, 1150, "black")); }
	return cooler;
}
