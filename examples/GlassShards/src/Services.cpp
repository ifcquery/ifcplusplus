#include <algorithm>
#include <iostream>
#include <stdexcept>

#include "ShardServices.h"

// Pipes and ducts of the storeys L1 to L23 and the risers. The highest storey and the plant rooms are in ServicesPlant.cpp

const PipeRiser RISER_CHILLED = { &CHILLED, 30700, 17640, 139.7, B2, PLANT }, RISER_RETURN = { &CHILLED_RETURN, 30450, 17800, 139.7, B2, PLANT };
const PipeRiser RISER_FIRE = { &FIRE_WATER, 31000, 18540, RISER_FIRE_SIZE, B2, L23 }, RISER_WATER = { &COLD_WATER, 30750, 18645, 54, B2, L11 }, RISER_WATER_HIGH = { &COLD_WATER, 30500, 18725, 54, B2, L23 };
const PipeRiser RISER_HEATING = { &HEATING, 29200, 18290, 88.9, B2, PLANT }, RISER_HEATING_RETURN = { &HEATING_RETURN, 28950, 18395, 88.9, B2, PLANT };

namespace
{
	const Size DROP = { 160 }, ROW = { 250 };		// round ducts: to an outlet, above a row of outlets
	const Size WING_FIRE = { 60.3 };
	const double BRANCH_PIPE = 80, OVER_DUCT = 98;	// axes of the branch pipes above the rafts: below the bolts of the beams, and between the ducts and the beams
	const double TRAY_X = 15750;					// on the front bridge in the south
}

// ---- helpers ------------------------------------------------------------------------------------------------------
ShardServices::Path ShardServices::clean(const Path& path)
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

Element ShardServices::line(const Medium& m, const Floor& f, const Element& from, Path path, const Vec3& d, Size size, std::vector<Branch>& branches, const Path& at, double end)
{
	Vec3 start = path.back();
	Element last = from;
	path = clean(path);
	if (path.size() > 1)
	{
		if (dot(normalized(path.back() - path[path.size() - 2]), d) < 0.9)
		{
			start = start + d * (size.round() ? size.w * (m.type == Medium::PIPE ? 0.9 : 1) : size.w / 2 + 30);		// behind the bend
			path.push_back(start);
		}
		last = net.run(m, f.level, from, path, size);
	}
	double l = end > -1e8 ? end - dot(start, d) : 0;
	for (size_t i = 0; i < branches.size(); ++i)
	{
		branches[i].at = dot(at[i] - start, d);
		if (end < -1e8) { l = std::max(l, branches[i].at + branches[i].size.across(branches[i].direction, d) / 2 + (m.type == Medium::PIPE ? 40 : 60)); }
	}
	if (l < 1) { return last; }
	return net.main(m, f.level, start, start + d * l, size, branches, 0);
}

void ShardServices::sprinklers(const Floor& f, const Element& from, const Path& path, const Vec3& d, const std::vector<Spot>& spots, std::vector<Branch>* more, const Path& more_at, double end, Size size)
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

void ShardServices::head(const Floor& f, const Spot& s, const Element& tee, const Vec3& from)
{
	const Vec3 at = { s.x, s.y, s.z };
	net.device(FIRE_WATER, f.level, sprinkler(), frameAt(at), pipe(FIRE_WATER, f, tee, { from, { s.x, s.y, from.z }, at }, HEAD), at);
}

void ShardServices::outlet(const Floor& f, const Spot& s, const Element& from, const Path& path, Size size)
{
	const Vec3 top = { s.x, s.y, s.z + 245 };
	Path p = path;
	p.push_back(top);
	net.device(SUPPLY, f.level, diffuser(), frameAt(s.x, s.y, s.z).turned(s.angle), pipe(SUPPLY, f, from, p, size), top);
}

Element ShardServices::damper(const Medium& m, const Floor& f, Size size, const Element& from, const Vec3& wall, const Vec3& d, Vec3& end, double before)
{
	const double l = size.round() ? 300 : 500;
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
	const Element e = net.device(m, f.level, part, at, from, at.o);
	// a short duct behind it, so that a main can begin there
	const Vec3 flange = end;
	end = end + d * 15;
	return net.run(m, f.level, e, { flange, end }, size);
}

bool ShardServices::column(int level, double x, double y0, double y1) const
{
	return std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return c.from <= level && level < c.to && std::abs(c.x - x) < 1 && c.y > y0 && c.y < y1; });
}

bool ShardServices::belowRaft(const Floor& f, const CooledRaft& r, double x, double y, double half_x, double half_y) const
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
double ShardServices::hosePlace(const CooledRaft& r, double at, double lo, double hi) const
{
	const double side = r.x > at ? 1 : -1, first = side > 0 ? 300 : 360;
	auto on_raft = [&](double place)
	{
		for (double v : { first, first + 120 })
		{
			const double x = at + side * 235, y = place + v;
			if (y < lo || y > hi) { return false; }
			// they pass between the beams
			for (const FrameBeam& b : t.beams)
			{
				const double half = b.section->b / 2;
				if (b.level == r.level + 1 && Rect{ at - 60, y - 12, at + 60, y + 12 }.overlaps(b.along_x ? Rect{ b.from, b.line - half, b.to, b.line + half } : Rect{ b.line - half, b.from, b.line + half, b.to })) { return false; }
			}
			if (std::none_of(r.pieces.begin(), r.pieces.end(), [&](const Polygon& p) { return contains(p, x - 20, y - 20) && contains(p, x + 20, y - 20) && contains(p, x + 20, y + 20) && contains(p, x - 20, y + 20); })) { return false; }
		}
		return true;
	};
	for (int i = 0; i <= 24; ++i)
	{
		for (double v : { -75.0 * i, 75.0 * i }) { if (on_raft(r.y + v)) { return r.y + v; } }
	}
	return 1e9;
}

template <class Condition> ShardServices::CooledLine ShardServices::cool(Floor& f, double x, double lo, double hi, Condition condition)
{
	CooledLine l;
	l.at = x;
	for (size_t i = 0; i < f.rafts.size(); ++i)
	{
		const CooledRaft& r = f.rafts[i];
		if (f.cooled[i] || !condition(r) || std::abs(std::abs(r.x - x) - 750) > 1) { continue; }
		const double place = hosePlace(r, x, lo, hi);
		if (place > 1e8) { continue; }
		f.cooled[i] = true;
		l.rafts.push_back({ f.level, r.x, place, false, 0 });
		const double first = r.x > x ? 300 : 360;
		l.lo = std::min(l.lo, place + first);
		l.hi = std::max(l.hi, place + first + 120);
	}
	return l;
}

// Ducts and pipes through the fire walls: one opening for all that are close to each other
void ShardServices::openings()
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

void ShardServices::grilles(const Floor& f, const std::vector<Spot>& spots, const std::vector<Branch>& branches)
{
	for (size_t i = 0; i < spots.size(); ++i) { net.device(EXTRACT, f.level, extractGrille(branches[i].end.z - f.ceiling), frameAt(spots[i].x, spots[i].y, f.ceiling), branches[i].tee, branches[i].end); }
}

void ShardServices::rowOfOutlets(const Floor& f, const Branch& up, double x, double y, const std::vector<Spot>& spots, std::vector<Branch>* more, const Path& more_at)
{
	const Size size = up.size;
	double y0 = y - 200, y1 = y + 200;
	for (const Spot& s : spots) { y0 = std::min(y0, s.y - 180); y1 = std::max(y1, s.y + 180); }
	std::vector<Branch> branches = { { y - y0, DOWN, size } };
	for (const Spot& s : spots) { branches.push_back({ s.y - y0, DOWN, DROP }); }
	if (more)
	{
		for (size_t i = 0; i < more->size(); ++i) { (*more)[i].at = more_at[i].y - y0; branches.push_back((*more)[i]); }
	}
	net.main(SUPPLY, f.level, { x, y0, f.web }, { x, y1, f.web }, size, branches, y - y0);
	net.join(SUPPLY, f.level, net.run(SUPPLY, f.level, up.tee, { up.end, branches[0].end }, size), branches[0].tee, branches[0].end);
	for (size_t i = 0; i < spots.size(); ++i) { outlet(f, spots[i], branches[i + 1].tee, { branches[i + 1].end }); }
	if (more) { std::copy(branches.begin() + 1 + spots.size(), branches.end(), more->begin()); }
}

// ---- vertical mains -----------------------------------------------------------------------------------------------
void ShardServices::risers()
{
	// air: the shaft in the north and the one in the south. The duct at DUCT_X_1 leads to the outer main of a shard, the other one to the inner main
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		const double y = s.core(15300), z0 = z(L1) + ductHeight(L1) - 500;
		const Vec3 d = s.south ? NORTH : SOUTH;
		std::vector<Branch> supply, extract;
		for (int level = L1; level < PLANT; ++level)
		{
			supply.push_back({ z(level) + ductHeight(level) - z0, d, SHARD_DUCT });
			extract.push_back({ z(level) + ductHeight(level) - z0, d, SHARD_DUCT });
		}
		const double x_supply = s.south ? DUCT_X_2 : DUCT_X_1, x_extract = s.south ? DUCT_X_1 : DUCT_X_2;
		supply.push_back({ z(PLANT) + PLANT_DUCT - z0, d, PLANT_MAIN });
		extract.push_back({ z(PLANT) + PLANT_DUCT - z0, d, PLANT_MAIN });
		net.main(SUPPLY, PLANT, { x_supply, y, z0 }, { x_supply, y, z(PLANT) + PLANT_DUCT + 500 }, { 1180, 2000 }, supply, 1e6);
		net.main(EXTRACT, PLANT, { x_extract, y, z0 }, { x_extract, y, z(PLANT) + PLANT_DUCT + 500 }, { 1180, 2000 }, extract, 1e6);
		for (int level = L1; level <= PLANT; ++level)
		{
			supplyOutlet[{ s.south, level }] = supply[level - L1];
			extractOutlet[{ s.south, level }] = extract[level - L1];
		}
	}
	// pipes. The drinking water has two pressure zones
	for (const PipeRiser* r : { &RISER_CHILLED, &RISER_RETURN, &RISER_FIRE, &RISER_WATER, &RISER_WATER_HIGH, &RISER_HEATING, &RISER_HEATING_RETURN })
	{
		const double leg = r->size * 0.9, z0 = z(B2) + (r->medium == &COLD_WATER ? BASEMENT_WATER : mainHeight(B2)) + leg;
		const bool fire = r == &RISER_FIRE, water = r->medium == &COLD_WATER;
		std::vector<Branch> branches;
		std::vector<int> levels;
		if (r == &RISER_CHILLED || r == &RISER_RETURN || fire || water)
		{
			for (int level = r == &RISER_WATER_HIGH ? L12 : r == &RISER_WATER ? B1 : L1; level <= std::min<int>(r->to, L23); ++level)
			{
				if (fire && level % 2 == L2 % 2) { continue; }		// from the second riser
				levels.push_back(level);
				branches.push_back({ z(level) + mainHeight(level) + (r == &RISER_CHILLED ? 80 : water ? 5 : -70) - z0, EAST, fire ? MAIN_FIRE : water ? Size{ 22 } : MAIN_CHILLED });
			}
		}
		const double top = r->to == PLANT ? z(PLANT) + 2880 - leg : z(r->to) + mainHeight(r->to) + 300;
		const Element last = net.main(*r->medium, PLANT, { r->x, r->y, z0 }, { r->x, r->y, top }, { r->size }, branches, 0);
		for (size_t i = 0; i < levels.size(); ++i) { outlets[{ r->medium, levels[i] }] = branches[i]; }
		if (r->to == PLANT) { outlets[{ r->medium, PLANT }] = { 0, UP, { r->size }, false, last, { r->x, r->y, top } }; }
	}
	// second riser of the sprinklers, in another shaft
	std::vector<Branch> branches;
	std::vector<int> levels;
	const double z0 = z(B2) + 2750 + RISER_FIRE_SIZE * 0.9;
	for (int level = L2; level <= L24; level += 2) { levels.push_back(level); branches.push_back({ z(level) + mainHeight(level) + 230 - z0, SOUTH, MAIN_FIRE }); }
	net.main(FIRE_WATER, PLANT, { FIRE_RISER_2.x, FIRE_RISER_2.y, z0 }, { FIRE_RISER_2.x, FIRE_RISER_2.y, z(L24) + mainHeight(L24) + 400 }, { RISER_FIRE_SIZE }, branches, 0);
	for (size_t i = 0; i < levels.size(); ++i) { secondRiser[levels[i]] = branches[i]; }
}

// ---- one floor ----------------------------------------------------------------------------------------------------
ShardServices::Floor ShardServices::begin(int level) const
{
	Floor f;
	const double zf = z(level);
	f.level = level;
	f.ground = level == L1;
	f.ceiling = zf + (f.ground ? ceilingHeight(L1) : SPINE);
	f.low = f.ceiling + 75;
	f.main = zf + mainHeight(level);
	f.high = f.main + 80;
	f.duct = zf + ductHeight(level);
	f.over = f.main + 225;
	f.web = steelTop(level + 1) - 300;
	f.arm = f.ceiling + 360;
	f.branch = zf + ceilingHeight(level) + BRANCH_PIPE;
	f.cross = f.branch + 100;
	f.row = zf + (f.ground ? 4674 : ceilingHeight(level) + OVER_DUCT);
	for (const CeilingDevice& d : t.devices) { if (d.level == level) { f.spots.push_back({ d }); f.spots.back().z += zf; } }
	for (const CooledRaft& r : t.cooledRafts) { if (r.level == level) { f.rafts.push_back(r); f.cooled.push_back(false); } }
	return f;
}

void ShardServices::floor(int level)
{
	Floor f = begin(level);
	feedPipes(f);
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		hallAir(f, s);
		hallChilled(f, s);
		hallSprinklers(f, s);
	}
	end(f);
}

void ShardServices::end(Floor& f)
{
	trays(f);
	electrical(f);
	for (const Spot& s : f.spots)
	{
		if (!s.served) { std::printf("%s: nothing is connected with the %s at %.0f, %.0f\n", t.levelName(f.level).c_str(), s.type == InCeiling::SPRINKLER ? "sprinkler" : s.type == InCeiling::SUPPLY ? "air outlet" : "extract grille", s.x, s.y); ++unserved; }
	}
	for (size_t i = 0; i < f.rafts.size(); ++i)
	{
		++(f.cooled[i] ? raftsCooled : raftsPlain);
		if (!f.cooled[i] && f.level < L4) { std::printf("%s: raft at %.0f, %.0f is not cooled\n", t.levelName(f.level).c_str(), f.rafts[i].x, f.rafts[i].y); }
	}
}

// From the outlets in the pipe shaft along the wall of the core, above the toilets. Both ends go to the hall
void ShardServices::feedPipes(Floor& f)
{
	struct Feed { const Medium* medium; double x; Size size; };
	for (const Feed& p : { Feed{ &CHILLED, X_CHILLED, MAIN_CHILLED }, Feed{ &CHILLED_RETURN, X_CHILLED_RETURN, MAIN_CHILLED }, Feed{ &FIRE_WATER, X_SPRINKLER, MAIN_FIRE } })
	{
		const auto it = outlets.find({ p.medium, f.level });
		std::vector<Branch> tee;
		if (it == outlets.end()) { net.main(*p.medium, f.level, { p.x, 14500, f.high }, { p.x, 21500, f.high }, p.size, tee, 0); continue; }		// supplied by the second riser
		const Branch& outlet = it->second;
		const bool same_height = std::abs(outlet.end.z - f.high) < 1;
		tee.push_back({ outlet.end.y - 14500, same_height ? WEST : DOWN, p.size });
		net.main(*p.medium, f.level, { p.x, 14500, f.high }, { p.x, 21500, f.high }, p.size, tee, outlet.end.y - 14500);
		Path path = { outlet.end };
		if (!same_height) { path.push_back({ p.x, outlet.end.y, outlet.end.z }); }
		path.push_back(tee[0].end);
		net.join(*p.medium, f.level, net.run(*p.medium, f.level, outlet.tee, path, p.size), tee[0].tee, tee[0].end);
	}
}

// ---- hall around the core -----------------------------------------------------------------------------------------
// Ducts from the core over the rear bridge, with branches to the sharp end of the middle shard and to the rooms beside the core
void ShardServices::hallAir(Floor& f, const Side& s)
{
	const Vec3 out = s.south ? NORTH : SOUTH;
	const double wall = s.y(f.ground ? 290 : 0), before = f.ground ? 330 : 300;		// fire wall of the bridge
	const bool shard = f.has(s);
	auto shaft = [&](const Medium& m, const Branch& outlet)
	{
		const double x = outlet.end.x;
		const Vec3 at = { x, s.south ? 22270.0 : 13730.0, f.duct };
		const Element e = net.device(m, f.level, fireDamper(SHARD_DUCT), frameAt(x, s.south ? 22270 : 13230, f.duct), net.run(m, f.level, outlet.tee, { outlet.end, at }, SHARD_DUCT), at);
		return net.run(m, f.level, e, { at + out * 500, at + out * 515 }, SHARD_DUCT);
	};
	for (bool supply : { true, false })
	{
		const Medium& m = supply ? SUPPLY : EXTRACT;
		const Branch& riser = (supply ? supplyOutlet : extractOutlet).at({ s.south, f.level });
		const double x = riser.end.x;
		const Vec3 start = { x, s.core(13215), f.duct };
		std::vector<Branch> branches;
		Path at;
		auto add = [&](double y, const Vec3& direction, Size size) { branches.push_back({ 0, direction, size }); at.push_back({ x, y, f.duct }); return branches.size() - 1; };
		const std::vector<Spot> grille = supply ? std::vector<Spot>{} : take(f, InCeiling::EXTRACT, [&](const Spot& p) { return std::abs(p.x - x) < 1 && p.y > s.core(13100) - 1e5 * !s.south && p.y < (s.south ? 1e5 : 13100.0) && (p.y > 18000) == s.south; });
		for (const Spot& p : grille) { add(p.y, DOWN, { 400, 200 }); }
		const bool to_middle = supply != s.south;
		const size_t middle = to_middle ? add(s.core(12850), WEST, SHARD_DUCT) : 0;
		size_t row = 0, room = 0;
		std::vector<Spot> in_row, in_room;
		if (supply)
		{
			if (s.south)
			{
				in_row = take(f, InCeiling::SUPPLY, [](const Spot& p) { return std::abs(p.y - HALL_AIR_S) < 1 && p.x < 30000; });
				in_room = take(f, InCeiling::SUPPLY, [](const Spot& p) { return p.x > 36000 && p.y > 14000 && p.y < 28000; });
				if (!in_row.empty()) { row = add(HALL_AIR_S, UP, ROW); }
				if (!in_room.empty()) { room = add(26300, UP, DROP); }
			}
			else
			{
				in_room = take(f, InCeiling::SUPPLY, [](const Spot& p) { return p.x > 36000 && std::abs(p.y - ROOM_AIR) < 1; });
				if (!in_room.empty()) { room = add(ROOM_AIR, UP, DROP); }
			}
		}
		const Element last = line(m, f, shaft(m, riser), { start }, out, SHARD_DUCT, branches, at, shard ? (wall - out.y * before) * out.y : -1e9);
		grilles(f, grille, branches);
		if (to_middle) { middleAir(f, branches[middle].tee, branches[middle].end, supply); }
		if (!in_row.empty())
		{
			std::vector<Branch> down;
			Path places;
			for (const Spot& p : in_row) { down.push_back({ 0, DOWN, DROP }); places.push_back({ p.x, p.y, f.web }); }
			line(m, f, branches[row].tee, { branches[row].end, { x, HALL_AIR_S, f.web } }, WEST, ROW, down, places);
			for (size_t i = 0; i < in_row.size(); ++i) { outlet(f, in_row[i], down[i].tee, { down[i].end }); }
		}
		if (!in_room.empty())
		{
			// through the web of a girder, then below the beams
			const double y = at[room].y, x_down = f.ground ? 31900 : 31700, x_corridor = 37150;
			std::vector<Branch> down;
			Path places;
			std::vector<Spot> corridor;
			for (const Spot& p : in_room)
			{
				if (std::abs(p.y - y) > 1) { corridor.push_back(p); continue; }
				down.push_back({ 0, DOWN, DROP });
				places.push_back({ p.x, y, f.arm });
			}
			const double turn = x_corridor - DROP.w;
			Element from = branches[room].tee;
			Path path = { branches[room].end, { x, y, f.web } };
			if (f.ground)		// through a fire wall
			{
				Vec3 end;
				path.push_back({ 31605 - 210, y, f.web });
				from = damper(m, f, DROP, net.run(m, f.level, from, path, DROP), { 31605, y, f.web }, EAST, end, 210);
				path = { end };
			}
			path.push_back({ x_down, y, f.web });
			path.push_back({ x_down, y, f.arm });
			line(m, f, from, path, EAST, DROP, down, places, corridor.empty() ? -1e9 : turn);
			size_t i = 0;
			for (const Spot& p : in_room) { if (std::abs(p.y - y) < 1) { outlet(f, p, down[i].tee, { down[i].end }); ++i; } }
			for (const Spot& p : corridor)
			{
				std::vector<Branch> last_one = { { 0, DOWN, DROP } };
				line(m, f, {}, { { turn, y, f.arm }, { x_corridor, y, f.arm }, { x_corridor, p.y, f.arm } }, WEST, DROP, last_one, { { p.x, p.y, f.arm } });
				outlet(f, p, last_one[0].tee, { last_one[0].end });
			}
		}
		if (!shard) { continue; }
		Vec3 end;
		const Element in_wall = damper(m, f, SHARD_DUCT, last, { x, wall, f.duct }, out, end, before);
		shardAir(f, s, in_wall, end, supply);
	}
}

// Chilled water for the shard, and in the north for the sharp end of the middle shard. All pipes lie just above the lower ceiling, below the ducts
void ShardServices::hallChilled(Floor& f, const Side& s)
{
	if (s.south && !f.has(s)) { return; }
	for (bool first : { true, false })
	{
		const Medium& m = first ? CHILLED : CHILLED_RETURN;
		const double x = first ? X_CHILLED : X_CHILLED_RETURN, y = s.core(first ? 12750 : 12600), x_shard = first ? 30915 : 31010;
		std::vector<Branch> to_shard;
		Path at;
		if (f.has(s)) { to_shard.push_back({ 0, UP, MAIN_CHILLED }); at.push_back({ x_shard, y, f.low }); }
		const double x_middle = middleTurn(first), leg = MAIN_CHILLED.w * 0.9;
		line(m, f, {}, { { x, s.core(14500), f.high }, { x, s.core(12950), f.high }, { x, s.core(12950), f.low }, { x, y, f.low } }, WEST, MAIN_CHILLED, to_shard, at, s.south ? -1e9 : -(x_middle + leg));
		if (!s.south) { middleChilled(f, first, {}, { { x_middle + leg, y, f.low } }); }
		if (f.has(s)) { shardChilled(f, s, to_shard[0], first); }
	}
}

// path: from the core to the main in the sharp end of the middle shard
void ShardServices::middleChilled(Floor& f, bool first, const Element& from, Path path)
{
	if (first)
	{
		cooledLines.clear();
		for (double x : { 9750.0, 6750.0, 3750.0, 750.0, -2250.0 })
		{
			const CooledLine l = cool(f, x, 12000, 24500, [](const CooledRaft& r) { return r.y > 11000 && r.y < 25000 && r.x < HALL_WEST && (r.y < MID_ZONE.y0 || r.y > MID_ZONE.y1) && r.x > MID_ZONE.x0; });
			if (!l.empty() && !(f.ground && x < 9000)) { cooledLines[x] = l; }
		}
	}
	const Medium& m = first ? CHILLED : CHILLED_RETURN;
	const double x = middleTurn(first), y = first ? MID_CHILLED : MID_RETURN, dx = first ? -40 : 40;
	path.push_back({ x, path.back().y, f.low });
	path.push_back({ x, y, f.low });
	std::vector<Branch> tees;
	Path at;
	for (const auto& l : cooledLines) { tees.push_back({ 0, UP, BRANCH_CHILLED }); at.push_back({ l.first + dx, y, f.low }); }
	if (!f.ground) { tees.push_back({ 0, UP, BRANCH_CHILLED }); at.push_back({ first ? -3500.0 : -3400.0, y, f.low }); }		// to the sharp edge
	line(m, f, from, path, WEST, MAIN_CHILLED, tees, at);
	if (!f.ground) { middleTip(f, tees.back(), first); }
	size_t i = 0;
	for (const auto& [x_line, l] : cooledLines)
	{
		const double y0 = std::min(l.lo - 60, y - 100), y1 = std::max(l.hi + 60, y + 100);
		std::vector<Branch> down = { { y - y0, DOWN, BRANCH_CHILLED } };
		net.main(m, f.level, { x_line + dx, y0, f.row }, { x_line + dx, y1, f.row }, BRANCH_CHILLED, down, down[0].at);
		net.join(m, f.level, net.run(m, f.level, tees[i].tee, { tees[i].end, down[0].end }, BRANCH_CHILLED), down[0].tee, down[0].end);
		++i;
		if (first) { hoses(f.level, f.row, x_line, 0, true, l.rafts, false, f.row - (z(f.level) + ceilingHeight(f.level)) - 42); }
	}
}

void ShardServices::hallSprinklers(Floor& f, const Side& s)
{
	const double y = s.core(HALL_SPRINKLER), h = f.low, x0 = 11950, x1 = 37020;
	const Vec3 out = s.south ? NORTH : SOUTH, in = s.south ? SOUTH : NORTH;
	auto between = [&](double x_0, double x_1, double c0, double c1) { const double a = s.core(c0), b = s.core(c1); return heads(f, x_0, x_1, std::min(a, b), std::max(a, b)); };		// c: y in the northern half
	const std::vector<Spot> row = between(11900, 37000, HALL_SPRINKLER - 1, HALL_SPRINKLER + 1);
	struct To { double x; Vec3 direction; Size size; };
	std::vector<Branch> more;
	Path at;
	auto add = [&](double x, const Vec3& direction, Size size) { more.push_back({ 0, direction, size }); at.push_back({ x, y, h }); return more.size() - 1; };
	const size_t feed = add(X_SPRINKLER, in, MAIN_FIRE), rooms = add(34800, out, BRANCH_FIRE), rear = add(s.south ? 24600 : 30050, out, BRANCH_FIRE);
	const auto second = secondRiser.find(f.level);
	const bool riser = !s.south && second != secondRiser.end(), shard = f.has(s);
	const size_t front = shard ? add(14415, out, BRANCH_FIRE) : 0, beside = shard && f.ground && !s.south ? add(15810, out, BRANCH_FIRE) : 0, to_shard = shard ? add(31112, UP, MAIN_FIRE) : 0, from_riser = riser ? add(FIRE_RISER_2.x, UP, MAIN_FIRE) : 0;
	const size_t west = s.south ? add(12500, SOUTH, BRANCH_FIRE) : add(12300, NORTH, MAIN_FIRE), lobby = s.south ? add(LOBBY_SPRINKLERS, SOUTH, BRANCH_FIRE) : add(36400, NORTH, BRANCH_FIRE);
	sprinklers(f, {}, { { x1, y, h } }, WEST, row, &more, at, -x0, MAIN_FIRE);
	net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, {}, { { X_SPRINKLER, s.core(14500), f.high }, { X_SPRINKLER, s.core(12950), f.high }, { X_SPRINKLER, s.core(12950), h }, more[feed].end }, MAIN_FIRE), more[feed].tee, more[feed].end);
	if (riser)
	{
		const Branch& r = second->second;
		net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, r.tee, { r.end, { r.end.x, y, r.end.z }, more[from_riser].end }, MAIN_FIRE), more[from_riser].tee, more[from_riser].end);
	}
	auto from = [&](size_t i, const Vec3& d, const std::vector<Spot>& spots) { sprinklers(f, more[i].tee, { more[i].end }, d, spots); };
	from(rooms, out, between(31700, 37800, 7000, 12000));
	if (shard) { from(front, out, between(13500, 15200, s.south ? 36000 - SIDE_S.y(0) : SIDE_N.y(0), 12000)); }
	if (beside > 0) { from(beside, out, between(15800, 15820, SIDE_N.y(0), 12000)); }		// on the other side of the exit of stair 1
	if (s.south)
	{
		from(lobby, SOUTH, heads(f, LOBBY_SPRINKLERS - 1, LOBBY_SPRINKLERS + 1, CORE_1.y0, CORE_1.y1));
		from(west, SOUTH, heads(f, 12200, 12400, 18000, 22600));
		// over the hall to the rear bridge
		std::vector<Branch> to_bridge;
		Path place;
		const std::vector<Spot> bridge = heads(f, 29000, 30500, 27500, SIDE_S.y(0));
		if (!bridge.empty()) { to_bridge.push_back({ 0, NORTH, BRANCH_FIRE }); place.push_back({ 30100, 26450, h }); }
		sprinklers(f, more[rear].tee, { more[rear].end, { 24600, 26450, h } }, EAST, heads(f, 25000, 31000, 25500, 27400), &to_bridge, place);
		if (!bridge.empty()) { sprinklers(f, to_bridge[0].tee, { to_bridge[0].end }, NORTH, bridge); }
	}
	else
	{
		from(lobby, NORTH, heads(f, 36900, 37000, 13300, 22700));
		const std::vector<Spot> beside = between(23000, 28000, 9000, 10500);
		std::vector<Branch> to_west;
		Path place;
		if (!beside.empty()) { to_west.push_back({ 0, WEST, BRANCH_FIRE }); place.push_back({ 30050, 10050, h }); }
		sprinklers(f, more[rear].tee, { more[rear].end }, SOUTH, between(29500, 30500, SIDE_N.y(0), 12000), &to_west, place);
		if (!beside.empty()) { sprinklers(f, to_west[0].tee, { to_west[0].end }, WEST, beside); }
		middleSprinklers(f, more[west]);
	}
	if (shard) { shardSprinklers(f, s, more[to_shard]); }
}

// ---- sharp end of the middle shard --------------------------------------------------------------------------------
// The supply air comes from the northern shaft, the extract air goes to the southern one
void ShardServices::middleAir(Floor& f, const Element& from, const Vec3& start, bool supply)
{
	const Medium& m = supply ? SUPPLY : EXTRACT;
	const double y0 = start.y, x = supply ? 13030 : 12900, y1 = supply ? MID_SUPPLY : MID_EXTRACT, leg = SHARD_DUCT.w / 2 + 30;
	std::vector<Branch> branches;
	Path at;
	const std::vector<Spot> beside = supply ? take(f, InCeiling::SUPPLY, [](const Spot& s) { return std::abs(s.y - HALL_AIR) < 1; }) : std::vector<Spot>{};
	for (const Spot& s : beside) { branches.push_back({ 0, UP, ROW }); at.push_back({ s.x, y0, f.duct }); }
	const std::vector<Spot> grille = supply ? std::vector<Spot>{} : take(f, InCeiling::EXTRACT, [&](const Spot& s) { return std::abs(s.y - y0) < 1 && s.x < 25000; });		// in the lounge
	for (const Spot& s : grille) { branches.push_back({ 0, DOWN, { 400, 200 } }); at.push_back({ s.x, y0, f.duct }); }
	line(m, f, from, { start }, WEST, SHARD_DUCT, branches, at, -(x + leg));
	grilles(f, grille, branches);
	for (size_t i = 0; i < beside.size(); ++i)
	{
		const Spot& s = beside[i];
		std::vector<Branch> down = { { 0, DOWN, DROP } };
		line(m, f, branches[i].tee, { branches[i].end, { s.x, y0, f.web } }, SOUTH, ROW, down, { { s.x, s.y, f.web } });
		outlet(f, s, down[0].tee, { down[0].end });
	}
	Path path = { { x + leg, y0, f.duct }, { x, y0, f.duct } };
	Element last;
	path.push_back({ x, y1, f.duct });
	if (f.level != PLANT && (!f.ground || supply))		// on the ground floor the supply air passes the exit of stair 1
	{
		Vec3 end;
		path.push_back({ HALL_WEST + 300, y1, f.duct });
		last = damper(m, f, SHARD_DUCT, net.run(m, f.level, last, path, SHARD_DUCT), { HALL_WEST, y1, f.duct }, WEST, end);
		path = { end };
	}
	branches.clear();
	at.clear();
	if (!supply)
	{
		const std::vector<Spot> spots = take(f, InCeiling::EXTRACT, [](const Spot& s) { return std::abs(s.y - MID_EXTRACT) < 1; });
		for (const Spot& s : spots) { branches.push_back({ 0, DOWN, { 400, 200 } }); at.push_back({ s.x, y1, f.duct }); }
		line(m, f, last, path, WEST, SHARD_DUCT, branches, at);
		grilles(f, spots, branches);
		return;
	}
	std::map<double, std::vector<Spot> > rows;
	for (const Spot& s : take(f, InCeiling::SUPPLY, [](const Spot& s) { return s.x < HALL_WEST && s.y > 13000 && s.y < 23000; })) { rows[s.x].push_back(s); }
	auto in_tip = [](double x) { return x < MID_ZONE.x0; };
	for (const auto& r : rows) { branches.push_back({ 0, UP, in_tip(r.first) ? DROP : ROW }); at.push_back({ in_tip(r.first) ? MID_ZONE.x0 + 250 : r.first, y1, f.duct }); }
	line(m, f, last, path, WEST, SHARD_DUCT, branches, at);
	size_t i = 0;
	for (const auto& [x_row, spots] : rows)
	{
		const Branch& b = branches[i++];
		if (in_tip(x_row)) { outlet(f, spots[0], b.tee, { b.end, { b.end.x, y1, f.web }, { x_row, y1, f.web } }); continue; }
		rowOfOutlets(f, b, x_row, y1, spots);
	}
}

void ShardServices::middleSprinklers(Floor& f, const Branch& from)
{
	const double x = from.end.x, y = MID_SPRINKLER, h = f.low, leg = MAIN_FIRE.w * 0.9;
	sprinklers(f, from.tee, { from.end }, NORTH, heads(f, x - 1, x + 1, 13000, 17000), nullptr, {}, y - leg, MAIN_FIRE);
	const std::vector<Spot> below = heads(f, MID_ZONE.x0, HALL_WEST, y - 1, y + 1);
	std::map<double, std::vector<Spot> > rows;
	for (const Spot& s : heads(f, f.ground ? 9000 : -3000, HALL_WEST, 12000, 24000)) { const double line_x = std::round(s.x / 1500) * 1500; rows[line_x + (column(f.level, line_x, 12000, 24000) ? 800 : line_x == 4500 ? 300 : -300)].push_back(s); }
	std::vector<Branch> more;
	Path at;
	for (const auto& r : rows) { more.push_back({ 0, UP, BRANCH_FIRE }); at.push_back({ r.first, y, h }); }
	if (f.ground) { more.push_back({ 0, SOUTH, BRANCH_FIRE, true }); at.push_back({ 8000, y, h }); }
	sprinklers(f, {}, { { x, y - leg, h }, { x, y, h } }, WEST, below, &more, at, -1e9, MAIN_FIRE);
	size_t i = 0;
	for (const auto& [x_row, spots] : rows)
	{
		const Branch& b = more[i++];
		double y0 = y - 100, y1 = y + 100;
		for (const Spot& s : spots) { y0 = std::min(y0, s.y - 60); y1 = std::max(y1, s.y + 60); }
		const bool to_tip = !f.ground && i == 1;		// the first one is next to the sharp edge
		if (to_tip) { y1 = std::max(y1, 19100.0 + 60); }
		std::vector<Branch> down = { { 0, DOWN, BRANCH_FIRE } };
		Path places = { { x_row, y, f.row } };
		if (to_tip) { down.push_back({ 0, UP, BRANCH_FIRE }); places.push_back({ x_row, 19100, f.row }); }
		sprinklers(f, {}, { { x_row, y0, f.row } }, NORTH, spots, &down, places, y1);
		net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, b.tee, { b.end, down[0].end }, BRANCH_FIRE), down[0].tee, down[0].end);
		if (!to_tip) { continue; }
		std::vector<Spot> tip = heads(f, -1e5, MID_ZONE.x0, 12000, 24000);
		std::sort(tip.begin(), tip.end(), [](const Spot& p, const Spot& q) { return p.x > q.x; });
		const Spot last = tip.back();
		tip.pop_back();
		const double x_last = -7850, y_last = 18400;		// behind the column
		std::vector<Branch> to_last = { { 0, SOUTH, HEAD } };
		sprinklers(f, down[1].tee, { down[1].end, { x_row, 19100, f.row + 100 }, { -2500, 19100, f.row + 100 }, { -2500, 19100, f.row } }, WEST, tip, &to_last, { { x_last, 19100, f.row } });
		net.device(FIRE_WATER, f.level, sprinkler(), frameAt(last.x, last.y, last.z), pipe(FIRE_WATER, f, to_last[0].tee, { to_last[0].end, { x_last, y_last, f.row }, { last.x, y_last, f.row }, { last.x, last.y, f.row }, { last.x, last.y, last.z } }, HEAD), { last.x, last.y, last.z });
	}
	if (f.ground) { middleStair(f, more.back()); }
}

// On the ground floor the pipes pass on both sides of the opening above the main stair
void ShardServices::middleStair(Floor& f, const Branch& from)
{
	const double h = f.low, leg = BRANCH_FIRE.w * 0.9, x = from.end.x;
	sprinklers(f, from.tee, { from.end2 }, NORTH, heads(f, 7000, 8200, 17000, 19000), nullptr, {}, 20850 - leg);
	sprinklers(f, {}, { { x, 20850 - leg, h }, { x, 20850, h } }, WEST, heads(f, 2000, 7000, 20000, 22000));
	const double x_tip = -600, y_tip = 18450;
	sprinklers(f, from.tee, { from.end, { x, 15150, h } }, WEST, heads(f, 2000, 7000, 14000, 16000), nullptr, {}, -(x_tip + leg));
	std::vector<Branch> tip = { { 0, WEST, BRANCH_FIRE } };
	sprinklers(f, {}, { { x_tip + leg, 15150, h }, { x_tip, 15150, h } }, NORTH, heads(f, -1600, -800, 15000, 21000), &tip, { { x_tip, y_tip, h } });
	sprinklers(f, tip[0].tee, { tip[0].end }, WEST, heads(f, -1e5, -3000, 12000, 24000));
}

// The rafts in front of the lower ceiling
void ShardServices::middleTip(Floor& f, const Branch& from, bool first)
{
	const Medium& m = first ? CHILLED : CHILLED_RETURN;
	static std::vector<CooledLine> lines;
	if (first)
	{
		lines.clear();
		for (double x : { -5250.0, -8250.0 }) { const CooledLine l = cool(f, x, 17300, 18200, [](const CooledRaft& r) { return r.x < MID_ZONE.x0 && r.y > 15000 && r.y < 21000; }); if (!l.empty()) { lines.push_back(l); } }
	}
	const double y = from.end.y, y_down = MID_CHILLED + 120;
	std::vector<Branch> tees;
	Path at;
	for (const CooledLine& l : lines) { tees.push_back({ 0, first ? NORTH : UP, BRANCH_CHILLED }); at.push_back({ l.at + (first ? -40 : 40), y, f.row }); }
	line(m, f, from.tee, { from.end, { from.end.x, y, f.row } }, WEST, BRANCH_CHILLED, tees, at);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const double x = at[i].x, end = lines[i].hi + 60;
		if (first) { pipe(m, f, tees[i].tee, { tees[i].end, { x, end, f.row } }, BRANCH_CHILLED); hoses(f.level, f.row, lines[i].at, 0, true, lines[i].rafts, false, OVER_DUCT - 42); }
		else { pipe(m, f, tees[i].tee, { tees[i].end, { x, y, f.row + 100 }, { x, y_down, f.row + 100 }, { x, y_down, f.row }, { x, end, f.row } }, BRANCH_CHILLED); }
	}
}

// ---- outer shards -------------------------------------------------------------------------------------------------
void ShardServices::shardAir(Floor& f, const Side& s, const Element& from, const Vec3& start, bool supply)
{
	const Medium& m = supply ? SUPPLY : EXTRACT;
	const double y = s.y(supply ? s.supply() : s.extract()), x = start.x;
	std::vector<Branch> branches;
	Path at;
	const Path path = { start, { x, y, f.duct } };
	auto here = [&](const Spot& p) { return s.d(p.y) > 0; };
	if (!supply)
	{
		const std::vector<Spot> spots = take(f, InCeiling::EXTRACT, [&](const Spot& p) { return here(p) && std::abs(p.y - y) < 1; });
		for (const Spot& p : spots) { branches.push_back({ 0, DOWN, { 400, 200 } }); at.push_back({ p.x, y, f.duct }); }
		line(m, f, from, path, WEST, SHARD_DUCT, branches, at);
		grilles(f, spots, branches);
		return;
	}
	const std::vector<Spot> in_wing = s.south ? std::vector<Spot>{} : take(f, InCeiling::SUPPLY, [&](const Spot& p) { return here(p) && p.x > REAR; });
	const std::vector<Spot> tip = take(f, InCeiling::SUPPLY, [&](const Spot& p) { return here(p) && p.x < (s.south ? 12000 : 9000); });
	std::map<double, std::vector<Spot> > rows;
	for (const Spot& p : take(f, InCeiling::SUPPLY, here)) { rows[p.x].push_back(p); }
	double x_last = -1e9;
	for (const auto& r : rows) { branches.push_back({ 0, UP, ROW }); at.push_back({ r.first, y, f.duct }); x_last = std::max(x_last, r.first); }
	const double x_tip = s.south ? 13500 : 10500;		// the duct to the sharp edge begins here
	if (s.south) { branches.push_back({ 0, UP, ROW }); at.push_back({ x_tip, y, f.duct }); }
	if (x_last > x)			// the main also leads to the wing
	{
		branches.push_back({ 0, SOUTH, SHARD_DUCT });
		at.push_back({ x, y, f.duct });
		line(m, f, {}, { { x_last + 200, y, f.duct } }, WEST, SHARD_DUCT, branches, at);
		net.join(m, f.level, net.run(m, f.level, from, { start, branches.back().end }, SHARD_DUCT), branches.back().tee, branches.back().end);
	}
	else { line(m, f, from, path, WEST, SHARD_DUCT, branches, at); }
	auto to_tip = [&](const Element& tee, const Path& way)
	{
		std::vector<Branch> down;
		Path places;
		for (const Spot& p : tip) { down.push_back({ 0, DOWN, DROP }); places.push_back({ p.x, p.y, f.web }); }
		line(m, f, tee, way, WEST, ROW, down, places);
		for (size_t i = 0; i < tip.size(); ++i) { outlet(f, tip[i], down[i].tee, { down[i].end }); }
	};
	size_t i = 0;
	for (const auto& [x_row, spots] : rows)
	{
		std::vector<Branch> more;
		Path places;
		const bool tip_here = !s.south && x_row == x_tip, wing_here = !in_wing.empty() && x_row == 28500;
		if (tip_here) { more.push_back({ 0, WEST, ROW }); places.push_back({ x_row, s.y(TIP_AIR), f.web }); }
		if (wing_here) { more.push_back({ 0, EAST, ROW }); places.push_back({ x_row, WING_AIR, f.web }); }
		rowOfOutlets(f, branches[i++], x_row, y, spots, &more, places);
		if (tip_here) { to_tip(more[0].tee, { more[0].end }); }
		if (!wing_here) { continue; }
		// in the wing: down to ducts along y below the beams
		std::map<double, std::vector<Spot> > arms;
		for (const Spot& p : in_wing) { arms[p.x].push_back(p); }
		std::vector<Branch> down;
		places.clear();
		for (const auto& arm : arms) { down.push_back({ 0, DOWN, DROP }); places.push_back({ arm.first, WING_AIR, f.web }); }
		line(m, f, more.back().tee, { more.back().end }, EAST, ROW, down, places);
		size_t k = 0;
		for (const auto& [x_arm, list] : arms)
		{
			double y0 = WING_AIR - 150, y1 = WING_AIR + 150;
			for (const Spot& p : list) { y0 = std::min(y0, p.y - 140); y1 = std::max(y1, p.y + 140); }
			std::vector<Branch> b = { { WING_AIR - y0, UP, DROP } };
			for (const Spot& p : list) { b.push_back({ p.y - y0, DOWN, DROP }); }
			net.main(m, f.level, { x_arm, y0, f.arm }, { x_arm, y1, f.arm }, DROP, b, b[0].at);
			net.join(m, f.level, net.run(m, f.level, down[k].tee, { down[k].end, b[0].end }, DROP), b[0].tee, b[0].end);
			for (size_t n = 0; n < list.size(); ++n) { outlet(f, list[n], b[n + 1].tee, { b[n + 1].end }); }
			++k;
		}
	}
	if (s.south) { to_tip(branches[rows.size()].tee, { branches[rows.size()].end, { x_tip, y, f.web } }); }
}

// From the hall above the lower ceiling to the mains in the shard. In the south below the ducts
ShardServices::Path ShardServices::toShard(const Floor& f, const Side& s, const Branch& from, double y) const
{
	const double x = from.end.x;
	if (!s.south) { return { from.end, { x, from.end.y, f.main }, { x, y, f.main } }; }
	return { from.end, { x, from.end.y, f.main }, { x, 23800, f.main }, { x, 23800, f.low }, { x, y, f.low }, { x, y, f.main } };
}

void ShardServices::shardChilled(Floor& f, const Side& s, const Branch& from, bool first)
{
	const Medium& m = first ? CHILLED : CHILLED_RETURN;
	static std::vector<CooledLine> lines, tip;
	const double d_tip = 940;			// the lines begin behind the pipes along the crack
	if (first)
	{
		lines.clear();
		tip.clear();
		auto here = [&](const CooledRaft& r) { return s.d(r.y) > 0; };
		for (double x = s.south ? 14250 : 9750; x < 45500; x += x == 27750 && !s.south ? 1500 : 3000)
		{
			const CooledLine l = cool(f, x, s.south ? s.y(ZONE + 100) : -1e5, s.south ? 1e5 : s.y(ZONE + 100), [&](const CooledRaft& r) { return here(r) && r.x > s.start(); });
			if (!l.empty()) { lines.push_back(l); }
		}
		for (double x : s.south ? std::vector<double>{ 11250, 8250, 5250 } : std::vector<double>{ 6750, 3750, 750 })
		{
			const CooledLine l = cool(f, x, s.south ? s.y(d_tip + 60) : -1e5, s.south ? 1e5 : s.y(d_tip + 60), [&](const CooledRaft& r) { return here(r) && r.x < s.start(); });
			if (!l.empty()) { tip.push_back(l); }
		}
	}
	const Vec3 off = f.ground ? DOWN : UP;		// the branches leave the mains
	const double y = s.y(first ? D_CHILLED : D_RETURN), dx = first ? -40 : 40, x_tip = s.south ? (first ? 13060 : 12960) : (first ? 8560 : 8460);
	std::vector<Branch> tees;
	Path at;
	double x_last = from.end.x;
	for (const CooledLine& l : lines) { tees.push_back({ 0, off, BRANCH_CHILLED }); at.push_back({ l.at + dx, y, f.main }); x_last = std::max(x_last, l.at + dx); }
	if (!tip.empty()) { tees.push_back({ 0, off, BRANCH_CHILLED }); at.push_back({ x_tip, y, f.main }); }
	if (s.south)
	{
		tees.push_back({ 0, DOWN, MAIN_CHILLED });
		at.push_back({ from.end.x, y, f.main });
		line(m, f, {}, { { x_last + 100, y, f.main } }, WEST, MAIN_CHILLED, tees, at);
		Path path = toShard(f, s, from, y);
		path.back() = tees.back().end;
		net.join(m, f.level, net.run(m, f.level, from.tee, path, MAIN_CHILLED), tees.back().tee, tees.back().end);
	}
	else { line(m, f, from.tee, toShard(f, s, from, y), WEST, MAIN_CHILLED, tees, at); }
	auto end = [&](const CooledLine& l) { return s.south ? l.hi + 60 : l.lo - 60; };
	for (size_t i = 0; i < lines.size(); ++i)
	{
		pipe(m, f, tees[i].tee, { tees[i].end, { at[i].x, y, f.branch }, { at[i].x, end(lines[i]), f.branch } }, BRANCH_CHILLED);
		if (first) { hoses(f.level, f.branch, lines[i].at, 0, true, lines[i].rafts, false, BRANCH_PIPE - 42); }
	}
	if (tip.empty()) { return; }
	// along the crack to the sharp edge. The lines pass above the other pipes there
	const double y_tip = s.y(first ? 640 : 730);
	const Branch start = tees[lines.size()];
	tees.clear();
	at.clear();
	for (const CooledLine& l : tip) { tees.push_back({ 0, UP, BRANCH_CHILLED }); at.push_back({ l.at + dx, y_tip, f.branch }); }
	line(m, f, start.tee, { start.end, { x_tip, y, f.branch }, { x_tip, y_tip, f.branch } }, WEST, BRANCH_CHILLED, tees, at);
	for (size_t i = 0; i < tip.size(); ++i)
	{
		const double x = at[i].x;
		pipe(m, f, tees[i].tee, { tees[i].end, { x, y_tip, f.cross }, { x, s.y(d_tip), f.cross }, { x, s.y(d_tip), f.branch }, { x, end(tip[i]), f.branch } }, BRANCH_CHILLED);
		if (first) { hoses(f.level, f.branch, tip[i].at, 0, true, tip[i].rafts, false, BRANCH_PIPE - 42); }
	}
}

void ShardServices::shardSprinklers(Floor& f, const Side& s, const Branch& from)
{
	const Vec3 out = s.south ? NORTH : SOUTH, off = f.ground ? DOWN : UP;
	const double y = s.y(D_SPRINKLER), x_tip = s.south ? 12850 : 8350, x_wing = 30850;
	auto here = [&](double x0, double x1, double d0, double d1) { return take(f, InCeiling::SPRINKLER, [=](const Spot& p) { return p.x > x0 && p.x < x1 && s.d(p.y) > d0 && s.d(p.y) < d1; }); };
	const std::vector<Spot> in_wing = s.south ? std::vector<Spot>{} : here(REAR, 1e5, 0, 1e5);
	const std::vector<Spot> zone = here(s.start(), 1e5, D_HEADS - 1, D_HEADS + 1);
	auto grouped = [&](const std::vector<Spot>& spots)
	{
		std::map<double, std::vector<Spot> > rows;
		for (const Spot& p : spots)
		{
			const double x = std::round(p.x / 1500) * 1500;
			rows[x == REAR || x == 28500 ? x + 300 : x - (column(f.level, x, std::min(s.y(0), s.y(12000)), std::max(s.y(0), s.y(12000))) ? 470 : 300)].push_back(p);
		}
		return rows;
	};
	const auto rows = grouped(here(s.start(), 1e5, ZONE, 1e5)), tip = grouped(here(-1e5, s.start(), 0, 1e5));
	std::vector<Branch> tees;
	Path at;
	double x_last = from.end.x;
	auto add = [&](double x, const Vec3& direction, Size size) { tees.push_back({ 0, direction, size }); at.push_back({ x, y, f.main }); x_last = std::max(x_last, x); };
	for (const auto& r : rows) { add(r.first, off, BRANCH_FIRE); }
	for (const Spot& p : zone) { add(p.x - (column(f.level, p.x, std::min(y, p.y), std::max(y, p.y)) ? 380 : 0), DOWN, HEAD); }
	add(x_tip, off, BRANCH_FIRE);
	if (!in_wing.empty()) { add(x_wing, DOWN, WING_FIRE); }
	if (s.south)
	{
		add(from.end.x, DOWN, MAIN_FIRE);
		line(FIRE_WATER, f, {}, { { x_last + 100, y, f.main } }, WEST, MAIN_FIRE, tees, at);
		Path path = toShard(f, s, from, y);
		path.back() = tees.back().end;
		net.join(FIRE_WATER, f.level, net.run(FIRE_WATER, f.level, from.tee, path, MAIN_FIRE), tees.back().tee, tees.back().end);
	}
	else { line(FIRE_WATER, f, from.tee, toShard(f, s, from, y), WEST, MAIN_FIRE, tees, at); }
	size_t i = 0;
	for (const auto& [x, spots] : rows)
	{
		const Branch& b = tees[i++];
		sprinklers(f, b.tee, { b.end, { x, y, f.branch } }, out, spots);
	}
	for (const Spot& p : zone)
	{
		const Branch& b = tees[i++];
		net.device(FIRE_WATER, f.level, sprinkler(), frameAt(p.x, p.y, p.z), pipe(FIRE_WATER, f, b.tee, { b.end, { b.end.x, y, f.low }, { b.end.x, p.y, f.low }, { p.x, p.y, f.low }, { p.x, p.y, p.z } }, HEAD), { p.x, p.y, p.z });
	}
	// along the crack to the sharp edge
	const double y_tip = s.y(830);
	std::vector<Branch> to_heads;
	Path places;
	for (const auto& r : tip) { to_heads.push_back({ 0, out, BRANCH_FIRE }); places.push_back({ r.first, y_tip, f.branch }); }
	line(FIRE_WATER, f, tees[i].tee, { tees[i].end, { x_tip, y, f.branch }, { x_tip, y_tip, f.branch } }, WEST, BRANCH_FIRE, to_heads, places);
	size_t k = 0;
	for (const auto& r : tip) { sprinklers(f, to_heads[k].tee, { to_heads[k].end }, out, r.second); ++k; }
	if (in_wing.empty()) { return; }
	// northern wing: a pipe along x with rows on both sides
	const Branch& b = tees[i + 1];
	const double y_wing = -3300;
	std::map<double, std::vector<Spot> > lines;
	for (const Spot& p : in_wing) { lines[p.x].push_back(p); }
	std::vector<Branch> both;
	places.clear();
	for (const auto& l : lines) { both.push_back({ 0, SOUTH, BRANCH_FIRE, true }); places.push_back({ l.first, y_wing, f.low }); }
	line(FIRE_WATER, f, b.tee, { b.end, { x_wing, y, f.low }, { x_wing, y_wing, f.low } }, EAST, WING_FIRE, both, places);
	k = 0;
	for (const auto& [x, spots] : lines)
	{
		std::vector<Spot> north, south;
		for (const Spot& p : spots) { (p.y > y_wing ? north : south).push_back(p); }
		const Branch& c = both[k++];
		if (!south.empty()) { sprinklers(f, c.tee, { c.end }, SOUTH, south); }
		if (!north.empty()) { sprinklers(f, c.tee, { c.end2 }, NORTH, north); }
	}
}

// ---- electrical ---------------------------------------------------------------------------------------------------
Element ShardServices::tray(const Floor& f, const Path& path)
{
	std::vector<Branch> none;
	const double step = 32, half = TRAY.w / 2;
	auto vertical = [](const Vec3& d) { return std::abs(d.z) > 0.5; };
	Element last;
	for (size_t i = 0; i + 1 < path.size(); ++i)
	{
		const Vec3 d = normalized(path[i + 1] - path[i]);
		Vec3 p = path[i], q = path[i + 1];
		Vec3 on = p;
		if (i > 0)
		{
			const Vec3 before = normalized(path[i] - path[i - 1]);
			if (vertical(d)) { p = p - d * 30; on = path[i] - before * step; }
			else { p = p + d * (vertical(before) ? step : half + 2); }
		}
		if (i + 2 < path.size())
		{
			const Vec3 next = normalized(path[i + 2] - path[i + 1]);
			q = vertical(next) ? q - d * step : q + d * (vertical(d) ? 30 : half);
		}
		const Vec3 along = vertical(d) && i > 0 ? normalized(path[i] - path[i - 1]) : Vec3{ 0, 1, 0 };
		const Element e = net.main(CABLES, f.level, p, q, vertical(d) && std::abs(along.x) > 0.5 ? Size{ TRAY.h, TRAY.w } : TRAY, none, 0);
		if (i == 0) { net.plant(CABLES, e); }
		else { net.attach(CABLES, f.level, on, e); }
		last = e;
	}
	return last;
}

void ShardServices::trays(Floor& f)
{
	std::vector<Branch> none;
	auto room = [&](double x, double y) { return Vec3{ x, y, f.over }; };
	auto below = [&](double x, double y) { return Vec3{ x, y, z(f.level) + trayHeight(f.level) }; };
	auto main = [&](const Vec3& from, const Vec3& to) { return net.main(CABLES, f.level, from, to, TRAY, none, 0); };
	// north: from the data room over the ducts and the rear bridge
	{
		const double y = 12200, x = 29535, y_main = SIDE_N.y(D_TRAY);
		Path path = { room(26600, 14600), room(26600, y), room(x, y) };
		if (f.has(SIDE_N)) { for (const Vec3& p : { Vec3{ x, y, f.duct }, Vec3{ x, 9000, f.duct }, Vec3{ x, 9000, f.low }, Vec3{ x, y_main + TRAY.w / 2 + 34, f.low }, Vec3{ x, y_main + TRAY.w / 2 + 34, f.duct + 30 } }) { path.push_back(p); } }
		const Element last = tray(f, path);
		if (f.has(SIDE_N))
		{
			main({ 29800, y_main, f.duct }, { 8900, y_main, f.duct });
			net.attach(CABLES, f.level, { x, y_main, f.duct }, last, {}, true);
		}
	}
	// south: from the electrical room around stair 1, over the front bridge and below the extract air
	{
		const double y = 23800, x = TRAY_X, x_west = 12900, y_over = 23400, y_main = SIDE_S.y(D_TRAY);
		Path path = { below(15500, 15100), below(x_west, 15100), below(x_west, y_over), below(x, y_over), below(x, y) };
		if (f.has(SIDE_S)) { for (const Vec3& p : { Vec3{ x, y, f.low }, Vec3{ x, y_main - TRAY.w / 2 - 34, f.low }, Vec3{ x, y_main - TRAY.w / 2 - 34, f.duct + 30 } }) { path.push_back(p); } }
		const Element last = tray(f, path);
		if (f.has(SIDE_S))
		{
			main({ 13800, y_main, f.duct }, { 29900, y_main, f.duct });
			net.attach(CABLES, f.level, { x, y_main, f.duct }, last, {}, true);
		}
	}
	// west: to the sharp end of the middle shard
	{
		const double x = 12050, x_down = 11700, y_end = MID_TRAY;
		tray(f, { below(15500, 14600), below(x, 14600), below(x, y_end), below(x_down, y_end), { x_down, y_end, f.duct }, { f.ground ? 8300.0 : -3600.0, y_end, f.duct } });
	}
}

void ShardServices::electrical(Floor& f)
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
		const double c = std::min(s.y, 36000 - s.y);
		const bool row = std::abs(SIDE_N.d(s.y) - D_HEADS) < 1 || std::abs(SIDE_S.d(s.y) - D_HEADS) < 1 || std::abs(c - HALL_SPRINKLER) < 1 || std::abs(s.y - MID_SPRINKLER) < 1 || std::abs(s.x - 36965) < 1 || (std::abs(s.x - LOBBY_SPRINKLERS) < 1 && s.y < CORE_1.y1);
		if (s.type == InCeiling::SPRINKLER && row && s.x > 9000 && s.x < (f.level == PLANT ? 23000 : 36000)) { device(f.level, Flow::FIRE_ALARM, i++ % 3 == 2 ? speaker : detector, frameAt(s.x + 600, s.y, s.z)); }
	}
	doors(f.level);
	distributionRooms(f.level, 16050);
}

// Escape signs and call points at the doors of the stairs and of their vestibules
void ShardServices::doors(int level)
{
	const double zf = z(level);
	PartDef *sign = exitSign(), *call = callPoint();
	const Frame west = { { CORE_1.x0, 0, zf }, { 0, -1, 0 }, { 1, 0, 0 }, UP }, north = { { 0, CORE_1.y1, zf }, { -1, 0, 0 }, { 0, -1, 0 }, UP };
	device(level, Flow::LIGHTING, sign, west.at(-STAIR_1_DOOR, 0, 2300));
	device(level, Flow::FIRE_ALARM, call, west.at(-STAIR_1_DOOR + 700, 0, 1200));
	device(level, Flow::LIGHTING, sign, north.at(-STAIR_2_DOOR, 0, 2300));
	device(level, Flow::FIRE_ALARM, call, north.at(-STAIR_2_DOOR + 700, 0, 1200));
}

// Hose reels on a wet riser, with a valve for the fire brigade, in front of stair 2
void ShardServices::hoseReels()
{
	const Pt p = WET_RISER_1;
	const double wall = CORE_1.y1, z0 = z(B2) + 2750 + WET_RISER_SIZE * 0.9;
	std::vector<Branch> branches;
	for (int level = L1; level <= L24; ++level) { branches.push_back({ z(level) + 1150 - z0, NORTH, { 42.4 } }); }
	net.main(HYDRANTS, PLANT, { p.x, p.y, z0 }, { p.x, p.y, z(L24) + 2000 }, { WET_RISER_SIZE }, branches, 0);
	for (int level = L1; level <= L24; ++level)
	{
		const Branch& b = branches[level - L1];
		const Vec3 end = { p.x, wall, b.end.z };
		const Element reel = device(level, Flow::SPRINKLER, hoseReel(), { { p.x + 270, wall, b.end.z }, { -1, 0, 0 }, { 0, -1, 0 }, UP });
		net.join(HYDRANTS, level, net.run(HYDRANTS, level, b.tee, { b.end, end }, { 42.4 }), reel, end);
	}
}

void ShardServices::build()
{
	risers();
	for (int level = L1; level <= L23; ++level)
	{
		floor(level);
		sanitary(level, outlets.at({ &COLD_WATER, level }));
	}
	sanitary(B1, outlets.at({ &COLD_WATER, B1 }));
	hoseReels();
	highestStorey();
	roof();
	basementPipes();
	basementSprinklers();
	electricalPlant();
	openings();
	checkSprinklers();
	std::cout << "Ceiling rafts: " << raftsCooled << " with chilled water, " << raftsPlain << " without. Devices without a connection: " << unserved << "\n";
	net.finish(std::cout, true);
}

void buildServices(GlassShards& t)
{
	ShardServices(t).build();
}
