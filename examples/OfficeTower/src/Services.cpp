#include <algorithm>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>

#include "Network.h"

// Building services. The mains of a floor lie above the lower ceilings along the core, from the core to the facade: extract air, supply air,
// chilled water, sprinklers, cables. The branches run between the beams, below them (pipes) or through their web openings (ducts).

namespace
{
	const Medium SUPPLY = { Flow::SUPPLY_AIR, "supply air", "S250GD", "duct", Medium::DUCT };
	const Medium EXTRACT = { Flow::EXTRACT_AIR, "extract air", "S250GD", "duct extract", Medium::DUCT, true };
	const Medium CHILLED = { Flow::CHILLED_WATER, "chilled water, flow, insulated", "P235GH", "pipe chilled" };
	const Medium CHILLED_RETURN = { Flow::CHILLED_WATER, "chilled water, return, insulated", "P235GH", "pipe chilled return", Medium::PIPE, true };
	const Medium HEATING = { Flow::HEATING, "heating, flow, insulated", "P235GH", "pipe heating" };
	const Medium HEATING_RETURN = { Flow::HEATING, "heating, return, insulated", "P235GH", "pipe heating return", Medium::PIPE, true };
	const Medium COOLING = { Flow::CHILLED_WATER, "recooling water, flow", "P235GH", "pipe water" };
	const Medium COOLING_RETURN = { Flow::CHILLED_WATER, "recooling water, return", "P235GH", "galvanised", Medium::PIPE, true };
	const Medium FIRE_WATER = { Flow::SPRINKLER, "sprinkler water", "P235GH", "pipe sprinkler" };
	const Medium COLD_WATER = { Flow::COLD_WATER, "cold water", "1.4401", "pipe water" };
	const Medium WASTE = { Flow::WASTE_WATER, "waste water, cast iron", "EN-GJL-150", "pipe waste", Medium::PIPE, true };
	const Medium CABLES = { Flow::ELECTRICAL, "power and data cables", "S250GD", "tray", Medium::TRAY };

	const Vec3 UP = { 0, 0, 1 }, DOWN = { 0, 0, -1 }, EAST = { 1, 0, 0 }, WEST = { -1, 0, 0 }, NORTH = { 0, 1, 0 }, SOUTH = { 0, -1, 0 };
	const Size MAIN_DUCT = { 500, 300 }, TRAY = { 300, 60 };
	const Size MAIN_CHILLED = { 76.1 }, BRANCH_CHILLED = { 35 }, MAIN_FIRE = { 88.9 }, BRANCH_FIRE = { 42.4 }, HEAD = { 21.3 };
	const double X_WING_SPRINKLER = 10057.5, X_WING_CHILLED = 10700, X_WING_RETURN = 10810, X_WING_DUCT = 11500, X_WING_TRAY = 9400;

	// pipes in the shaft: x, y of the risers
	struct Riser { const Medium* medium; double x, y, size; int from, to; };
	const Riser RISER_CHILLED = { &CHILLED, 30700, 17640, 139.7, B1, ROOF }, RISER_RETURN = { &CHILLED_RETURN, 30450, 17800, 139.7, B1, ROOF }, RISER_FIRE = { &FIRE_WATER, 31000, 18560, 114.3, B1, L12 }, RISER_WATER = { &COLD_WATER, 30750, 18700, 54, B1, L12 };
	const Riser RISER_COOLING = { &COOLING, 29800, 17975, 168.3, B1, ROOF }, RISER_COOLING_RETURN = { &COOLING_RETURN, 29500, 18160, 168.3, B1, ROOF }, RISER_HEATING = { &HEATING, 29200, 18290, 88.9, B1, ROOF }, RISER_HEATING_RETURN = { &HEATING_RETURN, 28950, 18395, 88.9, B1, ROOF };

	class Services
	{
	public:
		explicit Services(Tower& tower) : t(tower), a(tower.a), net(tower) {}
		void build();

	private:
		Tower& t;
		Author& a;
		Network net;
		std::map<std::pair<const Medium*, int>, Branch> outlets;		// of the risers: medium and floor
		std::map<std::pair<bool, int>, Branch> supply_outlet, extract_outlet;	// north or south, and floor

		double z(int level) const { return floorLevel(level); }
		Element device(int level, Flow flow, PartDef* part, const Frame& at)
		{
			const Element e = a.place(part, at, t.where(level, at.o.x, at.o.y));
			a.assign(t.system(flow, level), e);
			return e;
		}
		Element machine(Kind kind, int level, Flow flow, const std::string& name, const std::string& description, double weight, const std::vector<Body>& bodies, const Frame& at, const std::vector<Property>& properties = {});

		struct Side			// the mains on one side of the core
		{
			double x0 = 1e9, x1 = -1e9;
			bool exists() const { return x1 > x0; }
			bool covers(double x) const { return x > x0 - 50 && x < x1 + 50; }
		};
		struct Floor
		{
			int level;
			double main, ceiling, branch_pipe, hop, branch_duct;		// heights
			double wing;												// height of the mains in the wing: on L2 they pass above the ceiling of the auditorium
			Side side[2];
			std::vector<Raft> rafts;
		};
		bool served(const Floor& f, const Raft& r, bool north) const;	// from the mains on this side of the core

		void risers();
		void floor(int level);
		void air(Floor& f, bool north);
		void water(Floor& f, bool north);
		void sprinklers(Floor& f, bool north);
		void trays(Floor& f, bool north);
		void wing(Floor& f);
		void feedPipes(Floor& f);
		void electrical(Floor& f);
		void sanitary(int level);
		const SanitaryDevice& sanitaryAt(int level, double x, double y) const;
		std::vector<std::pair<double, Element> > basins(const SanitaryDevice& table) const;
		std::vector<std::pair<double, Element> > urinals(int level) const;
		void doors(int level);
		PartDef* sprinkler();
		void head(const Floor& f, const Raft& r, const Element& tee, const Vec3& from);
		void overPipes(const Floor& f, const Vec3& from, const Vec3& to, double crossing, std::vector<Branch>& branches);
		void hoses(const Floor& f, double x0, double y0, bool along_y, const std::vector<Raft>& rafts, bool return_first = false);
		void drops(const Floor& f, const std::vector<Branch>& branches);
		std::vector<Vec3> branchPath(const Floor& f, const Vec3& start, bool north, bool over_ducts, double end) const;
		void plant();
		void roof();
	};
}

Element Services::machine(Kind kind, int level, Flow flow, const std::string& name, const std::string& description, double weight, const std::vector<Body>& bodies, const Frame& at, const std::vector<Property>& properties)
{
	PartDef* part = a.part(kind, name, description, "Equipment", "equipment", bodies);
	part->weight = weight;
	for (const Property& p : properties)
	{
		part->with(p);
	}
	return device(level, flow, part, at);
}

bool Services::served(const Floor& f, const Raft& r, bool north) const
{
	if (r.y < 13000) { return !north; }
	if (r.y < 23000) { return north != f.side[0].covers(r.x); }		// beside the core: from the south, if there are mains
	return north && r.y < 38000;
}

// ---- vertical mains -----------------------------------------------------------------------------------------------
void Services::risers()
{
	// air: one shaft for each half of the floors
	for (bool north : { false, true })
	{
		const double y = mirrored(north, 15300), z0 = z(L1) + mainHeight(L1) - 500, z1 = z(ROOF) + 2700;
		std::vector<Branch> supply, extract;
		for (int level = L1; level < ROOF; ++level)
		{
			supply.push_back({ z(level) + mainHeight(level) + CROSSING - z0, north ? NORTH : SOUTH, MAIN_DUCT });
			extract.push_back({ z(level) + mainHeight(level) - z0, north ? NORTH : SOUTH, MAIN_DUCT });
		}
		supply.push_back({ z(ROOF) + 900 - z0, north ? NORTH : SOUTH, { 1200, 780 } });
		extract.push_back({ z(ROOF) + 2100 - z0, north ? NORTH : SOUTH, { 1100, 780 } });
		net.main(SUPPLY, ROOF, { DUCT_OUTLET_SUPPLY, y, z0 }, { DUCT_OUTLET_SUPPLY, y, z(ROOF) + 1400 }, { 1240, 2000 }, supply, 1e6);
		net.main(EXTRACT, ROOF, { DUCT_OUTLET_EXTRACT, y, z0 }, { DUCT_OUTLET_EXTRACT, y, z1 }, { 1180, 2000 }, extract, 1e6);
		for (int level = L1; level <= ROOF; ++level)
		{
			supply_outlet[{ north, level }] = supply[level - L1];
			extract_outlet[{ north, level }] = extract[level - L1];
		}
	}
	// pipes
	for (const Riser* r : { &RISER_CHILLED, &RISER_RETURN, &RISER_FIRE, &RISER_WATER, &RISER_COOLING, &RISER_COOLING_RETURN, &RISER_HEATING, &RISER_HEATING_RETURN })
	{
		const double bottom = z(B1) + mainHeight(B1), leg = r->size * 0.9, z0 = bottom + leg;
		std::vector<Branch> branches;
		const bool floors = r == &RISER_CHILLED || r == &RISER_RETURN || r == &RISER_FIRE || r == &RISER_WATER;
		const Size size = r == &RISER_FIRE ? MAIN_FIRE : r == &RISER_WATER ? Size{ 22 } : MAIN_CHILLED;
		const double offset = r == &RISER_CHILLED ? 80 : r == &RISER_WATER ? 5 : -70;
		for (int level = L1; floors && level < ROOF; ++level)
		{
			branches.push_back({ z(level) + mainHeight(level) + offset - z0, EAST, size });
		}
		const double top = r->to == ROOF ? z(ROOF) + 2620 - leg : z(L12) + mainHeight(L12) + 300;
		const Element last = net.main(*r->medium, ROOF, { r->x, r->y, z0 }, { r->x, r->y, top }, { r->size }, branches, 0);
		for (int level = L1; floors && level < ROOF; ++level)
		{
			outlets[{ r->medium, level }] = branches[level - L1];
		}
		if (r->to == ROOF)
		{
			Branch& b = outlets[{ r->medium, ROOF }];
			b.end = { r->x, r->y, top };
			b.tee = last;
		}
	}
	// exhaust air of the toilets, with a fan on the roof
	std::vector<Branch> exhaust;
	const double z0 = z(B1) + 2600;
	for (int level = B1; level < ROOF; ++level)
	{
		exhaust.push_back({ z(level) + 2860 - z0, SOUTH, { 160 }, true });
	}
	const double fan = z(ROOF) + 900;
	const Element top = net.main(EXTRACT, ROOF, { X_EXHAUST, 18000, z0 }, { X_EXHAUST, 18000, fan }, { 300 }, exhaust, 1e6);
	for (int level = B1; level < ROOF; ++level)
	{
		const Branch& b = exhaust[level - B1];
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
	const Element unit = machine(Kind::AIR_HANDLER, ROOF, Flow::EXTRACT_AIR, "Roof fan 4000 m3/h", "exhaust air of the toilets, EC motor 1.1 kW", 85, { a.cylinder({ 0, 0, 0 }, { 0, 0, 80 }, 420, "galvanised"), a.cylinder({ 0, 0, 80 }, { 0, 0, 420 }, 620, "equipment light"), a.cylinder({ 0, 0, 420 }, { 0, 0, 480 }, 760, "equipment") }, frameAt(X_EXHAUST, 18000, fan));
	net.join(EXTRACT, ROOF, unit, top, { X_EXHAUST, 18000, fan });
}

// ---- one floor ----------------------------------------------------------------------------------------------------
void Services::floor(int level)
{
	Floor f;
	f.level = level;
	f.main = z(level) + mainHeight(level);
	f.ceiling = z(level) + ceilingHeight(level);
	f.branch_pipe = f.ceiling + 95;
	f.hop = f.main + 230;
	f.wing = level == L2 ? f.main + CROSSING : f.main;
	f.branch_duct = steelTop(level + 1) - 300;
	for (const CeilingHole& h : t.ceilingHoles)
	{
		if (h.level == level && (h.grille || (h.y < 13000 || h.y < 26200)))
		{
			Side& side = f.side[h.y > 18000];
			side.x0 = std::min(side.x0, h.x - 500);
			side.x1 = std::max(side.x1, h.x + 500);
		}
	}
	for (const Raft& r : t.rafts)
	{
		if (r.level == level) { f.rafts.push_back(r); }
	}
	feedPipes(f);
	for (bool north : { false, true })
	{
		air(f, north);
		water(f, north);
		sprinklers(f, north);
		trays(f, north);
	}
	electrical(f);
}

// Path of a branch pipe from the tee in the main to the last raft. Beside the core it passes above the ducts
std::vector<Vec3> Services::branchPath(const Floor& f, const Vec3& start, bool north, bool over_ducts, double end) const
{
	if (!over_ducts)
	{
		return { start, { start.x, start.y, f.branch_pipe }, { start.x, end, f.branch_pipe } };
	}
	const double y = mirrored(north, 12850);
	return { start, { start.x, start.y, f.hop }, { start.x, y, f.hop }, { start.x, y, f.branch_pipe }, { start.x, end, f.branch_pipe } };
}

// From the outlets in the shaft along the wall of the core, above the toilets, to the mains on both sides
void Services::feedPipes(Floor& f)
{
	struct Feed { const Medium* medium; double x, y_main; Size size; };
	for (const Feed& p : { Feed{ &CHILLED, X_CHILLED, Y_CHILLED, MAIN_CHILLED }, Feed{ &CHILLED_RETURN, X_CHILLED_RETURN, Y_CHILLED_RETURN, MAIN_CHILLED }, Feed{ &FIRE_WATER, X_SPRINKLER, Y_SPRINKLER, MAIN_FIRE } })
	{
		const Branch& outlet = outlets.at({ p.medium, f.level });
		const double high = f.main + 80, over = f.main + 250;
		const bool level_with_main = std::abs(outlet.end.z - high) < 1;
		std::vector<Branch> tee = { { outlet.end.y - 14500, level_with_main ? WEST : DOWN, p.size } };
		net.main(*p.medium, f.level, { p.x, 14500, high }, { p.x, 21500, high }, p.size, tee, outlet.end.y - 14500);
		std::vector<Vec3> path = { outlet.end };
		if (!level_with_main) { path.push_back({ p.x, outlet.end.y, outlet.end.z }); }
		path.push_back(tee[0].end);
		net.join(*p.medium, f.level, net.run(*p.medium, f.level, outlet.tee, path, p.size), tee[0].tee, tee[0].end);
		for (bool north : { false, true })
		{
			const double y = mirrored(north, 12950), y_main = mirrored(north, p.y_main);
			net.run(*p.medium, f.level, {}, { { p.x, mirrored(north, 14500), high }, { p.x, y, high }, { p.x, y, over }, { p.x, y_main, over }, { p.x, y_main, f.main + net.branchEnd(*p.medium, EAST, UP, p.size) } }, p.size);
		}
	}
}

// Air outlets below a branch duct
void Services::drops(const Floor& f, const std::vector<Branch>& branches)
{
	for (const Branch& b : branches)
	{
		if (b.direction.z > -0.5 || b.size.w > 161)
		{
			continue;
		}
		PartDef* diffuser = a.part(Kind::DIFFUSER, "Swirl diffuser 340", "with plenum box, supply air 60 - 120 m3/h", "S235", "white", { a.box(-170, -170, -8, 170, 170, 0), a.box(-150, -150, 0, 150, 150, 45), a.box(-200, -200, 45, 200, 200, 245, "duct"), a.cylinder({ 0, 0, -10 }, { 0, 0, -8 }, 260, "graphite") });
		diffuser->weight = 9;
		diffuser->with({ "Pset_AirTerminalTypeCommon", "AirFlowrateRange", Property::FLOW, 90.0 / 3600 });
		const Vec3 top = { b.end.x, b.end.y, f.ceiling + 245 };
		const Element pipe = net.run(SUPPLY, f.level, b.tee, { b.end, top }, b.size);
		net.device(SUPPLY, f.level, diffuser, frameAt(b.end.x, b.end.y, f.ceiling), pipe, top);
	}
}

void Services::air(Floor& f, bool north)
{
	const Side& side = f.side[north];
	if (!side.exists())
	{
		return;
	}
	const Vec3 to_facade = north ? NORTH : SOUTH;
	const double y_supply = mirrored(north, Y_SUPPLY), y_extract = mirrored(north, Y_EXTRACT);
	auto damper = [&](const Medium& m, double x, double height)
	{
		const double y0 = mirrored(north, 13730), y1 = mirrored(north, 13230);
		PartDef* part = a.part(Kind::FIRE_DAMPER, "Fire damper 500 x 300", "EI 90 S, with motor and release at 72 degrees", "S250GD", "galvanised", { a.box(-250, 0, -150, 250, 500, 150), a.box(-270, 0, -170, 270, 25, 170), a.box(-270, 475, -170, 270, 500, 170), a.box(250, 40, -60, 310, 200, 60, "red") });
		part->weight = 24;
		part->with({ "Pset_DamperTypeCommon", "Operation", "AUTOMATIC" })->with({ "Pset_DamperTypeFireDamper", "FireResistanceRating", "EI 90 S" });
		const Branch& outlet = m.returns ? extract_outlet.at({ north, f.level }) : supply_outlet.at({ north, f.level });
		const Element duct = net.run(m, f.level, outlet.tee, { outlet.end, { x, y0, height } }, MAIN_DUCT);
		return net.device(m, f.level, part, frameAt(x, std::min(y0, y1), height), duct, { x, y0, height });
	};

	// extract air: main with grilles in the ceiling below it
	{
		std::vector<Branch> branches = { { DUCT_OUTLET_EXTRACT - side.x0, -to_facade, MAIN_DUCT } };
		for (const CeilingHole& h : t.ceilingHoles)
		{
			if (h.level == f.level && h.grille && (h.y > 18000) == north) { branches.push_back({ h.x - side.x0, DOWN, { 400, 200 } }); }
		}
		net.main(EXTRACT, f.level, { side.x0, y_extract, f.main }, { side.x1, y_extract, f.main }, MAIN_DUCT, branches, DUCT_OUTLET_EXTRACT - side.x0);
		const Element d = damper(EXTRACT, DUCT_OUTLET_EXTRACT, f.main);
		const Vec3 start = { DUCT_OUTLET_EXTRACT, mirrored(north, 13230), f.main };
		net.join(EXTRACT, f.level, net.run(EXTRACT, f.level, d, { start, branches[0].end }, MAIN_DUCT), branches[0].tee, branches[0].end);
		for (size_t i = 1; i < branches.size(); ++i)
		{
			const double level_z = f.level == L1 ? f.ceiling : f.ceiling - (CEILING - SPINE), top = branches[i].end.z - level_z;
			PartDef* grille = a.part(Kind::GRILLE, "Extract air grille 450 x 250", "aluminium, 180 m3/h, with silencer", "Aluminium", "white", { a.extrude(a.polygon(rect(-225, -125, 225, 125), { rect(-195, -95, 195, 95) }), frameAt(0, 0, -8), 8), a.box(-200, -100, 0, 200, 100, top, "duct extract") });
			grille->weight = 4;
			net.device(EXTRACT, f.level, grille, frameAt(branches[i].end.x, y_extract, level_z), branches[i].tee, branches[i].end);
		}
	}

	// supply air: from the shaft above the extract main, then down into the main; branches in the web openings of the beams
	const Size branch = { 250 };
	std::vector<Branch> branches = { { DUCT_OUTLET_SUPPLY - side.x0, UP, MAIN_DUCT } };
	std::vector<std::vector<Raft> > lines;
	for (double x : DUCT_LINES)
	{
		std::vector<Raft> line;
		for (const Raft& r : f.rafts)
		{
			if (r.air != 0 && std::abs(r.x - x) < 1 && served(f, r, north)) { line.push_back(r); }
		}
		if (!line.empty() && side.covers(x))
		{
			branches.push_back({ x - side.x0, UP, branch });
			lines.push_back(line);
		}
	}
	const bool wing_duct = north && t.hasWing(f.level);
	if (wing_duct) { branches.push_back({ X_WING_DUCT - side.x0, UP, MAIN_DUCT }); }
	net.main(SUPPLY, f.level, { side.x0, y_supply, f.main }, { side.x1, y_supply, f.main }, MAIN_DUCT, branches, DUCT_OUTLET_SUPPLY - side.x0);
	const double over = f.main + CROSSING;
	const Element d = damper(SUPPLY, DUCT_OUTLET_SUPPLY, over);
	net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, d, { { DUCT_OUTLET_SUPPLY, mirrored(north, 13230), over }, { DUCT_OUTLET_SUPPLY, y_supply, over }, branches[0].end }, MAIN_DUCT), branches[0].tee, branches[0].end);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const double x = lines[i].front().x;
		double y0 = y_supply - 200, y1 = y_supply + 200;
		for (const Raft& r : lines[i]) { y0 = std::min(y0, r.y + r.air - 250); y1 = std::max(y1, r.y + r.air + 250); }
		std::vector<Branch> outlets_down = { { y_supply - y0, DOWN, branch } };
		for (const Raft& r : lines[i]) { outlets_down.push_back({ r.y + r.air - y0, DOWN, { 160 } }); }
		net.main(SUPPLY, f.level, { x, y0, f.branch_duct }, { x, y1, f.branch_duct }, branch, outlets_down, y_supply - y0);
		net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, branches[i + 1].tee, { branches[i + 1].end, outlets_down[0].end }, branch), outlets_down[0].tee, outlets_down[0].end);
		drops(f, outlets_down);
	}
	if (!wing_duct)
	{
		return;
	}
	// into the wing: above the pipes and trays, then down below the beams
	const double y0 = 27000, y1 = 56000, z_wing = steelTop(f.level + 1) - 250;
	std::map<double, std::vector<Raft> > rows;
	for (const Raft& r : f.rafts)
	{
		if (r.air != 0 && r.y > 38000 && r.y + r.air < y1 + 1500) { rows[r.y + r.air].push_back(r); }
	}
	const double end = std::max(y1, rows.empty() ? 0 : rows.rbegin()->first + 200);
	std::vector<Branch> tees;
	for (const auto& row : rows) { tees.push_back({ row.first - y0, UP, { 200 } }); }
	std::vector<Vec3> path = { branches.back().end, { X_WING_DUCT, y_supply, over } };
	if (f.wing < over - 1) { path.push_back({ X_WING_DUCT, 26700, over }); path.push_back({ X_WING_DUCT, 26700, f.wing }); }
	path.push_back({ X_WING_DUCT, y0, f.wing });
	net.run(SUPPLY, f.level, branches.back().tee, path, MAIN_DUCT);
	net.main(SUPPLY, f.level, { X_WING_DUCT, y0, f.wing }, { X_WING_DUCT, end, f.wing }, MAIN_DUCT, tees, 0);
	size_t i = 0;
	for (const auto& row : rows)
	{
		double x0 = X_WING_DUCT - 200, x1 = X_WING_DUCT + 200;
		for (const Raft& r : row.second) { x0 = std::min(x0, r.x - 250); x1 = std::max(x1, r.x + 250); }
		std::vector<Branch> down = { { X_WING_DUCT - x0, DOWN, { 200 } } };
		for (const Raft& r : row.second) { down.push_back({ r.x - x0, DOWN, { 160 } }); }
		net.main(SUPPLY, f.level, { x0, row.first, z_wing }, { x1, row.first, z_wing }, { 200 }, down, X_WING_DUCT - x0);
		net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, tees[i].tee, { tees[i].end, down[0].end }, { 200 }), down[0].tee, down[0].end);
		drops(f, down);
		++i;
	}
}

// Flexible connections between the chilled water pipes and the ceiling rafts on both sides
// Hoses from a pair of pipes, 40 mm on both sides of the line. 'return_first': the return pipe has the lower coordinate
void Services::hoses(const Floor& f, double x0, double y0, bool along_y, const std::vector<Raft>& rafts, bool return_first)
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
				if (far_pipe) { b.push_back(a.tube({ { side * -40, v, r + 8 }, { side * -40, v, r + 45 }, { side * 175, v, r + 45 }, { side * 235, v, -20 }, { side * 235, v, -53 } }, 7)); }
				else { b.push_back(a.tube({ { side * (40 + r + 1), v, 0 }, { side * 160, v, 0 }, { side * 235, v, -30 }, { side * 235, v, -53 } }, 7)); }
			}
			return b;
		}());
		hose->length = 600;
		hose->weight = 0.6;
		const Frame at = along_y ? frameAt(x0, raft.y, f.branch_pipe) : Frame{ { raft.x, y0, f.branch_pipe }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
		const Element e = device(f.level, Flow::CHILLED_WATER, hose, at);
		const double far_hose = along_y && side < 0 ? 360 : 300, near_hose = far_hose + 120;
		net.attach(return_first ? CHILLED_RETURN : CHILLED, f.level, at.point({ -40, along * (side > 0 ? far_hose : near_hose), 0 }), e);
		net.attach(return_first ? CHILLED : CHILLED_RETURN, f.level, at.point({ 40, along * (side > 0 ? near_hose : far_hose), 0 }), e);
	}
}

void Services::water(Floor& f, bool north)
{
	const Side& side = f.side[north];
	if (!side.exists())
	{
		return;
	}
	struct Line { double x; bool over; std::vector<Raft> rafts; double shift; };
	std::vector<Line> lines;
	for (int i = 0; i < 16; ++i)
	{
		for (bool over : { false, true })
		{
			Line behind_facade = { 3000.0 * i, false, {}, 1220 };		// the facade of the set-back storeys stands on the axis, the pipes pass on the other side of these rafts
			Line line = { 3000.0 * i, over, {}, !over ? 0.0 : i == 1 && f.level <= L2 ? 1060.0 : 160.0 };		// not through the posts of the lobby
			for (const Raft& r : f.rafts)
			{
				const bool beside_core = r.y > 13000 && r.y < 23000;
				if (line.x > 23900 && r.y > 36000) { continue; }		// the pipe would lie outside
				if (t.setBack(f.level) && line.x == SETBACK_X && std::abs(r.x - SETBACK_X - 750) < 1 && r.y > 26000) { behind_facade.rafts.push_back(r); continue; }
				if (std::abs(std::abs(r.x - line.x) - 750) < 1 && beside_core == over && served(f, r, north)) { line.rafts.push_back(r); }
			}
			if (!line.rafts.empty() && side.covers(line.x + 40 + line.shift) && side.covers(line.x - 40)) { lines.push_back(line); }
			if (north && !over && !behind_facade.rafts.empty()) { lines.push_back(behind_facade); }
		}
	}
	const bool wing_pipes = north && t.hasWing(f.level);
	for (const Medium* m : { &CHILLED, &CHILLED_RETURN })
	{
		const bool first = m == &CHILLED;
		const double y = mirrored(north, first ? Y_CHILLED : Y_CHILLED_RETURN), dx = first ? -40 : 40;
		std::vector<Branch> tees = { { (first ? X_CHILLED : X_CHILLED_RETURN) - side.x0, UP, MAIN_CHILLED } };
		for (const Line& line : lines) { tees.push_back({ line.x + dx + line.shift - side.x0, line.over || f.branch_pipe > f.main ? UP : DOWN, BRANCH_CHILLED }); }
		if (wing_pipes) { tees.push_back({ (first ? X_WING_CHILLED : X_WING_RETURN) - side.x0, UP, { 60.3 } }); }
		net.main(*m, f.level, { side.x0, y, f.main }, { side.x1, y, f.main }, MAIN_CHILLED, tees, X_CHILLED - side.x0);
		for (size_t i = 0; i < lines.size(); ++i)
		{
			double end = lines[i].rafts.front().y;
			for (const Raft& r : lines[i].rafts) { end = north != lines[i].over ? std::max(end, r.y) : std::min(end, r.y); if (!north && lines[i].over) { end = std::max(end, r.y); } }
			if (!north && lines[i].over) { for (const Raft& r : lines[i].rafts) { end = std::max(end, r.y); } }
			const double direction = end > y ? 1 : -1;
			net.run(*m, f.level, tees[i + 1].tee, branchPath(f, tees[i + 1].end, north, lines[i].over, end + direction * (direction > 0 ? 600 : -100)), BRANCH_CHILLED);
			if (first) { hoses(f, lines[i].x + lines[i].shift, 0, true, lines[i].rafts); }
		}
		if (!wing_pipes)
		{
			continue;
		}
		const double x = first ? X_WING_CHILLED : X_WING_RETURN, y0 = 27000, y1 = 56000;
		std::vector<Vec3> to_wing = { tees.back().end };
		if (f.wing > f.main + 1) { to_wing.push_back({ x, y, f.wing }); }
		else { for (const Vec3& v : { Vec3{ x, y, f.main + 150 }, Vec3{ x, 26600, f.main + 150 }, Vec3{ x, 26600, f.main } }) { to_wing.push_back(v); } }
		to_wing.push_back({ x, y0, f.wing });
		net.run(*m, f.level, tees.back().tee, to_wing, { 60.3 });
		// pairs of pipes to the west and to the east, between two rows of rafts
		struct Pair { double y; bool east; std::vector<Raft> west_rafts, east_rafts, turned; };
		std::vector<Pair> pairs;
		for (double row : { 38250.0, 41250.0, 47250.0, 53250.0 })
		{
			Pair p = { row, false, {}, {}, {} };
			for (const Raft& r : f.rafts)
			{
				if (r.y < 38000 || std::abs(std::abs(r.y - row) - 1500) > 1) { continue; }
				if (r.x < 9000 && row > 40000) { p.west_rafts.push_back(r); }
				if (r.x > 13000 && row < 40000) { p.east_rafts.push_back(r); }
				if (r.x > 13000 && row > 46000 && r.y > row) { p.east_rafts.push_back(r); }
				if (r.x > 13000 && row > 50000 && r.y < row) { p.east_rafts.push_back(r); }
			}
			if (row < 40000) { for (const Raft& r : f.rafts) { if (r.y > 41300 && r.y < 47000 && std::abs(r.x - 21750) < 1) { p.turned.push_back(r); } } }
			if ((!p.west_rafts.empty() || !p.east_rafts.empty()) && row < y1 + 300) { pairs.push_back(p); }
		}
		std::vector<Branch> wing_tees;
		for (const Pair& p : pairs) { wing_tees.push_back({ p.y + dx - y0, UP, BRANCH_CHILLED }); }
		net.main(*m, f.level, { x, y0, f.wing }, { x, y1, f.wing }, { 60.3 }, wing_tees, 0);
		for (size_t i = 0; i < pairs.size(); ++i)
		{
			const Pair& p = pairs[i];
			const double yp = p.y + dx;
			double x0 = x, x1 = x;
			for (const Raft& r : p.west_rafts) { x0 = std::min(x0, r.x - 580); }
			for (const Raft& r : p.east_rafts) { x1 = std::max(x1, r.x + 580); }
			const double over = f.wing + 250;
			// the branch leaves the main at the top, a second tee divides it
			const Vec3 start = { x, yp, wing_tees[i].end.z };
			const double zb = f.branch_pipe > f.wing ? f.branch_pipe : f.wing + 125;
			auto east = [&](const Element& from, const Vec3& at)
			{
				const double rise = first ? 11050 : 10990;
				std::vector<Vec3> path = { at, { rise, yp, zb }, { rise, yp, over }, { 12200, yp, over }, { 12200, yp, f.branch_pipe }, { x1, yp, f.branch_pipe } };
				if (!p.turned.empty())
				{
					const double xt = 21000 - dx;
					path.back().x = xt;
					path.push_back({ xt, 46400, f.branch_pipe });
				}
				net.run(*m, f.level, from, path, BRANCH_CHILLED);
			};
			auto west = [&](const Element& from, const Vec3& at)
			{
				std::vector<Vec3> path = { at };
				if (zb > f.branch_pipe + 1) { path.push_back({ 9800, yp, zb }); path.push_back({ 9800, yp, f.branch_pipe }); }
				path.push_back({ x0, yp, f.branch_pipe });
				net.run(*m, f.level, from, path, BRANCH_CHILLED);
			};
			if (x0 < x && x1 > x)
			{
				std::vector<Branch> divide = { { 100, DOWN, BRANCH_CHILLED } };
				net.main(*m, f.level, { x - 100, yp, zb }, { x + 60, yp, zb }, BRANCH_CHILLED, divide, 100);
				net.join(*m, f.level, net.run(*m, f.level, wing_tees[i].tee, { start, divide[0].end }, BRANCH_CHILLED), divide[0].tee, divide[0].end);
				west({}, { x - 100, yp, zb });
				east({}, { x + 60, yp, zb });
			}
			else
			{
				const Element riser = wing_tees[i].tee;
				if (x0 < x)
				{
					std::vector<Vec3> path = { start, { x, yp, zb } };
					if (zb > f.branch_pipe + 1) { path.push_back({ 9800, yp, zb }); path.push_back({ 9800, yp, f.branch_pipe }); }
					path.push_back({ x0, yp, f.branch_pipe });
					net.run(*m, f.level, riser, path, BRANCH_CHILLED);
				}
				else
				{
					std::vector<Vec3> path = { start, { x, yp, over }, { 12200, yp, over }, { 12200, yp, f.branch_pipe }, { x1, yp, f.branch_pipe } };
					if (!p.turned.empty())
					{
						const double xt = 21000 - dx;
						path.back().x = xt;
						path.push_back({ xt, 46400, f.branch_pipe });
					}
					net.run(*m, f.level, riser, path, BRANCH_CHILLED);
				}
			}
			if (first)
			{
				hoses(f, 0, p.y, false, p.west_rafts);
				std::vector<Raft> direct;
				for (const Raft& r : p.east_rafts) { if (p.turned.empty() || r.x < 20000) { direct.push_back(r); } }
				hoses(f, 0, p.y, false, direct);
				hoses(f, 21000, 0, true, p.turned, true);
			}
		}
	}
}

// Sprinkler head with its rosette
PartDef* Services::sprinkler()
{
	PartDef* part = a.part(Kind::SPRINKLER, "Sprinkler K80, pendent", "quick response, 68 degrees, with rosette", "CuZn", "chrome", { a.cylinder({ 0, 0, -5 }, { 0, 0, 0 }, 72, "white"), a.cylinder({ 0, 0, -38 }, { 0, 0, -5 }, 14), a.cylinder({ 0, 0, -42 }, { 0, 0, -38 }, 30), a.cylinder({ 4, 0, -30 }, { 4, 0, -8 }, 4, "red") });
	part->weight = 0.12;
	part->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "ActivationTemperature", Property::TEMPERATURE, 68 })->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "CoverageArea", Property::AREA, 9 })->with({ "Pset_FireSuppressionTerminalTypeSprinkler", "SprinklerType", "PENDENT" });
	return part;
}

// Sprinkler in the middle of a raft: arm from the tee, then down through the hole of the raft
void Services::head(const Floor& f, const Raft& r, const Element& tee, const Vec3& from)
{
	const Vec3 at = { r.x, r.y, f.ceiling };
	std::vector<Vec3> path = { from };
	if (std::abs(from.x - r.x) > 1 && std::abs(from.y - r.y) > 1) { path.push_back({ from.x, r.y, from.z }); }
	path.push_back({ r.x, r.y, from.z });
	path.push_back(at);
	net.device(FIRE_WATER, f.level, sprinkler(), frameAt(at), net.run(FIRE_WATER, f.level, tee, path, HEAD), at);
}

// Straight sprinkler pipe with tees that passes over the two chilled water pipes at the distance 'crossing' from its start
void Services::overPipes(const Floor& f, const Vec3& from, const Vec3& to, double crossing, std::vector<Branch>& branches)
{
	const Vec3 direction = normalized(to - from), up = { 0, 0, 150 }, start = from + direction * (crossing - 280), end = from + direction * (crossing + 280);
	const Vec3 p = from + direction * (crossing - 200), q = from + direction * (crossing + 200);
	std::vector<Branch> before, behind;
	for (const Branch& b : branches)
	{
		(b.at < crossing ? before : behind).push_back(b);
		if (b.at > crossing) { behind.back().at -= crossing + 280; }
	}
	net.main(FIRE_WATER, f.level, from, start, BRANCH_FIRE, before, 0);
	net.run(FIRE_WATER, f.level, {}, { start, p, p + up, q + up, q, end }, BRANCH_FIRE);
	net.main(FIRE_WATER, f.level, end, to, BRANCH_FIRE, behind, 0);
	size_t i = 0, k = 0;
	for (Branch& b : branches) { b = b.at < crossing ? before[i++] : behind[k++]; }
}

void Services::sprinklers(Floor& f, bool north)
{
	const Side& side = f.side[north];
	if (!side.exists())
	{
		return;
	}
	const double y = mirrored(north, Y_SPRINKLER), spine = f.level == L1 ? f.ceiling : f.ceiling - (CEILING - SPINE);
	struct Line { double x; bool over; std::vector<Raft> rafts; };
	std::vector<Line> lines;
	for (int i = 0; i < 16; ++i)
	{
		for (bool over : { false, true })
		{
			Line line = { 450 + 3000.0 * i, over, {} };
			for (const Raft& r : f.rafts)
			{
				if (r.devices && std::abs(r.x - 300 - line.x) < 1 && (r.y > 13000 && r.y < 23000) == over && served(f, r, north)) { line.rafts.push_back(r); }
			}
			if (!line.rafts.empty()) { lines.push_back(line); }
		}
	}
	const double x0 = std::min(side.x0, lines.empty() ? 1e9 : lines.front().x - 70), x1 = std::max(side.x1, lines.empty() ? -1e9 : lines.back().x + 200);
	std::vector<Branch> tees = { { X_SPRINKLER - x0, UP, MAIN_FIRE } };
	for (const Line& line : lines) { tees.push_back({ line.x + (line.over ? 130 : 0) - x0, line.over || f.branch_pipe > f.main ? UP : DOWN, BRANCH_FIRE }); }
	const bool wing_pipes = north && t.hasWing(f.level);
	if (wing_pipes) { tees.push_back({ X_WING_SPRINKLER - x0, UP, { 76.1 } }); }
	const size_t first_spot = tees.size();
	for (const CeilingHole& h : t.ceilingHoles)
	{
		if (h.level == f.level && !h.grille && std::abs(h.y - y) < 1) { tees.push_back({ h.x - x0, DOWN, HEAD }); }
	}
	net.main(FIRE_WATER, f.level, { x0, y, f.main }, { x1, y, f.main }, MAIN_FIRE, tees, X_SPRINKLER - x0);
	for (size_t i = first_spot; i < tees.size(); ++i)
	{
		Floor low = f;
		low.ceiling = spine;
		PartDef* part = sprinkler();
		const Vec3 at = { tees[i].end.x, y, spine };
		net.device(FIRE_WATER, f.level, part, frameAt(at), net.run(FIRE_WATER, f.level, tees[i].tee, { tees[i].end, at }, HEAD), at);
	}
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const Line& line = lines[i];
		const Branch& tee = tees[i + 1];
		double lo = 1e9, hi = -1e9;
		for (const Raft& r : line.rafts) { lo = std::min(lo, r.y); hi = std::max(hi, r.y); }
		const bool up = lo > y;
		std::vector<Vec3> path = branchPath(f, line.over ? Vec3{ line.x, tee.end.y, tee.end.z } : tee.end, north, line.over, up ? lo - 200 : hi + 200);
		if (line.over) { path.insert(path.begin(), { tee.end, { tee.end.x, tee.end.y, f.hop } }); path.erase(path.begin() + 2); }
		net.run(FIRE_WATER, f.level, tee.tee, path, BRANCH_FIRE);
		std::vector<Branch> arms;
		const double start = path.back().y;
		for (const Raft& r : line.rafts) { arms.push_back({ std::abs(r.y - start), EAST, HEAD }); }
		net.main(FIRE_WATER, f.level, path.back(), { line.x, up ? hi + 100 : lo - 100, f.branch_pipe }, BRANCH_FIRE, arms, 0);
		for (size_t k = 0; k < arms.size(); ++k) { head(f, line.rafts[k], arms[k].tee, arms[k].end); }
	}
	if (!wing_pipes)
	{
		return;
	}
	// wing: main below the low ceiling, branches to the west and to the east
	const double x = X_WING_SPRINKLER, y0 = 26450, y1 = 56100;
	const Size size = { 76.1 };
	std::vector<Vec3> to_wing = { tees[first_spot - 1].end };
	if (f.wing > f.main + 1) { to_wing.push_back({ x, y, f.wing }); }
	else { for (const Vec3& v : { Vec3{ x, y, f.main + 170 }, Vec3{ x, 26200, f.main + 170 }, Vec3{ x, 26200, f.main } }) { to_wing.push_back(v); } }
	to_wing.push_back({ x, y0, f.wing });
	net.run(FIRE_WATER, f.level, tees[first_spot - 1].tee, to_wing, size);
	std::map<double, std::vector<Raft> > rows;
	std::vector<Raft> beside, behind_truss;		// east of core 2, and where the truss blocks the way
	for (const Raft& r : f.rafts)
	{
		if (!r.devices || r.y < 38000) { continue; }
		if ((f.level == L6 || f.level == L7) && r.x < -1500 && std::abs(r.y - 48750) < 1) { behind_truss.push_back(r); continue; }
		if (r.x > CORE_2.x1 && r.y > CORE_2.y0 && r.y < CORE_2.y1) { beside.push_back(r); }
		else { rows[r.y].push_back(r); }
	}
	std::vector<Branch> down;
	for (const CeilingHole& h : t.ceilingHoles)
	{
		if (h.level == f.level && !h.grille && std::abs(h.x - x) < 5 && h.y > 26300) { down.push_back({ h.y - y0, DOWN, HEAD }); }
	}
	const size_t spots = down.size();
	const double shift = -220;		// the branches keep away from the splices of the beams
	for (const auto& row : rows) { down.push_back({ row.first + shift - y0, UP, BRANCH_FIRE }); }
	const double end = std::max(y1, rows.empty() ? 0 : rows.rbegin()->first + shift + 150);
	net.main(FIRE_WATER, f.level, { x, y0, f.wing }, { x, end, f.wing }, size, down, 0);
	for (size_t i = 0; i < spots; ++i)
	{
		PartDef* part = sprinkler();
		const Vec3 at = { x, down[i].end.y, spine };
		net.device(FIRE_WATER, f.level, part, frameAt(at), net.run(FIRE_WATER, f.level, down[i].tee, { down[i].end, at }, HEAD), at);
	}
	size_t i = spots;
	const double zb = f.branch_pipe > f.wing ? f.branch_pipe : f.wing + 130, over = f.wing + 250;
	for (const auto& row : rows)
	{
		const Branch& tee = down[i++];
		const double yb = row.first + shift;
		std::vector<Raft> west, east;
		for (const Raft& r : row.second) { (r.x < x ? west : east).push_back(r); }
		auto arms = [&](const std::vector<Raft>& rafts, double from, double to)
		{
			std::vector<Branch> b;
			for (const Raft& r : rafts) { b.push_back({ std::abs(r.x - from), NORTH, HEAD }); }
			// a side branch at the end of the row serves the rafts that its own row cannot reach
			const bool east_side = to > from;
			const std::vector<Raft>& more = east_side ? beside : behind_truss;
			const double x_more = east_side ? 21450 : -2485;
			const bool extend = !more.empty() && std::abs(row.first - (east_side ? 39750 : 45750)) < 1;
			if (extend) { b.push_back({ std::abs(x_more - from), NORTH, BRANCH_FIRE }); if (!east_side) { to = x_more - 80; } }
			if (extend && east_side) { overPipes(f, { from, yb, f.branch_pipe }, { to, yb, f.branch_pipe }, 21000 - from, b); }
			else { net.main(FIRE_WATER, f.level, { from, yb, f.branch_pipe }, { to, yb, f.branch_pipe }, BRANCH_FIRE, b, 0); }
			for (size_t k = 0; k < rafts.size(); ++k) { head(f, rafts[k], b[k].tee, b[k].end); }
			if (extend)
			{
				std::vector<Branch> side_arms;
				const double ys = b.back().end.y;
				double last_y = 0;
				for (const Raft& r : more) { side_arms.push_back({ r.y - ys, EAST, HEAD }); last_y = std::max(last_y, r.y); }
				if (east_side) { net.main(FIRE_WATER, f.level, { x_more, ys, f.branch_pipe }, { x_more, last_y + 100, f.branch_pipe }, BRANCH_FIRE, side_arms, 0); }
				else { overPipes(f, { x_more, ys, f.branch_pipe }, { x_more, last_y + 100, f.branch_pipe }, 47250 - ys, side_arms); }
				for (size_t k = 0; k < more.size(); ++k) { head(f, more[k], side_arms[k].tee, side_arms[k].end); }
			}
		};
		auto far_end = [&](const std::vector<Raft>& rafts, double sign) { double v = -1e9; for (const Raft& r : rafts) { v = std::max(v, sign * r.x); } return sign * v + sign * 100; };
		std::vector<Branch> divide = { { 150, DOWN, BRANCH_FIRE } };
		if (!west.empty() && !east.empty())
		{
			net.main(FIRE_WATER, f.level, { x - 150, yb, zb }, { x + 150, yb, zb }, BRANCH_FIRE, divide, 150);
			net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, tee.tee, { tee.end, divide[0].end }, BRANCH_FIRE), divide[0].tee, divide[0].end);
		}
		const bool both = !west.empty() && !east.empty();
		if (!west.empty())
		{
			std::vector<Vec3> path = both ? std::vector<Vec3>{ { x - 150, yb, zb } } : std::vector<Vec3>{ tee.end, { x, yb, zb } };
			if (zb > f.branch_pipe + 1) { path.push_back({ 9600, yb, zb }); path.push_back({ 9600, yb, f.branch_pipe }); }
			path.push_back({ 9000, yb, f.branch_pipe });
			net.run(FIRE_WATER, f.level, both ? Element{} : tee.tee, path, BRANCH_FIRE);
			arms(west, 9000, far_end(west, -1));
		}
		if (!east.empty())
		{
			std::vector<Vec3> path = both ? std::vector<Vec3>{ { x + 150, yb, zb } } : std::vector<Vec3>{ tee.end, { x, yb, zb } };
			for (const Vec3& p : { Vec3{ 11040, yb, zb }, Vec3{ 11040, yb, over }, Vec3{ 12200, yb, over }, Vec3{ 12200, yb, f.branch_pipe }, Vec3{ 13200, yb, f.branch_pipe } }) { path.push_back(p); }
			net.run(FIRE_WATER, f.level, both ? Element{} : tee.tee, path, BRANCH_FIRE);
			arms(east, 13200, far_end(east, 1));
		}
	}
}

// ---- electrical ---------------------------------------------------------------------------------------------------
void Services::trays(Floor& f, bool north)
{
	const Side& side = f.side[north];
	if (!side.exists())
	{
		return;
	}
	const double y = mirrored(north, Y_TRAY), over = f.main + 225, x = north ? 15000 : 26600;
	std::vector<Branch> none;
	net.main(CABLES, f.level, { side.x0, y, f.main }, { side.x1, y, f.main }, TRAY, none, 0);
	// from the electrical room or the data room, above the ducts
	const Element feed = net.main(CABLES, f.level, { x, mirrored(north, 14600), over }, { x, y, over }, TRAY, none, 0);
	net.plant(CABLES, feed);
	net.attach(CABLES, f.level, { x, y, f.main }, feed, {}, true);
	if (north && t.hasWing(f.level))
	{
		net.attach(CABLES, f.level, { X_WING_TRAY, y, f.main }, {}, { X_WING_TRAY, y + 152, f.main });
		net.main(CABLES, f.level, { X_WING_TRAY, y + 152, f.main }, { X_WING_TRAY, f.level == L2 ? 47700.0 : 56000.0, f.main }, TRAY, none, 0);
	}
}

void Services::electrical(Floor& f)
{
	PartDef* panel = a.part(Kind::LIGHT, "LED panel 1200 x 300", "surface mounted, 32 W, 4200 lm, 4000 K, dimmed by daylight, UGR < 19", "Aluminium", "white", { a.extrude(a.polygon(rect(-150, -600, 150, 600), { rect(-142, -592, 142, 592) }), frameAt(0, 0, -14), 14), a.box(-142, -592, -10, 142, 592, 0, "light white") });
	panel->weight = 3.2;
	panel->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 32 })->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SURFACE" })->with({ "Pset_LightFixtureTypeCommon", "NumberOfSources", Property::INTEGER, 1 });
	PartDef* detector = a.part(Kind::SMOKE_DETECTOR, "Smoke detector", "optical, addressable, with base", "Plastic", "white", { a.cylinder({ 0, 0, -18 }, { 0, 0, 0 }, 110), a.cylinder({ 0, 0, -45 }, { 0, 0, -18 }, 80), a.cylinder({ 28, 0, -47 }, { 28, 0, -45 }, 5, "red") });
	PartDef* speaker = a.part(Kind::SPEAKER, "Ceiling loudspeaker", "voice alarm, 6 W, EN 54-24", "Plastic", "white", { a.cylinder({ 0, 0, -12 }, { 0, 0, 0 }, 190), a.cylinder({ 0, 0, -14 }, { 0, 0, -12 }, 150, "graphite") });
	PartDef* access = a.part(Kind::ACCESS_POINT, "WLAN access point", "Wi-Fi 7, supplied through the data cable", "Plastic", "white", { a.extrude(a.roundedRectangle(220, 220, 40), frameAt(0, 0, -32), 32), a.cylinder({ 0, 60, -34 }, { 0, 60, -32 }, 10, "led") });
	detector->weight = 0.2; speaker->weight = 0.9; access->weight = 0.8;
	for (const Raft& r : f.rafts)
	{
		if (r.devices)
		{
			continue;
		}
		const int i = static_cast<int>(std::lround((r.x - 2250) / 3000)), k = static_cast<int>(std::lround(r.y / 3000));
		bool free = true;
		for (const Column& c : t.columns) { if (c.from <= f.level && f.level < c.to && std::hypot(c.x - r.x, c.y - r.y) < 1250) { free = std::abs(c.x - r.x) > 560 || std::abs(c.y - r.y) > 1000; } }
		if (!free)
		{
			continue;
		}
		device(f.level, Flow::LIGHTING, panel, frameAt(r.x, r.y + (f.level == L2 && std::abs(r.y - 27750) < 1 ? 150 : 0), f.ceiling));		// beside the glass wall
		const Frame at = frameAt(r.x, r.y + std::min(1000.0, r.half - 150), f.ceiling);
		bool clear = true;
		for (const Column& c : t.columns) { if (c.from <= f.level && f.level < c.to && std::abs(c.x - at.o.x) < 560 && std::abs(c.y - at.o.y) < 560) { clear = false; } }
		if (!clear) { continue; }
		const int pattern = ((i + 2 * k) % 6 + 6) % 6;
		if (pattern == 0 || pattern == 3) { device(f.level, Flow::FIRE_ALARM, detector, at); }
		else if (pattern == 1) { device(f.level, Flow::FIRE_ALARM, speaker, at); }
		else if (pattern == 4) { device(f.level, Flow::DATA, access, at); }
	}
	doors(f.level);
	// distribution boards and data racks
	const double zf = z(f.level);
	auto cabinet = [&](double w, double d, double h, const std::string& front) { return std::vector<Body>{ a.box(-w / 2, 0, 100, w / 2, d, h, "equipment light"), a.box(-w / 2 + 15, -6, 120, w / 2 - 15, 0, h - 20, front), a.box(-w / 2 + 30, 40, 0, w / 2 - 30, d - 20, 100, "black"), a.box(w / 2 - 90, -22, 950, w / 2 - 70, -6, 1150, "black") }; };
	const Frame board = frameAt(14600, 22300 - 410, zf);
	Element last = machine(Kind::BOARD, f.level, Flow::ELECTRICAL, "Floor distribution board", "3 x 63 A, 72 modules, with meters", 180, cabinet(800, 400, 2000, "equipment light"), board);
	machine(Kind::BOARD, f.level, Flow::LIGHTING, "Lighting control panel", "KNX and emergency lighting", 120, cabinet(600, 400, 2000, "equipment light"), board.at(760, 0, 0));
	a.assign(t.system(Flow::FIRE_ALARM, f.level), last);
	for (double y : { 14860.0, 15640.0 })
	{
		machine(Kind::RACK, f.level, Flow::DATA, "Data rack 42 HE", "19 inch, 800 x 1000 mm, two switches 48 ports, patch panels", 260, cabinet(760, 980, 2050, "glass dark"), Frame{ { 26500 - 260, y, zf }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } });
	}
}

// Escape signs, call points and hose reels at the doors of the stairs
void Services::doors(int level)
{
	const double zf = z(level);
	PartDef* sign = a.part(Kind::EXIT_SIGN, "Exit sign", "LED, 1 h with battery, recognition distance 30 m", "Plastic", "sign green", { a.box(-200, -28, 0, 200, 0, 170, "white"), a.box(-192, -31, 8, 192, -28, 162, "sign green"), a.box(-150, -33, 65, 40, -31, 105, "light white"), a.box(60, -33, 40, 110, -31, 130, "light white") });
	sign->weight = 1.1;
	PartDef* call = a.part(Kind::CALL_POINT, "Manual call point", "red, with glass, EN 54-11", "Plastic", "red", { a.box(-50, -45, -50, 50, 0, 50), a.box(-30, -47, -25, 30, -45, 25, "white") });
	call->weight = 0.2;
	PartDef* reel = a.part(Kind::HOSE_REEL, "Hose reel with extinguisher", "hose 30 m, DN 25, cabinet 700 x 900 mm", "S235", "red", { a.box(-350, -230, -450, 350, 0, 450, "white"), a.box(-330, -236, -430, 330, -230, 430, "red"), a.box(250, -250, -40, 270, -236, 40, "chrome") });
	reel->weight = 38;
	const Frame west = { { CORE_1.x0, 0, 0 }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, north = { { 0, CORE_1.y1, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } }, wing = { { CORE_2.x0, 0, 0 }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } };
	device(level, Flow::LIGHTING, sign, west.at(-14430, 0, zf + 2300));
	device(level, Flow::FIRE_ALARM, call, west.at(-13730, 0, zf + 1200));
	device(level, Flow::LIGHTING, sign, north.at(-26600, 0, zf + 2300));
	device(level, Flow::FIRE_ALARM, call, north.at(-27300, 0, zf + 1200));
	device(level, Flow::SPRINKLER, reel, north.at(-28100, 0, zf + 1150));
	if (t.hasWing(level))
	{
		device(level, Flow::LIGHTING, sign, wing.at(-41380, 0, zf + 2300));
		device(level, Flow::FIRE_ALARM, call, wing.at(-42080, 0, zf + 1200));
	}
}

// ---- toilets ------------------------------------------------------------------------------------------------------
void Services::sanitary(int level)
{
	const double zf = z(level);
	// cold water: from the shaft along the wall of the core, then down behind the installation walls
	const Branch& outlet = outlets.at({ &COLD_WATER, level });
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

const SanitaryDevice& Services::sanitaryAt(int level, double x, double y) const
{
	for (const SanitaryDevice& d : t.sanitary) { if (d.level == level && std::abs(d.x - x) < 5 && std::abs(d.y - y) < 5) { return d; } }
	throw std::runtime_error(fmt("no sanitary device at %.0f %.0f on level %d", x, y, level));
}

// Where the pipes of a wash table end, x
std::vector<std::pair<double, Element> > Services::basins(const SanitaryDevice& table) const
{
	return { { table.x - table.spread, table.element }, { table.x + table.spread, table.element } };
}

std::vector<std::pair<double, Element> > Services::urinals(int level) const
{
	std::vector<std::pair<double, Element> > list;
	for (double x : { 33800.0, 34550.0, 35300.0 }) { list.emplace_back(x, sanitaryAt(level, x, 22434).element); }
	return list;
}

// ---- plant rooms --------------------------------------------------------------------------------------------------
void Services::plant()
{
	const double zf = z(B1), main = zf + mainHeight(B1);
	// chillers and heat exchangers
	auto feet = [&](std::vector<Body>& b, double w, double d) { for (double x : { -w, w }) { for (double y : { -d, d }) { b.push_back(a.box(x - 60, y - 60, 0, x + 60, y + 60, 120, "black")); } } };
	std::vector<Body> chiller = { a.box(-2000, -650, 120, 1950, 650, 260, "graphite"), a.cylinder({ -1800, -330, 620 }, { 1800, -330, 620 }, 620, "pipe chilled"), a.cylinder({ -1800, 330, 620 }, { 1800, 330, 620 }, 560, "equipment"), a.cylinder({ -900, 0, 1350 }, { 500, 0, 1350 }, 620, "equipment light"), a.cylinder({ 500, 0, 1350 }, { 900, 0, 1350 }, 480, "equipment"), a.box(1050, -620, 260, 1950, 620, 1950, "equipment light"), a.box(1100, -626, 1300, 1400, -620, 1600, "screen on"), a.tube({ { -700, -330, 900 }, { -700, -330, 1100 }, { -700, -150, 1250 } }, 90, "pipe chilled") };
	feet(chiller, 1850, 500);
	std::vector<Body> exchanger = { a.box(-250, -400, 100, -210, 400, 1500, "equipment"), a.box(-210, -320, 160, 210, 320, 1440, "stainless"), a.box(210, -400, 100, 250, 400, 1500, "equipment"), a.cylinder({ 250, 200, 400 }, { 420, 200, 400 }, 89, "pipe heating"), a.cylinder({ 250, -200, 400 }, { 420, -200, 400 }, 89, "pipe heating return"), a.cylinder({ 250, 200, 1200 }, { 420, 200, 1200 }, 89, "pipe heating"), a.cylinder({ 250, -200, 1200 }, { 420, -200, 1200 }, 89, "pipe heating return"), a.box(-250, -400, 0, -190, 400, 100, "black"), a.box(190, -400, 0, 250, 400, 100, "black") };
	std::vector<Body> pump = { a.box(-250, -250, 0, 250, 250, 80, "concrete"), a.cylinder({ -260, 0, 330 }, { 260, 0, 330 }, 140, "equipment"), a.cylinder({ 0, 0, 80 }, { 0, 0, 520 }, 300, "equipment"), a.cylinder({ 0, 0, 520 }, { 0, 0, 1000 }, 240, "graphite"), a.box(-90, -220, 640, 90, -110, 860, "equipment light") };
	std::vector<Body> vessel = { a.cylinder({ 0, 0, 180 }, { 0, 0, 2300 }, 1100, "equipment light"), a.mesh([] { Mesh m = cushion(1090, 1090, 360, 2, 20, 8); m.place(frameAt(0, 0, 2300)); return m; }(), "equipment light"), a.cylinder({ -350, 0, 0 }, { -350, 0, 200 }, 90, "black"), a.cylinder({ 350, 0, 0 }, { 350, 0, 200 }, 90, "black"), a.cylinder({ 0, 350, 0 }, { 0, 350, 200 }, 90, "black"), a.cylinder({ 0, -350, 0 }, { 0, -350, 200 }, 90, "black") };
	std::vector<Element> chillers, pumps, exchangers;
	for (double y : { 2700.0, 6300.0 }) { chillers.push_back(machine(Kind::CHILLER, B1, Flow::CHILLED_WATER, "Chiller 450 kW", "water cooled, two circuits, refrigerant R1234ze, SEER 7.4", 3900, chiller, frameAt(10900, y, zf), { { "Pset_ChillerTypeCommon", "NominalCapacity", Property::POWER, 450000 } })); }
	for (double x : { 14000.0, 15000.0, 16000.0 }) { pumps.push_back(machine(Kind::PUMP, B1, Flow::CHILLED_WATER, "Pump 65 m3/h", "vertical inline, speed controlled, 7.5 kW", 145, pump, frameAt(x, 1300, zf))); }
	for (double x : { 1600.0, 3100.0 }) { machine(Kind::VESSEL, B1, Flow::CHILLED_WATER, "Buffer vessel 2000 l", "chilled water, insulated", 420, vessel, frameAt(x, 2000, zf)); }
	for (double x : { 20000.0, 21600.0, 23200.0 }) { exchangers.push_back(machine(Kind::HEAT_EXCHANGER, B1, Flow::HEATING, "Plate heat exchanger 350 kW", "district heating 110/50, secondary side 55/35", 390, exchanger, frameAt(x, 2300, zf))); }
	for (double x : { 25500.0, 26500.0 }) { machine(Kind::PUMP, B1, Flow::HEATING, "Pump 30 m3/h", "vertical inline, speed controlled, 3 kW", 145, pump, frameAt(x, 1300, zf)); }
	machine(Kind::VESSEL, B1, Flow::HEATING, "Expansion vessel 1000 l", "with pressure maintenance", 260, vessel, frameAt(29500, 1700, zf));

	// electrical rooms
	auto row = [&](Kind kind, const std::string& name, const std::string& description, int fields, double weight, const Frame& at)
	{
		std::vector<Body> b = { a.box(0, 40, 0, fields * 800.0, 780, 100, "black"), a.box(0, 0, 100, fields * 800.0, 800, 2200, "equipment light") };
		for (int i = 0; i < fields; ++i)
		{
			b.push_back(a.box(i * 800.0 + 12, -8, 120, i * 800.0 + 788, 0, 1500, "equipment light"));
			b.push_back(a.box(i * 800.0 + 12, -8, 1515, i * 800.0 + 788, 0, 2180, "equipment light"));
			b.push_back(a.box(i * 800.0 + 250, -14, 1650, i * 800.0 + 550, -8, 1900, "glass dark"));
			b.push_back(a.box(i * 800.0 + 700, -26, 750, i * 800.0 + 725, -8, 950, "black"));
		}
		return machine(kind, B1, Flow::ELECTRICAL, name, description, weight, b, at);
	};
	row(Kind::SWITCHBOARD, "Low voltage switchboard", "8 fields, 2 x 1250 A, with coupling", 8, 3200, frameAt(31500, 7300, zf));
	row(Kind::SWITCHBOARD, "Medium voltage switchgear", "4 fields, 20 kV, SF6 free", 4, 1500, frameAt(35300, 800, zf).turned(180).at(-3200, -800, 0));
	std::vector<Body> transformer = { a.box(-850, -500, 80, 850, 500, 200, "graphite"), a.box(-850, -480, 1500, 850, 480, 1650, "graphite") };
	for (double x : { -550.0, 0.0, 550.0 }) { transformer.push_back(a.cylinder({ x, 0, 200 }, { x, 0, 1500 }, 480, "corten")); transformer.push_back(a.cylinder({ x, 0, 1650 }, { x, 0, 1850 }, 90, "white")); }
	for (double x : { -700.0, 700.0 }) { transformer.push_back(a.box(x - 100, -480, 0, x + 100, 480, 80, "black")); }
	for (double x : { 33100.0, 35600.0 }) { machine(Kind::TRANSFORMER, B1, Flow::ELECTRICAL, "Transformer 1000 kVA", "cast resin, 20 / 0.4 kV", 2300, transformer, frameAt(x, 3800, zf), { { "Pset_TransformerTypeCommon", "MaximumApparentPower", Property::POWER, 1000000 } }); }
	std::vector<Body> generator = { a.box(-1700, -550, 0, 1700, 550, 350, "black"), a.box(-1500, -480, 350, 300, 480, 1500, "pipe sprinkler"), a.cylinder({ 300, 0, 900 }, { 1300, 0, 900 }, 850, "equipment"), a.box(-1690, -500, 420, -1500, 500, 1650, "graphite"), a.box(600, -350, 1330, 1100, 350, 1900, "equipment light"), a.tube({ { -500, 0, 1500 }, { -500, 0, 2350 }, { -500, 1500, 2350 } }, 110, "stainless"), a.cylinder({ -500, 1500, 2350 }, { -500, 2700, 2350 }, 480, "stainless") };
	machine(Kind::GENERATOR, B1, Flow::ELECTRICAL, "Emergency generator 400 kVA", "diesel engine with silencer, for lifts, smoke extraction and sprinkler pumps", 3700, generator, frameAt(42700, 3200, zf));

	// sprinkler tank with pumps, water connection
	std::vector<Body> tank = { a.extrude(a.polygon(rect(-1740, -3400, 1740, 3400), { rect(-1720, -3380, 1720, 3380) }), frameAt(0, 0, 120), 2700, "galvanised"), a.box(-1740, -3400, 60, 1740, 3400, 120, "galvanised"), a.box(-1720, -3380, 120, 1720, 3380, 2650, "water"), a.box(-1740, -3400, 0, -1600, 3400, 60, "black"), a.box(1600, -3400, 0, 1740, 3400, 60, "black"), a.box(-100, -3400, 0, 100, 3400, 60, "black") };
	for (double y = -2550; y < 3000; y += 1700) { tank.push_back(a.box(-1800, y - 40, 120, -1740, y + 40, 2820, "steel")); tank.push_back(a.box(1740, y - 40, 120, 1800, y + 40, 2820, "steel")); }
	const Element basin = machine(Kind::TANK, B1, Flow::SPRINKLER, "Sprinkler tank 60 m3", "bolted steel panels with lining", 3100, tank, frameAt(42800, 32000, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 60 } });
	std::vector<Element> fire_pumps;
	for (double y : { 29200.0, 30400.0 }) { fire_pumps.push_back(machine(Kind::PUMP, B1, Flow::SPRINKLER, "Sprinkler pump 1800 l/min", "vertical inline, 30 kW, on the emergency supply", 320, pump, frameAt(38600, y, zf))); }

	std::vector<Body> filter = { a.box(-900, 0, 0, 900, 250, 60, "black"), a.cylinder({ -900, 130, 900 }, { 900, 130, 900 }, 76, "pipe water"), a.cylinder({ -300, 130, 620 }, { -300, 130, 1050 }, 180, "stainless"), a.cylinder({ 250, 130, 820 }, { 250, 130, 980 }, 200, "pipe chilled"), a.box(-860, 100, 60, -820, 160, 870, "galvanised"), a.box(820, 100, 60, 860, 160, 870, "galvanised") };
	const Element meter = machine(Kind::VALVE, B1, Flow::COLD_WATER, "Water connection DN 65", "meter, filter and pressure reducer", 90, filter, frameAt(30000, 35300, zf));

	// pipes from the shaft to the plant rooms. They leave the shaft side by side and turn one after the other
	struct Line { const Riser* riser; double x, y, x_end; };
	const std::vector<Line> lines = { { &RISER_CHILLED, 31800, 11900, 12080 }, { &RISER_RETURN, 31960, 11700, 12260 }, { &RISER_COOLING, 32135, 11480, 12450 }, { &RISER_COOLING_RETURN, 32320, 11250, 12660 }, { &RISER_HEATING, 32460, 11080, 23700 }, { &RISER_HEATING_RETURN, 32570, 10950, 23900 } };
	for (const Line& l : lines)
	{
		const Riser& r = *l.riser;
		const Size size = { r.size };
		const bool heating = r.size < 100;
		std::vector<Vec3> path = { { r.x, r.y, main + r.size * 0.9 }, { r.x, r.y, main }, { l.x, r.y, main }, { l.x, l.y, main }, { l.x_end, l.y, main } };
		std::vector<Branch> tees;
		if (heating)
		{
			// header above the heat exchangers
			const double y = r.medium == &HEATING ? 2500 : 2100, x0 = l.x_end - 300;
			path.push_back({ l.x_end, y, main });
			path.push_back({ x0 + 200, y, main });
			for (double x : { 20000.0, 21600.0, 23200.0 }) { tees.push_back({ x0 + 200 - x - 335, DOWN, size }); }
			tees.back().at = std::max(tees.back().at, 60.0);
			net.run(*r.medium, B1, {}, path, size);
			net.main(*r.medium, B1, path.back(), { 20200, y, main }, size, tees, 0);
			for (size_t i = 0; i < tees.size(); ++i)
			{
				const Vec3 end = { tees[i].end.x, y, zf + 1244.5 };
				net.join(*r.medium, B1, exchangers[i], net.run(*r.medium, B1, tees[i].tee, { tees[i].end, end }, size), end);
			}
			continue;
		}
		path.push_back({ l.x_end, 8000, main });
		for (double y : { 6300.0, 2700.0 }) { tees.push_back({ 8000 - y, DOWN, size }); }
		net.run(*r.medium, B1, {}, path, size);
		net.main(*r.medium, B1, path.back(), { l.x_end, 2500, main }, size, tees, 0);
		for (size_t i = 0; i < tees.size(); ++i)
		{
			const Vec3 end = { l.x_end, tees[i].end.y, zf + 1950 };
			net.join(*r.medium, B1, chillers[1 - i], net.run(*r.medium, B1, tees[i].tee, { tees[i].end, end }, size), end);
		}
	}
	// sprinklers and cold water
	net.run(FIRE_WATER, B1, {}, { { RISER_FIRE.x, RISER_FIRE.y, main + RISER_FIRE.size * 0.9 }, { RISER_FIRE.x, RISER_FIRE.y, main }, { 32700, RISER_FIRE.y, main }, { 32700, 24300, main }, { 38000, 24300, main }, { 38000, 28500, main } }, { RISER_FIRE.size });
	std::vector<Branch> from_pumps = { { 700, DOWN, { RISER_FIRE.size } }, { 1900, DOWN, { RISER_FIRE.size } } };
	net.main(FIRE_WATER, B1, { 38000, 28500, main }, { 38000, 30600, main }, { RISER_FIRE.size }, from_pumps, 0);
	for (int i = 0; i < 2; ++i)
	{
		const double y = from_pumps[i].end.y;
		net.join(FIRE_WATER, B1, fire_pumps[i], net.run(FIRE_WATER, B1, from_pumps[i].tee, { from_pumps[i].end, { 38000, y, zf + 330 }, { 38340, y, zf + 330 } }, { RISER_FIRE.size }), { 38340, y, zf + 330 });
		net.join(FIRE_WATER, B1, basin, net.run(FIRE_WATER, B1, fire_pumps[i], { { 38860, y, zf + 330 }, { 41060, y, zf + 330 } }, { RISER_FIRE.size }), { 41060, y, zf + 330 });
	}
	const Element cold = net.run(COLD_WATER, B1, {}, { { RISER_WATER.x, RISER_WATER.y, main + RISER_WATER.size * 0.9 }, { RISER_WATER.x, RISER_WATER.y, main }, { 32450, RISER_WATER.y, main }, { 32450, 34800, main }, { 31100, 34800, main }, { 31100, 34800, zf + 1900 } }, { RISER_WATER.size });
	net.join(COLD_WATER, B1, meter, cold, { 31100, 34800, zf + 1900 });

	// waste water stacks
	const double collector = z(L1) - 750;
	std::vector<Branch> into = { { 15100 - 14900 + 200, UP, { 110 } }, { 20900 - 14900 + 200, UP, { 110 } } };
	const Element last = net.main(WASTE, ROOF, { 31790, 14700, collector }, { 31790, 23500, collector }, { 160 }, into, 1e6);
	net.plant(WASTE, net.run(WASTE, ROOF, last, { { 31790, 23500, collector }, { 31790, 24300, collector }, { 32100, 24300, collector }, { 32100, 35500, collector } }, { 160 }));		// to the sewer
	for (int i = 0; i < 2; ++i)
	{
		const double y = i == 0 ? 15100 : 20900, z0 = into[i].end.z;
		std::vector<Branch> floors;		// to both sides, and to the toilet in front of the stack
		for (int level = L1; level < ROOF; ++level) { floors.push_back({ z(level) + 220 - z0, SOUTH, { 90 }, true }); }
		for (int level = L1; level < ROOF; ++level) { floors.push_back({ z(level) + 95 - z0, EAST, { 90 } }); }
		net.main(WASTE, ROOF, { 31790, y, z0 }, { 31790, y, z(ROOF) + 650 }, { 110 }, floors, 0);
		for (int level = L1; level < ROOF; ++level)
		{
			const Branch& b = floors[level - L1];
			for (bool north : { false, true })
			{
				const Vec3 start = north ? b.end2 : b.end;
				// the pipes in the low walls begin behind the last toilet
				const double end = i == 0 ? (north ? 16250 : Y_PIPES_WOMEN - 45) : (north ? Y_PIPES_URINALS + 45 : 18990);
				std::vector<Branch> toilets;
				if (i == 0 && !north) { toilets.push_back({ start.y - Y_PIPES_WOMEN, EAST, { 50 } }); }
				if (i == 1 && north) { toilets.push_back({ Y_PIPES_URINALS - start.y, EAST, { 50 } }); }
				if (i == 1 && !north) { toilets.push_back({ start.y - Y_PIPES_MEN, EAST, { 90 } }); toilets.push_back({ start.y - 19040, EAST, { 50 } }); }
				const size_t first = toilets.size();
				std::vector<Element> devices;
				for (const SanitaryDevice& d : t.sanitary)
				{
					if (d.level != level || std::abs(d.x - 31900) > 20) { continue; }
					if (d.y > std::min(start.y, end) && d.y < std::max(start.y, end)) { toilets.push_back({ std::abs(d.y - start.y), EAST, { 90 } }); devices.push_back(d.element); }
					if (!north && std::abs(d.y - y) < 50) { const Branch& m = floors[NUM_LEVELS - 2 + level - L1]; net.join(WASTE, level, m.tee, d.element, m.end); }
				}
				net.main(WASTE, level, start, { 31790, end, start.z }, { 90 }, toilets, 0);
				for (size_t k = 0; k < devices.size(); ++k) { net.join(WASTE, level, toilets[first + k].tee, devices[k], toilets[first + k].end); }
				if (first == 0) { continue; }
				const Vec3 from = toilets[0].end;
				auto row = [&](double x_end, Size size, double height, const std::vector<std::pair<double, Element> >& outlets)
				{
					std::vector<Branch> up;
					for (const auto& outlet : outlets) { up.push_back({ outlet.first - from.x, UP, { 40 } }); }
					net.main(WASTE, level, from, { x_end, from.y, from.z }, size, up, 0);
					for (size_t k = 0; k < up.size(); ++k)
					{
						const Vec3 top = { up[k].end.x, from.y, z(level) + height };
						net.join(WASTE, level, net.run(WASTE, level, up[k].tee, { up[k].end, top }, { 40 }), outlets[k].second, top);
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
	doors(B1);
}

void Services::roof()
{
	const double zf = z(ROOF), top = zf + 160;		// on the gravel
	// two air handling units, one for each half
	Element units[2];
	for (bool north : { false, true })
	{
		const double y = mirrored(north, 10200), x1 = 28000, l = 9600, w = 1300, h = 2850;
		std::vector<Body> b = { a.box(-l, -w, 150, 0, w, h, "equipment light"), a.box(-l - 40, -w - 40, h, 40, w + 40, h + 60, "galvanised"), a.box(-l, -w + 60, 0, 0, -w + 180, 150, "steel"), a.box(-l, w - 180, 0, 0, w - 60, 150, "steel") };
		for (int i = 0; i < 6; ++i)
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
		const Element unit = machine(Kind::AIR_HANDLER, ROOF, Flow::SUPPLY_AIR, "Air handling unit 42 000 m3/h", "filters ISO ePM1 60 %, rotary heat recovery 80 %, heating and cooling coils, EC fans", 7800, b, frameAt(x1, y, top), { { "Pset_UnitaryEquipmentTypeAirHandler", "DualDeck", false } });
		a.assign(t.system(Flow::EXTRACT_AIR, ROOF), unit);
		units[north] = unit;
		const Branch &s = supply_outlet.at({ north, ROOF }), &e = extract_outlet.at({ north, ROOF });
		net.join(SUPPLY, ROOF, unit, net.run(SUPPLY, ROOF, s.tee, { s.end, { s.end.x, y, s.end.z }, { x1, y, s.end.z } }, s.size), { x1, y, s.end.z });
		net.join(EXTRACT, ROOF, unit, net.run(EXTRACT, ROOF, e.tee, { e.end, { e.end.x, y, e.end.z }, { x1, y, e.end.z } }, e.size), { x1, y, e.end.z });
	}
	// dry coolers east of the core, on steel frames
	std::vector<Body> cooler = { a.box(-1100, -3600, 500, 1100, 3600, 620, "steel"), a.box(-1100, -3600, 620, 1100, 3600, 1750, "equipment light"), a.box(-1110, -3500, 680, -1100, 3500, 1690, "graphite"), a.box(1100, -3500, 680, 1110, 3500, 1690, "graphite") };
	for (double y : { -3400.0, 0.0, 3400.0 }) { for (double x : { -900.0, 900.0 }) { cooler.push_back(a.box(x - 60, y - 60, 0, x + 60, y + 60, 500, "steel")); } }
	for (int i = 0; i < 5; ++i) { cooler.push_back(a.extrude(a.ring(1240, 1160), frameAt(0, -2840 + i * 1420.0, 1750), 180, "equipment")); cooler.push_back(a.cylinder({ 0, -2840 + i * 1420.0, 1800 }, { 0, -2840 + i * 1420.0, 1830 }, 1150, "black")); }
	std::vector<Element> coolers;
	for (double x : { 35300.0, 37900.0 }) { coolers.push_back(machine(Kind::DRY_COOLER, ROOF, Flow::CHILLED_WATER, "Dry cooler 560 kW", "5 fans, adiabatic pre-cooling, 45 dB(A) in 10 m", 1650, cooler, frameAt(x, 18000, top))); }
	const double x = 33700, high = zf + 2620;
	int i = 0;
	for (const Riser* r : { &RISER_COOLING, &RISER_COOLING_RETURN })
	{
		const Branch& b = outlets.at({ r->medium, ROOF });
		const double xt = x - 250 * i, face = 35300 - 1110, zc = top + 1100;
		const Element last = net.run(*r->medium, ROOF, b.tee, { b.end, { r->x, r->y, high }, { xt, r->y, high }, { xt, r->y, zc }, { face, r->y, zc } }, { r->size });
		net.join(*r->medium, ROOF, last, coolers[0], { face, r->y, zc });
		const Element between = net.run(*r->medium, ROOF, coolers[0], { { 36410, r->y, zc }, { 36790, r->y, zc } }, { r->size });
		net.join(*r->medium, ROOF, between, coolers[1], { 36790, r->y, zc });
		++i;
	}
	// chilled water and heating to the coils of both units. The pipes along the core lie one level higher, so that they cross the others
	i = 0;
	const double upper = high + 300;
	for (const Riser* r : { &RISER_CHILLED, &RISER_RETURN, &RISER_HEATING, &RISER_HEATING_RETURN })
	{
		const Branch& b = outlets.at({ r->medium, ROOF });
		const double xs[] = { 32050, 32270, 32470, 32640 }, ys[] = { 8300, 8080, 7890, 7730 }, xe[] = { 24000, 24300, 25000, 25250 };
		const Size size = { r->size };
		std::vector<Branch> tee = { { r->y - 14000, DOWN, size } };
		net.main(*r->medium, ROOF, { xs[i], 14000, upper }, { xs[i], 22000, upper }, size, tee, r->y - 14000);
		net.join(*r->medium, ROOF, net.run(*r->medium, ROOF, b.tee, { b.end, { r->x, r->y, high }, { xs[i], r->y, high }, tee[0].end }, size), tee[0].tee, tee[0].end);
		for (bool north : { false, true })
		{
			const Vec3 face = { xe[i], mirrored(north, 8886), top + 900 };
			const Element last = net.run(*r->medium, ROOF, {}, { { xs[i], mirrored(north, 14000), upper }, { xs[i], mirrored(north, ys[i]), upper }, { xe[i], mirrored(north, ys[i]), upper }, { xe[i], mirrored(north, ys[i]), face.z }, face }, size);
			net.join(*r->medium, ROOF, last, units[north], face);
		}
		++i;
	}
	// screen of vertical solar modules around the plant. The air for the coolers comes in below it
	const std::vector<Pt> posts = screenPosts();
	const double base = slabTop(ROOF), post_height = top - base + SCREEN_HEIGHT;
	PartDef* post = a.part(Kind::FACADE_POST, "Screen post SHS 150x150x12.5", "with base plate on the slab above a beam, insulated foot", "S355J2", "graphite", { a.box(-200, -200, 0, 200, 200, 20, "steel plate"), a.extrude(a.hollow(150, 150, 12.5, 18), frameAt(0, 0, 20), post_height - 20), a.extrude(a.polygon(rect(-200, -200, 200, 200), { rect(-78, -78, 78, 78) }), frameAt(0, 0, 60), 310, "insulation"), a.box(-75, -75, post_height, 75, 75, post_height + 5) });
	post->length = post_height;
	for (size_t i = 0; i < posts.size(); ++i)
	{
		const Pt &p = posts[i], &q = posts[(i + 1) % posts.size()];
		a.place(post, frameAt(p.x, p.y, base), t.storey[ROOF]);
		const double l = std::hypot(q.x - p.x, q.y - p.y), w = (l - 150 - 30) / 2, z0 = 480, h = (SCREEN_HEIGHT - z0 - 20) / 2;
		// two rows of two modules in a frame. The outer side looks away from the plant
		const Vec3 d = { (q.x - p.x) / l, (q.y - p.y) / l, 0 };
		const Frame outer = { { 0, -20, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
		std::vector<Body> b;
		for (int row = 0; row < 2; ++row)
		{
			for (int k = 0; k < 2; ++k) { for (const Body& body : solarModule(a, outer.at(85 + k * (w + 10), z0 + row * (h + 20), 0), w, h, 12)) { b.push_back(body); } }
			b.push_back(a.box(80, -20, z0 + row * (h + 20) + 200, l - 80, 30, z0 + row * (h + 20) + 260, "graphite"));
			b.push_back(a.box(80, -20, z0 + row * (h + 20) + h - 260, l - 80, 30, z0 + row * (h + 20) + h - 200, "graphite"));
		}
		PartDef* part = a.part(Kind::SOLAR_PANEL, "Vertical solar modules", "4 bifacial glass-glass modules on two rails each, between the posts of the screen", "Glass", "solar", b);
		part->length = l; part->height = 2 * h + 20; part->width = 62;
		part->weight = 4 * w * h * 1e-6 * 27 + 40;
		if (part->count == 0) { part->with({ "Photovoltaics", "PeakPower", Property::POWER, std::round(4 * w * h * 1e-6 * SOLAR_POWER) }); }
		device(ROOF, Flow::ELECTRICAL, part, Frame{ { p.x, p.y, top }, d, { -d.y, d.x, 0 }, UP });
	}
	// photovoltaics: rows of modules on ballasted frames
	auto modules = [&](int level, double height, const Rect& r)
	{
		const double tilt = 10 * PI / 180, w = 1134, l = 1762;
		PartDef* module = a.part(Kind::SOLAR_PANEL, "Solar module 440 Wp", "glass-glass, 1762 x 1134 mm, on a ballasted frame, 10 degrees", "Glass", "solar", { a.extrude(a.rectangle(l - 60, w - 60), Frame{ { 0, 0, 210 }, { 1, 0, 0 }, { 0, std::cos(tilt), std::sin(tilt) }, { 0, -std::sin(tilt), std::cos(tilt) } }, 32), a.extrude(a.polygon(rect(-l / 2, -w / 2, l / 2, w / 2), { rect(-l / 2 + 30, -w / 2 + 30, l / 2 - 30, w / 2 - 30) }), Frame{ { 0, 0, 210 }, { 1, 0, 0 }, { 0, std::cos(tilt), std::sin(tilt) }, { 0, -std::sin(tilt), std::cos(tilt) } }, 34, "graphite"), a.box(-700, -520, 0, -640, 520, 60, "galvanised"), a.box(640, -520, 0, 700, 520, 60, "galvanised"), a.box(-700, 440, 60, -640, 480, 270, "galvanised"), a.box(640, 440, 60, 700, 480, 270, "galvanised"), a.box(-700, -480, 60, -640, -440, 115, "galvanised"), a.box(640, -480, 60, 700, -440, 115, "galvanised") });
		module->weight = 48;
		for (double y = r.y0 + 600; y + 600 < r.y1; y += 1650)
		{
			for (double x = r.x0 + 900; x + 900 < r.x1; x += 1790) { device(level, Flow::ELECTRICAL, module, frameAt(x, y, height)); }
		}
	};
	modules(ROOF, top, { 1500, 1500, 43500, 6400 });
	modules(ROOF, top, { 1500, 7600, 10200, 28400 });
	modules(ROOF, top, { 1500, 29700, 43500, 34600 });
	PartDef* drain = a.part(Kind::ROOF_DRAIN, "Roof drain DN 80", "siphonic, with leaf guard", "1.4301", "stainless", { a.cylinder({ 0, 0, 0 }, { 0, 0, 20 }, 340), a.cylinder({ 0, 0, 20 }, { 0, 0, 90 }, 220) });
	drain->weight = 6;
	for (double px : { 900.0, 44100.0 }) { for (double py : { 900.0, 35100.0 }) { device(ROOF, Flow::RAINWATER, drain, frameAt(px, py, top)); } }
}

void Services::build()
{
	risers();
	for (int level = L1; level < ROOF; ++level)
	{
		floor(level);
		sanitary(level);
	}
	plant();
	roof();
	net.finish(std::cout);
}

void buildServices(Tower& t)
{
	Services(t).build();
}
