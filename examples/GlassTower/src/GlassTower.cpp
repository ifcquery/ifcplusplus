#include "GlassTower.h"

namespace
{
	std::vector<double> heights(double (*of)(int))
	{
		std::vector<double> z;
		for (int level = B2; level < NUM_LEVELS; ++level) { z.push_back(of(level)); }
		return z;
	}
}

GlassTower::GlassTower(Author& author) : Building(author, heights(floorLevel), heights(slabTop))
{
	const Polygon &h = HIGH_PRISM, &l = LOW_PRISM;
	const Polygon basement = { h[0], h[1], l[0], l[1], l[2], l[3], l[4], h[2], h[3], h[4], h[5] };
	const Polygon both = { h[0], h[1], { BRIDGE_1, GAP_0 }, { BRIDGE_1, GAP_1 }, l[0], l[1], l[2], l[3], l[4], { BRIDGE_0, GAP_1 }, { BRIDGE_0, GAP_0 }, h[2], h[3], h[4], h[5] };
	for (int level = B2; level < NUM_LEVELS; ++level)
	{
		glass[level] = level < L1 ? basement : twin(level) ? both : h;
		slab[level] = level <= L1 ? basement : twin(level) ? both : h;
	}

	// ---- columns
	for (const auto& [axis, x, y] : { std::tuple{ "A2", 9000.0, 10500.0 }, { "A3", 9000.0, 22500.0 }, { "B1", 13500.0, 4500.0 }, { "C1", 22500.0, 4500.0 }, { "D1", 31500.0, 4500.0 }, { "F2", 37500.0, 10500.0 }, { "F3", 37500.0, 22500.0 } })
	{
		columns.push_back({ axis, x, y, L1, PLANT });
	}
	for (const auto& [axis, x, y] : { std::tuple{ "B5", 13500.0, 32100.0 }, { "C4", 22500.0, 29100.0 }, { "C6", 22500.0, 38100.0 }, { "D8", 31500.0, 44100.0 }, { "E5", 36000.0, 32100.0 }, { "E7", 36000.0, 41100.0 } })
	{
		columns.push_back({ axis, x, y, L1, L18, true });
	}
}

Tube GlassTower::columnSize(const Column& c, int level) const
{
	const int step = (level >= L15 ? 2 : level >= L8 ? 1 : 0) + (c.wing && c.axis != "B5" ? 1 : 0);		// B5 carries the bridge and two long cantilevers
	return step == 0 ? Tube{ 711, 25 } : step == 1 ? Tube{ 610, 20 } : step == 2 ? Tube{ 508, 16 } : Tube{ 406.4, 12.5 };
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
