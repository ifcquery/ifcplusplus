#include <algorithm>
#include <iostream>
#include <stdexcept>

#include "TowerServices.h"

// The building services of the storeys L1 to L20 and the risers. The plant rooms are in ServicesPlant.cpp

const PipeRiser RISER_CHILLED = { &CHILLED, 30700, 17640, 139.7, B2, PLANT }, RISER_RETURN = { &CHILLED_RETURN, 30450, 17800, 139.7, B2, PLANT };
const PipeRiser RISER_FIRE = { &FIRE_WATER, 31000, 18540, RISER_FIRE_SIZE, B2, L20 }, RISER_WATER = { &COLD_WATER, 30750, 18645, 54, B2, L9 }, RISER_WATER_HIGH = { &COLD_WATER, 30500, 18725, 54, B2, L20 };
const PipeRiser RISER_COOLING = { &COOLING, 29800, 17975, 168.3, B2, PLANT }, RISER_COOLING_RETURN = { &COOLING_RETURN, 29500, 18160, 168.3, B2, PLANT };
const PipeRiser RISER_HEATING = { &HEATING, 29200, 18290, 88.9, B2, PLANT }, RISER_HEATING_RETURN = { &HEATING_RETURN, 28950, 18395, 88.9, B2, PLANT };

namespace
{
	const Size DROP = { 160 }, ROW = { 250 }, WIDE_ROW = { 315 };			// round ducts: to an outlet, above a row of outlets, to the east side of the low prism
	const double SOUTH_0 = 7060, SOUTH_1 = 37900;							// ends of the mains in the high prism, x
	const double SECOND_FEED = 27900, CORNER_FEED = 37830, ROOM_FEED = 37770;	// tees in them: second riser of the sprinklers, sprinkler and air beyond the lower ceiling
	const double BRANCH_PIPE = 88;											// axis of the branch pipes above the ceiling: between the rafts and the bolts of the beams
	const double X_HALL[] = { 31150, 31300, 31500 }, Y_TURN[] = { 23100, 23250, 23450 }, Y_HALL[] = { 26750, 26900, 27050 };		// way of the pipes from the toilets to the low prism: flow, return, sprinklers
	const double HALL_FEED = 31900;											// sprinklers of the hall, x
	const double OVER_WEST = 130, OVER_HEAD = 250;		// distances of the tees from the axes of the pipes that they feed
	const double PAIR_Y = 36600, EAST_DOWN = 26100;							// chilled water for the east side of the low prism
	const double SPRINKLERS_EAST = 29450, SUB_MAIN = 37100;					// sprinkler pipes to the east side, y
}

// ---- helpers ------------------------------------------------------------------------------------------------------
TowerServices::Path TowerServices::clean(const Path& path)
{
	Path p;
	for (const Vec3& v : path)
	{
		if (!p.empty() && length(v - p.back()) < 0.5) { continue; }
		if (p.size() > 1 && dot(normalized(v - p.back()), normalized(p.back() - p[p.size() - 2])) > 0.999) { p.pop_back(); }
		p.push_back(v);
	}
	return p;
}

void TowerServices::line(const Medium& m, const Floor& f, const Element& from, Path path, const Vec3& d, Size size, std::vector<Branch>& branches, const Path& at, double end)
{
	Vec3 start = path.back();
	path = clean(path);
	if (path.size() > 1)
	{
		if (dot(normalized(path.back() - path[path.size() - 2]), d) < 0.9)
		{
			start = start + d * (size.w * (m.type == Medium::PIPE ? 0.9 : 1));		// behind the bend
			path.push_back(start);
		}
		net.run(m, f.level, from, path, size);
	}
	double l = end > -1e8 ? end - dot(start, d) : 0;
	for (size_t i = 0; i < branches.size(); ++i)
	{
		branches[i].at = dot(at[i] - start, d);
		if (end < -1e8) { l = std::max(l, branches[i].at + branches[i].size.across(branches[i].direction, d) / 2 + (m.type == Medium::PIPE ? 40 : 60)); }
	}
	net.main(m, f.level, start, start + d * l, size, branches, 0);
}

void TowerServices::sprinklers(const Floor& f, const Element& from, const Path& path, const Vec3& d, const std::vector<Spot>& spots, std::vector<Branch>* more, const Path& more_at, double end, Size size)
{
	std::vector<Branch> branches;
	Path at;
	const Vec3& p = path.back();
	std::vector<std::pair<size_t, bool> > tee_of;		// of each head, and if it is on the opposite side of a cross
	for (const Spot& s : spots)
	{
		const Vec3 to_head = Vec3{ s.x, s.y, p.z } - p, side = to_head - d * dot(to_head, d);
		const double distance = length(side);
		const Vec3 direction = distance < 1 ? DOWN : side * (1 / distance);
		bool opposite = false;
		for (size_t i = 0; i < branches.size() && !opposite; ++i)
		{
			if (std::abs(dot(at[i] - Vec3{ s.x, s.y, p.z }, d)) < 1 && dot(branches[i].direction, direction) < -0.9) { branches[i].both = opposite = true; tee_of.emplace_back(i, true); }
		}
		if (opposite) { continue; }
		tee_of.emplace_back(branches.size(), false);
		branches.push_back({ 0, direction, HEAD });
		at.push_back({ s.x, s.y, p.z });
	}
	const size_t heads = branches.size();
	if (more)
	{
		branches.insert(branches.end(), more->begin(), more->end());
		at.insert(at.end(), more_at.begin(), more_at.end());
	}
	line(FIRE_WATER, f, from, path, d, size, branches, at, end);
	for (size_t i = 0; i < spots.size(); ++i) { const Branch& b = branches[tee_of[i].first]; head(f, spots[i], b.tee, tee_of[i].second ? b.end2 : b.end); }
	if (more) { std::copy(branches.begin() + heads, branches.end(), more->begin()); }
}

void TowerServices::head(const Floor& f, const Spot& s, const Element& tee, const Vec3& from)
{
	const Vec3 at = { s.x, s.y, s.z };
	net.device(FIRE_WATER, f.level, sprinkler(), frameAt(at), pipe(FIRE_WATER, f, tee, { from, { s.x, s.y, from.z }, at }, HEAD), at);
}

void TowerServices::outlet(const Floor& f, const Spot& s, const Element& from, const Path& path, Size size)
{
	const Vec3 top = { s.x, s.y, s.z + 245 };
	Path p = path;
	p.push_back(top);
	net.device(SUPPLY, f.level, diffuser(), frameAt(s.x, s.y, s.z).turned(s.angle), pipe(SUPPLY, f, from, p, size), top);
}

Element TowerServices::damper(const Medium& m, const Floor& f, Size size, const Element& from, const Vec3& wall, const Vec3& d, Vec3& end)
{
	const double before = damperStart(size), l = size.round() ? 300 : 500;
	const Frame at = { wall - d * before, cross(d, UP), d, UP };
	PartDef* part = nullptr;
	if (size.round())
	{
		const double r = size.w / 2;
		part = a.part(Kind::FIRE_DAMPER, fmt("Fire damper %.0f", size.w), "round, EI 90 S, with motor and release at 72 degrees", "S250GD", "galvanised", { a.cylinder({ 0, 0, 0 }, { 0, l, 0 }, size.w), a.cylinder({ 0, 0, 0 }, { 0, 20, 0 }, size.w + 30), a.cylinder({ 0, l - 20, 0 }, { 0, l, 0 }, size.w + 30), a.box(r - 5, 30, -45, r + 55, 130, 45, "red") });
		part->weight = 5 * size.w / 160;
		part->with({ "Pset_DamperTypeCommon", "Operation", "AUTOMATIC" })->with({ "Pset_DamperTypeFireDamper", "FireResistanceRating", "EI 90 S" });
	}
	else { part = fireDamper(size); }
	end = at.o + d * l;
	dampers.push_back({ f.level, at.o, end, size });
	return net.device(m, f.level, part, at, from, at.o);
}

bool TowerServices::column(int level, double x, double y0, double y1) const
{
	return std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return c.from <= level && level < c.to && std::abs(c.x - x) < 1 && c.y > y0 && c.y < y1; });
}

bool TowerServices::belowRaft(const Floor& f, const CooledRaft& r, double x, double y, double half_x, double half_y) const
{
	const Rect box = { x - half_x, y - half_y, x + half_x, y + half_y };
	auto outside = [&](const Pt& p, const Pt& q)		// a wall beside the box
	{
		double s0 = 0, s1 = 1;
		for (int i = 0; i < 2; ++i)
		{
			const double a = i ? p.y : p.x, d = (i ? q.y : q.x) - a, lo = (i ? box.y0 : box.x0) - 80, hi = (i ? box.y1 : box.x1) + 80;
			if (std::abs(d) < 1) { if (a < lo || a > hi) { return true; } continue; }
			s0 = std::max(s0, std::min((lo - a) / d, (hi - a) / d));
			s1 = std::min(s1, std::max((lo - a) / d, (hi - a) / d));
		}
		return s0 > s1;
	};
	return std::any_of(r.pieces.begin(), r.pieces.end(), [&](const Polygon& p) { return contains(p, box.x0, box.y0) && contains(p, box.x1, box.y0) && contains(p, box.x1, box.y1) && contains(p, box.x0, box.y1); })
		&& std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { const double d = t.columnSize(c, f.level).diameter / 2 + 20; return c.from <= f.level && f.level < c.to && c.x > box.x0 - d && c.x < box.x1 + d && c.y > box.y0 - d && c.y < box.y1 + d; })
		&& std::none_of(f.spots.begin(), f.spots.end(), [&](const Spot& s) { return s.type != InCeiling::LIGHT && Rect{ s.x - 180, s.y - 180, s.x + 180, s.y + 180 }.overlaps(box); })
		&& std::all_of(t.partitions.begin(), t.partitions.end(), [&](const Building::Partition& w) { return w.level != f.level || w.top < z(f.level) + ceilingHeight(f.level) - 100 || outside(w.from, w.to); });
}

// Where the hoses of BuildingServices::hoses() end above a raft: 235 mm beside the line
double TowerServices::hosePlace(const CooledRaft& r, double at, bool along_y, double lo, double hi) const
{
	const double side = (along_y ? r.x : r.y) > at ? 1 : -1, first = along_y ? (side > 0 ? 300 : 360) : -side * 300, second = first + (first > 0 ? 120 : -120);
	auto on_raft = [&](double place)
	{
		for (double v : { first, second })
		{
			const double s = place + v, x = along_y ? at + side * 235 : s, y = along_y ? s : at + side * 235;
			if (s < lo || s > hi) { return false; }
			// they pass between the beams
			const Rect hose = along_y ? Rect{ at - 60, y - 12, at + 60, y + 12 } : Rect{ x - 12, at - 60, x + 12, at + 60 };
			for (const FrameBeam& b : t.beams)
			{
				const double half = b.section->b / 2;
				if (b.level == r.level + 1 && hose.overlaps(b.along_x ? Rect{ b.from, b.line - half, b.to, b.line + half } : Rect{ b.line - half, b.from, b.line + half, b.to })) { return false; }
			}
			if (std::none_of(r.pieces.begin(), r.pieces.end(), [&](const Polygon& p) { return contains(p, x - 20, y - 20) && contains(p, x + 20, y - 20) && contains(p, x + 20, y + 20) && contains(p, x - 20, y + 20); })) { return false; }
		}
		return true;
	};
	const double centre = along_y ? r.y : r.x;
	for (int i = 0; i <= 24; ++i)
	{
		for (double s : { -75.0 * i, 75.0 * i }) { if (on_raft(centre + s)) { return centre + s; } }
	}
	return 1e9;
}

template <class Condition> TowerServices::CooledLine TowerServices::cool(Floor& f, double at, bool along_y, double lo, double hi, Condition condition)
{
	CooledLine l;
	for (size_t i = 0; i < f.rafts.size(); ++i)
	{
		const CooledRaft& r = f.rafts[i];
		if (f.cooled[i] || !condition(r) || std::abs(std::abs((along_y ? r.x : r.y) - at) - (along_y ? 750 : 1500)) > 1) { continue; }
		const double place = hosePlace(r, at, along_y, lo, hi);
		if (place > 1e8) { continue; }
		f.cooled[i] = true;
		l.rafts.push_back(along_y ? Raft{ f.level, r.x, place, false, 0 } : Raft{ f.level, place, r.y, false, 0 });
		const double side = (along_y ? r.x : r.y) > at ? 1 : -1, first = along_y ? (side > 0 ? 300 : 360) : -side * 300, second = first + (first > 0 ? 120 : -120);
		l.lo = std::min(l.lo, place + std::min(first, second));
		l.hi = std::max(l.hi, place + std::max(first, second));
	}
	return l;
}

// Ducts and pipes through the fire walls: one opening for all that are close to each other
void TowerServices::openings()
{
	std::vector<Network::Piece> pieces = net.straightPieces();
	for (const Network::Piece& p : dampers) { pieces.push_back(p); }
	size_t count = 0;
	for (const FireWall& w : t.fireWalls)
	{
		const Frame to_wall = w.frame.inverse();
		std::vector<Rect> holes;
		for (const Network::Piece& p : pieces)
		{
			if (p.level != w.level) { continue; }
			const Vec3 u = to_wall.point(p.from), v = to_wall.point(p.to);
			if (u.y * v.y >= 0 || std::abs(u.y - v.y) < 1) { continue; }
			const double k = u.y / (u.y - v.y), x = u.x + (v.x - u.x) * k, h = u.z + (v.z - u.z) * k;
			if (x < 0 || x > w.length || h < w.bottom || h > storeyHeight(w.level)) { continue; }
			const double gap = p.size.w > 60 ? 25 : 12, half = p.size.w / 2 + gap, high = (p.size.round() ? p.size.w : p.size.h) / 2 + gap;
			holes.push_back({ x - half, std::max(w.bottom, h - high), x + half, h + high });
		}
		for (bool merged = true; merged;)
		{
			merged = false;
			for (size_t i = 0; i < holes.size() && !merged; ++i)
			{
				for (size_t k = i + 1; k < holes.size() && !merged; ++k)
				{
					Rect &p = holes[i], &q = holes[k];
					if (p.x0 > q.x1 + 60 || q.x0 > p.x1 + 60 || p.y0 > q.y1 + 60 || q.y0 > p.y1 + 60) { continue; }
					p = { std::min(p.x0, q.x0), std::min(p.y0, q.y0), std::max(p.x1, q.x1), std::max(p.y1, q.y1) };
					holes.erase(holes.begin() + k);
					merged = true;
				}
			}
		}
		for (const Rect& r : holes)
		{
			a.opening(w.element, w.frame.at(r.x0, -w.thickness / 2, r.y0), r.x1 - r.x0, w.thickness, r.y1 - r.y0);
			++count;
		}
	}
	std::cout << "Openings for ducts and pipes in fire walls: " << count << "\n";
}

// ---- vertical mains -----------------------------------------------------------------------------------------------
void TowerServices::risers()
{
	// air: the southern shaft for the high prism, the northern one for the low prism and the hall
	for (bool north : { false, true })
	{
		const double y = mirrored(north, 15300), z0 = z(L1) + mainHeight(L1) - 500;
		const Vec3 d = north ? NORTH : SOUTH;
		const int last = north ? L17 : L20;
		std::vector<Branch> supply, extract;
		for (int level = L1; level <= last; ++level)
		{
			supply.push_back({ z(level) + mainHeight(level) + (north ? 0 : CROSSING) - z0, d, MAIN_DUCT });
			extract.push_back({ z(level) + mainHeight(level) - z0, d, MAIN_DUCT });
		}
		supply.push_back({ z(PLANT) + PLANT_SUPPLY[north] - z0, d, { 1200, 780 } });
		extract.push_back({ z(PLANT) + PLANT_EXTRACT[north] - z0, d, { 1100, 780 } });
		net.main(SUPPLY, PLANT, { DUCT_OUTLET_SUPPLY, y, z0 }, { DUCT_OUTLET_SUPPLY, y, z(PLANT) + PLANT_SUPPLY[north] + 500 }, { 1240, 2000 }, supply, 1e6);
		net.main(EXTRACT, PLANT, { DUCT_OUTLET_EXTRACT, y, z0 }, { DUCT_OUTLET_EXTRACT, y, z(PLANT) + PLANT_EXTRACT[north] + 500 }, { 1180, 2000 }, extract, 1e6);
		for (int level = L1; level <= last; ++level)
		{
			supplyOutlet[{ north, level }] = supply[level - L1];
			extractOutlet[{ north, level }] = extract[level - L1];
		}
		supplyOutlet[{ north, PLANT }] = supply.back();
		extractOutlet[{ north, PLANT }] = extract.back();
	}
	// pipes. The drinking water has two pressure zones
	for (const PipeRiser* r : { &RISER_CHILLED, &RISER_RETURN, &RISER_FIRE, &RISER_WATER, &RISER_WATER_HIGH, &RISER_COOLING, &RISER_COOLING_RETURN, &RISER_HEATING, &RISER_HEATING_RETURN })
	{
		const double leg = r->size * 0.9, z0 = z(B2) + (r->medium == &COLD_WATER ? BASEMENT_WATER : mainHeight(B2)) + leg;
		const bool fire = r == &RISER_FIRE, water = r->medium == &COLD_WATER, heating = r == &RISER_HEATING || r == &RISER_HEATING_RETURN;
		std::vector<Branch> branches;
		std::vector<int> levels;
		if (r == &RISER_CHILLED || r == &RISER_RETURN || fire || water)
		{
			for (int level = r == &RISER_WATER_HIGH ? L10 : r == &RISER_WATER ? B1 : L1; level <= std::min<int>(r->to, L20); ++level)
			{
				if (fire && level % 2 == L2 % 2) { continue; }		// from the second riser
				levels.push_back(level);
				branches.push_back({ z(level) + mainHeight(level) + (r == &RISER_CHILLED ? 80 : water ? 5 : -70) - z0, EAST, fire ? MAIN_FIRE : water ? Size{ 22 } : MAIN_CHILLED });
			}
		}
		if (heating) { levels.push_back(B1); branches.push_back({ z(B1) + GARDEN_FEED - z0, EAST, { 35 } }); }		// to the winter garden
		const double top = r->to == PLANT ? z(PLANT) + (r->size > 150 ? 2600 : 2880) - leg : z(r->to) + mainHeight(r->to) + 300;
		const Element last = net.main(*r->medium, PLANT, { r->x, r->y, z0 }, { r->x, r->y, top }, { r->size }, branches, 0);
		for (size_t i = 0; i < levels.size(); ++i) { outlets[{ r->medium, levels[i] }] = branches[i]; }
		if (r->to == PLANT) { outlets[{ r->medium, PLANT }] = { 0, UP, { r->size }, false, last, { r->x, r->y, top } }; }
	}
	// second riser of the sprinklers, in another shaft
	{
		std::vector<Branch> branches;
		std::vector<int> levels;
		const double z0 = z(B2) + 2750 + RISER_FIRE_SIZE * 0.9;
		for (int level = L2; level <= L20; level += 2) { levels.push_back(level); branches.push_back({ z(level) + mainHeight(level) + 230 - z0, SOUTH, MAIN_FIRE }); }
		net.main(FIRE_WATER, PLANT, { FIRE_RISER_2.x, FIRE_RISER_2.y, z0 }, { FIRE_RISER_2.x, FIRE_RISER_2.y, z(L20) + mainHeight(L20) + 400 }, { RISER_FIRE_SIZE }, branches, 0);
		for (size_t i = 0; i < levels.size(); ++i) { secondRiser[levels[i]] = branches[i]; }
	}
}

// ---- one floor ----------------------------------------------------------------------------------------------------
void TowerServices::floor(int level)
{
	Floor f;
	f.level = level;
	f.main = z(level) + mainHeight(level);
	f.high = f.main + 80;
	f.over = f.main + CROSSING;
	f.branch = z(level) + ceilingHeight(level) + BRANCH_PIPE;
	f.cross = f.branch + 110;
	f.web = steelTop(level + 1) - 300;
	f.hall = z(level) + (level == L1 ? ceilingHeight(level) : SPINE) + 75;
	f.low = level < L18;
	for (const CeilingDevice& d : t.devices)
	{
		if (d.level != level) { continue; }
		f.spots.push_back({ d });
		f.spots.back().z += z(level);
		if (d.type == InCeiling::EXTRACT && std::abs(d.x - X_TRUNK_EXTRACT) < 1) { f.trunk = std::max(f.trunk, d.y); }
	}
	f.trunk = f.trunk < 37000 ? 37200 : 41650;		// the offices along the river have a shorter lower ceiling
	for (const CooledRaft& r : t.cooledRafts) { if (r.level == level) { f.rafts.push_back(r); f.cooled.push_back(false); } }
	feedPipes(f);
	southAir(f);
	southPipes(f);
	hall(f);
	if (f.low)
	{
		northAir(f);
		northPipes(f);
	}
	trays(f);
	electrical(f);
	for (const Spot& s : f.spots)
	{
		if (!s.served) { throw std::runtime_error(fmt("%s: nothing is connected with the %s at %.0f, %.0f", t.levelName(level).c_str(), s.type == InCeiling::SPRINKLER ? "sprinkler" : s.type == InCeiling::SUPPLY ? "air outlet" : "extract grille", s.x, s.y)); }
	}
	for (size_t i = 0; i < f.rafts.size(); ++i)
	{
		++(f.cooled[i] ? raftsCooled : raftsPlain);
		if (!f.cooled[i] && level < L4) { std::printf("%s: raft at %.0f, %.0f is not cooled\n", t.levelName(level).c_str(), f.rafts[i].x, f.rafts[i].y); }
	}
}

// From the outlets in the pipe shaft along the wall of core 1, above the toilets, to the mains in the south. The northern ends go to the hall and to the low prism
void TowerServices::feedPipes(Floor& f)
{
	struct Feed { const Medium* medium; double x, y_main; Size size; };
	for (const Feed& p : { Feed{ &CHILLED, X_CHILLED, Y_CHILLED, MAIN_CHILLED }, Feed{ &CHILLED_RETURN, X_CHILLED_RETURN, Y_CHILLED_RETURN, MAIN_CHILLED }, Feed{ &FIRE_WATER, X_SPRINKLER, Y_SPRINKLER, MAIN_FIRE } })
	{
		const double over = f.main + 250;
		const auto it = outlets.find({ p.medium, f.level });
		std::vector<Branch> tee;
		if (it == outlets.end()) { net.main(*p.medium, f.level, { p.x, 14500, f.high }, { p.x, 21500, f.high }, p.size, tee, 0); }		// supplied by the second riser
		else
		{
			const Branch& outlet = it->second;
			const bool same_height = std::abs(outlet.end.z - f.high) < 1;
			tee.push_back({ outlet.end.y - 14500, same_height ? WEST : DOWN, p.size });
			net.main(*p.medium, f.level, { p.x, 14500, f.high }, { p.x, 21500, f.high }, p.size, tee, outlet.end.y - 14500);
			Path path = { outlet.end };
			if (!same_height) { path.push_back({ p.x, outlet.end.y, outlet.end.z }); }
			path.push_back(tee[0].end);
			net.join(*p.medium, f.level, net.run(*p.medium, f.level, outlet.tee, path, p.size), tee[0].tee, tee[0].end);
		}
		net.run(*p.medium, f.level, {}, { { p.x, 14500, f.high }, { p.x, 12950, f.high }, { p.x, 12950, over }, { p.x, p.y_main, over }, { p.x, p.y_main, f.main + net.branchEnd(*p.medium, EAST, UP, p.size) } }, p.size);
	}
}

// ---- high prism ---------------------------------------------------------------------------------------------------
void TowerServices::southAir(Floor& f)
{
	const bool ground = f.level == L1, divided = f.level >= L3;		// by the fire wall between the units A and B
	const double y_extract = extractLine(f.level), ceiling = f.hall - 75;
	auto shaft = [&](const Medium& m, const Branch& outlet)
	{
		Vec3 end;
		const double x = outlet.end.x;
		const Element duct = net.run(m, f.level, outlet.tee, { outlet.end, { x, 13730, outlet.end.z } }, MAIN_DUCT);
		const Element d = net.device(m, f.level, fireDamper(MAIN_DUCT), frameAt(x, 13230, outlet.end.z), duct, { x, 13730, outlet.end.z });
		return d;
	};
	// a main in one piece, or in two with a fire damper between them. The branches are given with their x, 'at' is filled in here
	auto mains = [&](const Medium& m, double y, std::vector<Branch>& branches, double feed)
	{
		if (!divided)
		{
			for (Branch& b : branches) { b.at -= SOUTH_0; }
			net.main(m, f.level, { SOUTH_0, y, f.main }, { SOUTH_1, y, f.main }, MAIN_DUCT, branches, feed - SOUTH_0);
			return;
		}
		const Vec3 wall = { 24750, y, f.main };
		const double cut = wall.x + damperStart(MAIN_DUCT);
		std::vector<Branch> east, west;
		for (const Branch& b : branches) { (b.at > wall.x ? east : west).push_back(b); }
		for (Branch& b : east) { b.at = SOUTH_1 - b.at; }
		for (Branch& b : west) { b.at -= SOUTH_0; }
		const Element last = net.main(m, f.level, { SOUTH_1, y, f.main }, { cut, y, f.main }, MAIN_DUCT, east, SOUTH_1 - feed);
		Vec3 end;
		const Element d = damper(m, f, MAIN_DUCT, last, wall, WEST, end);
		const Element first = net.main(m, f.level, { SOUTH_0, y, f.main }, end, MAIN_DUCT, west, 1e6);
		net.join(m, f.level, d, first, end);
		size_t i = 0, k = 0;
		for (Branch& b : branches) { b = b.at > wall.x ? east[i++] : west[k++]; }
	};

	// extract air: main with grilles in the ceiling below it
	Branch room_extract;
	{
		const std::vector<Spot> grilles = take(f, InCeiling::EXTRACT, [&](const Spot& s) { return std::abs(s.y - y_extract) < 1; });
		std::vector<Branch> branches = { { DUCT_OUTLET_EXTRACT, NORTH, MAIN_DUCT } };
		for (const Spot& s : grilles) { branches.push_back({ s.x, DOWN, { 400, 200 } }); }
		if (!ground) { branches.push_back({ ROOM_EXTRACT, NORTH, DROP }); }
		mains(EXTRACT, y_extract, branches, DUCT_OUTLET_EXTRACT);
		const Element d = shaft(EXTRACT, extractOutlet.at({ false, f.level }));
		net.join(EXTRACT, f.level, net.run(EXTRACT, f.level, d, { { DUCT_OUTLET_EXTRACT, 13230, f.main }, branches[0].end }, MAIN_DUCT), branches[0].tee, branches[0].end);
		for (size_t i = 0; i < grilles.size(); ++i)
		{
			const Branch& b = branches[i + 1];
			net.device(EXTRACT, f.level, extractGrille(b.end.z - ceiling), frameAt(b.end.x, y_extract, ceiling), b.tee, b.end);
		}
		room_extract = branches.back();
	}

	// supply air: from the shaft above the extract main, then down into the main. Branches in the web openings of the beams
	std::vector<Branch> branches = { { DUCT_OUTLET_SUPPLY, UP, MAIN_DUCT }, { ROOM_FEED, UP, DROP } };
	std::vector<std::vector<Spot> > lines;
	for (double x : DUCT_LINES)
	{
		std::vector<Spot> spots = take(f, InCeiling::SUPPLY, [&](const Spot& s) { return std::abs(s.x - x) < 1 && s.y < GAP_0; });
		if (spots.empty()) { continue; }
		branches.push_back({ x, UP, ROW });
		lines.push_back(spots);
	}
	mains(SUPPLY, Y_SUPPLY, branches, DUCT_OUTLET_SUPPLY);
	const Element d = shaft(SUPPLY, supplyOutlet.at({ false, f.level }));
	net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, d, { { DUCT_OUTLET_SUPPLY, 13230, f.over }, { DUCT_OUTLET_SUPPLY, Y_SUPPLY, f.over }, branches[0].end }, MAIN_DUCT), branches[0].tee, branches[0].end);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const double x = lines[i].front().x;
		double y0 = Y_SUPPLY - 200, y1 = Y_SUPPLY + 200;
		for (const Spot& s : lines[i]) { y0 = std::min(y0, s.y - 180); y1 = std::max(y1, s.y + 180); }
		std::vector<Branch> down = { { Y_SUPPLY - y0, DOWN, ROW } };
		for (const Spot& s : lines[i]) { down.push_back({ s.y - y0, DOWN, DROP }); }
		net.main(SUPPLY, f.level, { x, y0, f.web }, { x, y1, f.web }, ROW, down, Y_SUPPLY - y0);
		net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, branches[i + 2].tee, { branches[i + 2].end, down[0].end }, ROW), down[0].tee, down[0].end);
		for (size_t k = 0; k < lines[i].size(); ++k) { outlet(f, lines[i][k], down[k + 1].tee, { down[k + 1].end }); }
	}
	sharedRooms(f, branches[1], room_extract);
}

// Air of the corner in the south-east and of the two shared rooms: between the beams where it crosses others, otherwise below them
void TowerServices::sharedRooms(Floor& f, const Branch& supply, const Branch& extract)
{
	const double high = f.main + 470, low = f.main + 90;
	const std::vector<Spot> corner = take(f, InCeiling::SUPPLY, [](const Spot& s) { return s.x > LOW_DUCT_LINES[0] && std::abs(s.y - 13900) < 1; });
	std::vector<Branch> tee;
	Path at;
	if (f.level != L1) { tee.push_back({ 0, NORTH, DROP }); at.push_back({ ROOM_SUPPLY, 13900, high }); }
	line(SUPPLY, f, supply.tee, { supply.end, { ROOM_FEED, Y_SUPPLY, f.over }, { ROOM_FEED, 12800, f.over }, { ROOM_FEED, 12800, f.main }, { ROOM_FEED, 13900, f.main }, { ROOM_FEED, 13900, high } }, EAST, DROP, tee, at, 38900);
	outlet(f, corner.at(0), {}, { { 38900, 13900, high }, { corner[0].x, 13900, high } });
	if (f.level == L1) { return; }

	const Vec3 wall = { ROOM_SUPPLY, 15038.1, high };
	Vec3 end;
	Element d = damper(SUPPLY, f, DROP, net.run(SUPPLY, f.level, tee[0].tee, { tee[0].end, wall - NORTH * damperStart(DROP) }, DROP), wall, NORTH, end);
	std::vector<Spot> spots = take(f, InCeiling::SUPPLY, [](const Spot& s) { return s.x > ROOM_SUPPLY - 1 && s.y > 15038 && s.y < 22500; });
	std::vector<Branch> branches;
	at.clear();
	for (const Spot& s : spots)
	{
		branches.push_back({ 0, std::abs(s.x - ROOM_SUPPLY) < 1 ? DOWN : EAST, DROP });
		at.push_back({ ROOM_SUPPLY, s.y, low });
	}
	line(SUPPLY, f, d, { end, { ROOM_SUPPLY, 15450, high }, { ROOM_SUPPLY, 15450, low } }, NORTH, DROP, branches, at);
	for (size_t i = 0; i < spots.size(); ++i)
	{
		if (branches[i].direction.z < -0.5) { outlet(f, spots[i], branches[i].tee, { branches[i].end }); continue; }
		std::vector<Branch> down = { { 0, DOWN, DROP } };
		line(SUPPLY, f, branches[i].tee, { branches[i].end }, EAST, DROP, down, { { spots[i].x, spots[i].y, low } });
		outlet(f, spots[i], down[0].tee, { down[0].end });
	}

	// extract air
	const Vec3 door = { ROOM_EXTRACT, 15038.1, f.main };
	d = damper(EXTRACT, f, DROP, net.run(EXTRACT, f.level, extract.tee, { extract.end, door - NORTH * damperStart(DROP) }, DROP), door, NORTH, end);
	spots = take(f, InCeiling::EXTRACT, [](const Spot& s) { return s.x > ROOM_EXTRACT && s.y > 15038 && s.y < 22500; });
	branches.clear();
	at.clear();
	for (const Spot& s : spots) { branches.push_back({ 0, EAST, DROP }); at.push_back({ ROOM_EXTRACT, s.y, f.main }); }
	net.run(EXTRACT, f.level, d, { end, end + NORTH * 100 }, DROP);
	line(EXTRACT, f, {}, { end + NORTH * 100 }, NORTH, DROP, branches, at);
	for (size_t i = 0; i < spots.size(); ++i)
	{
		const Spot& s = spots[i];
		const double top = f.main - DROP.w;
		d = damper(EXTRACT, f, DROP, net.run(EXTRACT, f.level, branches[i].tee, { branches[i].end, { 37500 - damperStart(DROP), s.y, f.main } }, DROP), { 37500, s.y, f.main }, EAST, end);
		const Vec3 at_grille = { s.x, s.y, top };
		net.device(EXTRACT, f.level, extractGrille(top - s.z), frameAt(s.x, s.y, s.z), net.run(EXTRACT, f.level, d, { end, { s.x, s.y, f.main }, at_grille }, DROP), at_grille);
	}
}

void TowerServices::southPipes(Floor& f)
{
	const bool ground = f.level == L1;
	const Vec3 off = ground ? DOWN : UP;							// the branches leave the mains
	const double crossing = ground ? f.branch : f.cross;			// height where they pass the ducts
	// ---- chilled water: lines to the south, and in the west also to the north
	struct Place { double x; bool north; CooledLine line; };
	std::vector<Place> places;
	for (double x : { 8250.0, 11250.0, 14250.0, 17250.0, 20250.0, 23250.0, 26250.0, 29250.0, 30750.0, 33750.0, 36750.0 })
	{
		const Place p = { x, false, cool(f, x, true, 3000, 9700, [](const CooledRaft& r) { return r.y < 9782; }) };
		if (!p.line.empty()) { places.push_back(p); }
	}
	for (double x : { 8250.0, 9750.0 })
	{
		const Place p = { x, true, cool(f, x, true, 13400, GAP_0, [](const CooledRaft& r) { return r.y > 12000 && r.y < GAP_0 && r.x < 11250; }) };
		if (!p.line.empty()) { places.push_back(p); }
	}
	for (const Medium* m : { &CHILLED, &CHILLED_RETURN })
	{
		const bool first = m == &CHILLED;
		const double y = first ? Y_CHILLED : Y_CHILLED_RETURN, dx = first ? -40 : 40, shift = 160, y_down = first ? 12750 : 12850;
		std::vector<Branch> tees = { { (first ? X_CHILLED : X_CHILLED_RETURN) - SOUTH_0, UP, MAIN_CHILLED } };
		for (const Place& p : places) { tees.push_back({ p.x + dx + (p.north ? shift : 0) - SOUTH_0, off, BRANCH_CHILLED }); }
		if (ground) { tees.push_back({ (first ? 37180 : 37300) - SOUTH_0, off, BRANCH_CHILLED }); }
		net.main(*m, f.level, { SOUTH_0, y, f.main }, { SOUTH_1, y, f.main }, MAIN_CHILLED, tees, tees[0].at);
		for (size_t i = 0; i < places.size(); ++i)
		{
			const Place& p = places[i];
			const Branch& b = tees[i + 1];
			const double x = p.x + dx, xt = b.end.x;
			if (p.north) { pipe(*m, f, b.tee, { b.end, { xt, y, crossing }, { xt, y_down, crossing }, { xt, y_down, f.branch }, { x, y_down, f.branch }, { x, p.line.hi + 60, f.branch } }, BRANCH_CHILLED); }
			else { pipe(*m, f, b.tee, { b.end, { x, y, f.branch }, { x, p.line.lo - 60, f.branch } }, BRANCH_CHILLED); }
			if (first) { hoses(f.level, f.branch, p.x, 0, true, p.line.rafts, false, BRANCH_PIPE - 42); }
		}
		if (ground) { loungePipes(f, tees, first); }
	}

	// ---- sprinklers: heads between the two ducts, rafts in the south, in the west
	const double y = Y_SPRINKLER;
	const bool second = secondRiser.count(f.level) > 0;
	const std::vector<Spot> between = take(f, InCeiling::SPRINKLER, [&](const Spot& s) { return std::abs(s.y - headLine(f.level)) < 1; });
	const std::vector<Spot> stair = take(f, InCeiling::SPRINKLER, [](const Spot& s) { return std::abs(s.y - STAIR_SPRINKLERS) < 1; });
	const std::vector<Spot> corner = take(f, InCeiling::SPRINKLER, [](const Spot& s) { return s.x > 38000 && s.y < 13300; });
	std::map<double, std::vector<Spot> > south, west;
	for (const Spot& s : take(f, InCeiling::SPRINKLER, [](const Spot& s) { return s.y < LOW_ZONE; })) { const double x = std::round(s.x / 1500) * 1500; south[x + (ground && x > MAIN_STAIR.x1 && x < MAIN_STAIR.x1 + 1000 ? 470 : column(f.level, x, 3000, 10900) ? -470 : -300)].push_back(s); }		// beside the columns and the stair
	for (const Spot& s : take(f, InCeiling::SPRINKLER, [](const Spot& s) { return s.x < 11250 && s.y > 13300 && s.y < GAP_0; })) { west[s.x < 9000 ? 7200 : 10200].push_back(s); }
	std::vector<Branch> tees = { { X_SPRINKLER - SOUTH_0, UP, MAIN_FIRE } };
	for (const auto& line : south) { tees.push_back({ line.first - SOUTH_0, off, BRANCH_FIRE }); }
	for (const auto& line : west) { tees.push_back({ line.first + OVER_WEST - SOUTH_0, off, BRANCH_FIRE }); }
	for (const Spot& s : between) { tees.push_back({ s.x + OVER_HEAD - SOUTH_0, off, HEAD }); }
	tees.push_back({ CORNER_FEED - SOUTH_0, off, HEAD });
	if (second) { tees.push_back({ SECOND_FEED - SOUTH_0, UP, MAIN_FIRE }); }
	net.main(FIRE_WATER, f.level, { SOUTH_0, y, f.main }, { SOUTH_1, y, f.main }, MAIN_FIRE, tees, second ? tees.back().at : tees[0].at);
	size_t i = 1;
	for (const auto& [x, spots] : south)
	{
		const Branch& b = tees[i++];
		std::vector<Branch> more;
		if (!stair.empty() && std::abs(x - 13030) < 1) { more.push_back({ 0, EAST, BRANCH_FIRE }); }
		sprinklers(f, b.tee, { b.end, { x, y, f.branch } }, SOUTH, spots, &more, { { x, STAIR_SPRINKLERS, f.branch } });
		if (!more.empty()) { sprinklers(f, more[0].tee, { more[0].end }, EAST, stair); }
	}
	for (const auto& [x, spots] : west)
	{
		const Branch& b = tees[i++];
		const double xt = x + OVER_WEST;
		sprinklers(f, b.tee, { b.end, { xt, y, crossing }, { xt, 12850, crossing }, { xt, 12850, f.branch }, { x, 12850, f.branch } }, NORTH, spots);
	}
	auto drop = [&](const Spot& s, const Branch& b, Path path)
	{
		path.insert(path.begin(), b.end);
		path.push_back({ s.x, s.y, s.z });
		net.device(FIRE_WATER, f.level, sprinkler(), frameAt(s.x, s.y, s.z), pipe(FIRE_WATER, f, b.tee, path, HEAD), path.back());
	};
	for (const Spot& s : between)
	{
		const double xt = s.x + OVER_HEAD, low = ground ? f.branch : f.main - 170;
		drop(s, tees[i++], { { xt, y, crossing }, { xt, s.y, crossing }, { xt, s.y, low }, { s.x, s.y, low } });
	}
	drop(corner.at(0), tees[i++], { { CORNER_FEED, y, f.branch }, { 38400, y, f.branch }, { 38400, corner[0].y, f.branch }, { corner[0].x, corner[0].y, f.branch } });
	if (second)
	{
		const Branch& r = secondRiser.at(f.level);
		const double h = r.end.z;
		net.run(FIRE_WATER, f.level, r.tee, { r.end, { r.end.x, 12950, h }, { SECOND_FEED, 12950, h }, { SECOND_FEED, y, h }, tees.back().end }, MAIN_FIRE);
	}
}

// The rafts in the east of the ground floor
void TowerServices::loungePipes(Floor& f, const std::vector<Branch>& tees, bool first)
{
	const Medium& m = first ? CHILLED : CHILLED_RETURN;
	static CooledLine west, east;
	const double x_west = 38250, x_east = 41250, dx = first ? -40 : 40;
	if (first)
	{
		auto here = [](const CooledRaft& r) { return r.x > 36100 && r.y > 15038 && r.y < 22700; };
		west = cool(f, x_west, true, 16900, 22700, here);
		east = cool(f, x_east, true, 16500, 22700, here);
		hoses(f.level, f.branch, x_west, 0, true, west.rafts, false, BRANCH_PIPE - 42);
		hoses(f.level, f.branch, x_east, 0, true, east.rafts, false, BRANCH_PIPE - 42);
	}
	const Branch& b = tees.back();
	const double y0 = first ? Y_CHILLED : Y_CHILLED_RETURN, y1 = first ? 12900 : 12780, y_east = first ? 16300 : 16200, x = x_west + dx;
	std::vector<Branch> to_east = { { 0, first ? UP : EAST, BRANCH_CHILLED } };
	line(m, f, b.tee, { b.end, { b.end.x, y0, f.branch }, { b.end.x, y1, f.branch }, { x, y1, f.branch } }, NORTH, BRANCH_CHILLED, to_east, { { x, y_east, f.branch } }, west.hi + 60);
	Path path = { to_east[0].end };
	if (first) { for (const Vec3& p : { Vec3{ x, y_east, f.cross }, Vec3{ 38480, y_east, f.cross }, Vec3{ 38480, y_east, f.branch } }) { path.push_back(p); } }		// over the return pipe
	path.push_back({ x_east + dx, y_east, f.branch });
	path.push_back({ x_east + dx, east.hi + 60, f.branch });
	pipe(m, f, to_east[0].tee, path, BRANCH_CHILLED);
}

// ---- hall ---------------------------------------------------------------------------------------------------------
// The sprinkler pipes lie just above the lower ceiling, below all ducts
void TowerServices::hall(Floor& f)
{
	const bool ground = f.level == L1;
	const double y = 23740, h = f.hall, x_passage = ground ? 37030 : 36470;
	// from the pipe above the toilets
	std::vector<Branch> down = { { 0, DOWN, BRANCH_FIRE } };
	line(FIRE_WATER, f, {}, { { X_SPRINKLER, 21500, f.high }, { X_SPRINKLER, Y_TURN[2], f.high } }, WEST, MAIN_FIRE, down, { { HALL_FEED, Y_TURN[2], f.high } }, -(f.low ? 31700 : 31800));
	const std::vector<Spot> row = take(f, InCeiling::SPRINKLER, [&](const Spot& s) { return std::abs(s.y - y) < 1 && s.x > 11250; });
	std::vector<Branch> more = { { 0, SOUTH, BRANCH_FIRE }, { 0, SOUTH, HEAD }, { 0, SOUTH, BRANCH_FIRE }, { 0, SOUTH, BRANCH_FIRE } };
	sprinklers(f, {}, { { 11900, y, h } }, EAST, row, &more, { { HALL_FEED, y, h }, { 12300, y, h }, { x_passage, y, h }, { LOBBY_SPRINKLERS, y, h } });
	sprinklers(f, more[3].tee, { more[3].end }, SOUTH, take(f, InCeiling::SPRINKLER, [](const Spot& s) { return std::abs(s.x - LOBBY_SPRINKLERS) < 1 && s.y > CORE_1.y0 && s.y < CORE_1.y1; }));
	net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, down[0].tee, { down[0].end, { HALL_FEED, Y_TURN[2], h }, more[0].end }, BRANCH_FIRE), more[0].tee, more[0].end);
	head(f, take(f, InCeiling::SPRINKLER, [](const Spot& s) { return std::abs(s.x - 12300) < 1 && s.y < 23000; }).at(0), more[1].tee, more[1].end);
	// passage to the east side, with the rooms beside it
	const std::vector<Spot> passage = take(f, InCeiling::SPRINKLER, [&](const Spot& s) { return (std::abs(s.x - 36770) < 1 || (ground && std::abs(s.x - 37500) < 1)) && s.y > 13300 && s.y < y; });
	std::map<double, std::vector<Spot> > rooms;
	const std::vector<Spot> beside = take(f, InCeiling::SPRINKLER, [&](const Spot& s) { return s.x > 37500 && s.y > 13300 && s.y < y; });
	std::vector<Branch> to_rooms;
	Path at;
	if (ground) { to_rooms.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ x_passage, 20250, h }); }
	else
	{
		for (const Spot& s : beside) { rooms[s.y].push_back(s); }
		for (const auto& room : rooms) { to_rooms.push_back({ 0, EAST, BRANCH_FIRE }); at.push_back({ x_passage, room.first, h }); }
	}
	sprinklers(f, more[2].tee, { more[2].end }, SOUTH, passage, &to_rooms, at);
	if (ground) { sprinklers(f, to_rooms[0].tee, { to_rooms[0].end, { x_passage, 20250, f.cross }, { 40200, 20250, f.cross } }, SOUTH, beside); return; }		// above the chilled water
	size_t i = 0;
	for (const auto& room : rooms) { sprinklers(f, to_rooms[i].tee, { to_rooms[i].end }, EAST, room.second); ++i; }
}

// ---- low prism ----------------------------------------------------------------------------------------------------
void TowerServices::northAir(Floor& f)
{
	const double ceiling = f.hall - 75, y_wall = 28200, y_extract = 26200;
	auto shaft = [&](const Medium& m, const Branch& outlet)
	{
		const Vec3 start = { outlet.end.x, 22270, f.main };
		return net.device(m, f.level, fireDamper(MAIN_DUCT), frameAt(start), net.run(m, f.level, outlet.tee, { outlet.end, start }, MAIN_DUCT), start);
	};
	auto grilles = [&](const std::vector<Spot>& spots, const std::vector<Branch>& branches)
	{
		for (size_t i = 0; i < spots.size(); ++i) { net.device(EXTRACT, f.level, extractGrille(branches[i].end.z - ceiling), frameAt(spots[i].x, spots[i].y, ceiling), branches[i].tee, branches[i].end); }
	};
	Vec3 end;
	// extract air, with two grilles in the hall
	{
		std::vector<Spot> spots = take(f, InCeiling::EXTRACT, [&](const Spot& s) { return std::abs(s.y - y_extract) < 1; });
		std::vector<Branch> branches;
		Path at;
		auto add = [&](double y) { branches.clear(); at.clear(); for (const Spot& s : spots) { branches.push_back({ 0, DOWN, { 400, 200 } }); at.push_back({ s.x, y > 0 ? y : s.y, f.main }); } };
		add(y_extract);
		const Element d = shaft(EXTRACT, extractOutlet.at({ true, f.level }));
		const double leg = MAIN_DUCT.w / 2 + 30, x = X_TRUNK_EXTRACT;
		net.run(EXTRACT, f.level, d, { { DUCT_OUTLET_EXTRACT, 22770, f.main }, { DUCT_OUTLET_EXTRACT, y_extract, f.main }, { DUCT_OUTLET_EXTRACT - leg, y_extract, f.main } }, MAIN_DUCT);
		line(EXTRACT, f, {}, { { DUCT_OUTLET_EXTRACT - leg, y_extract, f.main } }, WEST, MAIN_DUCT, branches, at, -(x + leg));
		grilles(spots, branches);
		const Element duct = net.run(EXTRACT, f.level, {}, { { x + leg, y_extract, f.main }, { x, y_extract, f.main }, { x, y_wall - damperStart(MAIN_DUCT), f.main } }, MAIN_DUCT);
		const Element wall = damper(EXTRACT, f, MAIN_DUCT, duct, { x, y_wall, f.main }, NORTH, end);
		net.run(EXTRACT, f.level, wall, { end, end + NORTH * 100 }, MAIN_DUCT);
		spots = take(f, InCeiling::EXTRACT, [&](const Spot& s) { return std::abs(s.x - x) < 1; });
		add(0);
		line(EXTRACT, f, {}, { end + NORTH * 100 }, NORTH, MAIN_DUCT, branches, at);
		grilles(spots, branches);
	}
	// supply air: rows in the web openings of the beams
	const std::vector<Spot> east = take(f, InCeiling::SUPPLY, [](const Spot& s) { return std::abs(s.x - EAST_DUCT) < 1 && s.y > GAP_1; });
	std::map<double, std::vector<Spot> > rows;
	for (const Spot& s : take(f, InCeiling::SUPPLY, [](const Spot& s) { return s.y > GAP_1; }))
	{
		double best = LOW_DUCT_LINES[0];
		for (double y : LOW_DUCT_LINES) { if (std::abs(s.y - y) < std::abs(s.y - best)) { best = y; } }
		rows[best].push_back(s);
	}
	rows[PAIR_Y];		// leads to the east side in any case
	std::vector<Branch> tees;
	Path at;
	for (const auto& row : rows) { if (row.first < f.trunk - 100) { tees.push_back({ 0, UP, row.first == PAIR_Y ? WIDE_ROW : ROW }); at.push_back({ X_TRUNK_SUPPLY, row.first, f.main }); } }
	const double x = X_TRUNK_SUPPLY;
	const Element duct = net.run(SUPPLY, f.level, shaft(SUPPLY, supplyOutlet.at({ true, f.level })), { { DUCT_OUTLET_SUPPLY, 22770, f.main }, { DUCT_OUTLET_SUPPLY, 25500, f.main }, { x, 25500, f.main }, { x, y_wall - damperStart(MAIN_DUCT), f.main } }, MAIN_DUCT);
	const Element wall = damper(SUPPLY, f, MAIN_DUCT, duct, { x, y_wall, f.main }, NORTH, end);
	net.run(SUPPLY, f.level, wall, { end, end + NORTH * 100 }, MAIN_DUCT);
	line(SUPPLY, f, {}, { end + NORTH * 100 }, NORTH, MAIN_DUCT, tees, at);
	// duct along y in the east. It supplies the rows behind the end of the main
	std::vector<Branch> branches = { { 0, WEST, WIDE_ROW } };		// at the row that leads to it
	const double x_joint = EAST_DUCT - WIDE_ROW.w / 2 - 20;
	double y0 = 1e9, y1 = -1e9;
	for (const Spot& s : east) { y0 = std::min(y0, s.y - 180); y1 = std::max(y1, s.y + 180); }
	branches[0].at = EAST_ROW - y0;
	for (const Spot& s : east) { branches.push_back({ s.y - y0, DOWN, DROP }); }
	for (const auto& row : rows) { if (row.first > f.trunk - 100) { branches.push_back({ row.first - y0, WEST, ROW }); y1 = std::max(y1, row.first + 200); } }
	net.main(SUPPLY, f.level, { EAST_DUCT, y0, f.web }, { EAST_DUCT, y1, f.web }, WIDE_ROW, branches, EAST_ROW - y0);
	for (size_t i = 0; i < east.size(); ++i) { outlet(f, east[i], branches[i + 1].tee, { branches[i + 1].end }); }
	size_t from_trunk = 0;
	std::vector<Spot>& middle = rows[PAIR_Y];
	const auto first_east = std::stable_partition(middle.begin(), middle.end(), [](const Spot& s) { return s.x < 26000; });
	const std::vector<Spot> east_spots(first_east, middle.end());
	middle.erase(first_east, middle.end());
	for (const auto& [y, spots] : rows)
	{
		const bool wide = y == PAIR_Y, trunk = y < f.trunk - 100;
		const Size size = wide ? WIDE_ROW : ROW;
		double x0 = trunk ? x - 250 : 1e9, x1 = wide ? 26100 : trunk ? x + 250 : x_joint;
		for (const Spot& s : spots) { x0 = std::min(x0, s.x - 180); x1 = std::max(x1, s.x + 180); }
		std::map<double, std::vector<Spot> > places;		// one outlet, or two on both sides of the duct
		for (const Spot& s : spots) { places[s.x].push_back(s); }
		std::vector<Branch> arms;
		for (const auto& [x_arm, list] : places) { arms.push_back({ x_arm - x0, list[0].y > y ? NORTH : SOUTH, DROP, list.size() > 1 }); }
		if (trunk) { arms.push_back({ x - x0, DOWN, size }); }
		net.main(SUPPLY, f.level, { x0, y, f.web }, { x1, y, f.web }, size, arms, trunk ? x - x0 : 1e6);
		size_t i = 0;
		for (const auto& place : places)
		{
			const Branch& b = arms[i++];
			for (const Spot& s : place.second) { outlet(f, s, b.tee, { (s.y > y) == (b.direction.y > 0) ? b.end : b.end2, { s.x, s.y, f.web } }); }
		}
		if (trunk) { const Branch &up = tees[from_trunk++], &down = arms[places.size()]; net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, up.tee, { up.end, down.end }, size), down.tee, down.end); }
	}
	// behind core 2 to the east
	at.clear();
	tees.clear();
	for (const Spot& s : east_spots) { tees.push_back({ 0, SOUTH, DROP }); at.push_back({ s.x, EAST_ROW, f.web }); }
	if (f.level == L17) { tees.push_back({ 0, SOUTH, WIDE_ROW }); at.push_back({ GARDEN_DUCT.x, EAST_ROW, f.web }); }
	line(SUPPLY, f, {}, { { 26100, PAIR_Y, f.web }, { 26440, PAIR_Y, f.web }, { 26440, EAST_ROW, f.web } }, EAST, WIDE_ROW, tees, at, x_joint);
	for (size_t i = 0; i < east_spots.size(); ++i) { outlet(f, east_spots[i], tees[i].tee, { tees[i].end, { east_spots[i].x, east_spots[i].y, f.web } }); }
	if (f.level == L17) { outlets[{ &SUPPLY, L17 }] = tees.back(); }
}

void TowerServices::northPipes(Floor& f)
{
	const bool ground = f.level == L1, rooms = f.trunk < 40000;
	const Vec3 off = ground ? DOWN : UP;
	const double crossing = ground ? f.branch : f.cross;
	auto low = [](const CooledRaft& r) { return r.y > GAP_1; };
	// ---- chilled water: rows along x in the west, lines along y in the east
	struct Row { double y; CooledLine line; };
	std::vector<Row> rows;
	for (double y : { 30600.0, 36600.0, 39600.0 })
	{
		if (y > f.trunk) { continue; }
		const Row r = { y, cool(f, y, false, 0, 22700, [&](const CooledRaft& r) { return low(r) && r.x < 23250; }) };
		if (!r.line.empty()) { rows.push_back(r); }
	}
	struct Line { double x; CooledLine north, south; };
	std::vector<Line> lines;
	for (double x : { 27750.0, 30750.0, 33750.0, 35250.0 })
	{
		const Line l = { x, cool(f, x, true, 37000, 1e5, [&](const CooledRaft& r) { return low(r) && r.y > 37000; }), x < 32250 ? CooledLine{} : cool(f, x, true, 29600, 36200, [&](const CooledRaft& r) { return low(r) && r.y < 37000; }) };
		if (!l.north.empty() || !l.south.empty()) { lines.push_back(l); }
	}
	for (const Medium* m : { &CHILLED, &CHILLED_RETURN })
	{
		const bool first = m == &CHILLED;
		const double d = first ? -40 : 40, x_main = first ? X_TRUNK_CHILLED : X_TRUNK_RETURN, x_feed = first ? X_CHILLED : X_CHILLED_RETURN, y_feed = Y_HALL[!first], x_down = first ? 22920 : 23000, side = 330;
		std::vector<Branch> tees;
		Path at;
		for (const Row& r : rows) { tees.push_back({ 0, off, BRANCH_CHILLED }); at.push_back({ x_main, r.y - side + d, f.high }); }
		tees.push_back({ 0, off, BRANCH_CHILLED });
		at.push_back({ x_main, PAIR_Y + d, f.high });
		line(*m, f, {}, { { x_feed, 21500, f.high }, { x_feed, Y_TURN[!first], f.high }, { X_HALL[!first], Y_TURN[!first], f.high }, { X_HALL[!first], y_feed, f.high }, { x_main, y_feed, f.high } }, NORTH, MAIN_CHILLED, tees, at);
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const double y = at[i].y, y_row = rows[i].y + d;
			pipe(*m, f, tees[i].tee, { tees[i].end, { x_main, y, crossing }, { x_down, y, crossing }, { x_down, y, f.branch }, { x_down, y_row, f.branch }, { rows[i].line.lo - 60, y_row, f.branch } }, BRANCH_CHILLED);
			if (first) { hoses(f.level, f.branch, 0, rows[i].y, false, rows[i].line.rafts, false, BRANCH_PIPE - 42); }
		}
		// to the east: the lines cross the other pipe of the pair
		const double y = PAIR_Y + d;
		std::vector<Branch> branches;
		Path places;
		for (const Line& l : lines)
		{
			if (!l.north.empty()) { branches.push_back({ 0, first ? UP : NORTH, BRANCH_CHILLED }); places.push_back({ l.x + d - (first ? 85 : 0), y, f.branch }); }
			if (!l.south.empty()) { branches.push_back({ 0, first ? SOUTH : UP, BRANCH_CHILLED }); places.push_back({ l.x + d + (first ? 0 : 85), y, f.branch }); }
		}
		const Branch& b = tees.back();
		line(*m, f, b.tee, { b.end, { x_main, y, crossing }, { EAST_DOWN, y, crossing }, { EAST_DOWN, y, f.branch } }, EAST, BRANCH_CHILLED, branches, places);
		size_t i = 0;
		for (const Line& l : lines)
		{
			const double x = l.x + d;
			for (bool north : { true, false })
			{
				const CooledLine& c = north ? l.north : l.south;
				if (c.empty()) { continue; }
				const Branch& tee = branches[i++];
				const double end = north ? c.hi + 60 : c.lo - 60, y_down = north ? PAIR_Y + 250 : PAIR_Y - 250;
				if (north == first) { pipe(*m, f, tee.tee, { tee.end, { tee.end.x, y, f.cross }, { tee.end.x, y_down, f.cross }, { tee.end.x, y_down, f.branch }, { x, y_down, f.branch }, { x, end, f.branch } }, BRANCH_CHILLED); }
				else { pipe(*m, f, tee.tee, { tee.end, { x, end, f.branch } }, BRANCH_CHILLED); }
				if (first) { hoses(f.level, f.branch, l.x, 0, true, c.rafts, false, BRANCH_PIPE - 42); }
			}
		}
	}

	// ---- sprinklers
	auto spots = [&](double x0, double x1, double y0, double y1) { return take(f, InCeiling::SPRINKLER, [=](const Spot& s) { return s.x > x0 && s.x < x1 && s.y > y0 && s.y < y1; }); };
	// hall between the prisms
	std::vector<Branch> down = { { 0, DOWN, BRANCH_FIRE } };
	line(FIRE_WATER, f, {}, { { 31700, Y_TURN[2], f.high }, { X_HALL[2], Y_TURN[2], f.high }, { X_HALL[2], Y_HALL[2], f.high } }, WEST, MAIN_FIRE, down, { { 31000, Y_HALL[2], f.high } }, -25500);
	std::vector<Branch> feed = { { 0, SOUTH, BRANCH_FIRE } };
	sprinklers(f, {}, { { 31080, 27230, f.hall } }, WEST, spots(11250, 32000, 27000, 27500), &feed, { { 31000, 27230, f.hall } });
	pipe(FIRE_WATER, f, down[0].tee, { down[0].end, { 31000, Y_HALL[2], f.hall }, feed[0].end }, BRANCH_FIRE);
	// main with the heads below it, rows to the west and pipes to the east side
	const std::vector<Spot> beyond = take(f, InCeiling::SPRINKLER, [&](const Spot& s) { return std::abs(s.x - X_TRUNK_SPRINKLER) < 500 && s.y > f.trunk; });		// behind the end of the lower ceiling
	const std::vector<Spot> below = spots(X_TRUNK_SPRINKLER - 1, X_TRUNK_SPRINKLER + 1, 28200, 1e5), west = spots(0, 23250, 28200, 1e5);
	std::map<double, std::vector<Spot> > row;
	std::vector<double> places = { 29570, 32570, 35570 };
	if (rooms) { places.push_back(36980); }
	else { places.push_back(38570); places.push_back(40300); }
	const Polygon inner = offsetPolygon(LOW_PRISM, { 350 });
	for (const Spot& s : west)
	{
		double best = places[0];
		if (!rooms || s.x > 14000) { for (double y : places) { if (std::abs(s.y - y) < std::abs(s.y - best) && contains(inner, s.x - 100, y)) { best = y; } } }
		row[best].push_back(s);
	}
	std::vector<Branch> tees;
	Path at;
	const double x = X_TRUNK_SPRINKLER;
	auto tee = [&](double y, const Vec3& direction, Size size) { tees.push_back({ 0, direction, size }); at.push_back({ x, y, f.high }); };
	for (const Spot& s : below) { tee(s.y, DOWN, HEAD); }
	for (const auto& r : row) { tee(r.first, off, BRANCH_FIRE); }
	tee(SPRINKLERS_EAST, off, BRANCH_FIRE);
	tee(SUB_MAIN, off, BRANCH_FIRE);
	if (!rooms) { tee(41500, off, HEAD); }
	line(FIRE_WATER, f, {}, { { 25500, Y_HALL[2], f.high }, { x, Y_HALL[2], f.high } }, NORTH, MAIN_FIRE, tees, at);
	size_t i = 0;
	for (const Spot& s : below) { head(f, s, tees[i].tee, tees[i].end); ++i; }
	for (const auto& [y, list] : row)
	{
		const Branch& b = tees[i++];
		std::vector<Spot> direct = list, lounge;
		if (rooms) { lounge.assign(std::stable_partition(direct.begin(), direct.end(), [](const Spot& s) { return s.x > 14000 || s.y < PAIR_Y - 6000; }), direct.end()); direct.resize(direct.size() - lounge.size()); }
		std::vector<Branch> more(lounge.empty() ? 0 : 1, { 0, off, BRANCH_FIRE });
		sprinklers(f, b.tee, { b.end, { x, y, crossing }, { 23000, y, crossing }, { 23000, y, f.branch } }, WEST, direct, &more, lounge.empty() ? Path{} : Path{ { 11700, y, f.branch } });
		// over the chilled water to the lounge at the end of the offices
		if (!lounge.empty()) { sprinklers(f, more[0].tee, { more[0].end, { 11700, y, crossing }, { 11700, y + 1500, crossing }, { 11700, y + 1500, f.branch } }, NORTH, lounge); }
	}
	// east side: a pipe in front of core 2 with two lines to the north, and a second one behind it
	const double x_first = rooms ? 26230 : 26530, x_second = rooms ? 29130 : 29530;		// beside the outlets of the small rooms
	std::map<double, std::vector<Spot> > south_part, north_part;
	const std::vector<Spot> front = spots(26000, 1e5, 28200, SPRINKLERS_EAST);
	for (const Spot& s : spots(32250, 1e5, SPRINKLERS_EAST, 36250)) { south_part[s.x < 34500 ? 32530 : 35530].push_back(s); }
	for (const Spot& s : spots(23250, 1e5, 36900, 1e5))
	{
		double best = x_first;
		for (double line_x : { x_second, 32530.0, 35530.0 }) { if (std::abs(s.x - line_x) < std::abs(s.x - best)) { best = line_x; } }
		north_part[best].push_back(s);
	}
	{
		const Branch &b = tees[i], &c = tees[i + 1];
		std::vector<Branch> to_north = { { 0, NORTH, BRANCH_FIRE }, { 0, NORTH, BRANCH_FIRE } };
		const double y = SPRINKLERS_EAST, y0 = PAIR_Y - 350, y1 = PAIR_Y + 350;
		sprinklers(f, b.tee, { b.end, { x, y, crossing }, { EAST_DOWN, y, crossing }, { EAST_DOWN, y, f.branch } }, EAST, front, &to_north, { { 32530, y, f.branch }, { 35530, y, f.branch } });
		for (const Branch& n : to_north)
		{
			const double xn = n.end.x;
			sprinklers(f, n.tee, { n.end }, NORTH, south_part[xn], nullptr, {}, y0);
			// over the chilled water
			sprinklers(f, {}, { { xn, y0, f.branch }, { xn, y0 + 70, f.branch }, { xn, y0 + 70, f.cross }, { xn, y1 - 70, f.cross }, { xn, y1 - 70, f.branch } }, NORTH, north_part[xn]);
		}
		std::vector<Branch> first = { { 0, DOWN, BRANCH_FIRE } };
		Path places = { { x_first, SUB_MAIN, f.cross } };
		if (rooms) { first.push_back({ 0, NORTH, HEAD }); places.push_back({ beyond.at(0).x, SUB_MAIN, f.cross }); }
		line(FIRE_WATER, f, c.tee, { c.end, { x, SUB_MAIN, f.cross } }, EAST, BRANCH_FIRE, first, places, x_second - 130);
		if (rooms) { head(f, beyond[0], first[1].tee, first[1].end); }
		else { const Branch& e = tees[i + 2]; const Spot& s = beyond.at(0); net.device(FIRE_WATER, f.level, sprinkler(), frameAt(s.x, s.y, s.z), pipe(FIRE_WATER, f, e.tee, { e.end, { x, e.end.y, crossing }, { x, s.y, crossing }, { s.x, s.y, s.z } }, HEAD), { s.x, s.y, s.z }); }
		sprinklers(f, first[0].tee, { first[0].end, { x_first, SUB_MAIN, f.branch } }, NORTH, north_part[x_first]);
		sprinklers(f, {}, { { x_second - 130, SUB_MAIN, f.cross }, { x_second, SUB_MAIN, f.cross }, { x_second, SUB_MAIN, f.branch } }, NORTH, north_part[x_second]);
	}
}

// ---- electrical ---------------------------------------------------------------------------------------------------
void TowerServices::trays(Floor& f)
{
	std::vector<Branch> none;
	const double over = f.main + 225, step = 30;
	// from a room in core 1 above the ducts, then down between two beams. y: of the vertical part, sign: direction
	auto from_core = [&](double x, double y_room, double y, double sign, double y_end)
	{
		const Element feed = net.main(CABLES, f.level, { x, y_room, over }, { x, y - sign * step, over }, TRAY, none, 0);
		const Element down = net.run(CABLES, f.level, {}, { { x, y, over - step }, { x, y, f.main - step } }, TRAY);
		const Element along = net.main(CABLES, f.level, { x, y + sign * step, f.main }, { x, y_end, f.main }, TRAY, none, 0);
		net.plant(CABLES, feed);
		net.attach(CABLES, f.level, { x, y - sign * (step - 10), over }, down);
		net.attach(CABLES, f.level, { x, y, f.main }, along);
		return along;
	};
	net.main(CABLES, f.level, { SOUTH_0, Y_TRAY, f.main }, { SOUTH_1, Y_TRAY, f.main }, TRAY, none, 0);
	const Element south = from_core(26600, 14600, 10720, -1, Y_TRAY + 152);
	net.attach(CABLES, f.level, { 26600, Y_TRAY, f.main }, south, {}, true);
	from_core(15000, 21400, 23280, 1, f.low ? 27700 : 24700);
	if (f.low)
	{
		// from the electrical room in core 2
		net.main(CABLES, f.level, { X_TRUNK_TRAY, 28450, f.main }, { X_TRUNK_TRAY, f.trunk, f.main }, TRAY, none, 0);
		const Element feed = net.main(CABLES, f.level, { 26400, 35600, f.main + 75 }, { X_TRUNK_TRAY - 100, 35600, f.main + 75 }, TRAY, none, 0);
		net.plant(CABLES, feed);
		net.attach(CABLES, f.level, { X_TRUNK_TRAY, 35600, f.main }, feed, {}, true);
	}
}

void TowerServices::electrical(Floor& f)
{
	PartDef *panel = ledPanel(), *detector = smokeDetector(), *speaker = loudspeaker(), *access = accessPoint();
	for (const Spot& s : take(f, InCeiling::LIGHT, [](const Spot&) { return true; }))
	{
		const auto raft = std::find_if(f.rafts.begin(), f.rafts.end(), [&](const CooledRaft& r) { return std::abs(r.x - s.x) < 1 && std::abs(r.y - s.y) < 1; });
		if (raft == f.rafts.end()) { device(f.level, Flow::LIGHTING, panel, frameAt(s.x, s.y, s.z).turned(s.angle)); continue; }
		double y = 1e9;
		for (double dy : { 0.0, 200.0, -200.0, 400.0, -400.0, 600.0, -600.0, 800.0, -800.0 }) { if (belowRaft(f, *raft, s.x, s.y + dy, 160, 610)) { y = s.y + dy; break; } }
		if (y > 1e8) { continue; }
		device(f.level, Flow::LIGHTING, panel, frameAt(s.x, y, s.z));
		const Frame at = frameAt(s.x, y + 1000, s.z);
		if (!belowRaft(f, *raft, at.o.x, at.o.y, 120, 120)) { continue; }
		const int i = static_cast<int>(std::lround(s.x / 3000)), k = static_cast<int>(std::lround(s.y / 3000)), pattern = ((i + 2 * k) % 6 + 6) % 6;
		if (pattern == 0 || pattern == 3) { device(f.level, Flow::FIRE_ALARM, detector, at); }
		else if (pattern == 1) { device(f.level, Flow::FIRE_ALARM, speaker, at); }
		else if (pattern == 4) { device(f.level, Flow::DATA, access, at); }
	}
	// below the lower ceilings beside the sprinklers
	int i = 0;
	for (const Spot& s : f.spots)
	{
		const bool row = std::abs(s.y - headLine(f.level)) < 1 || std::abs(s.y - 23740) < 1 || std::abs(s.y - 27230) < 1 || std::abs(s.x - X_TRUNK_SPRINKLER) < 1 || std::abs(s.x - 36770) < 1 || (std::abs(s.x - LOBBY_SPRINKLERS) < 1 && s.y < CORE_1.y1);
		if (s.type == InCeiling::SPRINKLER && row && s.x < 38000) { device(f.level, Flow::FIRE_ALARM, i++ % 3 == 2 ? speaker : detector, frameAt(s.x + 600, s.y, s.z)); }
	}
	doors(f.level);
	distributionRooms(f.level);
}

// Escape signs and call points at the doors of the stairs and of their vestibules
void TowerServices::doors(int level)
{
	const double zf = z(level);
	PartDef *sign = exitSign(), *call = callPoint();
	const Frame west = { { CORE_1.x0, 0, zf }, { 0, -1, 0 }, { 1, 0, 0 }, UP }, north = { { 0, CORE_1.y1, zf }, { -1, 0, 0 }, { 0, -1, 0 }, UP };
	device(level, Flow::LIGHTING, sign, west.at(-14430, 0, 2300));
	device(level, Flow::FIRE_ALARM, call, west.at(-13730, 0, 1200));
	device(level, Flow::LIGHTING, sign, north.at(-26600, 0, 2300));
	device(level, Flow::FIRE_ALARM, call, north.at(-27300, 0, 1200));
}

// Hose reels on two wet risers, with a valve for the fire brigade
void TowerServices::hoseReels()
{
	Floor f;
	f.level = PLANT;
	for (bool second : { false, true })
	{
		const Pt p = second ? WET_RISER_2 : WET_RISER_1;
		const Vec3 d = second ? EAST : NORTH;
		const double wall = second ? CORE_2.x1 : CORE_1.y1, z0 = z(B2) + (second ? 3415 : 2750) + WET_RISER_SIZE * 0.9;
		std::vector<Branch> branches;
		const int last = second ? L18 : L20;
		for (int level = L1; level <= last; ++level) { branches.push_back({ z(level) + 1150 - z0, d, { 42.4 } }); }
		net.main(HYDRANTS, PLANT, { p.x, p.y, z0 }, { p.x, p.y, z(last) + 2000 }, { WET_RISER_SIZE }, branches, 0);
		for (int level = L1; level <= last; ++level)
		{
			const Branch& b = branches[level - L1];
			const Vec3 end = second ? Vec3{ wall, p.y, b.end.z } : Vec3{ p.x, wall, b.end.z };
			const Frame at = second ? Frame{ { wall, p.y, b.end.z }, NORTH, { -1, 0, 0 }, UP } : Frame{ { 28100, wall, b.end.z }, { -1, 0, 0 }, { 0, -1, 0 }, UP };
			const Element reel = device(level, Flow::SPRINKLER, hoseReel(), at);
			net.join(HYDRANTS, level, net.run(HYDRANTS, level, b.tee, { b.end, end }, { 42.4 }), reel, end);
		}
	}
}

void TowerServices::build()
{
	risers();
	for (int level = L1; level <= L20; ++level)
	{
		floor(level);
		sanitary(level, outlets.at({ &COLD_WATER, level }));
	}
	sanitary(B1, outlets.at({ &COLD_WATER, B1 }));
	hoseReels();
	winterGarden();
	basementPipes();
	basementSprinklers();
	electricalPlant();
	plantFloor();
	openings();
	checkSprinklers();
	std::cout << "Ceiling rafts: " << raftsCooled << " with chilled water, " << raftsPlain << " without\n";
	net.finish(std::cout);
}

void buildServices(GlassTower& t)
{
	TowerServices(t).build();
}
