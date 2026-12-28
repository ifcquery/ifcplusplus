#include "FitOut.h"

#include <algorithm>
#include <stdexcept>

// Office floors, and what all floors have in common

// ---- rooms --------------------------------------------------------------------------------------------------------
std::vector<Region> FitOut::inside(int level, const std::vector<Rect>& rects, const std::vector<Rect>& voids, double distance, const Lines& lines) const
{
	const Polygon limit = t.interior(level, distance);
	std::vector<Region> regions = rectRegion(rects, voids);
	for (Region& r : regions)
	{
		if (r.outline.size() == 4 && lines.empty()) { r.outline = clipRect(limit, bounds(r.outline)); continue; }		// also right at the concave corners of a floor
		for (size_t i = 0; i < limit.size(); ++i)
		{
			// a wall cuts the region if a part of the wall lies in it
			const Pt &p = limit[i], &q = limit[(i + 1) % limit.size()];
			const double l = std::hypot(q.x - p.x, q.y - p.y), nx = -(q.y - p.y) / l * 5, ny = (q.x - p.x) / l * 5;
			int samples = 0;		// more than 300 mm: a room may begin a little before the end of a wall at a concave corner
			for (double s = 20; s < l; s += 50)
			{
				const double x = p.x + (q.x - p.x) * s / l, y = p.y + (q.y - p.y) * s / l;
				samples += contains(r.outline, x + nx, y + ny) && contains(r.outline, x - nx, y - ny);
			}
			if (samples > 6) { r.outline = clip(r.outline, p, q, true); }
		}
		for (const auto& line : lines) { r.outline = clip(r.outline, line.first, line.second, true); }
		if (!lines.empty()) { r.voids.erase(std::remove_if(r.voids.begin(), r.voids.end(), [&](const Polygon& v) { return std::none_of(v.begin(), v.end(), [&](const Pt& p) { return contains(r.outline, p.x, p.y); }); }), r.voids.end()); }		// they were in the part that is cut off
	}
	regions.erase(std::remove_if(regions.begin(), regions.end(), [](const Region& r) { return r.outline.size() < 3 || std::abs(signedArea(r.outline)) < 5e5; }), regions.end());
	return regions;
}

void FitOut::openRoom(int level, const std::string& name, const std::string& use, int persons, const std::vector<Rect>& rects, const Lines& lines, double height, bool public_area)
{
	const std::vector<Region> regions = inside(level, rects, closed[level], 300, lines);
	double total = 0;
	for (const Region& r : regions) { total += std::abs(signedArea(r.outline)); }
	for (const Region& r : regions) { room(level, name, use, r, static_cast<int>(std::lround(persons * std::abs(signedArea(r.outline)) / total)), height, public_area); }
}

void FitOut::coreRooms(int level)
{
	const bool plant = level == PLANT;
	const double to_slab = plant ? CORE_TOP : level == B2 ? 3500 : level == B1 ? 3650 : t.steel(level + 1) - z(level);
	std::vector<Rect>& c = closed[level];
	c.push_back({ CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 });
	room(level, "Lift lobby", "Circulation", Rect{ 19250, 13300, 22450, 22700 }, 0, 0, level == L1 || level == L2);
	room(level, "Stair 1", "Escape stair", Rect{ 13700, 13700, 16450, 19700 }, 0, to_slab);
	room(level, "Stair 2", "Escape stair", Rect{ 25250, 16300, 28000, 22300 }, 0, to_slab);
	room(level, "Electrical room", "Technical room", Rect{ 13700, 19950, 16450, 22300 }, 0, to_slab);
	room(level, "Data room", "Technical room", Rect{ 25250, 13700, 28000, 16050 }, 0, to_slab);
	room(level, "Air shaft south", "Shaft", Rect{ 28250, 13700, 31300, 16600 }, 0, to_slab);
	room(level, "Pipe shaft", "Shaft", Rect{ 28250, 16850, 31300, 19150 }, 0, to_slab);
	room(level, "Air shaft north", "Shaft", Rect{ 28250, 19400, 31300, 22300 }, 0, to_slab);
	if (level <= CORE_2.top)
	{
		c.push_back({ CORE_2.x0, CORE_2.y0, CORE_2.x1, CORE_2.y1 });
		room(level, "Electrical room low prism", "Technical room", Rect{ 26250, 32850, 28975, 36000 }, 0, to_slab);
		room(level, "Riser shaft", "Shaft", Rect{ 29225, 32850, 31950, 36000 }, 0, to_slab);
	}
	later.push_back([=]
	{
		solidFloor(level, { rect(19250, 13700, 22450, 22300), {} }, "Terrazzo", "terrazzo");
		solidFloor(level, { rect(13700, 19950, 16450, 22300), {} }, "Screed", "screed");
		solidFloor(level, { rect(25250, 13700, 28000, 16050), {} }, "Screed", "screed");
		if (level <= CORE_2.top) { solidFloor(level, { rect(26250, 32850, 28975, 36000), {} }, "Screed", "screed"); }
		if (level == B2)
		{
			// in front of the lowest flight of the stairs and beside it
			solidFloor(level, { { { 13705, 13705 }, { 16445, 13705 }, { 16445, 19695 }, { 15015, 19695 }, { 15015, 15015 }, { 13705, 15015 } }, {} }, "Screed", "screed");
			solidFloor(level, { { { 27995, 22295 }, { 25255, 22295 }, { 25255, 16305 }, { 26685, 16305 }, { 26685, 20985 }, { 27995, 20985 } }, {} }, "Screed", "screed");
		}
		if (plant || level < L1) { return; }
		const double h = level == L1 ? 3000 : 2700;
		liftLobby(level, h);
		for (const Pt& p : lobbySprinklers()) { t.devices.push_back({ level, InCeiling::SPRINKLER, p.x, p.y, h }); }
	});
}

// ---- walls --------------------------------------------------------------------------------------------------------
Pt FitOut::meet(const FacadeEdge& facade, const Pt& from, const Vec3& direction, double distance) const
{
	const Vec3 p = { from.x - facade.f.o.x, from.y - facade.f.o.y, 0 };
	const double s = (distance - dot(p, facade.f.y)) / dot(direction, facade.f.y);
	return { from.x + direction.x * s, from.y + direction.y * s };
}

void FitOut::wallToGlass(int level, const Pt& from, const Vec3& direction, WallType type, const FacadeEdge& facade, const std::vector<DoorAt>& doors)
{
	const Pt to = meet(facade, from, direction);
	const Cut cut = { { to.x, to.y, 0 }, -facade.f.y };
	wall(level, from, to, type, doors, 0, std::abs(dot(direction, facade.f.x)) > 0.002 ? &cut : nullptr);
	connection(level, facade, to, ceilingHeight(level) - 2);
}

void FitOut::connection(int level, const FacadeEdge& facade, const Pt& end, double height)
{
	const double s = dot(Vec3{ end.x, end.y, 0 } - facade.f.o, facade.f.x);
	const double axis = facade.mullion(static_cast<int>(std::lround(s / facade.module())));
	if (std::abs(s - axis) > 8) { throw std::runtime_error(fmt("wall on %s at %.0f, %.0f ends %.0f mm beside a mullion", t.levelName(level).c_str(), end.x, end.y, s - axis)); }
	PartDef* part = a.part(Kind::PARTITION, "Facade connection 60", "sound and fire insulated panel between a wall and a mullion", "Gypsum board", "dark frame", { a.box(-30, FRAME_1 + 2, 0, 30, WALL_END - 2, height) });
	part->length = WALL_END - FRAME_1 - 4;
	part->width = 60;
	part->height = height;
	a.place(part, facade.f.at(axis, 0, z(level)), t.storey[level]);
}

void FitOut::fireWall(int level, const Pt& from, Pt to, WallType type, const std::vector<DoorAt>& doors, const FacadeEdge* facade)
{
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	const bool along_x = std::abs(d.x) > 0.5, glazed = type == WallType::FIRE_GLASS;
	const double thickness = type == WallType::FIRE_120 ? 150 : glazed ? 70 : 125, top = t.steel(level + 1) - z(level) - 5, ceiling = ceilingHeight(level) - (glazed && level != L1 ? CEILING - SPINE : 0) - 2;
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
	else if (glazed) { for (double s : { 0.0, l - 160 }) { notches.push_back({ s - 1, top - EDGE_BEAM, s + 161, 2 * top }); } }		// both ends of the bridge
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
		// the wall to unit A goes up to the floor above, the others carry the ceiling
		const double h = height - 2;
		if (first)
		{
			fireWall(level, { r.x0 - 75, r.y0 + 75 }, { r.x1 - 22, r.y0 + 75 }, WallType::FIRE_120);		// steel plates in the core
			fireWall(level, { r.x0, r.y0 + 150 }, { r.x0, r.y1 }, WallType::FIRE_120);
			wall(level, { r.x0 + 75, r.y1 - 75 }, { r.x1, r.y1 - 75 }, WallType::FIRE_120, { { 1100, DoorType::GLASS, FIRE_DOOR, 1110 } }, h);
		}
		else
		{
			wall(level, { r.x0, r.y1 - 75 }, { r.x1, r.y1 - 75 }, WallType::FIRE_120, {}, h);
			// above the low prism the way to the east side leads through it, its doors are held open
			const std::vector<DoorAt> door = { { 960, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } };
			wall(level, { r.x0 + 75, r.y0 }, { r.x0 + 75, r.y1 - 150 }, WallType::FIRE_120, t.twin(level) ? std::vector<DoorAt>{} : door, h);
			wall(level, { r.x1 - 75, r.y0 }, { r.x1 - 75, r.y1 - 150 }, WallType::FIRE_120, door, h);
		}
		PartDef* board = a.part(Kind::CEILING, "Fire-resistant ceiling", "steel channels between two linings of fire-resistant board, EI 120 from both sides", "Gypsum board", "white", { a.box(0, 0, 0, r.x1 - r.x0 - (first ? 76 : 0), r.y1 - r.y0 - (first ? 151 : 0), 98) });
		board->width = 98;
		board->with({ "Pset_CoveringCommon", "FireRating", "EI 120" });
		a.place(board, frameAt(r.x0 + (first ? 76 : 0), r.y0 + (first ? 151 : 0), z(level) + height), t.storey[level]);
		for (double s : { 0.25, 0.75 }) { first ? downlight(level, (r.x0 + 75 + r.x1) / 2, r.y0 + (r.y1 - r.y0) * s, height) : downlight(level, r.x0 + (r.x1 - r.x0) * s, (r.y0 + r.y1 - 150) / 2, height); }
	});
}

// ---- floors -------------------------------------------------------------------------------------------------------
void FitOut::raisedFloor(int level, const std::vector<Rect>& rects, const std::string& style, const Lines& lines)
{
	std::vector<Rect> voids = { { CORE_1.x0 - 3, CORE_1.y0 - 3, TOILETS.x1 + 3, CORE_1.y1 + 3 } };
	if (level <= CORE_2.top) { voids.push_back({ CORE_2.x0 - 3, CORE_2.y0 - 3, CORE_2.x1 + 3, CORE_2.y1 + 3 }); }
	if (level == L2) { voids.push_back({ MAIN_STAIR.x0, MAIN_STAIR.y0 - 62, MAIN_STAIR.x1 + 62, MAIN_STAIR.y1 + 62 }); }		// with its balustrades
	// holes around the columns: round, or square at the edge of an area
	std::vector<Vec3> round;
	auto radius = [&](const Column& c) { return std::max(t.columnSize(c, level).diameter, t.columnSize(c, level - 1).diameter) / 2 + 12; };		// the splice is above the floor
	const std::vector<Region> whole = inside(level, rects, voids, SLAB_EDGE + 6, lines);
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
	for (const Region& r : inside(level, rects, voids, SLAB_EDGE + 6, lines))
	{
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
Polygon FitOut::area(int, const Rect& r, double distance) const
{
	return clipRect(offsetPolygon(r.y0 < GAP_0 ? HIGH_PRISM : LOW_PRISM, { distance }), r);
}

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
					const double half = d.type == InCeiling::SPRINKLER ? 45 : d.type == InCeiling::EXTRACT ? 225 : d.type == InCeiling::SUPPLY ? 175 : 95;
					if (!free(piece.outline, d.x, d.y, half)) { throw std::runtime_error(fmt("ceiling on %s: device at %.0f, %.0f is at the edge of a panel", t.levelName(level).c_str(), d.x, d.y)); }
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
	if (done.size() != planned.size()) { throw std::runtime_error(fmt("ceiling on %s: %zu of %zu devices are not in a panel", t.levelName(level).c_str(), planned.size() - done.size(), planned.size())); }
	for (const CeilingDevice& d : done)
	{
		if (d.type == InCeiling::LIGHT) { downlight(level, d.x, d.y, height); }
		else { t.devices.push_back(d); }
	}
	planned.clear();
}

// Chilled ceiling panels in the grid of 1.5 x 3 m. Every second row carries a sprinkler and an air outlet, the others a lamp
void FitOut::rafts(int level, const Polygon& area, bool low_prism)
{
	const Rect r = bounds(area);
	const double h = ceilingHeight(level), hanger = t.steel(level + 1) - z(level) - h - 5, y_grid = low_prism ? 27600 : r.y1 > 13400 ? 11250 : 750;		// the joints lie in the middle between the beams or, where a duct runs above them, below the duct
	for (int i = static_cast<int>(std::floor((r.x0 - 750) / 1500)); 750 + i * 1500.0 < r.x1; ++i)
	{
		for (int j = static_cast<int>(std::floor((r.y0 - y_grid) / 3000)); y_grid + j * 3000.0 < r.y1; ++j)
		{
			const double x = 1500 + i * 1500.0, y = y_grid + (j + 0.5) * 3000;
			const Polygon p = clipRect(area, { x - 675, y - 1425, x + 675, y + 1425 });
			if (p.size() < 3) { continue; }
			const Rect size = bounds(p);
			if (std::abs(signedArea(p)) < 2.5e5 || size.x1 - size.x0 < 250 || size.y1 - size.y0 < 250) { continue; }
			const std::vector<Piece> pieces = aroundColumns(level, p, 30);
			auto isFree = [&](double dx, double dy, double half)
			{
				return std::any_of(pieces.begin(), pieces.end(), [&](const Piece& piece) { return free(piece.outline, x + dx, y + dy, half) && std::none_of(piece.columns.begin(), piece.columns.end(), [&](const Vec3& c) { return std::hypot(c.x - x - dx, c.y - y - dy) < c.z / 2 + 1.5 * half; }); });
			};
			// the outlets are higher than the underside of the beams
			auto findOutlet = [&](const std::vector<double>& wanted)
			{
				for (double dy : wanted) { if (isFree(0, dy, 220) && std::none_of(t.beams.begin(), t.beams.end(), [&](const FrameBeam& b) { const double u = b.along_x ? y + dy : x, v = b.along_x ? x : y + dy; return b.level == level + 1 && std::abs(b.line - u) < b.section->b / 2 + 215 && v > b.from - 215 && v < b.to + 215; })) { return dy; } }
				return INF;
			};
			// a sprinkler in every second row, outlets where a duct is: in the high prism above the raft, in the low one beside it, or above the row in the east
			const bool devices = std::lround(x / 1500) % 2 == (low_prism ? 0 : 1), east = low_prism && std::abs(x - EAST_DUCT) < 1;
			const bool duct = low_prism ? devices && x < 31000 && y < 43000 : std::any_of(DUCT_LINES.begin(), DUCT_LINES.end(), [&](double line) { return std::abs(line - x) < 1; });
			double sprinkler = INF, air = INF, lamp = INF;
			// not in the middle: beside column E7, away from the next head at the glass, away from the row above the lower ceiling, and in the middle of the single offices
			double sprinkler_x = 0, wish = 0;
			if (low_prism) { wish = x == 36000 && y == 41100 ? -600 : x == 30000 && y == 44100 ? -300 : 0; }
			else if (level != L1 && x < HALL_WEST && y == 12750) { wish = 1200; }
			else if (level >= L3 && level % 3 == 1 && x == 7500 && y > 15000 && y < 19000) { sprinkler_x = 500; }
			else if (y == 5250 && (x == 22500 || x == 28500)) { sprinkler_x = x == 22500 ? 400 : 200; }		// closer to the wall of the next room
			// the next sprinkler in the same room is at least 2 m away
			auto apart = [&](double dy)
			{
				const int room = t.where(level, x + sprinkler_x, y + dy);
				return std::none_of(t.devices.begin(), t.devices.end(), [&](const CeilingDevice& d) { return d.level == level && d.type == InCeiling::SPRINKLER && std::hypot(d.x - x - sprinkler_x, d.y - y - dy) < 1995 && t.where(level, d.x, d.y) == room; });
			};
			auto findSprinkler = [&](std::vector<double> wanted)
			{
				wanted.insert(wanted.begin(), wish);
				for (double dy : wanted) { if (isFree(sprinkler_x, dy, 60) && apart(dy)) { return dy; } }
				return INF;
			};
			const double air_x = level == L2 && x == 27000 ? 12 : 0;		// beside the wall of the seminar room
			if (devices)
			{
				sprinkler = findSprinkler({ 0, 300, -300, 600, -600, 900, -900, 1050, -1050 });		// beside the hangers
				if (duct) { air = findOutlet(!low_prism ? std::vector<double>{ -750, 750, -450, 450, -1050, 1050 } : y < 30000 ? std::vector<double>{ 750, 1050 } : std::vector<double>{ -750, -1050 }); }
				if (std::abs(air - sprinkler) < 400) { const double other = findSprinkler({ 0, 300, 600, 900, 1050 }); if (other < INF) { sprinkler = other; } }
				if (std::abs(air - sprinkler) < 300) { air = INF; }
			}
			else if (east) { air = findOutlet({ -1050, 1050 }); if (air < INF && isFree(0, 0, 100)) { lamp = 0; } }
			else if (p.size() == 4 && isFree(0, 0, 100))
			{
				lamp = 0;
				if (low_prism && x == 22500 && y == 32100 && t.where(level, x, y) != t.where(level, x - 1500, y)) { sprinkler = 900; }		// between the meeting room and the lower ceiling
			}
			std::vector<Body> bodies;
			for (const Piece& piece : pieces)
			{
				std::vector<Polygon> outlet;
				std::vector<Vec3> round;
				for (const Vec3& c : piece.columns) { round.push_back({ c.x - x, c.y - y, c.z }); }
				if (air < INF && contains(piece.outline, x, y + air)) { outlet.push_back(rect(air_x - 155, air - 155, air_x + 155, air + 155)); }
				if (sprinkler < INF && contains(piece.outline, x + sprinkler_x, y + sprinkler)) { round.push_back({ sprinkler_x, sprinkler, 40 }); }
				bodies.push_back(a.extrude(a.polygon(moved(piece.outline, x, y), outlet, round), Frame{}, 40));
				for (double dx : { -400.0, 400.0 })
				{
					for (double dy : { -1200.0, 1200.0 })
					{
						if (free(piece.outline, x + dx, y + dy, 15) && std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - x - dx, c.y - y - dy) < 570; })) { bodies.push_back(a.cylinder({ dx, dy, 40 }, { dx, dy, hanger }, 6, "galvanised")); }
					}
				}
			}
			PartDef* part = a.part(Kind::CEILING, "Ceiling raft", "chilled metal ceiling with acoustic fleece, 90 W/m2", "Aluminium", "ceiling white", bodies);
			part->weight = std::abs(signedArea(p)) * 8.8e-6;
			part->width = 40;
			a.place(part, frameAt(x, y, z(level) + h), t.where(level, x, y));
			t.cooledRafts.push_back({ level, x, y, {} });
			for (const Piece& piece : pieces) { t.cooledRafts.back().pieces.push_back(piece.outline); }
			for (const auto& [type, dy] : { std::make_pair(InCeiling::SPRINKLER, sprinkler), std::make_pair(InCeiling::SUPPLY, air), std::make_pair(InCeiling::LIGHT, lamp) })
			{
				if (dy < INF) { t.devices.push_back({ level, type, x + (type == InCeiling::SUPPLY ? air_x : type == InCeiling::SPRINKLER ? sprinkler_x : 0), y + dy, h }); }
			}
		}
	}
}

void FitOut::roomPanel(int level, const Frame& room, double x0, double x1, const std::vector<Pt>& sprinklers, const Pt& outlet)
{
	const double h = ceilingHeight(level), hanger = t.steel(level + 1) - z(level) - h - 5, x = (x0 + x1) / 2, y = 2575, w = x1 - x0, d = 3450, angle = std::atan2(room.x.y, room.x.x) * 180 / PI;
	const Frame at = room.at(x, y, h), to_panel = at.inverse();
	auto local = [&](double px, double py) { const Vec3 v = to_panel.point({ px, py, 0 }); return Pt{ std::round(v.x * 10) / 10, std::round(v.y * 10) / 10 }; };
	Polygon outline;
	for (const Pt& c : rect(-w / 2, -d / 2, w / 2, d / 2)) { const Vec3 v = at.point({ c.x, c.y, 0 }); outline.push_back({ v.x, v.y }); }
	std::vector<Body> bodies;
	for (const Piece& piece : aroundColumns(level, outline, 30))
	{
		Polygon p;
		std::vector<Vec3> round;
		for (const Pt& c : piece.outline) { p.push_back(local(c.x, c.y)); }
		for (const Vec3& c : piece.columns) { const Pt q = local(c.x, c.y); round.push_back({ q.x, q.y, c.z }); }
		const Pt air = { outlet.x - x, outlet.y - y };
		for (const Pt& s : sprinklers) { if (contains(p, s.x - x, s.y - y)) { round.push_back({ s.x - x, s.y - y, 40 }); } }
		bodies.push_back(a.extrude(a.polygon(p, contains(p, air.x, air.y) ? std::vector<Polygon>{ rect(air.x - 155, air.y - 155, air.x + 155, air.y + 155) } : std::vector<Polygon>{}, round), Frame{}, 40));
	}
	for (double dx : { -w / 2 + 100, w / 2 - 100 }) { for (double dy : { -1500.0, 1500.0 })
		{
			// below a beam it ends at the flange
			Vec3 p = at.point({ dx, dy, 0 });
			double top = hanger;
			if (std::any_of(LOW_DUCT_LINES.begin(), LOW_DUCT_LINES.end(), [&](double line) { return std::abs(p.y - line) < 175; })) { p = at.point({ dx, dy * 0.75, 0 }); }		// beside the ducts
			for (const FrameBeam& b : t.beams) { if (b.level == level + 1 && std::abs(b.line - (b.along_x ? p.y : p.x)) < b.section->b / 2 + 15 && (b.along_x ? p.x : p.y) > b.from - 15 && (b.along_x ? p.x : p.y) < b.to + 15) { top = std::min(top, hanger - b.section->h); } }
			const Vec3 q = to_panel.point(p);
			bodies.push_back(a.cylinder({ q.x, q.y, 40 }, { q.x, q.y, top }, 6, "galvanised"));
		} }
	PartDef* part = a.part(Kind::CEILING, "Ceiling panel of a small room", "acoustic metal panel, parallel to the glass", "Aluminium", "ceiling white", bodies);
	part->weight = w * d * 8.8e-6;
	part->width = 40;
	a.place(part, at, t.where(level, at.o.x, at.o.y));
	auto device = [&](InCeiling type, const Pt& p) { const Vec3 v = room.point({ p.x, p.y, 0 }); t.devices.push_back({ level, type, v.x, v.y, h, angle }); };
	for (const Pt& s : sprinklers) { device(InCeiling::SPRINKLER, s); }
	device(InCeiling::SUPPLY, outlet);
	for (double side : { -1.0, 1.0 }) { device(InCeiling::LIGHT, { x + side * (w / 2 - 350), 2300 }); }
}

// Closed strip along a glass wall, with mitres at the corners
void FitOut::strip(int level, const FacadeEdge& before, const FacadeEdge& e, const FacadeEdge& after, const Rect& limit, double width)
{
	auto corner = [](const FacadeEdge& p, const FacadeEdge& q, double d) { const double k = std::tan(q.turn0 / 2); const Vec3 c = q.f.point({ d * k, d, 0 }); (void)p; return Pt{ c.x, c.y }; };
	const double d0 = FACADE_GAP, d1 = FACADE_GAP + width - 8;
	const Polygon p = clipRect({ corner(before, e, d0), corner(e, after, d0), corner(e, after, d1), corner(before, e, d1) }, limit);
	if (p.size() < 3 || std::abs(signedArea(p)) < 5e4) { return; }
	const Rect r = bounds(p);
	const double x = std::round(r.x0), y = std::round(r.y0);
	PartDef* part = a.part(Kind::CEILING, "Plasterboard ceiling", "strip along the facade, on a metal grid", "Gypsum board", "white", { a.extrude(a.polygon(moved(p, x, y)), Frame{}, 20) });
	part->width = 20;
	a.place(part, frameAt(x, y, z(level) + ceilingHeight(level)), t.storey[level]);
}

void FitOut::strips(int level, bool high_prism, const std::vector<int>& edges, const Rect& limit, double width)
{
	const std::vector<FacadeEdge>& e = high_prism ? high : low;
	const size_t n = e.size();
	for (int i : edges) { strip(level, e[(i + n - 1) % n], e[i], e[(i + 1) % n], limit, width); }
}

// Vertical board between the lower and the upper ceiling. The lower one is on the left side of the line
void FitOut::bulkhead(int level, const Pt& from, const Pt& to)
{
	const double l = std::hypot(to.x - from.x, to.y - from.y);
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	PartDef* part = a.part(Kind::CEILING, "Bulkhead", "vertical plasterboard at the side of the lower ceiling", "Gypsum board", "white", { a.box(0, -16, 0, l, -1, ceilingHeight(level) - SPINE + 40) });
	part->width = 15;
	a.place(part, Frame{ { from.x, from.y, z(level) + SPINE }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, t.storey[level]);
}

// ---- office floor -------------------------------------------------------------------------------------------------
void FitOut::table(int level, const Frame& at, const std::string& top, int seats)
{
	put(f.roundTable(900, 740, top), level, at);
	const std::string colour = fabric();
	for (int i = 0; i < seats; ++i) { put(f.visitorChair(colour), level, at.turned(45 + 360.0 * i / seats).at(0, -720, 0).turned(random.between(-10, 10))); }
}

// The hall between the units: lifts, toilets and the way to both stairs
void FitOut::hall(int level)
{
	const bool twin = t.twin(level);
	const double y1 = GAP_0 - 300;
	coreRooms(level);
	vestibule(level, VESTIBULE_1);
	vestibule(level, VESTIBULE_2);
	sanitaryRooms(level);
	std::vector<Rect> rects = { { HALL_WEST + 62.5, VESTIBULE_1.y1, 13300, 22700 }, { HALL_WEST + 62.5, 22700, TOILETS.x1, y1 }, { TOILETS.x1, EAST_DOOR + 62.5, EAST - 62.5, y1 }, { EAST - 62.5, EAST_END + 62.5, INF, y1 } };
	if (twin) { rects.push_back({ BRIDGE_0 + 300, y1, BRIDGE_1 - 300, HALL_LOW - 35 }); }
	openRoom(level, "Hall", "Circulation", 0, rects, {}, SPINE);
	later.push_back([=]
	{
		// walls
		const Vec3 east = { 1, 0, 0 };
		const double r = t.columnSize(t.columns[6], level - 1).diameter / 2 + 5;		// column F3 stands in the wall
		fireWall(level, { HALL_WEST, VESTIBULE_1.y1 }, { HALL_WEST, GAP_0 }, WallType::FIRE, { { level == L2 ? 1000.0 : 1900.0, DoorType::TIMBER, FIRE_DOOR }, { 5350, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }, &high[1]);
		if (level != L2) { fireWall(level, { UNITS, 13300 }, { UNITS, 3000 }, WallType::FIRE, {}, &high[4]); }
		fireWall(level, { TOILETS.x1, EAST_DOOR }, { INF, EAST_DOOR }, WallType::FIRE, { { 720, DoorType::GLASS, FIRE_DOOR } }, &high[5]);
		fireWall(level, { EAST, EAST_DOOR + 62.5 }, { EAST, 22500 - r }, WallType::FIRE, { { 1300, DoorType::TIMBER, FIRE_DOOR }, { 5000, DoorType::TIMBER, FIRE_DOOR } });
		fireWall(level, { EAST + r, EAST_END }, { INF, EAST_END }, WallType::FIRE, {}, &high[0]);
		wall_notches = { { ROOM_SUPPLY - EAST - 62.5 - 95, SPINE + 170, ROOM_SUPPLY - EAST - 62.5 + 95, 2 * CEILING } };
		wallToGlass(level, { EAST + 62.5, EAST_MIDDLE }, east, WallType::ACOUSTIC, high[0]);
		if (twin && level != L18) { fireWall(level, { BRIDGE_0 + BRIDGE_END, HALL_LOW }, { BRIDGE_1 - BRIDGE_END, HALL_LOW }, WallType::FIRE_GLASS, { { 2970, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 }, { 16470, DoorType::GLASS_DOUBLE, FIRE_DOOR, 1610 } }); }
		// floor
		std::vector<Rect> ground = { { HALL_WEST, 13300, 13300, 22700 }, { HALL_WEST, 22700, TOILETS.x1, GAP_0 - SLAB_EDGE - 6 }, { TOILETS.x1, EAST_DOOR, EAST, GAP_0 - SLAB_EDGE - 6 }, { EAST, EAST_END, INF, GAP_0 - SLAB_EDGE - 6 } };
		if (twin) { ground.push_back({ BRIDGE_0 + SLAB_EDGE + 6, GAP_0 - SLAB_EDGE - 6, BRIDGE_1 - SLAB_EDGE - 6, HALL_LOW }); }
		raisedFloor(level, ground, "terrazzo");
		// ceiling
		auto devices = [&](const std::vector<double>& xs, double y, InCeiling type) { for (double x : xs) { add(level, type, x, y, SPINE); } };
		const double joint = GAP_0 - FACADE_GAP;
		const Grid grid = { 750, 1500, 22710, joint - 22710 };
		if (twin && level != L18)
		{
			devices({ 15000, 18000, 21000, 24000, 27000, 30000 }, 27230, InCeiling::SPRINKLER);
			devices({ 13700, 16500, 19500, 22500, 25500, 28500, 31300 }, 27230, InCeiling::LIGHT);
			devices({ 15000, 18000, 21000, 24000, 27000, 30000 }, 25600, InCeiling::LIGHT);
			devices({ 25500, 28500 }, 26200, InCeiling::EXTRACT);
			panels(level, rect(BRIDGE_0 + FACADE_GAP, joint, BRIDGE_1 - FACADE_GAP, HALL_LOW - 65), { 750, 1500, joint, (HALL_LOW - 65 - joint) / 2 }, SPINE, true);
		}
		devices({ 12000, 15000, 18000, 21000 }, 23740, InCeiling::SPRINKLER);
		devices({ 13500, 16500, 19500, 22400 }, 23740, InCeiling::LIGHT);
		panels(level, rect(HALL_WEST + 65, 22710, VESTIBULE_2.x0 - 3, joint), grid, SPINE, true);
		devices({ 33000, 36000, 38500 }, 23740, InCeiling::SPRINKLER);
		devices({ 31500, 34500, 36950 }, 23740, InCeiling::LIGHT);
		panels(level, area(level, { VESTIBULE_2.x1 + 3, 22710, INF, joint }, FACADE_GAP), grid, SPINE, true);
		devices({ 12300 }, 20500, InCeiling::SPRINKLER);
		devices({ 12300 }, 19100, InCeiling::LIGHT);
		devices({ 12300 }, 21950, InCeiling::LIGHT);
		panels(level, rect(HALL_WEST + 65, VESTIBULE_1.y1 + 3, 13290, 22710), { HALL_WEST + 65, 1975, VESTIBULE_1.y1 + 3, (22710 - VESTIBULE_1.y1 - 3) / 3 }, SPINE, true);
		const double row = (22710 - EAST_DOOR - 65) / 5;
		for (int i = 0; i < 5; ++i) { add(level, i % 2 ? InCeiling::SPRINKLER : InCeiling::LIGHT, 36770, EAST_DOOR + 65 + (i + 0.5) * row, SPINE); }
		panels(level, rect(TOILETS.x1 + 10, EAST_DOOR + 65, EAST - 65, 22710), { TOILETS.x1 + 10, EAST - TOILETS.x1 - 75, EAST_DOOR + 65, row }, SPINE, true);
		put(f.bench(2200), level, at(level, 37200, 24300, 180));
		put(f.plant(1), level, at(level, 38450, 22950));
	});
}

// Two rooms for all units, between the hall and the slanting glass
void FitOut::sharedRooms(int level)
{
	auto add_room = [&](const std::string& name, const Rect& r, int persons)
	{
		room(level, name, "Meeting", inside(level, { r }, {}, 300).front(), persons, SPINE);
		closed[level].push_back(r);
	};
	add_room("Conference room", { EAST + 62.5, EAST_DOOR + 62.5, INF, EAST_MIDDLE - 50 }, 10);
	add_room("Meeting room", { EAST + 62.5, EAST_MIDDLE + 50, INF, EAST_END - 62.5 }, 6);
	later.push_back([=]
	{
		raisedFloor(level, { { EAST, EAST_DOOR, INF, EAST_END } }, "carpet blue");
		// lower ceiling with a gap to the glass
		const double gap = 900 - FACADE_GAP - 12;
		const Rect first = { EAST + 65, EAST_DOOR + 65, INF, EAST_MIDDLE - 52 }, second = { EAST + 65, EAST_MIDDLE + 52, INF, EAST_END - 65 };
		for (const Rect& r : { first, second })
		{
			const Polygon p = area(level, r, 900);
			const bool large = r.y0 < 17000;
			const double y = (r.y0 + r.y1) / 2 - (large ? 0 : 300);
			for (double x : large ? std::vector<double>{ 38900, 41000 } : std::vector<double>{ 38200, 40220 }) { add(level, InCeiling::SPRINKLER, x, y, SPINE); }
			add(level, InCeiling::SUPPLY, ROOM_SUPPLY, r.y0 + (large ? 1100 : 700), SPINE);
			if (large) { add(level, InCeiling::SUPPLY, 40600, r.y0 + 700, SPINE); }
			add(level, InCeiling::EXTRACT, large ? 38050 : 38300, r.y1 - 500, SPINE);
			for (double x : large ? std::vector<double>{ 39800, 41600 } : std::vector<double>{ 39500 }) { for (double dy : { -900.0, 900.0 }) { if (free(p, x, y + dy, 150)) { add(level, InCeiling::LIGHT, x, y + dy, SPINE); } } }
			panels(level, p, { 0, INF, 0, INF }, SPINE, false);
			strips(level, true, { 5, 0 }, { r.x0, r.y0, INF, r.y1 }, gap);
			for (size_t i = 0; i < p.size(); ++i)
			{
				const Pt &u = p[i], &v = p[(i + 1) % p.size()];
				if (std::abs(u.x - v.x) > 1 && std::abs(u.y - v.y) > 1) { const double l = std::hypot(v.x - u.x, v.y - u.y), dx = (v.x - u.x) / l * 14, dy = (v.y - u.y) / l * 14; bulkhead(level, { u.x + dx, u.y + dy }, { v.x - dx, v.y - dy }); }
			}
		}
		// furniture
		const Frame large = at(level, 39850, 16850), small = at(level, 39100, 20450, 90);
		put(f.table(3000, 1100, 740, "oak", true), level, large);
		chairs(level, large, 2700, 1100, fabric(), true);
		put(f.display(1450, 1350), level, at(level, EAST + 64, 17500, 90));
		put(f.roundTable(1300, 740, "white"), level, small);
		const std::string colour = fabric();
		for (int i = 0; i < 5; ++i) { put(f.visitorChair(colour), level, small.turned(20 + 72.0 * i).at(0, -900, 0)); }
		put(f.whiteboard(1500), level, at(level, 38900, EAST_MIDDLE + 52, 180));
		put(f.plant(2), level, at(level, 38000, EAST_MIDDLE - 420));
	});
}

// Ceilings of the units: rafts at the glass, a closed strip along it, and a lower metal ceiling below the main ducts. x1, x0: at the wall between A and B
void FitOut::ceilingA(int level, double x1)
{
	const Rect limit = { -INF, -INF, x1, INF };
	const double step = STRIP + FACADE_GAP;
	rafts(level, area(level, { -INF, -INF, limit.x1, LOW_ZONE - 18 }, step), false);
	rafts(level, area(level, { -INF, 13300, HALL_WEST - 78, INF }, step), false);
	panels(level, area(level, { -INF, LOW_ZONE - 18, LOW_ZONE_WEST - 18, 13300 }, step), { 0, INF, 0, INF }, CEILING, false);
	for (double x : { 7500.0, 10500.0, 13500.0, 16500.0, 19500.0, 22500.0 }) { add(level, InCeiling::SPRINKLER, x, headLine(level), SPINE); }
	for (double x : { 9000.0, 12000.0, 15000.0, 18000.0, 21000.0 }) { add(level, InCeiling::EXTRACT, x, 12260, SPINE); add(level, InCeiling::LIGHT, x + 1500, 12410, SPINE); add(level, InCeiling::LIGHT, x == 9000 ? 8100 : x, 10670, SPINE); }
	panels(level, rect(LOW_ZONE_WEST, LOW_ZONE, limit.x1, 13285), { 750, 1500, LOW_ZONE, 1742.5 }, SPINE, true);
	bulkhead(level, { LOW_ZONE_WEST - 15, LOW_ZONE }, { limit.x1, LOW_ZONE });
	bulkhead(level, { LOW_ZONE_WEST, 13285 }, { LOW_ZONE_WEST, LOW_ZONE });
	bulkhead(level, { HALL_WEST - 78, 13284 }, { LOW_ZONE_WEST - 15, 13284 });
	strips(level, true, { 1 }, { -INF, -INF, HALL_WEST - 65, INF });
	strips(level, true, { 2, 3, 4 }, limit);
}

void FitOut::ceilingB(int level, double x0)
{
	const double step = STRIP + FACADE_GAP;
	rafts(level, area(level, { x0, -INF, INF, LOW_ZONE - 18 }, step), false);
	for (double x : { 25500.0, 28500.0, 31500.0, 34500.0 }) { add(level, InCeiling::SPRINKLER, x, headLine(level), SPINE); add(level, InCeiling::LIGHT, x, 12410, SPINE); }
	if (level == L2) { add(level, InCeiling::SPRINKLER, 36890, headLine(level), SPINE); }		// beside the conference room
	for (double x : { 27000.0, 30000.0, 33000.0, 36000.0 }) { add(level, InCeiling::LIGHT, x, 10670, SPINE); if (x != 30000) { add(level, InCeiling::EXTRACT, x, 12260, SPINE); } }
	panels(level, rect(x0, LOW_ZONE, LOW_ZONE_EAST, 13285), { 750, 1500, LOW_ZONE, 1742.5 }, SPINE, true);
	bulkhead(level, { x0, LOW_ZONE }, { LOW_ZONE_EAST + 15, LOW_ZONE });
	bulkhead(level, { LOW_ZONE_EAST, LOW_ZONE }, { LOW_ZONE_EAST, EAST_DOOR - 65 });
	// between the lower ceiling and the glass
	add(level, InCeiling::SPRINKLER, 39350, 13000, CEILING);
	add(level, InCeiling::SUPPLY, 39300, 13900, CEILING);
	panels(level, area(level, { LOW_ZONE_EAST + 18, LOW_ZONE - 16, INF, EAST_DOOR - 65 }, step), { 0, INF, 0, INF }, CEILING, false);
	// to the door of the hall, below the ducts to the shared rooms
	add(level, InCeiling::LIGHT, 36700, 14050, SPINE);
	add(level, InCeiling::SPRINKLER, 36770, 14550, SPINE);
	panels(level, rect(TOILETS.x1 + 5, 13287, LOW_ZONE_EAST, EAST_DOOR - 65), { 0, INF, 0, INF }, SPINE, false);
	strips(level, true, { 4, 5 }, { x0, -INF, INF, EAST_DOOR - 65 });
}

// rows: length of the lower ceiling. depth: of the rooms along the river, which have their own ceilings. end: of the last one, along the glass.
// On the ground floor all ceilings have the same height, and the walls around the deliveries go through them
void FitOut::ceilingC(int level, int rows, double depth, double end)
{
	auto river = [&](double along) { const Vec3 p = low[2].f.point({ along, depth + 35, 0 }); return Pt{ p.x, p.y }; };
	const bool ground = level == L1;
	const double step = STRIP + FACADE_GAP, y0 = HALL_LOW + 62.5, trunk = HALL_LOW + 65 + 1500 * rows, spine = ground ? ceilingHeight(level) : SPINE, height = ceilingHeight(level), wall_y = joint(low[0], 5);
	const Pt line0 = river(0), line1 = river(1000);
	auto open = [&](const Rect& r) { const Polygon p = area(level, r, step); return depth > 0 ? clip(p, line0, line1, true) : p; };
	const Rect west = { -INF, y0, TRUNK_0 - 18, INF };
	if (depth > 0)
	{
		// the lounge behind the last room has rafts up to the glass
		auto across = [&](double s, double d) { const Vec3 p = low[2].f.point({ s, d, 0 }); return Pt{ p.x, p.y }; };
		rafts(level, clip(open(west), across(end + 75, 0), across(end + 75, 1000), true), true);
		rafts(level, clip(area(level, west, step), across(end + 95, 0), across(end + 95, -1000), true), true);
	}
	else { rafts(level, open(west), true); }
	if (ground)
	{
		rafts(level, open({ BRIDGE_1 + 100, y0, INF, wall_y - 66 }), true);
		rafts(level, open({ BRIDGE_1 + 10, wall_y + 66, INF, 36600 }), true);
	}
	else { rafts(level, open({ BRIDGE_1 + 10, y0, INF, 36600 }), true); }
	rafts(level, open({ TRUNK_1 + 18, 36600, INF, INF }), true);
	if (depth > 0) { add(level, InCeiling::SPRINKLER, 25090, 37420, height); }
	else { add(level, InCeiling::SPRINKLER, X_TRUNK_SPRINKLER, 42600, height); }
	const Rect beyond = { TRUNK_0 - 18, trunk + 18, depth > 0 ? TRUNK_1 - 3 : TRUNK_1 + 18, INF };
	if (area(level, beyond, step).size() > 2) { const Polygon p = open(beyond); if (p.size() > 2 && std::abs(signedArea(p)) > 1e5) { panels(level, p, { 0, INF, 0, INF }, height, false); } }
	const double middle = (TRUNK_0 + TRUNK_1) / 2;
	for (int i = 0; i < rows; ++i)
	{
		const double y = HALL_LOW + 65 + 1500 * (i + 0.5);
		if (i % 2 == 0) { add(level, InCeiling::SPRINKLER, X_TRUNK_SPRINKLER, i == 8 ? y - 415 : y, spine); add(level, InCeiling::LIGHT, middle - 675, y, spine); }
		else { add(level, InCeiling::LIGHT, middle + 675, y, spine); add(level, InCeiling::EXTRACT, X_TRUNK_EXTRACT, y, spine); }
	}
	panels(level, rect(TRUNK_0, HALL_LOW + 65, TRUNK_1 - 3, trunk), { TRUNK_0, (TRUNK_1 - TRUNK_0) / 2, HALL_LOW + 65, 1500 }, spine, true);
	if (!ground)
	{
		bulkhead(level, { TRUNK_0, trunk }, { TRUNK_0, HALL_LOW + 65 });
		bulkhead(level, { TRUNK_1, HALL_LOW + 65 }, { TRUNK_1, CORE_2.y0 });
		if (trunk > CORE_2.y1) { bulkhead(level, { TRUNK_1, CORE_2.y1 }, { TRUNK_1, trunk }); }
		bulkhead(level, { trunk > CORE_2.y1 ? TRUNK_1 + 16 : TRUNK_1 - 3, trunk }, { TRUNK_0 - 16, trunk });
	}
	// between the hall and the grid, and around core 2
	const double edge = GAP_1 + step;
	panels(level, rect(BRIDGE_0 + 10, GAP_1 + 200, TRUNK_0 - 18, edge - 3), { 0, INF, 0, INF }, height, false);
	add(level, InCeiling::SPRINKLER, 29450, 28980, height);
	for (double x : { 27600.0, 30600.0 }) { add(level, InCeiling::LIGHT, x, 28980, height); }
	panels(level, rect(TRUNK_1 + 18, GAP_1 + 200, ground ? BRIDGE_1 - 35 : BRIDGE_1 - 3, CORE_2.y0 - 3), { 0, INF, 0, INF }, height, false);
	panels(level, rect(TRUNK_1 + 18, CORE_2.y1 + 3, BRIDGE_1 + 10, 36600 - 40), { 0, INF, 0, INF }, height, false);
	strips(level, false, { 4 }, { -INF, -INF, BRIDGE_0 + 7, INF });
	strips(level, false, { 4 }, { BRIDGE_1 + (ground ? 97 : 7), -INF, INF, INF });
	if (ground) { strips(level, false, { 0 }, { -INF, -INF, INF, wall_y - 66 }); strips(level, false, { 0, 1, 2, 3 }, { -INF, wall_y + 66, INF, INF }); strips(level, false, { 3 }, { -INF, -INF, INF, wall_y + 64 }); }
	else { strips(level, false, { 0, 1, 2, 3 }, { -INF, -INF, INF, INF }); }
}

void FitOut::floorC(int level, const std::string& carpet)
{
	raisedFloor(level, { { -INF, GAP_1 + SLAB_EDGE + 6, BRIDGE_0 + SLAB_EDGE + 6, INF }, { BRIDGE_0 + SLAB_EDGE + 6, HALL_LOW, TRUNK_0, INF }, { TRUNK_1, HALL_LOW, BRIDGE_1 - SLAB_EDGE - 6, INF }, { BRIDGE_1 - SLAB_EDGE - 6, GAP_1 + SLAB_EDGE + 6, INF, INF } }, carpet);
	raisedFloor(level, { { TRUNK_0, HALL_LOW, TRUNK_1, INF } }, "carpet sand");
}

// Unit A: the west and south-west side of the high prism
void FitOut::unitA(int level, bool cells)
{
	const FacadeEdge &west = high[2], &corner = high[3], &south = high[4];
	const char modules[] = { 'M', "LTNK"[level % 4] };
	hub(level, at(level, HALL_WEST + 1500, 6750), modules[0], level);
	hub(level, at(level, HALL_WEST + 9000, 6750), modules[1], level);
	const double cell_x = 10050;
	const Pt joints[] = { { 0, joint(west, 3) }, { 0, joint(west, 5) }, { 0, joint(west, 7) } };
	if (cells)
	{
		for (int i = 0; i < 2; ++i)
		{
			const Rect r = { -INF, joints[i + 1].y + 50, cell_x - 25, joints[i].y - 50 };
			room(level, "Office", "Office", inside(level, { r }, {}, 300).front(), 1);
			closed[level].push_back({ r.x0, joints[i + 1].y - 50, cell_x + 25, joints[i].y + 50 });
		}
	}
	openRoom(level, "Office A", "Open office", cells ? 14 : 20, { { -INF, -INF, UNITS - 62.5, 13300 }, { -INF, 13300, HALL_WEST - 75, MIDDLE } });
	later.push_back([=]
	{
		const std::string carpet = level % 3 == 0 ? "carpet grey" : level % 3 == 1 ? "carpet blue" : "carpet green";
		raisedFloor(level, { { -INF, -INF, UNITS, LOW_ZONE }, { -INF, LOW_ZONE, HALL_WEST, MIDDLE } }, carpet);
		raisedFloor(level, { { HALL_WEST, LOW_ZONE, UNITS, 13300 } }, "carpet sand");
		ceilingA(level, UNITS - 65);

		// ---- at the glass
		cluster(level, along(level, south, 7800, 2130));
		lounge(level, along(level, corner, 4300, 1750), level);
		put(f.plant(0), level, along(level, corner, 1300, 900));
		put(f.armchair("fabric rust"), level, along(level, south, 1250, 1100).turned(-120));
		put(f.armchair("fabric rust"), level, along(level, south, 4000, 1100).turned(120));
		put(f.roundTable(450, 520, "oak"), level, along(level, south, 2850, 900));
		put(f.cabinet(3, 1100, "white", true), level, at(level, 21500, 5300, 90));
		plants(level, { { 23900, 4100 }, { 16500, 3900 } });
		if (cells)
		{
			for (int i = 0; i < 2; ++i)
			{
				const double y0 = joints[i + 1].y, y1 = joints[i].y;
				wallToGlass(level, { cell_x - 25, y0 }, { -1, 0, 0 }, WallType::ACOUSTIC, west);
				if (i == 0) { wallToGlass(level, { cell_x - 25, y1 }, { -1, 0, 0 }, WallType::ACOUSTIC, west); }
				wall(level, { cell_x, i == 1 ? y0 - 50 : y0 }, { cell_x, i == 0 ? y1 + 50 : y1 }, WallType::GLASS, { { (i == 1 ? 50.0 : 0.0) + 850, DoorType::GLASS, "" } });
				const Frame desk = at(level, 8100, (y0 + y1) / 2 + 150, -90);
				put(f.desk(true), level, desk);
				put(f.monitor(0), level, desk);
				put(f.deskSet(1), level, desk);
				put(f.taskChair(), level, desk.at(0, -720, 0).turned(12));
				put(f.visitorChair("leather"), level, desk.at(-350, 820, 0).turned(170));
				put(f.visitorChair("leather"), level, desk.at(400, 820, 0).turned(188));
				put(f.cabinet(2, 760, "oak", false), level, at(level, 8300, y1 - 285));
				put(f.plant(2), level, at(level, 9600, y1 - 420));
				++t.workplaces[level];
			}
		}
		else
		{
			cluster(level, along(level, west, 6100, 2450));
			cluster(level, along(level, west, 9700, 2450));
			plants(level, { { 7000, 20900 } });
		}
		// ---- beside the hall and the core
		put(f.pantry(3000), level, at(level, 15100, 13300 - 360));
		put(f.coffeeMachine(), level, at(level, 15400, 13300 - 300).at(0, 0, 890));
		put(f.locker(7), level, at(level, 18500, 13300 - 255));
		put(f.printer(), level, at(level, 20900, 13300 - 400));
		put(f.cabinet(2, 1100, "white", false), level, at(level, 22800, 13300 - 240));
		table(level, at(level, 7750, 23600, 20), "white", 3);
	});
}

// Unit B: the south-east side
void FitOut::unitB(int level, bool board)
{
	const FacadeEdge &south = high[4], &east = high[5];
	if (board)
	{
		hub(level, at(level, 25500 + 2250, 6750), 'M', level + 3);
	}
	else
	{
		hub(level, at(level, 25500 + 2250, 6750), "PLKT"[level % 4], level + 3);
	}
	openRoom(level, "Office B", "Open office", board ? 10 : 12, { { UNITS + 62.5, -INF, INF, 13300 }, { TOILETS.x1, 13300, INF, EAST_DOOR - 62.5 } });
	later.push_back([=]
	{
		const std::string carpet = level % 3 == 1 ? "carpet grey" : level % 3 == 2 ? "carpet blue" : "carpet green";
		raisedFloor(level, { { UNITS, -INF, INF, LOW_ZONE } }, carpet);
		raisedFloor(level, { { UNITS, LOW_ZONE, INF, 13300 }, { TOILETS.x1, 13300, INF, EAST_DOOR } }, "carpet sand");
		ceilingB(level, UNITS + 65);

		cluster(level, along(level, south, 26600 - south.f.o.x, 2150));
		cluster(level, along(level, east, 5500, 2250));
		put(f.armchair("fabric petrol"), level, along(level, east, 9900, 1000).turned(-120));
		put(f.armchair("fabric petrol"), level, along(level, east, 12200, 1000).turned(120));
		put(f.roundTable(450, 520, "oak"), level, along(level, east, 11050, 850));
		put(f.pantry(2400), level, at(level, 34600, 13300 - 360));
		put(f.coffeeMachine(), level, at(level, 34700, 13300 - 300).at(0, 0, 890));
		put(f.locker(7), level, at(level, 29300, 13300 - 255));
		put(f.printer(), level, at(level, 32300, 13300 - 400));
		plants(level, { { 25300, 9300 }, { 32700, 3900 }, { 34700, 3950 } });
	});
}

// Unit C: the low prism. plan 0: open, 1: offices along the river, 2: meeting rooms in the middle
void FitOut::unitC(int level, int plan)
{
	const FacadeEdge &east = low[0], &corner = low[1], &river = low[2];
	const double y0 = HALL_LOW + 62.5, depth = 4510;		// meets a mullion of the edge H-I
	auto onRiver = [=](double s, double d) { const Vec3 p = river.f.point({ s, d, 0 }); return Pt{ p.x, p.y }; };
	const std::vector<int> walls = { 3, 5, 7, 9, 12, 14, 16 };		// mullions between the offices
	const double last = walls.back() * river.module();
	std::vector<Rect> whole = { { -INF, y0, INF, INF } };
	if (plan == 1)
	{
		for (size_t i = 0; i < walls.size(); ++i)
		{
			const double s0 = i == 0 ? -20000 : walls[i - 1] * river.module() + 50, s1 = walls[i] * river.module() - 50;
			// the frame of the river side: left of the line is where the room is
			const Lines lines = { { onRiver(0, depth - 25), onRiver(-1000, depth - 25) }, { onRiver(s0, 0), onRiver(s0, -1000) }, { onRiver(s1, 0), onRiver(s1, 1000) } };
			const std::vector<Region> r = inside(level, whole, {}, 300, i == 0 ? Lines{ lines[0], lines[2] } : lines);
			room(level, i == 0 ? "Meeting room at the corner" : walls[i] - walls[i - 1] == 3 ? "Project room" : "Office", i == 0 ? "Meeting" : "Office", r.front(), i == 0 ? 6 : walls[i] - walls[i - 1] == 3 ? 4 : 2);
		}
		const Lines inner = { { onRiver(0, depth + 25), onRiver(1000, depth + 25) } }, end = { { onRiver(0, depth + 25), onRiver(-1000, depth + 25) }, { onRiver(last + 50, 0), onRiver(last + 50, -1000) } };
		openRoom(level, "Office C", "Open office", 12, whole, inner);
		openRoom(level, "Window lounge", "Open office", 2, whole, end);
	}
	else
	{
		if (plan == 2)
		{
			meetingRoom(level, at(level, 26250, CORE_2.y1 + 55), 4500, 3000, 'N', 8, "Workshop room");		// at the wall of the core
			meetingRoom(level, at(level, 17250, 30600), 4500, 3000, 'N', 6, "Meeting room");
		}
		else { meetingRoom(level, at(level, 17250, 30600), 4500, 3000, 'N', 6, "Meeting room"); }
		openRoom(level, "Office C", "Open office", plan == 0 ? 28 : 22, whole);
	}
	later.push_back([=]
	{
		const std::string carpet = level % 3 == 2 ? "carpet grey" : level % 3 == 0 ? "carpet blue" : "carpet green";
		floorC(level, carpet);
		ceilingC(level, plan == 1 ? 6 : 9, plan == 1 ? depth : 0, last);

		// ---- beside core 2 and at the entrance
		const Frame pantry = { { CORE_2.x1 + 360, 31400, z(level) }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
		put(f.pantry(3000), level, pantry);
		put(f.coffeeMachine(), level, pantry.at(300, 60, 890));
		table(level, at(level, 35000, 29900), "white", 4);
		table(level, at(level, 34900, 34400), "white", 4);
		if (plan != 2)
		{
			put(f.locker(7), level, at(level, 27700, CORE_2.y1 + 255, 180));
			put(f.printer(), level, at(level, 30300, CORE_2.y1 + 400, 180));
		}
		highTable(level, at(level, 9900, 30600), true);
		lounge(level, along(level, river, 26000, 1900), level + 1);
		plants(level, { { 8300, 29400 }, { 14400, 29000 }, { 22300, 31000 }, { 33300, 29000 } });
		cluster(level, along(level, east, 10100, 2550));
		if (plan != 1)
		{
			for (double s : { 7300.0, 12300.0, 17000.0, 21700.0 }) { cluster(level, along(level, river, s, 2560)); }
			lounge(level, along(level, corner, 4500, 1900), level + 2);
			if (plan == 0) { cluster(level, at(level, 29300, 38900)); }
			plants(level, { { 31900, 46900 } });
			return;
		}
		// ---- offices along the river
		cluster(level, at(level, 29300, 38700));
		cluster(level, at(level, 20000, 31300));
		for (size_t i = 0; i < walls.size(); ++i)
		{
			const double s0 = i == 0 ? 170 : walls[i - 1] * river.module(), s1 = walls[i] * river.module();
			const bool wide = s1 - s0 > 3500, first = i == 0;
			wall(level, onRiver(s0 + (first ? 0 : 0.5), depth), onRiver(s1 - 0.5, depth), WallType::GLASS, { { first ? 3300 : s1 - s0 - 800, DoorType::GLASS, "" } });
			wall(level, onRiver(s1, WALL_END), onRiver(s1, depth - 26), WallType::ACOUSTIC);
			connection(level, river, onRiver(s1, WALL_END), CEILING - 2);
			if (first) { connection(level, corner, onRiver(s0, depth), CEILING - 2); }
			const Frame room_at = along(level, river, s0, 0);
			// the outlets lie between the beams, beside a duct
			const double outlet_x[] = { 3600, 6000, 9000, 12000, 15750, 19500, 22500 }, outlet_y[] = { 4100, 3000, 2600, 4120, 3600, 3000, 3000 }, middle = first ? 2300 : (s0 + s1) / 2;
			roomPanel(level, along(level, river, 0, 0), first ? 900 : s0 + 350, s1 - 350, { { middle, 1250 }, { middle + (first ? 0 : wide ? 350 : i == 3 ? -500 : 500), 3350 } }, { outlet_x[i], outlet_y[i] });
			if (first)
			{
				const Frame table_at = room_at.at(2500, 2600, 0);
				put(f.table(2400, 1100, 740, "oak", true), level, table_at);
				chairs(level, table_at, 2100, 1100, fabric(), false);
				continue;
			}
			if (wide)
			{
				const Frame table_at = room_at.at(3100, 2000, 0);
				put(f.table(2000, 900, 740, "white", false), level, table_at);
				chairs(level, table_at, 1800, 900, fabric(), false);
				put(f.whiteboard(1500), level, room_at.at(52, 2300, 0).turned(90));
				continue;
			}
			for (double s : { -1.0, 1.0 })
			{
				const Frame desk = room_at.at((s1 - s0) / 2 + s * 420, 1700, 0).turned(s < 0 ? -90 : 90);
				put(f.desk(i % 2 == 0), level, desk);
				put(f.monitor(0), level, desk);
				put(f.deskSet(random.below(4)), level, desk);
				put(f.taskChair(), level, desk.at(0, -640, 0).turned(random.between(-8, 8)));
				++t.workplaces[level];
			}
			put(f.cabinet(1, 1100, "oak", false), level, room_at.at(500, depth - 280, 0));
		}
	});
}

void FitOut::officeFloor(int level)
{
	const bool cells = level % 3 == 1;
	hall(level);
	sharedRooms(level);
	unitA(level, cells);
	unitB(level, level % 2 == 0);
	if (t.twin(level) && level != L18) { unitC(level, level % 3); }
	place();
}

void FitOut::build()
{
	basement(B2);
	basement(B1);
	groundFloor();
	conferenceFloor();
	for (int level = L3; level <= L20; ++level)
	{
		officeFloor(level);
		if (level == L18) { winterGarden(); }
	}
	plantFloor();
	checkRooms();
}

void buildFitOut(GlassTower& t)
{
	FitOut(t).build();
}
