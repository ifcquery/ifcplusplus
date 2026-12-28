#include "GlassShards.h"

#include <algorithm>

namespace
{
	std::vector<double> heights(double (*of)(int))
	{
		std::vector<double> z;
		for (int level = B2; level < NUM_LEVELS; ++level) { z.push_back(of(level)); }
		return z;
	}

	// Outline of all shards of a storey with the bridges at both ends of the cracks, counter clockwise from the northern tip
	Polygon outline(bool north, bool south, bool wing_n, bool wing_s)
	{
		const Polygon &n = NORTH_SHARD.outline, &m = MIDDLE.outline, &s = SOUTH_SHARD.outline;
		if (!north) { return m; }
		Polygon p = { n[0], n[1] };
		if (wing_n) { p.insert(p.end(), WING_N.begin() + 1, WING_N.end()); }
		p.insert(p.end(), { { REAR_1, lowerEdge(REAR_1) }, m[1], m[2] });
		if (south)
		{
			p.push_back({ REAR_1, upperEdge(REAR_1) });
			if (wing_s) { p.insert(p.end(), WING_S.begin(), WING_S.end()); }
			p.insert(p.end(), { s[2], s[0], { FRONT_0, s[0].y }, { FRONT_0, upperEdge(FRONT_0) } });
		}
		p.insert(p.end(), { m[0], { FRONT_0, lowerEdge(FRONT_0) }, { FRONT_0, n[0].y } });
		return p;
	}
}

GlassShards::GlassShards(Author& author) : Building(author, heights(floorLevel), heights(slabTop))
{
	const Polygon crack_n = { { FRONT_1, NORTH_SHARD.outline[0].y }, { FRONT_1, lowerEdge(FRONT_1) }, { REAR_0, lowerEdge(REAR_0) }, { REAR_0, NORTH_SHARD.outline[0].y } };
	const Polygon crack_s = { { FRONT_1, upperEdge(FRONT_1) }, { FRONT_1, SOUTH_SHARD.outline[0].y }, { REAR_0, SOUTH_SHARD.outline[0].y }, { REAR_0, upperEdge(REAR_0) } };
	for (int level = B2; level < NUM_LEVELS; ++level)
	{
		glass[level] = level < L1 ? BASEMENT : outline(level < NORTH_SHARD.top, level < SOUTH_SHARD.top, hasWingN(level), hasWingS(level));
		// a terrace belongs to the floor of the storey beside it
		slab[level] = level <= L1 ? BASEMENT : withoutStraightCorners(outline(hasNorth(level), hasSouth(level), level <= WING_N_ROOF, level <= WING_S_ROOF));
		if (level > L1 && hasNorth(level)) { voids[level].push_back(crack_n); }
		if (level > L1 && hasSouth(level)) { voids[level].push_back(crack_s); }
	}

	// ---- columns: one row in each shard, the edges of the floors are free. A second row stands where the shards are wide
	struct At { const char* axis; double x, y; };
	for (const At& c : { At{ "M1", -7500, 18000 }, { "M2", 0, 18000 }, { "MA3", 7500, 15700 }, { "MB3", 7500, 20300 }, { "M7", 36000, 11800 }, { "M8", 36000, 24200 } }) { columns.push_back({ c.axis, c.x, c.y, L1, MIDDLE.top, c.x == 7500 }); }
	for (const At& c : { At{ "N2", 0, 2700 }, { "N3", 7500, 1350 }, { "N4", 15000, 2700 }, { "N5", 22500, 2700 }, { "N6", 30000, 2700 }, { "NA4", 15000, -1325 }, { "NA5", 22500, -3950 }, { "NA6", 30000, -6300 } }) { columns.push_back({ c.axis, c.x, c.y, L1, NORTH_SHARD.top, true }); }
	for (const At& c : { At{ "S3", 7500, 33000 }, { "S4", 15000, 34500 }, { "S5", 22500, 33000 }, { "S6", 30000, 33000 }, { "SA5", 22500, 37600 }, { "SA6", 30000, 40500 } }) { columns.push_back({ c.axis, c.x, c.y, L1, SOUTH_SHARD.top, true }); }
	for (const At& c : { At{ "W7", 37500, -8600 }, { "W8", 37500, -2650 }, { "W9", 45000, -11000 }, { "W10", 45000, -5100 } }) { columns.push_back({ c.axis, c.x, c.y, L1, WING_N_ROOF, true }); }
	for (const At& c : { At{ "V7", 37500, 34500 }, { "V9", 43500, 34500 } }) { columns.push_back({ c.axis, c.x, c.y, L1, WING_S_ROOF, true }); }
}

Tube GlassShards::columnSize(const Column& c, int level) const
{
	if (c.to <= WING_S_ROOF) { return { 406.4, 12.5 }; }
	const int step = (level >= L19 ? 3 : level >= L13 ? 2 : level >= L7 ? 1 : 0) + (c.wing ? 1 : 0);
	return step == 0 ? Tube{ 610, 32 } : step == 1 ? Tube{ 610, 20 } : step == 2 ? Tube{ 508, 16 } : Tube{ 406.4, 12.5 };
}

const std::vector<Terrace>& terraces()
{
	const Polygon &n = NORTH_SHARD.outline, &s = SOUTH_SHARD.outline;
	static const std::vector<Terrace> all = {
		{ WING_N_ROOF, "Terrace on the northern wing", WING_N, { false, false, false, true } },
		{ WING_S_ROOF, "Terrace on the southern wing", WING_S, { false, false, false, true } },
		{ NORTH_SHARD.top, "Garden on the northern shard", { n[0], n[1], { REAR_1, lowerEdge(REAR_1) }, { REAR_0, lowerEdge(REAR_0) }, { REAR_0, n[0].y }, { FRONT_1, n[0].y }, { FRONT_1, lowerEdge(FRONT_1) }, { FRONT_0, lowerEdge(FRONT_0) }, { FRONT_0, n[0].y } },
			{ false, false, true, false, false, false, true, false, false } },
		{ SOUTH_SHARD.top, "Terrace on the southern shard", { s[0], { FRONT_0, s[0].y }, { FRONT_0, upperEdge(FRONT_0) }, { FRONT_1, upperEdge(FRONT_1) }, { FRONT_1, s[0].y }, { REAR_0, s[0].y }, { REAR_0, upperEdge(REAR_0) }, { REAR_1, upperEdge(REAR_1) }, s[2] },
			{ false, false, true, false, false, false, true, false, false } } };
	return all;
}

// A square lies between the bed in the sharp end and the others
const std::vector<Polygon>& gardenBeds()
{
	static const std::vector<Polygon> all = [] {
		const Polygon inner = offsetPolygon(NORTH_SHARD.outline, { TERRACE_EDGE + GARDEN_PATH });
		std::vector<Polygon> beds;
		for (const auto& [x0, x1] : { std::make_pair(-1e6, 9500.0), std::make_pair(14500.0, 21300.0), std::make_pair(22800.0, 1e6) }) { beds.push_back(clip(clip(inner, { x0, 0 }, { x0, -1000 }, true), { x1, 0 }, { x1, 1000 }, true)); }
		return beds;
	}();
	return all;
}

std::vector<Polygon> GlassShards::storeyEdges(int level) const
{
	std::vector<Polygon> edges = { glass[level] };
	for (const Polygon& v : voids[level]) { if (level < (v[0].y < MIDDLE.outline[0].y ? NORTH_SHARD.top : SOUTH_SHARD.top)) { edges.push_back(v); } }
	return edges;
}

std::vector<Plate> plates(int level)
{
	std::vector<Plate> result;
	if (hasNorth(level))
	{
		Plate p = { NORTH_SHARD.outline, { { 2700 }, { 0 }, { -2650 }, { -5100 } } };
		if (level <= WING_N_ROOF)
		{
			p.outline = { NORTH_SHARD.outline[0], WING_N[1], WING_N[2], WING_N[3], NORTH_SHARD.outline[2] };
			p.secondaries.insert(p.secondaries.end(), { { -7500 }, { -9900 } });
		}
		result.push_back(p);
	}
	const bool stair = level == L2;		// the opening above the main stair interrupts a beam
	result.push_back({ MIDDLE.outline, { { 9000 }, { 11800 }, { 13600 }, { 15700, -1e6, 22500 }, { 16500, 22500 }, { 18000, -1e6, 22500 }, { 19500, 22500 }, { 20300, -1e6, 22500 }, { 22400 }, { 24200 }, { 27000 } } });
	if (stair)
	{
		for (BeamLine& b : result.back().secondaries) { if (b.y == 18000) { b.x1 = 0; } }
		result.back().secondaries.push_back({ 18000, 7390, 22500 });
	}
	if (hasSouth(level))
	{
		Plate p = { SOUTH_SHARD.outline, { { 33000 }, { 36000 }, { 39000 }, { 42000 } } };
		if (level <= WING_S_ROOF) { p.outline = { SOUTH_SHARD.outline[0], WING_S[1], WING_S[2], WING_S[3], SOUTH_SHARD.outline[2] }; }
		result.push_back(p);
	}
	return result;
}

Pt fromMap(double east, double north)
{
	const double angle = MAP_POSITION.angle * PI / 180, dx = 1000 * (MAP_ORIGIN.x + east - MAP_POSITION.easting), dy = 1000 * (MAP_ORIGIN.y + north - MAP_POSITION.northing);
	return { dx * std::cos(angle) + dy * std::sin(angle), -dx * std::sin(angle) + dy * std::cos(angle) };
}

Pt toMap(double x, double y)
{
	const double angle = MAP_POSITION.angle * PI / 180;
	return { MAP_POSITION.easting - MAP_ORIGIN.x + (x * std::cos(angle) - y * std::sin(angle)) / 1000, MAP_POSITION.northing - MAP_ORIGIN.y + (x * std::sin(angle) + y * std::cos(angle)) / 1000 };
}

std::vector<AirOutlet> airOutlets(int storey)
{
	std::vector<AirOutlet> result;
	const std::vector<Plate> floor = plates(storey + 1);
	const bool wing_n = storey < WING_N_ROOF, wing_s = storey < WING_S_ROOF;
	// not below a beam: the outlets are higher than its lower flange. Away from the columns
	auto isFree = [&](const Polygon& area, const Plate& plate, double x, double y)
	{
		for (double u : { -220.0, 220.0 }) { for (double v : { -220.0, 220.0 }) { if (!contains(area, x + u, y + v)) { return false; } } }
		if (std::any_of(plate.secondaries.begin(), plate.secondaries.end(), [&](const BeamLine& b) { return x > b.x0 && x < b.x1 && std::abs(b.y - y) < 320; })) { return false; }
		return true;
	};
	auto row = [&](const Polygon& area, const Plate& plate, double x, double middle, double out, AirOutlet::Where where)		// one outlet in a raft
	{
		for (double dy : { -750.0, -450.0, 750.0, 450.0, -1050.0, 1050.0 })
		{
			if (isFree(area, plate, x, middle + out * dy)) { result.push_back({ x, middle + out * dy, where }); return; }
		}
	};
	for (const Side& s : { SIDE_N, SIDE_S })
	{
		if (storey >= s.top()) { continue; }
		const Plate& plate = s.south ? floor.back() : floor.front();
		Polygon area = offsetPolygon((s.south ? SOUTH_SHARD : NORTH_SHARD).outline, { 700 });
		std::vector<double> lines = { 10500, 13500, 16500, 19500, 25500, 28500 };
		if (s.south) { lines.erase(lines.begin(), lines.begin() + 2); }
		for (double x : lines) { for (int i = 0; i < 3; ++i) { row(area, plate, x, s.y(ZONE + 18 + 1500 + 3000 * i), s.out(), s.south ? AirOutlet::SHARD_S : AirOutlet::SHARD_N); } }
		if (s.south && wing_s)
		{
			area = offsetPolygon({ { 20000, WING_S[0].y }, WING_S[1], WING_S[2], { 20000, WING_S[3].y } }, { 700 });
			for (double x : { 34500.0, 40500.0 }) { row(area, plate, x, s.y(ZONE + 18 + 1500), s.out(), AirOutlet::SHARD_S); }
		}
		if (s.south) { result.push_back({ 10500, s.y(2130), AirOutlet::TIP_S }); }
		else { for (double x : { 4500.0, 1500.0 }) { result.push_back({ x, s.y(TIP_AIR), AirOutlet::TIP_N }); } }
		if (!s.south && wing_n) { for (const Pt& p : { Pt{ 34500, -1700 }, Pt{ 34500, -6300 }, Pt{ 34500, -8700 }, Pt{ 40500, -6300 }, Pt{ 40500, -9500 } }) { result.push_back({ p.x, p.y, AirOutlet::WING }); } }
	}
	const Plate& middle = floor[hasNorth(storey + 1) ? 1 : 0];
	const Polygon area = offsetPolygon(MIDDLE.outline, { 700 });
	for (double x : storey == L1 ? std::vector<double>{ 10500 } : std::vector<double>{ 4500, 10500 })
	{
		row(area, middle, x, MID_ZONE.y0 - 18 - 1500, -1, AirOutlet::MIDDLE_LINE);
		row(area, middle, x, MID_ZONE.y1 + 18 + 1500, 1, AirOutlet::MIDDLE_LINE);
	}
	if (storey > L1) { result.push_back({ -4500, MID_SUPPLY, AirOutlet::MIDDLE_TIP }); }
	if (storey == PLANT) { return result; }		// the plant is behind the lounge
	for (double x : { 21000.0, 24000.0, 27000.0 }) { result.push_back({ x, HALL_AIR, AirOutlet::HALL_N }); }
	for (double x : { 27000.0, 24000.0 }) { result.push_back({ x, HALL_AIR_S, AirOutlet::HALL_S }); }
	return result;
}

// Where these ducts pass the beams above the storey
const std::vector<DuctOpening>& ductOpenings(int level)
{
	static std::map<int, std::vector<DuctOpening> > all;
	const auto known_level = all.find(level);
	if (known_level != all.end()) { return known_level->second; }
	std::vector<DuctOpening>& result = all[level];
	const int storey = level - 1;
	if (storey < L1) { return result; }
	const std::vector<Plate> floor = plates(level);
	auto line = [&](const Plate& plate, double x, double y0, double y1)		// along y
	{
		for (const BeamLine& b : plate.secondaries)
		{
			const bool known = std::any_of(result.begin(), result.end(), [&](const DuctOpening& o) { return o.along_x && o.line == b.y && o.at == x; });
			if (b.y > std::min(y0, y1) && b.y < std::max(y0, y1) && x > b.x0 && x < b.x1 && !known) { result.push_back({ true, b.y, x }); }
		}
	};
	const Plate& middle = floor[hasNorth(level) ? 1 : 0];
	for (const AirOutlet& o : airOutlets(storey))
	{
		switch (o.where)
		{
		case AirOutlet::SHARD_N: line(floor.front(), o.x, SIDE_N.y(SIDE_N.supply()), o.y); break;
		case AirOutlet::SHARD_S: line(floor.back(), o.x, SIDE_S.y(SIDE_S.supply()), o.y); break;
		case AirOutlet::MIDDLE_LINE: line(middle, o.x, MID_SUPPLY, o.y); break;
		case AirOutlet::HALL_N: line(middle, o.x, 12850, o.y); break;
		default: break;
		}
	}
	if (storey < NORTH_SHARD.top) { line(floor.front(), 10500, SIDE_N.y(SIDE_N.supply()), SIDE_N.y(TIP_AIR)); result.push_back({ false, 7500, SIDE_N.y(TIP_AIR) }); }
	if (storey < WING_N_ROOF) { line(floor.front(), 28500, SIDE_N.y(SIDE_N.supply()), WING_AIR); for (double x : { 30000.0, 37500.0 }) { result.push_back({ false, x, WING_AIR }); } }
	if (storey == PLANT) { line(middle, LOUNGE_AIR, 12850, HALL_AIR); }
	if (storey < PLANT) { for (double y : { HALL_AIR_S, ROOM_AIR }) { result.push_back({ false, 30000, y }); } }
	return result;
}
