// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

namespace
{
	// Level at a corner of the facets. In a flight the stringer passes through the middle of the treads
	double stringerCorner(double angle)
	{
		if (angle < LANDING + 1 || angle > TURN - LANDING - 1) { return walkLevel(angle); }
		const int quarter = static_cast<int>(angle / 90);
		const double part = (angle - 90 * quarter - LANDING) / (90 - 2 * LANDING);
		return part < 0.01 || part > 0.99 ? walkLevel(angle) : STOREY * quarter + RISER / 2 + part * (RISERS - 1) * RISER;
	}

	double rimPart(double angle) { return std::clamp((angle - LANDING) / 34, 0.0, 1.0); }		// the rim comes out of the ground at the first steps
}

double walkLevel(double angle)
{
	const double a = std::clamp(angle, 0.0, TURN - LANDING);
	const int quarter = static_cast<int>(a / 90);
	return STOREY * (quarter + std::clamp((a - 90 * quarter - LANDING) / (90 - 2 * LANDING), 0.0, 1.0));
}

double stringerLevel(double angle)
{
	const double below = std::floor(angle / FACET + 1e-9) * FACET;
	return mix(stringerCorner(below), stringerCorner(below + FACET), (angle - below) / FACET);
}

double stairEdge(double angle)
{
	static const std::vector<Pt> table = { { 0, 14770 }, { 11.25, 14240 }, { 15.2, 13990 }, { 19.2, 13720 }, { 23.2, 13420 }, { 27.1, 13110 }, { 31.1, 12780 }, { 35.1, 12430 }, { 39, 12070 }, { 43, 11700 }, { 47, 11320 },
		{ 51, 10950 }, { 54.9, 10570 }, { 58.9, 10190 }, { 62.9, 9820 }, { 66.8, 9460 }, { 70.8, 9110 }, { 74.8, 8770 }, { 78.75, 8440 }, { 87.2, 7800 }, { 94.7, 7290 }, { 101.3, 6900 }, { 109.2, 6500 }, { 117.1, 6140 },
		{ 125.1, 5860 }, { 133, 5640 }, { 141, 5480 }, { 148.9, 5360 }, { 156.8, 5300 }, { 168.75, OUTER_EDGE } };
	return interpolate(table, angle);
}

double platformEdge(double angle)
{
	if (angle <= TURN + 180) { return OUTER_EDGE; }
	// a circle that touches the edge of the stair in the east and the inner stringer in the west
	const double radius = 4337, east = OUTER_EDGE - radius, along = -east * std::cos(angle * PI / 180);
	return along + std::sqrt(radius * radius - east * east + along * along);
}

double helixLevel(double angle) { return STOREY * angle / 90; }

double rimLevel(double angle) { return angle >= TURN ? DECK + RIM_HEIGHT : helixLevel(angle) + mix(-helixLevel(LANDING), RIM_HEIGHT, rimPart(angle)); }
double rimRadius(double angle) { return angle >= TURN ? platformEdge(angle) + RIM_OFFSET : stairEdge(angle) + RIM_OFFSET * rimPart(angle); }

Pt hullFoot(double angle)
{
	if (angle < 170)
	{
		// it covers the space below the open stair
		static const std::vector<Pt> table = { { 11.25, 14290 }, { 22.5, 13350 }, { 33.75, 12200 }, { 45, 10900 }, { 56.25, 9800 }, { 67.5, 8650 }, { 78.75, 7450 }, { 90, 6500 }, { 101.25, 5750 }, { 112.5, 5150 }, { 123.75, 4650 },
			{ 135, 4300 }, { 146.25, 3950 }, { 157.5, 3700 }, { 168.75, 3275 } };
		return { interpolate(table, angle), angle < 165 ? GROUND + 20 : 15 };		// at the end it stands on the levelling ring
	}
	if (angle < 360) { return { RING_HULL_FOOT, 20 }; }						// on the levelling ring, outside of the feet of the columns
	if (angle > TURN + 332) { return { platformEdge(angle) + 34, DECK - 290 }; }	// the last piece has no more space beside the stair, it ends at the edge of the platform
	return { angle < 360 + 1.5 * FACET ? RING_HULL_FOOT : HULL_FOOT, stringerLevel(angle - 360) + 60 };
}

double hullRadius(double angle, double z)
{
	// between a straight line and a parabola, depending on the height. At the top it passes the outer side of the rim
	// The shape follows the helix, only the end at the inner stringer follows the landings. The hull of the platform is too low for that
	Pt foot = hullFoot(angle);
	if (angle >= 360 && angle < TURN) { foot.y = helixLevel(angle - 360) + 60; }
	const double height = rimLevel(angle) - foot.y, full = 4 * STOREY + RIM_HEIGHT - 60;
	return foot.x + (rimRadius(angle) + 55 - foot.x) * std::pow(std::clamp((z - foot.y) / height, 0.0, 1.0), 1 + std::pow(height / full, 4));
}

double rodLevel(double angle, int storeys) { return helixLevel(angle) - STOREY * storeys - STRINGER_HEIGHT / 2; }

bool hasRod(double angle, int storeys)
{
	const double z = rodLevel(angle, storeys);
	return angle > FACET - 1 && z > 400 && z < rimLevel(angle) - 1800 && angle < TURN + 280 && (std::abs(std::remainder(angle - 270, 360)) > 36 || z > ENTRANCE_TOP + 100);
}

double rodRadius(double angle, int storeys)
{
	// 29 mm behind the hull, which leans outwards
	const double z = rodLevel(angle, storeys), slope = (hullRadius(angle, z + 10) - hullRadius(angle, z - 10)) / 20;
	return hullRadius(angle, z) - 29 * std::hypot(1, slope);
}

double spacerLength(int number, int storeys)
{
	const double angle = 45 * number;
	if (storeys < 1 || storeys > 3 || number >= 8 * 5 || !hasRod(angle, storeys)) { return 0; }
	const double l = rodRadius(angle, storeys) - COLUMN_RADIUS - COLUMN_DIAMETER / 2;
	return l < 170 ? 0 : l;
}

double outerEdge(double angle) { return angle > TURN ? platformEdge(angle) : stairEdge(angle); }

StrutData strutAt(int m)
{
	StrutData s;
	s.angle = 45 * m;
	s.level = walkLevel(s.angle);
	s.column = m % 8;
	s.node = m <= 2 * QUARTERS ? m - 2 : (m % 2 == 0 ? 2 * QUARTERS - 2 : 2 * QUARTERS - 1);
	s.run = outerEdge(s.angle) - STRINGER_WIDTH / 2 - COLUMN_RADIUS;
	s.rise = s.level - STRINGER_HEIGHT - 55 - nodeLevel(s.node);
	s.slope = std::atan2(s.rise, s.run);
	return s;
}

PlatformBeam platformBeam(int c)
{
	const Vec3 column = columnAxis(c, PLATFORM_BEAM_AXIS);
	PlatformBeam b;
	b.target = { c % 4 == 2 ? 0 : (column.x > 0 ? CORE_X : -CORE_X), c % 4 == 0 ? 0 : (column.y > 0 ? CORE_Y : -CORE_Y), column.z };
	b.d = normalized(column - b.target);
	b.to_column = length(column - b.target);
	b.to_edge = b.to_column + toPlatformEdge(column, b.d);
	return b;
}

double toPlatformEdge(const Vec3& from, const Vec3& d)
{
	double l = 0;
	for (double step = 2000; step > 0.001; step /= 2)
	{
		const Vec3 p = from + d * (l + step);
		l += std::hypot(p.x, p.y) < facetRadius(TURN + walkedAngle(p), [](double angle) { return platformEdge(angle) - STRINGER_WIDTH; }) ? step : 0;
	}
	return l;
}

Vec3 onCircle(double angle, double radius, double z)
{
	return { -radius * std::cos(angle * PI / 180), radius * std::sin(angle * PI / 180), z };
}

double walkedAngle(const Vec3& p)
{
	const double angle = std::atan2(p.y, -p.x) * 180 / PI;
	return angle < -1e-6 ? angle + 360 : angle;
}

Vec3 onFacet(double angle, const Radius& radius, double z)
{
	const double corner = std::floor(angle / FACET + 1e-9), t = angle / FACET - corner;
	Vec3 p = onCircle(corner * FACET, radius(corner * FACET));
	if (t > 1e-6)
	{
		p = mix(p, onCircle((corner + 1) * FACET, radius((corner + 1) * FACET)), t);
	}
	p.z = z;
	return p;
}

double facetRadius(double angle, const Radius& radius)
{
	const double corner = std::floor(angle / FACET + 1e-9);
	const Vec3 a = onCircle(corner * FACET, radius(corner * FACET)), side = onCircle((corner + 1) * FACET, radius((corner + 1) * FACET)) - a, d = outwards(angle);
	return (a.x * side.y - a.y * side.x) / (d.x * side.y - d.y * side.x);
}

std::vector<double> facetAngles(double from, double to)
{
	std::vector<double> angles = { from };
	for (double a = (std::floor(from / FACET + 1e-6) + 1) * FACET; a < to - 1e-6; a += FACET)
	{
		angles.push_back(a);
	}
	angles.push_back(to);
	return angles;
}

Mesh sweepFacets(const Polygon& section, double from, double to, const Radius& radius, const Radius& level)
{
	std::vector<std::vector<Vec3> > rings;
	for (double angle : facetAngles(from, to))
	{
		std::vector<Vec3> ring;
		for (const Pt& p : section)
		{
			ring.push_back(onFacet(angle, [&](double at) { return radius(at) + p.x; }, level(angle) + p.y));
		}
		rings.push_back(ring);
	}
	return sweep(rings, section, section);
}

Polygon channel(bool outer)
{
	Polygon p = { { -100, 0 }, { 0, 0 }, { 0, -16 }, { -90, -16 }, { -90, -284 }, { 0, -284 }, { 0, -300 }, { -100, -300 } };
	if (!outer)
	{
		for (Pt& q : p)
		{
			q.x = -100 - q.x;	// from the web, the flanges point to the axis
		}
	}
	return p;
}

double pathLength(const std::vector<Vec3>& path)
{
	double l = 0;
	for (size_t i = 1; i < path.size(); ++i)
	{
		l += length(path[i] - path[i - 1]);
	}
	return l;
}

Tower::Tower(Author& author) : a(author), design(designTower())
{
	auto kind = [&](const char* ifc_class, const char* type, const char* mark, const char* pset, int flags, const char* quantities, ClashGroup clash) { return a.addKind({ ifc_class, type, mark, pset, flags, quantities, 0, clash }); };
	constexpr int LB = KindInfo::LOAD_BEARING, EXT = KindInfo::EXTERNAL;
	spiral_stair = kind("IfcStair", "SPIRAL_STAIR", "STR", "Pset_StairCommon", LB | EXT, "", ClashGroup::STRUCTURE);
	jack = kind("IfcActuator", "HYDRAULICACTUATOR", "HJ", "Pset_ActuatorTypeCommon", 0, "", ClashGroup::STRUCTURE);
	shell = kind("IfcRoof", "FREEFORM", "RO", "Pset_RoofCommon", LB | EXT, "", ClashGroup::ENVELOPE);
	ramp = kind("IfcRampFlight", "STRAIGHT", "RP", "Pset_RampFlightCommon", 0, "", ClashGroup::OUTSIDE);
	rim = kind("IfcMember", "MEMBER", "RI", "Pset_MemberCommon", LB | EXT, "Qto_MemberBaseQuantities", ClashGroup::STRUCTURE);
	hull = kind("IfcElementAssembly", "USERDEFINED", "HU", "", 0, "", ClashGroup::ENVELOPE);
	weld = kind("IfcFastener", "WELD", "w", "Pset_ElementComponentCommon", 0, "", ClashGroup::STRUCTURE);
}

void Tower::bolts(int diameter, const std::string& grade, double grip, const Frame& frame, const std::vector<Pt>& positions, In where)
{
	for (const Pt& p : positions)
	{
		a.place(a.bolt(diameter, grade, std::round(grip * 10) / 10), frame.at(p.x, p.y, 0), where);
	}
}

PartDef* Tower::stairLight()
{
	PartDef* light = a.part(Kind::LIGHT_POINT, "Stair light", "LED spot on a post of the railing", "Aluminium", "anthracite", { a.cylinder({ 0, 0, 0 }, { 0, 0, 22 }, 60), a.cylinder({ 0, 0, 22 }, { 0, 0, 25 }, 46, "led") });
	if (light->count == 0)
	{
		light->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 6 })->with({ "Pset_LightFixtureTypeCommon", "NumberOfSources", Property::INTEGER, 1 });
	}
	return light;
}
