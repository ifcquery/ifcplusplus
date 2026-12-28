#include <algorithm>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>

#include "Services.h"
#include "Tower.h"

// Building services. The mains of a floor lie above the lower ceilings along the core, from the core to the facade: extract air, supply air,
// chilled water, sprinklers, cables. The branches run between the beams, below them (pipes) or through their web openings (ducts).

namespace
{
	const double X_WING_SPRINKLER = 10057.5, X_WING_CHILLED = 10700, X_WING_RETURN = 10810, X_WING_DUCT = 11500, X_WING_TRAY = 9400;

	// pipes in the shaft: x, y of the risers
	struct Riser { const Medium* medium; double x, y, size; int from, to; };
	const Riser RISER_CHILLED = { &CHILLED, 30700, 17640, 139.7, B1, ROOF }, RISER_RETURN = { &CHILLED_RETURN, 30450, 17800, 139.7, B1, ROOF }, RISER_FIRE = { &FIRE_WATER, 31000, 18560, 114.3, B1, L12 }, RISER_WATER = { &COLD_WATER, 30750, 18700, 54, B1, L12 };
	const Riser RISER_COOLING = { &COOLING, 29800, 17975, 168.3, B1, ROOF }, RISER_COOLING_RETURN = { &COOLING_RETURN, 29500, 18160, 168.3, B1, ROOF }, RISER_HEATING = { &HEATING, 29200, 18290, 88.9, B1, ROOF }, RISER_HEATING_RETURN = { &HEATING_RETURN, 28950, 18395, 88.9, B1, ROOF };

	class Services : public BuildingServices
	{
	public:
		explicit Services(Tower& tower) : BuildingServices(tower), t(tower) {}
		void build();

	private:
		Tower& t;
		std::map<std::pair<const Medium*, int>, Branch> outlets;		// of the risers: medium and floor
		std::map<std::pair<bool, int>, Branch> supply_outlet, extract_outlet;	// north or south, and floor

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
		void doors(int level);
		void head(const Floor& f, const Raft& r, const Element& tee, const Vec3& from);
		void overPipes(const Floor& f, const Vec3& from, const Vec3& to, double crossing, std::vector<Branch>& branches);
		void drops(const Floor& f, const std::vector<Branch>& branches);
		std::vector<Vec3> branchPath(const Floor& f, const Vec3& start, bool north, bool over_ducts, double end) const;
		void plant();
		void roof();
	};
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
	toiletExhaust(B1, L12, z(ROOF) + 900);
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
		PartDef* outlet = diffuser();
		const Vec3 top = { b.end.x, b.end.y, f.ceiling + 245 };
		const Element pipe = net.run(SUPPLY, f.level, b.tee, { b.end, top }, b.size);
		net.device(SUPPLY, f.level, outlet, frameAt(b.end.x, b.end.y, f.ceiling), pipe, top);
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
		PartDef* part = fireDamper(MAIN_DUCT);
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
			net.device(EXTRACT, f.level, extractGrille(top), frameAt(branches[i].end.x, y_extract, level_z), branches[i].tee, branches[i].end);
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
			if (first) { hoses(f.level, f.branch_pipe, lines[i].x + lines[i].shift, 0, true, lines[i].rafts); }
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
				hoses(f.level, f.branch_pipe, 0, p.y, false, p.west_rafts);
				std::vector<Raft> direct;
				for (const Raft& r : p.east_rafts) { if (p.turned.empty() || r.x < 20000) { direct.push_back(r); } }
				hoses(f.level, f.branch_pipe, 0, p.y, false, direct);
				hoses(f.level, f.branch_pipe, 21000, 0, true, p.turned, true);
			}
		}
	}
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
	PartDef *panel = ledPanel(), *detector = smokeDetector(), *speaker = loudspeaker(), *access = accessPoint();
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
	distributionRooms(f.level);
}

// Escape signs, call points and hose reels at the doors of the stairs
void Services::doors(int level)
{
	const double zf = z(level);
	PartDef *sign = exitSign(), *call = callPoint(), *reel = hoseReel();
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

// ---- plant rooms --------------------------------------------------------------------------------------------------
void Services::plant()
{
	const double zf = z(B1), main = zf + mainHeight(B1);
	// chillers and heat exchangers
	const std::vector<Body> chiller = chillerBody(), exchanger = exchangerBody(), pump = pumpBody(), vessel = vesselBody();
	std::vector<Element> chillers, pumps, exchangers;
	for (double y : { 2700.0, 6300.0 }) { chillers.push_back(machine(Kind::CHILLER, B1, Flow::CHILLED_WATER, "Chiller 450 kW", "water cooled, two circuits, refrigerant R1234ze, SEER 7.4", 3900, chiller, frameAt(10900, y, zf), { { "Pset_ChillerTypeCommon", "NominalCapacity", Property::POWER, 450000 } })); }
	for (double x : { 14000.0, 15000.0, 16000.0 }) { pumps.push_back(machine(Kind::PUMP, B1, Flow::CHILLED_WATER, "Pump 65 m3/h", "vertical inline, speed controlled, 7.5 kW", 145, pump, frameAt(x, 1300, zf))); }
	for (double x : { 1600.0, 3100.0 }) { machine(Kind::VESSEL, B1, Flow::CHILLED_WATER, "Buffer vessel 2000 l", "chilled water, insulated", 420, vessel, frameAt(x, 2000, zf)); }
	for (double x : { 20000.0, 21600.0, 23200.0 }) { exchangers.push_back(machine(Kind::HEAT_EXCHANGER, B1, Flow::HEATING, "Plate heat exchanger 350 kW", "district heating 110/50, secondary side 55/35", 390, exchanger, frameAt(x, 2300, zf))); }
	for (double x : { 25500.0, 26500.0 }) { machine(Kind::PUMP, B1, Flow::HEATING, "Pump 30 m3/h", "vertical inline, speed controlled, 3 kW", 145, pump, frameAt(x, 1300, zf)); }
	machine(Kind::VESSEL, B1, Flow::HEATING, "Expansion vessel 1000 l", "with pressure maintenance", 260, vessel, frameAt(29500, 1700, zf));

	// electrical rooms
	switchboard(B1, "Low voltage switchboard", "8 fields, 2 x 1250 A, with coupling", 8, 3200, frameAt(31500, 7300, zf));
	switchboard(B1, "Medium voltage switchgear", "4 fields, 20 kV, SF6 free", 4, 1500, frameAt(35300, 800, zf).turned(180).at(-3200, -800, 0));
	const std::vector<Body> transformer = transformerBody();
	for (double x : { 33100.0, 35600.0 }) { machine(Kind::TRANSFORMER, B1, Flow::ELECTRICAL, "Transformer 1000 kVA", "cast resin, 20 / 0.4 kV", 2300, transformer, frameAt(x, 3800, zf), { { "Pset_TransformerTypeCommon", "MaximumApparentPower", Property::POWER, 1000000 } }); }
	const std::vector<Body> generator = generatorBody();
	machine(Kind::GENERATOR, B1, Flow::ELECTRICAL, "Emergency generator 400 kVA", "diesel engine with silencer, for lifts, smoke extraction and sprinkler pumps", 3700, generator, frameAt(42700, 3200, zf));

	// sprinkler tank with pumps, water connection
	std::vector<Body> tank = { a.extrude(a.polygon(rect(-1740, -3400, 1740, 3400), { rect(-1720, -3380, 1720, 3380) }), frameAt(0, 0, 120), 2700, "galvanised"), a.box(-1740, -3400, 60, 1740, 3400, 120, "galvanised"), a.box(-1720, -3380, 120, 1720, 3380, 2650, "water"), a.box(-1740, -3400, 0, -1600, 3400, 60, "black"), a.box(1600, -3400, 0, 1740, 3400, 60, "black"), a.box(-100, -3400, 0, 100, 3400, 60, "black") };
	for (double y = -2550; y < 3000; y += 1700) { tank.push_back(a.box(-1800, y - 40, 120, -1740, y + 40, 2820, "steel")); tank.push_back(a.box(1740, y - 40, 120, 1800, y + 40, 2820, "steel")); }
	const Element basin = machine(Kind::TANK, B1, Flow::SPRINKLER, "Sprinkler tank 60 m3", "bolted steel panels with lining", 3100, tank, frameAt(42800, 32000, zf), { { "Pset_TankTypeCommon", "NominalCapacity", Property::REAL, 60 } });
	std::vector<Element> fire_pumps;
	for (double y : { 29200.0, 30400.0 }) { fire_pumps.push_back(machine(Kind::PUMP, B1, Flow::SPRINKLER, "Sprinkler pump 1800 l/min", "vertical inline, 30 kW, on the emergency supply", 320, pump, frameAt(38600, y, zf))); }

	const std::vector<Body> filter = waterMeterBody();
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

	// waste water, with the pipe to the sewer
	const double collector = z(L1) - 750;
	wasteWater(L1, L12, collector, z(ROOF) + 650, { { 31790, 24300, collector }, { 32100, 24300, collector }, { 32100, 35500, collector } });
	doors(B1);
}

void Services::roof()
{
	const double zf = z(ROOF), top = zf + 160;		// on the gravel
	// two air handling units, one for each half
	Element units[2];
	for (bool north : { false, true })
	{
		const double y = mirrored(north, 10200), x1 = 28000, l = 9600;
		const std::vector<Body> b = airHandlerBody(l);
		const Element unit = machine(Kind::AIR_HANDLER, ROOF, Flow::SUPPLY_AIR, "Air handling unit 42 000 m3/h", "filters ISO ePM1 60 %, rotary heat recovery 80 %, heating and cooling coils, EC fans", 7800, b, frameAt(x1, y, top), { { "Pset_UnitaryEquipmentTypeAirHandler", "DualDeck", false } });
		a.assign(t.system(Flow::EXTRACT_AIR, ROOF), unit);
		units[north] = unit;
		const Branch &s = supply_outlet.at({ north, ROOF }), &e = extract_outlet.at({ north, ROOF });
		net.join(SUPPLY, ROOF, unit, net.run(SUPPLY, ROOF, s.tee, { s.end, { s.end.x, y, s.end.z }, { x1, y, s.end.z } }, s.size), { x1, y, s.end.z });
		net.join(EXTRACT, ROOF, unit, net.run(EXTRACT, ROOF, e.tee, { e.end, { e.end.x, y, e.end.z }, { x1, y, e.end.z } }, e.size), { x1, y, e.end.z });
	}
	// dry coolers east of the core, on steel frames
	const std::vector<Body> cooler = coolerBody();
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
		sanitary(level, outlets.at({ &COLD_WATER, level }));
	}
	plant();
	roof();
	net.finish(std::cout);
}

void buildServices(Tower& t)
{
	Services(t).build();
}
