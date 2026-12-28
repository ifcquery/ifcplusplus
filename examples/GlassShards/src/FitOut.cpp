#include "FitOut.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

// Office floors, and what all floors have in common

namespace
{
	double lineY(const Pt& p, const Pt& q, double x) { return p.y + (q.y - p.y) * (x - p.x) / (q.x - p.x); }
	// the wings with their upper and lower side extended behind the glass of the shard
	Polygon longWing(bool south)
	{
		const double x = 20000;
		if (south) { return { { x, WING_S[0].y }, WING_S[1], WING_S[2], { x, lineY(WING_S[3], WING_S[2], x) } }; }
		return { { x, lineY(WING_N[0], WING_N[1], x) }, WING_N[1], WING_N[2], { x, lineY(WING_N[3], WING_N[2], x) } };
	}
	const double RAFT_EDGE = 700;		// ceiling rafts begin here behind the glass: FACADE_GAP + STRIP
	const double TOP_HEIGHT = 2300;		// lower edge of the frosted signs

	bool overlap(const Polygon& p, const Polygon& q)		// of convex polygons
	{
		for (const Polygon* a : { &p, &q })
		{
			const Polygon& b = a == &p ? q : p;
			for (size_t i = 0; i < a->size(); ++i)
			{
				const Pt &u = (*a)[i], &v = (*a)[(i + 1) % a->size()];
				const bool ccw = signedArea(*a) > 0;
				if (std::all_of(b.begin(), b.end(), [&](const Pt& w) { const double side = (v.x - u.x) * (w.y - u.y) - (v.y - u.y) * (w.x - u.x); return ccw ? side <= 0 : side >= 0; })) { return false; }
			}
		}
		return true;
	}
}

// ---- rooms --------------------------------------------------------------------------------------------------------
Polygon FitOut::limit(Part part, double distance)
{
	switch (part)
	{
	case NORTHERN: return offsetPolygon(NORTH_SHARD.outline, { distance });
	case MIDDLE_PART: return offsetPolygon(MIDDLE.outline, { distance });
	case SOUTHERN: return offsetPolygon(SOUTH_SHARD.outline, { distance });
	default: return clip(offsetPolygon(longWing(part == WING_SOUTH), { distance }), { REAR - distance, 0 }, { REAR - distance, -1000 }, true);
	}
}

std::vector<Polygon> FitOut::parts(int level, double distance) const
{
	std::vector<Polygon> p = { limit(MIDDLE_PART, distance) };
	if (level < NORTH_SHARD.top) { p.push_back(limit(NORTHERN, distance)); }
	if (level < SOUTH_SHARD.top) { p.push_back(limit(SOUTHERN, distance)); }
	if (level < WING_N_ROOF) { p.push_back(limit(WING_NORTH, distance)); }
	if (level < WING_S_ROOF) { p.push_back(limit(WING_SOUTH, distance)); }
	for (const Side& s : { SIDE_N, SIDE_S }) { if (level < s.top()) { for (bool rear : { false, true }) { p.push_back(bridge(s, rear, distance, distance)); } } }
	return p;
}

Polygon FitOut::between(const Side& s, double x0, double x1, double distance, double d0)
{
	const double slope = 12000 / 52650.0, behind = distance * std::hypot(1, slope), y = s.y(d0);
	const Pt p = { x0, s.core(lowerEdge(x0) + behind) }, q = { x1, s.core(lowerEdge(x1) + behind) };
	return s.south ? Polygon{ p, q, { x1, y }, { x0, y } } : Polygon{ { x0, y }, { x1, y }, q, p };
}

std::vector<Region> FitOut::inside(const Polygon& limit, const std::vector<Rect>& rects, const std::vector<Rect>& voids) const
{
	// only what is near the area, so that no void lies outside of its outline
	const Rect b = bounds(limit);
	auto within = [&](const std::vector<Rect>& all)
	{
		std::vector<Rect> result;
		for (const Rect& r : all)
		{
			const Rect q = { std::max(r.x0, b.x0 - 10), std::max(r.y0, b.y0 - 10), std::min(r.x1, b.x1 + 10), std::min(r.y1, b.y1 + 10) };
			if (q.x1 > q.x0 && q.y1 > q.y0) { result.push_back(q); }
		}
		return result;
	};
	std::vector<Region> regions = rectRegion(within(rects), within(voids));
	for (Region& r : regions)
	{
		if (r.outline.size() == 4) { r.outline = clipRect(limit, bounds(r.outline)); continue; }
		for (size_t i = 0; i < limit.size(); ++i) { r.outline = clip(r.outline, limit[i], limit[(i + 1) % limit.size()], true); }
	}
	for (Region& r : regions) { r.voids.erase(std::remove_if(r.voids.begin(), r.voids.end(), [&](const Polygon& v) { return std::none_of(v.begin(), v.end(), [&](const Pt& p) { return contains(r.outline, p.x, p.y); }); }), r.voids.end()); }
	regions.erase(std::remove_if(regions.begin(), regions.end(), [](const Region& r) { return r.outline.size() < 3 || std::abs(signedArea(r.outline)) < 5e5; }), regions.end());
	return regions;
}

void FitOut::openRoom(int level, Part part, const std::string& name, const std::string& use, int persons, const std::vector<Rect>& rects, double height, bool public_area)
{
	const std::vector<Region> regions = inside(limit(part, 300), rects, closed[level]);
	double total = 0;
	for (const Region& r : regions) { total += std::abs(signedArea(r.outline)); }
	for (const Region& r : regions) { room(level, name, use, r, static_cast<int>(std::lround(persons * std::abs(signedArea(r.outline)) / total)), height, public_area); }
}

void FitOut::coreRooms(int level)
{
	const bool plant = level == PLANT;
	const double to_slab = plant ? CORE_TOP : level == B2 ? 3500 : level == B1 ? 3650 : t.steel(level + 1) - z(level);
	closed[level].push_back({ CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 });
	room(level, "Lift lobby", "Circulation", Rect{ 19250, 13100, 22450, 22900 }, 0, 0, level == L1 || level == L2 || level == L18 || plant);
	room(level, "Stair 1", "Escape stair", Rect{ 13700, 16300, 16450, 22300 }, 0, to_slab);
	room(level, "Stair 2", "Escape stair", Rect{ 25250, 16300, 28000, 22300 }, 0, to_slab);
	room(level, "Electrical room", "Technical room", Rect{ 13700, 13700, 16450, 16050 }, 0, to_slab);
	room(level, "Data room", "Technical room", Rect{ 25250, 13700, 28000, 16050 }, 0, to_slab);
	room(level, "Air shaft north", "Shaft", Rect{ 28250, 13700, 31300, 16600 }, 0, to_slab);
	room(level, "Pipe shaft", "Shaft", Rect{ 28250, 16850, 31300, 19150 }, 0, to_slab);
	room(level, "Air shaft south", "Shaft", Rect{ 28250, 19400, 31300, 22300 }, 0, to_slab);
	later.push_back([=]
	{
		solidFloor(level, { rect(19250, 13700, 22450, 22300), {} }, "Terrazzo", "terrazzo");
		solidFloor(level, { rect(13700, 13700, 16450, 16050), {} }, "Screed", "screed");
		solidFloor(level, { rect(25250, 13700, 28000, 16050), {} }, "Screed", "screed");
		if (level == B2)
		{
			// in front of the lowest flight of the stairs and beside it
			solidFloor(level, { { { 13705, 16305 }, { 16445, 16305 }, { 16445, 22295 }, { 15015, 22295 }, { 15015, 17615 }, { 13705, 17615 } }, {} }, "Screed", "screed");
			solidFloor(level, { { { 27995, 22295 }, { 25255, 22295 }, { 25255, 16305 }, { 26685, 16305 }, { 26685, 20985 }, { 27995, 20985 } }, {} }, "Screed", "screed");
		}
		if (level < L1) { return; }
		const double h = level == L1 ? 3000 : 2700;
		liftLobby(level, h);
		for (const Pt& p : lobbySprinklers()) { t.devices.push_back({ level, InCeiling::SPRINKLER, p.x, p.y, h }); }
	});
}

// ---- walls --------------------------------------------------------------------------------------------------------
const std::vector<FacadeEdge>& FitOut::edges(int level)
{
	std::vector<FacadeEdge>& e = facades[level];
	if (e.empty()) { for (const Polygon& outline : level < L1 ? std::vector<Polygon>{ BASEMENT } : t.storeyEdges(level)) { for (const FacadeEdge& edge : facadeEdges(outline)) { e.push_back(edge); } } }
	return e;
}

const FacadeEdge& FitOut::facadeAt(int level, const Pt& from, const Vec3& direction)
{
	const FacadeEdge* best = nullptr;
	double nearest = 1e9;
	for (const FacadeEdge& e : edges(level))
	{
		const double slope = dot(direction, e.f.y);
		if (slope > -1e-3) { continue; }		// not towards this wall
		const Vec3 p = { from.x - e.f.o.x, from.y - e.f.o.y, 0 };
		const double s = -dot(p, e.f.y) / slope, x = dot(p + direction * s, e.f.x);
		if (s > 0 && s < nearest && x > -1 && x < e.length + 1) { nearest = s; best = &e; }
	}
	if (!best) { throw std::runtime_error(fmt("no glass wall on %s from %.0f, %.0f", t.levelName(level).c_str(), from.x, from.y)); }
	return *best;
}

Pt FitOut::meet(const FacadeEdge& facade, const Pt& from, const Vec3& direction, double distance)
{
	const Vec3 p = { from.x - facade.f.o.x, from.y - facade.f.o.y, 0 };
	const double s = (distance - dot(p, facade.f.y)) / dot(direction, facade.f.y);
	return { from.x + direction.x * s, from.y + direction.y * s };
}

double FitOut::jointNear(const FacadeEdge& facade, double x, int more)
{
	int best = 1;
	auto at = [&](int k) { return facade.f.point({ facade.mullion(k), WALL_END, 0 }).x; };
	for (int k = 1; k < facade.units(); ++k) { if (std::abs(at(k) - x) < std::abs(at(best) - x)) { best = k; } }
	return at(best + (facade.f.x.x > 0 ? more : -more));
}

void FitOut::wallToGlass(int level, const Pt& from, const Vec3& direction, WallType type, const std::vector<DoorAt>& doors, double height)
{
	const FacadeEdge& facade = facadeAt(level, from, direction);
	const Pt to = meet(facade, from, direction);
	const Cut cut = { { to.x, to.y, 0 }, -facade.f.y };
	wall(level, from, to, type, doors, height, std::abs(dot(direction, facade.f.x)) > 0.002 ? &cut : nullptr);
	connection(level, facade, to, height > 0 ? height : ceilingHeight(level) - 2);
}

void FitOut::connection(int level, const FacadeEdge& facade, const Pt& end, double height)
{
	const double s = dot(Vec3{ end.x, end.y, 0 } - facade.f.o, facade.f.x);
	double axis = 1e9;
	for (int k = 0; k <= facade.units(); ++k) { if (std::abs(facade.mullion(k) - s) < std::abs(axis - s)) { axis = facade.mullion(k); } }
	const double off = s - axis;		// beside a corner the wall may end up to 130 mm away from the mullion, then the panel has an angle
	if (std::abs(off) > 130 || (std::abs(off) > 8 && axis > 200 && axis < facade.length - 200)) { throw std::runtime_error(fmt("wall on %s at %.0f, %.0f ends %.0f mm beside a mullion", t.levelName(level).c_str(), end.x, end.y, s - axis)); }
	PartDef* part = a.part(Kind::PARTITION, "Facade connection 60", "sound and fire insulated panel between a wall and a mullion", "Gypsum board", "dark frame", [&]
	{
		std::vector<Body> b = { a.box(-30, FRAME_1 + 2, 0, 30, WALL_END - 2, height) };
		if (std::abs(off) > 8) { b.push_back(off > 0 ? a.box(30, WALL_END - 62, 0, std::round(off) + 30, WALL_END - 2, height) : a.box(std::round(off) - 30, WALL_END - 62, 0, -30, WALL_END - 2, height)); }
		return b;
	}());
	part->length = WALL_END - FRAME_1 - 4;
	part->width = 60;
	part->height = height;
	a.place(part, facade.f.at(axis, 0, z(level)), t.storey[level]);
}

void FitOut::fireWall(int level, const Pt& from, Pt to, WallType type, const std::vector<DoorAt>& doors, bool to_facade, const std::vector<std::pair<double, double> >& below)
{
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	const bool along_x = std::abs(d.x) > 0.5, glazed = type == WallType::FIRE_GLASS;
	const FacadeEdge* facade = to_facade ? &facadeAt(level, from, d) : nullptr;
	const double thickness = type == WallType::FIRE_120 ? 150 : glazed ? 70 : 125, top = t.steel(level + 1) - z(level) - 5, ceiling = (glazed ? lowerHeight(level) : ceilingHeight(level)) - 2;
	if (facade) { to = meet(*facade, from, d); }
	const double l = std::hypot(to.x - from.x, to.y - from.y), line = along_x ? from.y : from.x;
	const Cut cut = facade ? Cut{ { to.x, to.y, 0 }, -facade->f.y } : Cut{};
	const bool slanting = facade && std::abs(dot(d, facade->f.x)) > 0.002;
	std::vector<Rect> notches;
	double upper = top;
	for (const FrameBeam& b : t.beams)
	{
		if (b.level != level + 1) { continue; }
		if (b.along_x == along_x)
		{
			// a beam along the wall: the wall ends below it and the bolts of its joints
			const double w0 = along_x ? std::min(from.x, to.x) : std::min(from.y, to.y), w1 = w0 + l;
			if (std::abs(b.line - line) < b.section->b / 2 + thickness / 2 + 5 && b.to > w0 && b.from < w1) { upper = std::min(upper, top - b.section->h - 70); }
		}
		else if (line > b.from - 100 && line < b.to + 100)
		{
			const double s = (b.line - (along_x ? from.x : from.y)) * (along_x ? d.x : d.y), half = b.section->b / 2 + 15;
			if (s + half > 0 && s - half < l) { notches.push_back({ s - half, top - b.section->h - 15, s + half, 2 * top }); }
		}
	}
	if (facade)
	{
		// the edge beam and the fire stop in front of the floor above
		const Pt p = meet(*facade, from, d, BEAM_TIP + 25);
		const double tangent = std::abs(dot(d, facade->f.x) / dot(d, facade->f.y));
		notches.push_back({ std::hypot(p.x - from.x, p.y - from.y) - tangent * thickness / 2, top - EDGE_BEAM, 2 * l + 1000, 2 * top });
		connection(level, *facade, to, std::min(upper, top - EDGE_BEAM));
	}
	for (const auto& [s0, s1] : below) { notches.push_back({ s0, top - EDGE_BEAM, s1, 2 * top }); }
	if (!facade && glazed && below.empty()) { for (double s : { 0.0, l - 160 }) { notches.push_back({ s - 1, top - EDGE_BEAM, s + 161, 2 * top }); } }		// both ends of the bridge
	const Frame w = { { from.x, from.y, z(level) }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
	if (!glazed)
	{
		wall_notches = notches;
		if (upper < top) { wall_notches.clear(); }
		const Element e = wall(level, from, to, type, doors, upper, slanting ? &cut : nullptr);
		wall_notches.clear();
		if (e.valid()) { t.fireWalls.push_back({ level, e, w, l, thickness, 0 }); }
		return;
	}
	wall(level, from, to, type, doors, ceiling, slanting ? &cut : nullptr);
	std::vector<Body> bodies;
	for (const Region& r : rectRegion({ { 0, ceiling + 2, slanting ? l + 120 : l, upper } }, notches))
	{
		bodies.push_back(a.extrude(a.polygon(moved(r.outline, 0, ceiling + 2), r.voids), Frame{ { 0, 35, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, 70));
		if (slanting) { bodies.back().cuts.push_back({ { l, 0, 0 }, w.inverse().direction(cut.normal) }); }
	}
	PartDef* part = a.part(Kind::PARTITION, "Panel above the glazing", "fire-resistant boards on steel profiles, joints with intumescent sealant, EI 30", "Gypsum board", "plaster", bodies);
	part->length = l;
	part->width = 70;
	part->height = upper - ceiling - 2;
	part->with({ "Pset_WallCommon", "FireRating", "EI 30" });
	t.fireWalls.push_back({ level, a.place(part, w.at(0, 0, ceiling + 2), t.storey[level]), w, l, 70, ceiling + 2 });
}

// Room between the hall and a safety stair, with overpressure. Its own ceiling lies below the main ducts
void FitOut::vestibule(int level, const Rect& r)
{
	const double height = 2600;
	const bool first = r.x0 < 20000;
	room(level, first ? "Vestibule of stair 1" : "Vestibule of stair 2", "Escape stair", first ? Rect{ r.x0 + 75, r.y0 + 150, r.x1, r.y1 - 150 } : Rect{ r.x0 + 150, r.y0, r.x1 - 150, r.y1 - 150 }, 0, height);
	closed[level].push_back(r);
	later.push_back([=]
	{
		// the wall to the office goes up to the floor above, the others carry the ceiling
		const double h = height - 2;
		if (first)
		{
			fireWall(level, { r.x0, r.y0 }, { r.x0, r.y1 }, WallType::FIRE_120);
			for (double y : { r.y0 + 75, r.y1 - 75 }) { wall(level, { r.x0 + 75, y }, { r.x1, y }, WallType::FIRE_120, { { 1000, DoorType::GLASS, FIRE_DOOR, 1110 } }, h); }
		}
		else
		{
			const std::vector<DoorAt> door = { { 1020, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } };
			const Pt west = { r.x0 + 75, r.y0 }, west_end = { r.x0 + 75, r.y1 - 150 }, north = { r.x0, r.y1 - 75 }, north_end = { r.x1, r.y1 - 75 };
			if (level == PLANT) { fireWall(level, west, west_end, WallType::FIRE_120, door); fireWall(level, north, north_end, WallType::FIRE_120); }		// between the lounge and the plant, which is also above the vestibule
			else { wall(level, west, west_end, WallType::FIRE_120, door, h); wall(level, north, north_end, WallType::FIRE_120, {}, h); }
			wall(level, { r.x1 - 75, r.y0 }, { r.x1 - 75, r.y1 - 150 }, WallType::FIRE_120, {}, h);
		}
		const Rect top = first ? Rect{ r.x0 + 76, r.y0, r.x1, r.y1 } : level == PLANT ? Rect{ r.x0 + 151, r.y0, r.x1, r.y1 - 151 } : r;
		PartDef* board = a.part(Kind::CEILING, "Fire-resistant ceiling", "steel channels between two linings of fire-resistant board, EI 120 from both sides", "Gypsum board", "white", { a.box(0, 0, 0, top.x1 - top.x0, top.y1 - top.y0, 98) });
		board->width = 98;
		board->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
		a.place(board, frameAt(top.x0, top.y0, z(level) + height), t.storey[level]);
		for (double s : { 0.25, 0.75 }) { first ? downlight(level, (r.x0 + 75 + r.x1) / 2, r.y0 + (r.y1 - r.y0) * s, height) : downlight(level, r.x0 + (r.x1 - r.x0) * s, (r.y0 + r.y1 - 150) / 2, height); }
	});
}

// ---- floors -------------------------------------------------------------------------------------------------------
void FitOut::aroundEdgePlates(int level, Polygon& floor, double distance)
{
	for (const FacadeEdge& e : edges(level))
	{
		if (e.corner0 != FacadeEdge::SHARP) { continue; }
		// l: from the edge along the bisector, w: to the side
		const double half = (PI - e.turn0) / 2, s = std::sin(half), c = std::cos(half), post = (SLAB_EDGE + 60) / s + 54;
		auto world = [&](double l, double w) { const Vec3 v = e.f.point({ l * c - w * s, l * s + w * c, 0 }); return Pt{ v.x, v.y }; };
		const double x = e.frame0 - 8, l0 = x * c + (FRAME_1 + 3) * s, w0 = x * s - (FRAME_1 + 3) * c, l1 = (SLAB_EDGE + 100) / s;
		const double side = post * s / c - distance / c, plate = w0 * (l1 - post) / (l1 - l0) + 3;
		const Pt tip = world(distance / s, 0);
		for (size_t i = 0; i < floor.size(); ++i)
		{
			if (std::hypot(floor[i].x - tip.x, floor[i].y - tip.y) > 2) { continue; }
			if (side < plate + 2)		// the floor ends behind the plate
			{
				const double end = l1 + 8, w = end * s / c - distance / c;
				floor[i] = world(end, w);
				floor.insert(floor.begin() + i + 1, world(end, -w));
				break;
			}
			floor[i] = world(post, side);
			floor.insert(floor.begin() + i + 1, { world(post, plate), world(l1 + 8, 0), world(post, -plate), world(post, -side) });
			break;
		}
	}
}

void FitOut::raisedFloor(int level, const Polygon& limit, const std::vector<Rect>& rects, const std::string& style, const std::vector<Rect>& more_voids)
{
	std::vector<Rect> voids = more_voids;
	voids.push_back({ CORE_1.x0 - 3, CORE_1.y0 - 3, CORE_1.x1 + 3, CORE_1.y1 + 3 });
	if (level != PLANT) { voids.push_back({ CORE_1.x1, WC_BLOCK.y0 - 3, WC_BLOCK.x1 + 3, WC_BLOCK.y1 + 3 }); }
	if (level == L2) { voids.push_back({ MAIN_STAIR.x0 - 62, MAIN_STAIR.y0 - 62, MAIN_STAIR.x1 + 1, MAIN_STAIR.y1 + 62 }); voids.push_back({ MAIN_STAIR.x1, MAIN_STAIR.y0 - 62, MAIN_STAIR.x1 + 62, 17992 }); }		// with its balustrades
	// holes around the columns: round, or square at the edge of an area
	std::vector<Vec3> round;
	auto radius = [&](const Column& c) { return std::max(t.columnSize(c, level).diameter, t.columnSize(c, level - 1).diameter) / 2 + 12; };		// the splice is above the floor
	const std::vector<Region> whole = inside(limit, rects, voids);
	for (const Column& c : t.columns)
	{
		if (c.from > level || level >= c.to) { continue; }
		const double r = radius(c);
		int in = 0;
		for (int i = 0; i < 16; ++i) { for (const Region& w : whole)
			{
				const double x = c.x + (r + 20) * std::cos(i * PI / 8), y = c.y + (r + 20) * std::sin(i * PI / 8);
				in += contains(w.outline, x, y) && std::none_of(w.voids.begin(), w.voids.end(), [&](const Polygon& v) { return contains(v, x, y); });
			} }
		if (in == 16) { round.push_back({ c.x, c.y, 2 * r }); }
		else if (in > 0) { voids.push_back({ c.x - r, c.y - r, c.x + r, c.y + r }); }
	}
	const bool stone = style == "terrazzo";
	for (Region& r : inside(limit, rects, voids))
	{
		aroundEdgePlates(level, r.outline, SLAB_EDGE + 6);
		std::vector<Vec3> holes;
		for (const Vec3& c : round) { if (contains(r.outline, c.x, c.y)) { holes.push_back(c); } }
		const Profile* profile = a.polygon(r.outline, r.voids, holes);
		const double cover = stone ? 14 : 8;
		PartDef* part = a.part(Kind::FLOORING, stone ? "Raised floor with terrazzo" : "Raised floor with carpet", fmt("calcium sulphate panels 600 x 600 mm on steel pedestals, F 30, %s", stone ? "terrazzo tiles 14 mm" : "carpet tiles 8 mm"), "Raised floor panel", style,
			{ a.extrude(profile, frameAt(0, 0, -38), 38 - cover, "screed"), a.extrude(profile, frameAt(0, 0, -cover), cover, style) });
		part->width = 38;
		part->layers = { { stone ? "Terrazzo" : "Fabric", cover, "Surface" }, { "Raised floor panel", 38 - cover, "Panel on pedestals" } };
		part->with({ "Pset_CoveringCommon", "FlammabilityRating", stone ? "A1fl" : "Bfl-s1" });
		a.place(part, frameAt(0, 0, z(level)), t.storey[level]);
	}
}

// ---- ceilings -----------------------------------------------------------------------------------------------------
// A convex panel, with a round hole for each column in it. A column at its edge cuts it into pieces
std::vector<FitOut::Piece> FitOut::aroundColumns(int level, const Polygon& p, double gap) const
{
	std::vector<Piece> pieces = { { p, {} } };
	for (const Column& c : t.columns)
	{
		if (c.from > level || level >= c.to) { continue; }
		const double r = t.columnSize(c, level).diameter / 2 + gap;
		std::vector<Piece> next;
		for (Piece& piece : pieces)
		{
			const Polygon hit = clipRect(piece.outline, { c.x - r, c.y - r, c.x + r, c.y + r });
			if (hit.size() < 3 || std::abs(signedArea(hit)) < 100) { next.push_back(piece); continue; }
			if (free(piece.outline, c.x, c.y, r + 25)) { piece.columns.push_back({ c.x, c.y, 2 * r }); next.push_back(piece); continue; }
			for (const Rect& side : { Rect{ -INF, -INF, c.x - r, INF }, Rect{ c.x + r, -INF, INF, INF }, Rect{ c.x - r, -INF, c.x + r, c.y - r }, Rect{ c.x - r, c.y + r, c.x + r, INF } })
			{
				const Polygon rest = clipRect(piece.outline, side);
				if (rest.size() >= 3 && std::abs(signedArea(rest)) > 5000) { next.push_back({ rest, piece.columns }); }
			}
		}
		pieces = next;
	}
	return pieces;
}

// Panels in a grid with the planned sprinklers, outlets, grilles and lamps. metal: perforated steel, otherwise one plasterboard ceiling without joints
void FitOut::panels(int level, const Polygon& area, const Grid& g, double height, bool metal)
{
	const Rect r = bounds(area);
	const double gap = metal ? 2 : 0, thickness = metal ? 25 : 20;
	std::vector<CeilingDevice> done;
	for (int i = static_cast<int>(std::floor((r.x0 - g.x0) / g.dx + 1e-6)); g.x0 + i * g.dx < r.x1 - 1; ++i)
	{
		for (int j = static_cast<int>(std::floor((r.y0 - g.y0) / g.dy + 1e-6)); g.y0 + j * g.dy < r.y1 - 1; ++j)
		{
			const Rect cell = { g.x0 + i * g.dx + gap, g.y0 + j * g.dy + gap, g.x0 + (i + 1) * g.dx - gap, g.y0 + (j + 1) * g.dy - gap };
			const Polygon p = clipRect(area, cell);
			if (p.size() < 3 || std::abs(signedArea(p)) < 30000) { continue; }
			const double x = metal ? g.x0 + (i + 0.5) * g.dx : std::round(r.x0), y = metal ? g.y0 + (j + 0.5) * g.dy : std::round(r.y0);
			std::vector<Body> bodies;
			for (const Piece& piece : aroundColumns(level, p, 25))
			{
				std::vector<Polygon> openings;
				std::vector<Vec3> round;
				for (const Vec3& c : piece.columns) { round.push_back({ c.x - x, c.y - y, c.z }); }
				for (const CeilingDevice& d : planned)
				{
					if (!contains(piece.outline, d.x, d.y)) { continue; }
					const double half = d.type == InCeiling::SPRINKLER ? 45 : d.type == InCeiling::EXTRACT ? 225 : d.type == InCeiling::SUPPLY ? 175 : 95, deep = d.type == InCeiling::EXTRACT ? 125 : half;
					if (!contains(piece.outline, d.x - half, d.y - deep) || !contains(piece.outline, d.x + half, d.y - deep) || !contains(piece.outline, d.x + half, d.y + deep) || !contains(piece.outline, d.x - half, d.y + deep))
					{
						if (d.type == InCeiling::LIGHT) { done.push_back({ level, InCeiling::LIGHT, INF, INF, 0 }); continue; }		// no space for this lamp
						throw std::runtime_error(fmt("ceiling on %s: device at %.0f, %.0f is at the edge of a panel", t.levelName(level).c_str(), d.x, d.y));
					}
					const double u = std::round((d.x - x) * 10) / 10, v = std::round((d.y - y) * 10) / 10;
					if (d.type == InCeiling::SPRINKLER) { round.push_back({ u, v, 40 }); }
					else if (d.type == InCeiling::SUPPLY) { openings.push_back(rect(u - 155, v - 155, u + 155, v + 155)); }
					else if (d.type == InCeiling::EXTRACT) { openings.push_back(rect(u - 205, v - 105, u + 205, v + 105)); }
					done.push_back(d);
				}
				bodies.push_back(a.extrude(a.polygon(moved(piece.outline, x, y), openings, round), Frame{}, thickness));
			}
			if (bodies.empty()) { continue; }
			PartDef* part = metal ? a.part(Kind::CEILING, "Metal ceiling panel", "steel 0.7 mm, perforated, with mineral wool, hinged", "S235", "ceiling white", bodies) : a.part(Kind::CEILING, "Plasterboard ceiling", "on a metal grid, acoustic perforation", "Gypsum board", "white", bodies);
			part->width = thickness;
			if (metal) { part->weight = std::abs(signedArea(p)) * 5.5e-6; }
			a.place(part, frameAt(x, y, z(level) + height), metal ? t.where(level, x, y) : t.storey[level]);
		}
	}
	for (const CeilingDevice& d : planned)
	{
		if (d.type != InCeiling::LIGHT && std::none_of(done.begin(), done.end(), [&](const CeilingDevice& o) { return o.type == d.type && o.x == d.x && o.y == d.y; })) { throw std::runtime_error(fmt("ceiling on %s: the device at %.0f, %.0f is not in a panel", t.levelName(level).c_str(), d.x, d.y)); }
	}
	for (CeilingDevice d : done)
	{
		if (d.x == INF) { continue; }
		d.z = height;
		if (d.type == InCeiling::LIGHT) { downlight(level, d.x, d.y, height); }
		else { t.devices.push_back(d); }
	}
	planned.clear();
}

// Chilled ceiling panels in the grid of 1.5 x 3 m. Every second column carries a sprinkler and an air outlet, the others a lamp
void FitOut::rafts(int level, const Polygon& area, double y0, const Rect& reach)
{
	const Rect r = bounds(area);
	const double h = ceilingHeight(level), hanger = t.steel(level + 1) - z(level) - h - 5;
	const std::vector<AirOutlet> outlets = airOutlets(level);
	std::vector<Pt> places;		// for a sprinkler: in the middle of the raft, or beside the hangers
	for (double dx : { 0.0, 580.0, -580.0 }) { for (double dy : { 0.0, 300.0, -300.0, 600.0, -600.0, 900.0, -900.0, 1050.0, -1050.0 }) { places.push_back({ dx, dy }); } }
	auto shape = [&](double x, double y)		// empty: no space for a raft
	{
		const Polygon p = clipRect(area, { x - 675, y - 1425, x + 675, y + 1425 });
		if (p.size() < 3) { return Polygon(); }
		const Rect size = bounds(p);
		return std::abs(signedArea(p)) < 2.5e5 || size.x1 - size.x0 < 250 || size.y1 - size.y0 < 250 ? Polygon() : p;
	};
	for (int i = static_cast<int>(std::floor((r.x0 - 750) / 1500)); 750 + i * 1500.0 < r.x1; ++i)
	{
		for (int j = static_cast<int>(std::floor((r.y0 - y0) / 3000)); y0 + j * 3000.0 < r.y1; ++j)
		{
			const double x = 1500 + i * 1500.0, y = y0 + (j + 0.5) * 3000;
			const Polygon p = shape(x, y);
			if (p.empty()) { continue; }
			const std::vector<Piece> pieces = aroundColumns(level, p, 30);
			auto isFree = [&](double dx, double dy, double half)
			{
				return std::any_of(pieces.begin(), pieces.end(), [&](const Piece& piece) { return free(piece.outline, x + dx, y + dy, half) && std::none_of(piece.columns.begin(), piece.columns.end(), [&](const Vec3& c) { return std::hypot(c.x - x - dx, c.y - y - dy) < c.z / 2 + 1.5 * half; }); });
			};
			const Rect own = bounds(p);
			const Pt centre = { (own.x0 + own.x1) / 2, (own.y0 + own.y1) / 2 };
			bool devices = std::lround(x / 1500) % 2 != 0;
			for (const RoomArea& room : t.rooms) { const double m2 = std::abs(signedArea(room.region.outline)) / 1e6; if (room.level == level && m2 > 10 && m2 < 16 && contains(room.region.outline, centre.x, centre.y)) { devices = !devices; } }		// two sprinklers in a meeting room, one in the middle of an office
			double sprinkler = INF, sprinkler_x = 0, air = INF, lamp = INF;
			for (const AirOutlet& o : outlets) { if (o.x == x && contains(p, o.x, o.y)) { air = o.y - y; } }
			if (air < INF && !isFree(0, air, 160)) { throw std::runtime_error(fmt("no space for the outlet at %.0f, %.0f on %s", x, y + air, t.levelName(level).c_str())); }
			if (devices)
			{
				// the next sprinkler in the same room is at least 2 m away
				auto apart = [&](double dx, double dy)
				{
					const int here = t.where(level, x + dx, y + dy);
					return std::none_of(t.devices.begin(), t.devices.end(), [&](const CeilingDevice& d) { return d.level == level && d.type == InCeiling::SPRINKLER && std::hypot(d.x - x - dx, d.y - y - dy) < 2000 && t.where(level, d.x, d.y) == here; });
				};
				// it has to reach the points that have no sprinkler yet and are nearer to this raft than to the next ones in the same room
				struct Next { Rect at; int room; };
				std::vector<Next> next;
				for (double u : { -3000.0, 0.0, 3000.0 })
				{
					for (double v : { -3000.0, 0.0, 3000.0 })
					{
						const Polygon q = u == 0 && v == 0 ? Polygon() : shape(x + u, y + v);
						if (q.empty()) { continue; }
						bool possible = false;
						for (const Pt& o : places) { possible = possible || free(q, x + u + o.x, y + v + o.y, 60); }
						const Rect r = bounds(q);
						if (possible) { next.push_back({ r, t.where(level, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2) }); }
					}
				}
				auto to = [](const Rect& r, double u, double v) { return std::hypot(std::max({ r.x0 - u, u - r.x1, 0.0 }), std::max({ r.y0 - v, v - r.y1, 0.0 })); };
				struct Point { double x, y; int room; };
				std::vector<Point> points;
				for (double u = x - 3450; u < x + 3500; u += 300)
				{
					for (double v = y - 2850; v < y + 3000; v += 300)
					{
						const int room = t.where(level, u, v);
						if ((v < y0) != (y < y0) || !reach.contains(u, v) || std::any_of(next.begin(), next.end(), [&](const Next& n) { return n.room == room && to(n.at, u, v) < to(own, u, v) - 1; })) { continue; }
						if (std::any_of(t.devices.begin(), t.devices.end(), [&](const CeilingDevice& d) { return d.level == level && d.type == InCeiling::SPRINKLER && std::hypot(d.x - u, d.y - v) < 2700 && t.where(level, d.x, d.y) == room; })) { continue; }
						points.push_back({ u, v, room });
					}
				}
				const int main_room = t.where(level, centre.x, centre.y);
				double least = INF;
				for (bool any_room : { false, true }) for (const Pt& o : places)
				{
					if (least < (any_room ? INF : 2500) || !isFree(o.x, o.y, 60) || !apart(o.x, o.y) || (air < INF && std::hypot(o.x, o.y - air) < 400)) { continue; }
					if (o.x < 0 && contains(MIDDLE.outline, centre.x, centre.y)) { continue; }		// there are the hoses of the chilled water
					const int here = t.where(level, x + o.x, y + o.y);
					if (!any_room && here != main_room) { continue; }
					double farthest = 0;
					for (const Point& q : points) { if (q.room == here) { farthest = std::max(farthest, std::hypot(q.x - x - o.x, q.y - y - o.y)); } }
					if (farthest < least - 1) { least = farthest; sprinkler = o.y; sprinkler_x = o.x; }
				}
			}
			else if (p.size() == 4 && isFree(0, 0, 100)) { lamp = 0; }
			std::vector<Body> bodies;
			for (const Piece& piece : pieces)
			{
				std::vector<Polygon> outlet;
				std::vector<Vec3> round;
				for (const Vec3& c : piece.columns) { round.push_back({ c.x - x, c.y - y, c.z }); }
				if (air < INF && contains(piece.outline, x, y + air)) { outlet.push_back(rect(-155, air - 155, 155, air + 155)); }
				if (sprinkler < INF && contains(piece.outline, x + sprinkler_x, y + sprinkler)) { round.push_back({ sprinkler_x, sprinkler, 40 }); }
				bodies.push_back(a.extrude(a.polygon(moved(piece.outline, x, y), outlet, round), Frame{}, 40));
				for (double dx : { -400.0, 400.0 })
				{
					for (double side : { -1.0, 1.0 })
					{
						for (double dy : { 1200.0, 1100.0, 1000.0, 900.0 })
						{
							// not at a beam
							const double hx = x + dx, hy = y + side * dy;
							if (std::any_of(t.beams.begin(), t.beams.end(), [&](const FrameBeam& b) { return b.level == level + 1 && std::abs(b.line - (b.along_x ? hy : hx)) < b.section->b / 2 + 15 && (b.along_x ? hx : hy) > b.from - 15 && (b.along_x ? hx : hy) < b.to + 15; })) { continue; }
							if (free(piece.outline, hx, hy, 15) && std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - hx, c.y - hy) < 570; })) { bodies.push_back(a.cylinder({ dx, side * dy, 40 }, { dx, side * dy, hanger }, 6, "galvanised")); }
							break;
						}
					}
				}
			}
			PartDef* part = a.part(Kind::CEILING, "Ceiling raft", "chilled metal ceiling with acoustic fleece, 90 W/m2", "Aluminium", "ceiling white", bodies);
			part->weight = std::abs(signedArea(p)) * 8.8e-6;
			part->width = 40;
			a.place(part, frameAt(x, y, z(level) + h), t.where(level, x, y));
			t.cooledRafts.push_back({ level, x, y, {} });
			for (const Piece& piece : pieces) { t.cooledRafts.back().pieces.push_back(piece.outline); }
			if (sprinkler < INF) { t.devices.push_back({ level, InCeiling::SPRINKLER, x + sprinkler_x, y + sprinkler, h }); }
			if (air < INF) { t.devices.push_back({ level, InCeiling::SUPPLY, x, y + air, h }); }
			if (lamp < INF) { t.devices.push_back({ level, InCeiling::LIGHT, x, y, h }); }
		}
	}
}

void FitOut::board(int level, const Polygon& p, double height)
{
	if (p.size() < 3 || std::abs(signedArea(p)) < 1e4) { return; }
	const Rect r = bounds(p);
	const double x = std::round(r.x0), y = std::round(r.y0);
	std::vector<Body> bodies;
	for (const Piece& piece : aroundColumns(level, p, 25)) { std::vector<Vec3> round; for (const Vec3& c : piece.columns) { round.push_back({ c.x - x, c.y - y, c.z }); } for (const CeilingDevice& d : t.devices) { if (d.level == level && d.z == height && free(piece.outline, d.x, d.y, 45)) { round.push_back({ d.x - x, d.y - y, 40 }); } } bodies.push_back(a.extrude(a.polygon(moved(piece.outline, x, y), {}, round), Frame{}, 20)); }
	PartDef* part = a.part(Kind::CEILING, "Plasterboard ceiling", "strip along the facade, on a metal grid", "Gypsum board", "white", bodies);
	part->width = 20;
	a.place(part, frameAt(x, y, z(level) + height), t.storey[level]);
}

void FitOut::edgeStrip(int level, const Polygon& outline, size_t i, const Rect& limit)
{
	const Polygon p = offsetPolygon(outline, { FACADE_GAP }), q = offsetPolygon(outline, { FACADE_GAP + STRIP - 8 });
	const size_t k = (i + 1) % outline.size();
	board(level, clipRect({ p[i], p[k], q[k], q[i] }, limit), ceilingHeight(level));
}

// Vertical board between the lower and the upper ceiling. The lower one is on the left side of the line
void FitOut::bulkhead(int level, const Pt& from, const Pt& to)
{
	if (level == L1) { return; }		// all ceilings have the same height
	const double l = std::hypot(to.x - from.x, to.y - from.y);
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	PartDef* part = a.part(Kind::CEILING, "Bulkhead", "vertical plasterboard at the side of the lower ceiling", "Gypsum board", "white", { a.box(0, -16, 0, l, -1, ceilingHeight(level) - SPINE + 40) });
	part->width = 15;
	a.place(part, Frame{ { from.x, from.y, z(level) + SPINE }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, t.storey[level]);
}

// An outer shard with its wing, without the lower ceiling of the northern wing
void FitOut::shardCeiling(int level, const Side& s)
{
	const bool wing_n = !s.south && level < WING_N_ROOF, wing_s = s.south && level < WING_S_ROOF;
	const double low = lowerHeight(level), x0 = s.start(), x1 = wing_s ? WING_S[1].x - FACADE_GAP : REAR - FACADE_GAP, end = wing_n ? REAR - 767 : x1;
	const bool wing_wall = s.south && level <= L2;		// between the shard and its wing, at x = 31589
	auto column = [&](double x, double d) { return (wing_wall && x == 31500) || std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return level < c.to && std::hypot(c.x - x, c.y - s.y(d)) < 750; }); };
	// ---- lower ceiling
	for (int k = static_cast<int>(x0 / 1500) + 1; k * 1500 < x1 - 200; ++k)
	{
		const double x = 1500.0 * k;
		if (k % 2 && wing_wall && k > 20) { add(level, InCeiling::SPRINKLER, k == 21 ? 30500 : k == 23 ? 33000 : x, s.y(D_HEADS)); }
		else if (k % 2) { add(level, InCeiling::SPRINKLER, x + 3000 > x1 - 200 ? x + 450 : x, s.y(D_HEADS)); }		// the last one is nearer to the glass
		else if (x < DUCT_X_1 - 1500 && !column(x, s.extract())) { add(level, InCeiling::EXTRACT, x, s.y(s.extract())); }
		if (!column(x, 911) && !(k % 2 == 0 && s.south)) { add(level, InCeiling::LIGHT, x, s.y(911)); }
		if (k % 2 == 0 && !column(x, 3234)) { add(level, InCeiling::LIGHT, x, s.y(3234)); }
	}
	const Rect zone = s.rect(x0, x1, FACADE_GAP, ZONE);
	panels(level, rect(zone.x0, zone.y0, zone.x1, zone.y1), { 750, 1500, zone.y0, (ZONE - FACADE_GAP) / 3 }, low, true);
	s.south ? bulkhead(level, { end, s.y(ZONE) }, { x0, s.y(ZONE) }) : bulkhead(level, { x0, s.y(ZONE) }, { end, s.y(ZONE) });
	bulkhead(level, { x0, zone.y1 }, { x0, zone.y0 });
	// between the zone and the fire walls of the bridges
	if (level != L1) for (double x : { FRONT_0, REAR_0 }) { const Rect r = s.rect(x + FACADE_GAP, x + 3000 - FACADE_GAP, x == REAR_0 ? 38 : 138, FACADE_GAP - 3); board(level, rect(r.x0, r.y0, r.x1, r.y1), low); }
	// ---- rafts
	const Polygon& outline = (s.south ? SOUTH_SHARD : NORTH_SHARD).outline;
	const Polygon area = offsetPolygon(outline, { RAFT_EDGE });
	t.devices.push_back({ level, InCeiling::SPRINKLER, s.south ? 3800.0 : -3500.0, s.south ? 32690.0 : 2960.0, ceilingHeight(level) });		// in the strip at the sharp edge
	rafts(level, clipRect(area, { -INF, -INF, x0 - 18, INF }), s.y(RAFT_EDGE), { -INF, -INF, x0, INF });
	rafts(level, clipRect(area, s.rect(x0, wing_n ? REAR - 750 - 18 : INF, ZONE + 18, INF)), s.y(ZONE + 18), { x0, -INF, INF, INF });
	// ---- strips at the glass
	const size_t slanting = s.south ? 2 : 0, crack = s.south ? 0 : 2;
	edgeStrip(level, outline, slanting, { -INF, -INF, wing_n ? REAR - 750 - 18 : INF, INF });
	edgeStrip(level, outline, crack, { -INF, -INF, x0 - 18, INF });
	if (wing_s)
	{
		const Polygon long_wing = longWing(true), inner = offsetPolygon(long_wing, { FACADE_GAP + STRIP - 8 });
		rafts(level, clipRect(limit(WING_SOUTH, RAFT_EDGE), s.rect(-INF, INF, ZONE + 18, INF)), s.y(ZONE + 18));
		edgeStrip(level, long_wing, 2, { REAR - FACADE_GAP + 3, -INF, INF, INF });
		edgeStrip(level, long_wing, 1, s.rect(-INF, INF, ZONE + 18, INF));
		const Polygon p = offsetPolygon(outline, { FACADE_GAP }), q = offsetPolygon(outline, { FACADE_GAP + STRIP - 8 });
		board(level, clip({ p[1], p[2], q[2], q[1] }, inner[3], inner[2], true), ceilingHeight(level));
	}
	else if (!wing_n) { edgeStrip(level, outline, 1, s.rect(-INF, INF, ZONE + 18, INF)); }
}

// The northern wing has one low ceiling, below ducts that run in both directions
void FitOut::wingCeiling(int level)
{
	const double low = lowerHeight(level), x0 = REAR - 750, y1 = SIDE_N.y(ZONE);
	const Polygon wide = offsetPolygon(longWing(false), { FACADE_GAP }), area = clipRect(wide, { x0, -INF, INF, y1 });
	for (const AirOutlet& o : airOutlets(level)) { if (o.where == AirOutlet::WING) { add(level, InCeiling::SUPPLY, o.x, o.y); } }
	auto ends = [&](double x) { const Rect r = bounds(clipRect(area, { x - 1, -INF, x + 1, INF })); return std::make_pair(r.y0, r.y1); };
	for (double x : { 32300.0, 35600.0, 38600.0, level == L1 ? 40100.0 : 41500.0, 44200.0, 46900.0 })		// on the ground floor beside the wall of the kitchen
	{
		const auto [from, to] = ends(x);
		const int n = static_cast<int>(std::ceil((to - from) / 3300));
		for (int i = 0; i < n; ++i) { const double y = std::round(from + (i + 0.5) * (to - from) / n); add(level, InCeiling::SPRINKLER, x, std::abs(y + 3300) < 100 ? -3420 : y); }		// beside the main pipe
	}
	for (double x : { 31500.0, 33400.0, 36600.0, 39600.0, 42600.0, 45900.0 })
	{
		const auto [from, to] = ends(x);
		for (double y = to - 900; y > from + 400; y -= 1900) { if (std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - x, c.y - y) < 500; })) { add(level, InCeiling::LIGHT, x, std::round(y)); } }
	}
	panels(level, area, whole(), low, false);
	board(level, clipRect(wide, { REAR - FACADE_GAP + 3, y1 + 3, INF, INF }), low);
	bulkhead(level, { x0, y1 }, { x0, bounds(clipRect(wide, { x0, -INF, x0 + 1, INF })).y0 });
}

// The sharp end of the middle shard: the mains in its middle, rafts on both sides
void FitOut::middleCeiling(int level)
{
	const bool ground = level == L1;		// the main stair is in front of the zone
	const Rect zone = { ground ? 8250 : MID_ZONE.x0, MID_ZONE.y0, MID_ZONE.x1, MID_ZONE.y1 };
	const double low = lowerHeight(level), east = HALL_WEST - 65;
	for (int k = static_cast<int>(std::floor(zone.x0 / 1500)) + 1; k * 1500 < zone.x1; ++k)
	{
		const double x = 1500.0 * k;
		if (k % 2) { add(level, InCeiling::SPRINKLER, x, MID_SPRINKLER); add(level, InCeiling::LIGHT, x, 18650); }
		else { if (x != 0) { add(level, InCeiling::EXTRACT, x, MID_EXTRACT); } add(level, InCeiling::LIGHT, x, 17350); }
	}
	panels(level, rect(zone.x0, zone.y0, zone.x1, zone.y1), { 750, 1500, zone.y0, 1300 }, low, true);
	bulkhead(level, { zone.x0, zone.y0 }, { zone.x1, zone.y0 });
	bulkhead(level, { zone.x1, zone.y1 }, { zone.x0, zone.y1 });
	bulkhead(level, { zone.x0, zone.y1 }, { zone.x0, zone.y0 });
	const Polygon area = offsetPolygon(MIDDLE.outline, { RAFT_EDGE });
	rafts(level, clipRect(area, { zone.x0 - 18, -INF, east, zone.y0 - 18 }), zone.y0 - 18);
	rafts(level, clipRect(area, { zone.x0 - 18, zone.y1 + 18, east, INF }), zone.y1 + 18);
	if (!ground) { rafts(level, clipRect(area, { -INF, -INF, zone.x0 - 18, INF }), 16500); }
	for (size_t i : { 0, 2 }) { edgeStrip(level, MIDDLE.outline, i, { -INF, -INF, east, INF }); }
}

// Metal ceiling of the hall on one side of the core, with the bridges, and the ceiling of the shared room at the rear
void FitOut::hallCeiling(int level, const Side& s, bool rooms)
{
	const double low = lowerHeight(level), west = HALL_WEST + 65, y1 = s.core(13090), rear = 37820;
	const Polygon area = limit(MIDDLE_PART, FACADE_GAP);
	const bool vestibules = level != L1;
	auto part = [&](double x0, double c0, double x1, double c1) { return clipRect(area, { x0, std::min(s.core(c0), s.core(c1)), x1, std::max(s.core(c0), s.core(c1)) }); };		// c: y in the northern half
	auto device = [&](InCeiling type, double x, double c) { add(level, type, x, s.core(c)); };
	const Grid grid = { 750, 1500, y1, 1310 }, near_ducts = { 28000, 1500, y1, 1310 };
	const std::vector<AirOutlet> outlets = airOutlets(level);
	// beside the core
	auto air = [&] { for (const AirOutlet& o : outlets) { if (o.where == (s.south ? AirOutlet::HALL_S : AirOutlet::HALL_N)) { add(level, InCeiling::SUPPLY, o.x, o.y); } } };
	if (!s.south)
	{
		air();
		for (double x : { 12000.0, 15000.0, 18000.0, 21000.0, 24000.0, 27000.0 }) { device(InCeiling::SPRINKLER, x, HALL_SPRINKLER); if (x < 27000) { device(InCeiling::LIGHT, x + 1500, HALL_SPRINKLER); } }
		for (double x : { 24000.0, 27000.0 }) { device(InCeiling::SPRINKLER, x, 9815); }
		for (double x : { 19500.0, 22500.0, 25500.0 }) { device(InCeiling::LIGHT, x, 11125); }
		for (double x : { 25500.0, 27000.0 }) { device(InCeiling::LIGHT, x, 9500); }
		panels(level, part(west, -INF, 28000, 13090), grid, low, true);
	}
	else
	{
		for (double x : { 12000.0, 15000.0, 18000.0, 20200.0, 22900.0 }) { device(InCeiling::SPRINKLER, x, HALL_SPRINKLER); }
		for (double x : { 13500.0, 16500.0, 19500.0, 22500.0 }) { device(InCeiling::LIGHT, x, HALL_SPRINKLER); }
		for (double x : { 19500.0, 22500.0 }) { device(InCeiling::LIGHT, x, 11125); }
		const double edge = vestibules ? VESTIBULE_2.x0 - 3 : 25003, above = s.core(VESTIBULE_2.y1) - 3;
		panels(level, part(west, -INF, edge, 13090), grid, low, true);
		const double y_v = vestibules ? above : 13090;
		if (!vestibules) { device(InCeiling::SPRINKLER, 27000, HALL_SPRINKLER); device(InCeiling::LIGHT, 25600, HALL_SPRINKLER); }
		for (double x : { 24000.0, 27000.0 }) { add(level, InCeiling::SUPPLY, x, HALL_AIR_S); }
		device(InCeiling::SPRINKLER, 25627, 9815);
		device(InCeiling::LIGHT, 27000, 9100);
		panels(level, part(edge + 6, -INF, 28000, y_v), grid, low, true);
		device(InCeiling::SPRINKLER, 28098, 8840);
		device(InCeiling::EXTRACT, DUCT_X_1, 9815);
	}
	// below the ducts to the bridge
	const double first = s.south ? VESTIBULE_2.x1 + 3 : 28000, room_line = rooms ? ROOM_SOUTH + 65 : 13090;
	for (double c : { HALL_SPRINKLER, 9815.0 }) { device(InCeiling::SPRINKLER, 29850, c); }
	if (!s.south) { device(InCeiling::EXTRACT, DUCT_X_2, 9815); device(InCeiling::LIGHT, 28750, 11125); device(InCeiling::LIGHT, 28750, 9100); }
	device(InCeiling::LIGHT, 30500, 11125);
	device(InCeiling::LIGHT, 30500, 8505);
	panels(level, part(first, -INF, 31000, 13090), near_ducts, low, true);
	const double room_west = roomWest(level, s), wall = room_west - 53;
	if (rooms)
	{
		panels(level, part(31000, -INF, wall, ROOM_SOUTH + 62), near_ducts, low, true);
		panels(level, part(31000, ROOM_SOUTH + 65, 31703, 13090), whole(), low, false);
		device(InCeiling::SPRINKLER, 33000, HALL_SPRINKLER);
		device(InCeiling::SPRINKLER, 36965, HALL_SPRINKLER);
		for (double x : { 34000.0, 35500.0 }) { device(InCeiling::LIGHT, x, HALL_SPRINKLER); }
		for (double x : { 32450.0, 37000.0 }) { device(InCeiling::LIGHT, x, 11250); }
		panels(level, part(31703, room_line, rear, 13290), { 31703, (rear - 31703) / 4, std::min(s.core(room_line), s.core(13290)), (13290 - room_line) / 2 }, low, true);
		// shared room
		device(InCeiling::SPRINKLER, 33300, 9000);
		device(InCeiling::SPRINKLER, 36500, 8850);
		device(InCeiling::SUPPLY, 36750, 9700);
		for (double x : { 32400.0, 34200.0, 35700.0, 37200.0 }) { device(InCeiling::LIGHT, x, 8300); device(InCeiling::LIGHT, x, 10000); }
		panels(level, part(room_west + 53, -INF, rear, ROOM_SOUTH - 53), whole(), low, false);
	}
	// bridges
	if (level >= s.top()) { return; }
	for (bool rear_bridge : { false, true })
	{
		const double d0 = rear_bridge ? -38 : 62;
		const Polygon p = bridge(s, rear_bridge, FACADE_GAP, d0);
		const double x0 = bounds(p).x0, line = rear_bridge ? 29850 : 14415;
		for (int i = 0; i < 6; ++i)
		{
			const double y = s.y(d0 - 700 - 1400 * i);
			if (!free(p, line, y, 60)) { continue; }
			if (i % 2 == 0) { add(level, InCeiling::SPRINKLER, line, y); add(level, InCeiling::LIGHT, x0 + 1170 + 585, y); }
			else { add(level, InCeiling::LIGHT, x0 + 585, y); }
		}
		panels(level, p, { x0, 1170, s.y(d0), 1400 }, low, true);
	}
}

// ---- furniture ----------------------------------------------------------------------------------------------------
void FitOut::table(int level, const Frame& at, const std::string& top, int seats)
{
	put(f.roundTable(900, 740, top), level, at);
	const std::string colour = fabric();
	for (int i = 0; i < seats; ++i) { put(f.visitorChair(colour), level, at.turned(45 + 360.0 * i / seats).at(0, -720, 0).turned(random.between(-10, 10))); }
}

void FitOut::beginFurniture(int level, const std::vector<Polygon>& areas)
{
	room_areas = areas;
	occupied.clear();
	for (const Column& c : t.columns) { if (c.from <= level && level < c.to) { const double r = t.columnSize(c, level).diameter / 2 + 40; block(Rect{ c.x - r, c.y - r, c.x + r, c.y + r }); } }
	for (const Rect& r : closed[level]) { block(r); }
	for (const Building::Partition& w : t.partitions)
	{
		if (w.level != level) { continue; }
		const double l = std::hypot(w.to.x - w.from.x, w.to.y - w.from.y), dx = (w.to.x - w.from.x) / l * 100, dy = (w.to.y - w.from.y) / l * 100;
		block(Polygon{ { w.from.x - dx + dy, w.from.y - dy - dx }, { w.to.x + dx + dy, w.to.y + dy - dx }, { w.to.x + dx - dy, w.to.y + dy + dx }, { w.from.x - dx - dy, w.from.y - dy + dx } });
	}
	for (const Building::DoorPlace& d : t.doors) { if (d.level == level) { const double r = std::max(950.0, d.width / 2 + 200); block(Rect{ d.x - r, d.y - r, d.x + r, d.y + r }); } }
	for (const FacadeDoor& d : FACADE_DOORS) { if (d.level == level) { block(Rect{ d.at.x - 1500, d.at.y - 1500, d.at.x + 1500, d.at.y + 1500 }); } }
}

bool FitOut::fits(const Frame& at, double x0, double y0, double x1, double y1)
{
	Polygon p;
	for (const Pt& c : rect(x0, y0, x1, y1)) { const Vec3 v = at.point({ c.x, c.y, 0 }); p.push_back({ v.x, v.y }); }
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Pt &u = p[i], &v = p[(i + 1) % p.size()];
		for (double s : { 0.0, 0.25, 0.5, 0.75 })
		{
			const double x = u.x + (v.x - u.x) * s, y = u.y + (v.y - u.y) * s;
			if (std::none_of(room_areas.begin(), room_areas.end(), [&](const Polygon& q) { return contains(q, x, y); })) { return false; }
		}
	}
	if (std::any_of(occupied.begin(), occupied.end(), [&](const Polygon& q) { return overlap(p, q); })) { return false; }
	occupied.push_back(p);
	return true;
}

int FitOut::desks(int level, const FacadeEdge& e, double s0, double s1, double distance)
{
	int n = 0;
	for (double s = s0; s < s1; s += 150)
	{
		const Frame at = along(level, e, s, distance);
		if (!fits(at, -1560, -1680, 1560, 1680)) { continue; }
		cluster(level, at);
		++n;
		s += 3150;
	}
	return n;
}

void FitOut::seats(int level, const FacadeEdge& e, double s0, double s1, int variant)
{
	int n = variant;
	for (double s = s0; s < s1; s += 300)
	{
		const Frame lounge_at = along(level, e, s, 1800), table_at = along(level, e, s, 1500), plant_at = along(level, e, s, 750);
		if (n % 3 == 0 && fits(lounge_at, -1800, -1320, 1800, 1400)) { lounge(level, lounge_at, n); ++n; s += 1800; continue; }
		if (n % 3 != 0 && fits(table_at, -1080, -1080, 1080, 1080)) { table(level, table_at.turned(random.below(60)), n % 2 ? "white" : "oak", 3 + n % 2); ++n; s += 1500; continue; }
		if (random.below(4) == 0 && fits(plant_at, -420, -420, 420, 420)) { put(f.plant(random.below(3)), level, plant_at); s += 900; }
		if (s > s0 + 300 && n % 3 == 0) { ++n; }		// the lounge is too large here
	}
}

// ---- office floor -------------------------------------------------------------------------------------------------
void FitOut::core(int level)
{
	coreRooms(level);
	vestibule(level, VESTIBULE_1);
	vestibule(level, VESTIBULE_2);
	sanitaryRooms(level);
}

void FitOut::bridges(int level, const Side& s)
{
	for (bool rear : { false, true })
	{
		Polygon p = bridge(s, rear, 300, rear ? 35 : 135);
		room(level, rear ? "Rear bridge" : "Front bridge", "Circulation", { p, {} }, 0, lowerHeight(level));
		later.push_back([=]
		{
			const double x = rear ? REAR_0 : FRONT_0, y = s.y(rear ? 0 : 100);		// at the rear the wall ends at a mullion
			fireWall(level, { x + BRIDGE_END, y }, { x + 3000 - BRIDGE_END, y }, WallType::FIRE_GLASS, { { 1500 - BRIDGE_END, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } });
			raisedFloor(level, bridge(s, rear, SLAB_EDGE + 6, SLAB_EDGE + 6), { { -INF, -INF, INF, INF } }, "terrazzo");
		});
	}
}

// Two rooms for all units in the corners at the rear
void FitOut::sharedRooms(int level)
{
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		const double west = roomWest(level, s);
		const Rect r = { west, std::min(s.core(5000), s.core(ROOM_SOUTH)), 39000, std::max(s.core(5000), s.core(ROOM_SOUTH)) };
		const Rect net = { r.x0 + 50, r.y0 + (s.south ? 50 : 0), r.x1, r.y1 - (s.south ? 0 : 50) };
		room(level, s.south ? "Conference room" : "Meeting room", "Meeting", inside(limit(MIDDLE_PART, 300), { net }, {}).front(), 10, SPINE);
		closed[level].push_back({ r.x0 - 50, r.y0 - (s.south ? 50 : 0), r.x1, r.y1 + (s.south ? 0 : 50) });
		later.push_back([=]
		{
			const double y = s.core(ROOM_SOUTH), h = SPINE - 2;
			wallToGlass(level, { west - 25, y }, { 1, 0, 0 }, WallType::GLASS, { { 5300, DoorType::GLASS, "" } }, h);
			wallToGlass(level, { west, y + s.out() * 26 }, { 0, s.out(), 0 }, WallType::ACOUSTIC, {}, h);
			raisedFloor(level, limit(MIDDLE_PART, SLAB_EDGE + 6), { { west, r.y0, INF, r.y1 } }, "carpet blue");
			const Frame large = at(level, 34700, s.core(8700));
			put(f.table(3600, 1200, 740, level % 2 ? "oak" : "white", true), level, large);
			chairs(level, large, 3300, 1200, fabric(), true);
			put(f.display(1450, 1350), level, at(level, west + 52, s.core(9000), 90));
			put(f.plant(2), level, at(level, 37350, s.core(9900 - (s.south ? 0 : 0))));
		});
	}
}

// The hall between the units: lifts, toilets and the way to both stairs. Above the outer shards it is a part of the offices
void FitOut::hall(int level)
{
	core(level);
	sharedRooms(level);
	const bool bridges_n = level < NORTH_SHARD.top, bridges_s = level < SOUTH_SHARD.top;
	openRoom(level, MIDDLE_PART, bridges_n ? "Hall" : "Office around the core", bridges_n ? "Circulation" : "Open office", bridges_n ? 0 : 24, { { HALL_WEST + 62.5, -INF, INF, INF } }, SPINE);
	if (bridges_n) { bridges(level, SIDE_N); }
	if (bridges_s) { bridges(level, SIDE_S); }
	later.push_back([=]
	{
		fireWall(level, { HALL_WEST, VESTIBULE_1.y1 }, { HALL_WEST, 1e6 }, WallType::FIRE, { { 1500, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, true);
		fireWall(level, { HALL_WEST, VESTIBULE_1.y0 }, { HALL_WEST, -1e6 }, WallType::FIRE, {}, true);
		raisedFloor(level, limit(MIDDLE_PART, SLAB_EDGE + 6), { { HALL_WEST, -INF, INF, INF } }, "terrazzo", { { roomWest(level, SIDE_N), -INF, INF, ROOM_SOUTH }, { roomWest(level, SIDE_S), 36000 - ROOM_SOUTH, INF, INF } });
		hallCeiling(level, SIDE_N, true);
		hallCeiling(level, SIDE_S, true);
		const double low = lowerHeight(level);
		// west of the core, and between the toilets and the rear glass
		add(level, InCeiling::SPRINKLER, 12390, 21585);
		for (double y : { 21152.0, 22553.0 }) { add(level, InCeiling::LIGHT, 12300, y); }
		panels(level, rect(HALL_WEST + 65, VESTIBULE_1.y1 + 3, 13290, 22907), { HALL_WEST + 65, 1985, VESTIBULE_1.y1 + 3, (22904 - VESTIBULE_1.y1) / 3 }, low, true);
		for (double y : { 15000.0, 18000.0, 21000.0 }) { add(level, InCeiling::SPRINKLER, 36965, y); }
		add(level, InCeiling::SUPPLY, 36750, 19900);
		for (double y : { 14200.0, 16300.0, 22000.0 }) { add(level, InCeiling::LIGHT, 36965, y); }
		panels(level, rect(WC_BLOCK.x1 + 10, 13293, 37820, 22707), { WC_BLOCK.x1 + 10, 37820 - WC_BLOCK.x1 - 10, 13293, (22707.0 - 13293) / 5 }, low, true);
	});
}

// The office in the sharp end of the middle shard
void FitOut::sharpEnd(int level, const char* name, const char* use, int persons)
{
	openRoom(level, MIDDLE_PART, name, use, persons, { { -INF, -INF, HALL_WEST - 62.5, INF } }, 0, level == L2 || level == L18);
	later.push_back([=]
	{
		const Polygon floor = limit(MIDDLE_PART, SLAB_EDGE + 6);
		raisedFloor(level, floor, { { -INF, -INF, HALL_WEST, INF } }, level % 3 == 0 ? "carpet grey" : level % 3 == 1 ? "carpet blue" : "carpet green");
		middleCeiling(level);
	});
}

// An outer shard. plan 0: open with a meeting room, 1: offices along the slanting glass, 2: meeting room and places for phone calls and small groups
void FitOut::shard(int level, const Side& s, int plan)
{
	const Part part = s.south ? SOUTHERN : NORTHERN, wing = s.south ? WING_SOUTH : WING_NORTH;
	const bool with_wing = level < (s.south ? WING_S_ROOF : WING_N_ROOF);
	const double front = ZONE + 50;		// walls of the rooms, beside the lower ceiling
	const Vec3 outwards = { 0, s.out(), 0 };
	auto module = [&](double x, char type, int number)		// 4.5 x 3 m, the door is on the side of the crack
	{
		hub(level, s.south ? at(level, x + 4500, s.y(front + 3000), 180) : at(level, x, s.y(front + 3000)), type, number);
		if (type != 'M') { later.push_back([=] { const Rect r = s.rect(x, x + 4500, front, front + 3000); block(r); }); }
	};
	const std::string side = s.south ? "south" : "north";
	const FacadeEdge& glass = facadeAt(level, { 20000, s.y(3000) }, outwards);
	std::vector<double> joints;
	const double hub_x = s.south || plan == 1 ? 23300 : plan == 2 ? 22900 : 19800;
	if (plan == 1)
	{
		joints = { jointNear(glass, s.south ? 18200 : 15950) };
		for (int more : s.south ? std::vector<int>{ 2 } : std::vector<int>{ 2, 4 }) { joints.push_back(jointNear(glass, joints[0], more)); }
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			const Rect r = s.rect(joints[i] + 50, joints[i + 1] - 50, front + 25, INF);
			room(level, "Office", "Office", inside(limit(part, 300), { r }, {}).front(), 2);
			closed[level].push_back(s.rect(joints[i] - 50, joints[i + 1] + 50, front - 25, INF));
		}
	}
	module(hub_x, 'M', level);
	openRoom(level, part, "Office " + side, "Open office", 18, { { -INF, -INF, INF, INF } });
	if (with_wing) { openRoom(level, wing, "Office " + side + ", wing", "Open office", 16, { { -INF, -INF, INF, INF } }); }
	later.push_back([=]
	{
		// ---- floors and ceilings
		const std::string carpet = level % 3 == 0 ? "carpet green" : level % 3 == 1 ? "carpet grey" : "carpet blue";
		const Polygon floor = limit(part, SLAB_EDGE + 6);
		raisedFloor(level, floor, { s.rect(-INF, INF, 0, ZONE) }, "carpet sand");
		raisedFloor(level, floor, { s.rect(-INF, INF, ZONE, INF) }, carpet);
		if (with_wing) { raisedFloor(level, limit(wing, SLAB_EDGE + 6), { { -INF, -INF, INF, INF } }, carpet); }
		shardCeiling(level, s);
		if (with_wing && !s.south) { wingCeiling(level); }
		// ---- offices
		for (size_t i = 0; i < joints.size(); ++i) { wallToGlass(level, { joints[i], s.y(front + 26) }, outwards, WallType::ACOUSTIC); }
		for (size_t i = 0; i + 1 < joints.size(); ++i)
		{
			const double x0 = joints[i], x1 = joints[i + 1], middle = (x0 + x1) / 2;
			wall(level, { x0 - (i == 0 ? 50 : 0), s.y(front) }, { x1 + (i + 2 == joints.size() ? 50 : 0), s.y(front) }, WallType::GLASS, { { i == 0 ? 800.0 : 750.0, DoorType::GLASS, "" } });
			const Frame desk = at(level, middle + 250, s.y(front + 1900), s.south ? 90 : -90);
			put(f.desk(true), level, desk);
			put(f.monitor(0), level, desk);
			put(f.deskSet(1), level, desk);
			put(f.taskChair(), level, desk.at(0, -720, 0).turned(12));
			put(f.visitorChair("leather"), level, desk.at(-350, 820, 0).turned(170));
			put(f.visitorChair("leather"), level, desk.at(400, 820, 0).turned(188));
			++t.workplaces[level];
		}
	});
}

void FitOut::officeFloor(int level)
{
	const bool north = level < NORTH_SHARD.top, south = level < SOUTH_SHARD.top;
	hall(level);
	sharpEnd(level);
	if (north) { shard(level, SIDE_N, level % 3); }
	if (south) { shard(level, SIDE_S, (level + 1) % 3); }
	place();

	// ---- furniture where it fits
	std::vector<Polygon> areas = parts(level, 370);
	beginFurniture(level, areas);
	// ways: along the crack, between the columns and the desks, and around the core
	for (const Side& s : { SIDE_N, SIDE_S }) { if (level < s.top()) { block(s.rect(s.start() - 3000, REAR, 1650, 2900)); for (double x : { FRONT_0, REAR_0 }) { block(s.rect(x, x + 3000, -20000, 1700)); } } }
	block(Rect{ HALL_WEST, VESTIBULE_1.y1, 13300, 26000 });
	block(Rect{ WC_BLOCK.x1, 10000, 37800, 26000 });
	block(Rect{ HALL_WEST - 2600, 21200, HALL_WEST, 23300 });
	for (double y : { 11900.0, 22900.0 }) { block(Rect{ HALL_WEST, y, 36000, y + 1200 }); }
	// pantry, lockers and printer at the fire wall of the hall
	const double back = HALL_WEST - 102;
	tryPut(f.pantry(3600), level, at(level, back - 350, 18000, -90), -1900, -1700, 1900, 350);
	tryPut(f.locker(6), level, at(level, back - 252, 14700, -90), -1250, -1150, 1250, 252);
	tryPut(f.printer(), level, at(level, back - 340, 20500, -90), -550, -1050, 350, 340);
	const FacadeEdge &west_n = facadeAt(level, { 0, 17000 }, { 0, -1, 0 }), &west_s = facadeAt(level, { 0, 19000 }, { 0, 1, 0 });
	auto s_of = [](const FacadeEdge& e, double x) { return (x - e.f.o.x) / e.f.x.x; };
	auto row = [&](const FacadeEdge& e, double x0, double x1, double distance) { const double u = s_of(e, x0), v = s_of(e, x1); return desks(level, e, std::min(u, v), std::max(u, v), distance); };
	auto fill = [&](const FacadeEdge& e, double x0, double x1, int variant) { const double u = s_of(e, x0), v = s_of(e, x1); seats(level, e, std::min(u, v), std::max(u, v), variant); };
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		if (level >= s.top()) { continue; }
		const FacadeEdge& glass = facadeAt(level, { 20000, s.y(3000) }, { 0, s.out(), 0 });
		const double x1 = !s.south && level < WING_N_ROOF ? 45500 : 31000;
		for (double distance : { 2150.0, 5800.0, 9400.0 }) { row(glass, 9000, x1, distance); }
		if (s.south && level < WING_S_ROOF)
		{
			const FacadeEdge& upper = facadeAt(level, { 38000, 34000 }, { 0, 1, 0 });
			for (double distance : { 2150.0, 5600.0 }) { row(upper, 31500, 44000, distance); }
			fill(upper, 32000, 44000, level);
		}
		fill(glass, -3000, x1, level + s.south);
	}
	row(west_n, -4000, 11000, 2200);
	row(west_s, -4000, 11000, 2200);
	if (!north) { const FacadeEdge& e = facadeAt(level, { 20000, 12000 }, { 0, -1, 0 }); row(e, 14000, 31000, 2000); fill(e, 14000, 31000, level); }
	if (!south) { const FacadeEdge& e = facadeAt(level, { 20000, 24000 }, { 0, 1, 0 }); row(e, 14000, 31000, 2000); fill(e, 14000, 31000, level + 1); }
	fill(west_n, -9000, 11000, level + 1);
	fill(west_s, -9000, 11000, level + 2);
	// benches and plants along the crack, with the view to the next shard
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		if (level >= s.top()) { continue; }
		int n = level;
		for (double x = s.start() + 5200; x < 31000; x += 2350)
		{
			if (n % 3 < 2) { if (tryPut(f.bench(1800), level, at(level, x, s.y(1050)), -950, -260, 950, 260)) { ++n; } }
			else if (tryPut(f.plant(n % 2 ? 2 : 0), level, at(level, x, s.y(950)), -420, -420, 420, 420)) { ++n; }
		}
	}
}

void FitOut::build()
{
	basement(B2);
	basement(B1);
	groundFloor();
	conferenceFloor();
	for (int level = L3; level < PLANT; ++level) { level == L18 ? cafeteria() : officeFloor(level); }
	skyLounge();
	terraceFurniture();
	checkRooms();
}

void buildFitOut(GlassShards& t)
{
	FitOut(t).build();
}
