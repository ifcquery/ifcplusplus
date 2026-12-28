#include "Building.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

std::string fmt(const char* format, ...)
{
	char buffer[1024];
	va_list args;
	va_start(args, format);
	std::vsnprintf(buffer, sizeof(buffer), format, args);
	va_end(args);
	return buffer;
}

Building::Building(Author& author, const std::vector<double>& floors, const std::vector<double>& slabs)
	: a(author), floors(floors), slabs(slabs), storey(floors.size()), glass(floors.size()), slab(floors.size()), voids(floors.size()), workplaces(floors.size()), toilets(floors.size())
{
}

Polygon Building::interior(int level, double distance) const { return offsetPolygon(withoutStraightCorners(glass[level]), { distance }); }

std::vector<Polygon> Building::floorEdges(int level) const
{
	std::vector<Polygon> edges = { slab[level] };
	edges.insert(edges.end(), voids[level].begin(), voids[level].end());
	return edges;
}

Intervals Building::floorLine(int level, bool along_x, double at, double distance) const
{
	Intervals line = clipLine(distance == 0 ? slab[level] : offsetPolygon(slab[level], { distance }), along_x, at);
	for (const Polygon& v : voids[level]) { for (const auto& [from, to] : clipLine(distance == 0 ? v : offsetPolygon(v, { distance }), along_x, at)) { subtract(line, from, to); } }
	return line;
}

bool Building::onFloor(int level, double x, double y) const
{
	return contains(slab[level], x, y) && std::none_of(voids[level].begin(), voids[level].end(), [&](const Polygon& v) { return contains(v, x, y); });
}

double Building::floorArea(int level) const
{
	double area = std::abs(signedArea(slab[level]));
	for (const Polygon& v : voids[level]) { area -= std::abs(signedArea(v)); }
	return area;
}

int Building::levelAt(int level, double z) const
{
	if (z > floors[level] - 1500 && (level == top() || z < floors[level + 1]))
	{
		return level;
	}
	int at = 0;
	while (at < top() && z >= floors[at + 1] - BUILD_UP)
	{
		++at;
	}
	return at;
}

int Building::where(int level, double x, double y) const
{
	for (const RoomArea& r : rooms)
	{
		if (r.level == level && contains(r.region.outline, x, y) && std::none_of(r.region.voids.begin(), r.region.voids.end(), [&](const Polygon& v) { return contains(v, x, y); }))
		{
			return r.space;
		}
	}
	return storey[level];
}

int Building::system(Flow flow, int level)
{
	const auto it = systems.find({ flow, level });
	if (it != systems.end())
	{
		return it->second;
	}
	const std::map<Flow, std::string> names = { { Flow::SUPPLY_AIR, "Supply air" }, { Flow::EXTRACT_AIR, "Extract air" }, { Flow::CHILLED_WATER, "Chilled water" }, { Flow::HEATING, "Heating" }, { Flow::SPRINKLER, "Sprinklers" }, { Flow::COLD_WATER, "Cold water" }, { Flow::HOT_WATER, "Hot water" },
		{ Flow::WASTE_WATER, "Waste water" }, { Flow::RAINWATER, "Rainwater" }, { Flow::ELECTRICAL, "Power" }, { Flow::LIGHTING, "Lighting" }, { Flow::DATA, "Data" }, { Flow::FIRE_ALARM, "Fire alarm" }, { Flow::CONVEYING, "Lifts" } };
	const std::string floor = level == top() ? "central" : levelName(level);
	return systems[{ flow, level }] = a.addSystem(flow, names.at(flow) + " " + floor, names.at(flow) + (level == top() ? ", central plant and vertical mains" : ", distribution on floor " + floor));
}

// ---- plane geometry -----------------------------------------------------------------------------------------------
Polygon withoutStraightCorners(Polygon p)
{
	for (size_t i = 0; i < p.size();)
	{
		const Pt& a = p[(i + p.size() - 1) % p.size()];
		const Pt& b = p[i];
		const Pt& c = p[(i + 1) % p.size()];
		if (std::abs((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x)) < 1)
		{
			p.erase(p.begin() + i);
		}
		else
		{
			++i;
		}
	}
	return p;
}

static bool insideConvex(const Pt& a, const Pt& b, const Pt& p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) >= 0; }

Polygon clip(const Polygon& p, const Pt& a, const Pt& b, bool left)
{
	Polygon result;
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Pt &q = p[i], &r = p[(i + 1) % p.size()];
		const bool q_in = insideConvex(a, b, q) == left, r_in = insideConvex(a, b, r) == left;
		if (q_in) { result.push_back(q); }
		if (q_in != r_in)
		{
			const double dq = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x), dr = (b.x - a.x) * (r.y - a.y) - (b.y - a.y) * (r.x - a.x), s = dq / (dq - dr);
			result.push_back({ q.x + (r.x - q.x) * s, q.y + (r.y - q.y) * s });
		}
	}
	return result;
}

Rect bounds(const Polygon& p)
{
	Rect r = { 1e30, 1e30, -1e30, -1e30 };
	for (const Pt& q : p) { r = { std::min(r.x0, q.x), std::min(r.y0, q.y), std::max(r.x1, q.x), std::max(r.y1, q.y) }; }
	return r;
}

Polygon smooth(const std::vector<Pt>& p, int steps)
{
	Polygon result;
	const size_t n = p.size();
	for (size_t i = 0; i < n; ++i)
	{
		const Pt &a = p[(i + n - 1) % n], &b = p[i], &c = p[(i + 1) % n], &d = p[(i + 2) % n];
		for (int k = 0; k < steps; ++k)
		{
			const double s = k / static_cast<double>(steps), s2 = s * s, s3 = s2 * s;
			auto f = [&](double u, double v, double w, double x) { return 500 * (2 * v + (w - u) * s + (2 * u - 5 * v + 4 * w - x) * s2 + (3 * v - u - 3 * w + x) * s3); };
			result.push_back({ f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y) });
		}
	}
	return result;
}

Intervals intersect(const Intervals& a, const Intervals& b)
{
	Intervals result;
	for (const auto& p : a)
	{
		for (const auto& q : b)
		{
			if (std::min(p.second, q.second) - std::max(p.first, q.first) > 50)
			{
				result.emplace_back(std::max(p.first, q.first), std::min(p.second, q.second));
			}
		}
	}
	return result;
}
void subtract(Intervals& a, double from, double to)
{
	Intervals result;
	for (const auto& p : a)
	{
		if (to <= p.first || from >= p.second)
		{
			result.push_back(p);
			continue;
		}
		if (from - p.first > 50) { result.emplace_back(p.first, from); }
		if (p.second - to > 50) { result.emplace_back(to, p.second); }
	}
	a = result;
}

Body hexagon(Author& a, const Vec3& from, const Vec3& axis, double across_flats, const std::string& style)
{
	const double depth = length(axis);
	return a.extrude(a.polygon(regularPolygon(across_flats / std::sqrt(3.0), 6)), frameZX(from, axis, std::abs(axis.x) / depth < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }), depth, style);
}

// ---- doors --------------------------------------------------------------------------------------------------------
Element placeDoor(Author& a, const Element& wall, double wall_thickness, const Frame& at, DoorType type, double width, double height, In where, const std::string& fire_rating)
{
	const bool two = type == DoorType::TIMBER_DOUBLE || type == DoorType::GLASS_DOUBLE, glass = type == DoorType::GLASS || type == DoorType::GLASS_DOUBLE;
	const double w = width / 2, d = wall_thickness / 2 + 12, frame = 50, leaf = glass ? 40 : 50;
	const std::string frame_style = glass ? "dark frame" : type == DoorType::STEEL ? "equipment light" : "graphite", leaf_style = type == DoorType::STEEL ? "equipment light" : "oak";
	std::vector<Body> bodies = {
		// steel frame that encloses the wall
		a.box(-w, -d, 0, -w + frame, d, height, frame_style), a.box(w - frame, -d, 0, w, d, height, frame_style), a.box(-w + frame, -d, height - frame, w - frame, d, height, frame_style) };
	const int leaves = two ? 2 : 1;
	const double clear = width - 2 * frame, lw = clear / leaves;
	for (int i = 0; i < leaves; ++i)
	{
		const double x0 = -w + frame + i * lw + 3, x1 = x0 + lw - 6, y0 = -leaf / 2, y1 = leaf / 2, z0 = 8, z1 = height - frame - 3;
		if (glass)
		{
			for (const Rect& r : { Rect{ x0, z0, x0 + 60, z1 }, Rect{ x1 - 60, z0, x1, z1 }, Rect{ x0 + 60, z0, x1 - 60, z0 + 90 }, Rect{ x0 + 60, z1 - 60, x1 - 60, z1 } })
			{
				bodies.push_back(a.box(r.x0, y0, r.y0, r.x1, y1, r.y1, "dark frame"));
			}
			bodies.push_back(a.box(x0 + 60, -6, z0 + 90, x1 - 60, 6, z1 - 60, "glass clear"));
		}
		else
		{
			bodies.push_back(a.box(x0, y0, z0, x1, y1, z1, leaf_style));
			if (type == DoorType::STEEL)
			{
				bodies.push_back(a.box(x0 + 80, y0 - 1.5, 15, x1 - 80, y0, 250, "stainless"));	// kick plate
			}
		}
		// lever handles on both sides, next to the edge that opens
		const double hx = i == 0 ? x1 - 65 : x0 + 65, inward = i == 0 ? -1 : 1;
		for (double side : { -1.0, 1.0 })
		{
			const double y = side * leaf / 2;
			bodies.push_back(a.cylinder({ hx, y, 1050 }, { hx, y + side * 8, 1050 }, 52, "stainless"));
			bodies.push_back(a.tube({ { hx, y + side * 8, 1050 }, { hx, y + side * 55, 1050 }, { hx + inward * 130, y + side * 55, 1050 } }, 9.5, "stainless"));
		}
		if (!fire_rating.empty())
		{
			bodies.push_back(a.box(x0 + lw / 2 - 130, y1, z1 - 90, x0 + lw / 2 + 130, y1 + 45, z1 - 30, "stainless"));	// door closer
		}
	}
	const char* names[] = { "Steel door", "Timber door", "Double timber door", "Glass door", "Double glass door" };
	PartDef* part = a.part(Kind::DOOR, fmt("%s %.0f x %.0f", names[static_cast<int>(type)], width, height), std::string(two ? "two leaves" : "one leaf") + (fire_rating.empty() ? "" : ", " + fire_rating) + ", steel frame",
		type == DoorType::STEEL ? "S235" : glass ? "Laminated glass" : "Oak veneer", leaf_style, bodies);
	if (part->count == 0)
	{
		part->width = width;
		part->height = height;
		part->operation = two ? "DOUBLE_DOOR_SINGLE_SWING" : "SINGLE_SWING_LEFT";
		part->with({ "Pset_DoorCommon", "HandicapAccessible", width >= 1000 })->with({ "Pset_DoorCommon", "SelfClosing", !fire_rating.empty() });
		if (!fire_rating.empty())
		{
			part->with({ "Pset_DoorCommon", "FireRating", fire_rating })->with({ "Pset_DoorCommon", "SmokeStop", true });
		}
		part->constituents = { { "Leaf", part->material }, { "Lining", "S235" } };
	}
	const Element opening = a.opening(wall, at.at(-w, -wall_thickness / 2, 0), width, wall_thickness, height);
	const Element door = a.place(part, at, where);
	a.fill(opening, door);
	return door;
}

// ---- stairs and lifts in the cores --------------------------------------------------------------------------------
void placeStair(Author& a, int storey, const Frame& corner, double shaft_width, double shaft_length, int flights, int n, const std::string& name, double height)
{
	const double going = 280, flight_width = 1300, joint = 5, thickness = 180, waist = 175;
	const double riser = height / (flights * n), run = (n - 1) * going, landing = 1320, far_landing = shaft_length - run - landing;
	const Element stair = a.group(Kind::STAIR, name, fmt("%d risers %.1f mm, going %.0f mm, clear width %.0f mm", flights * n, riser, going, flight_width - 100), corner, storey);

	Polygon steps = { { 0, 0 } };
	for (int i = 0; i < n; ++i)
	{
		steps.push_back({ i * going, (i + 1) * riser });
		if (i + 1 < n)
		{
			steps.push_back({ (i + 1) * going, (i + 1) * riser });
		}
	}
	steps.push_back({ run, (n - 1) * riser - waist });
	steps.push_back({ (waist - BUILD_UP) * going / riser, -BUILD_UP });		// the lowest flight stands on the foundation raft
	steps.push_back({ 0, -BUILD_UP });
	std::reverse(steps.begin(), steps.end());
	const Profile* profile = a.polygon(steps);
	const Frame section = { { flight_width, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };	// the section lies in the yz plane
	PartDef* flight = a.part(Kind::STAIR_FLIGHT, "Stair flight", fmt("precast, %d risers %.1f x %.0f mm", n, riser, going), "C35/45", "concrete fair-faced", { a.extrude(profile, section.at(0, 0, -flight_width), flight_width) });
	flight->risers = n;
	flight->riser = riser;
	flight->tread = going;
	flight->length = run;

	// railing next to the stair well: posts, flat bars and handrail
	std::vector<Body> rail;
	const double slope = riser / going;
	auto nosing = [&](double y) { return y * slope + riser; };
	for (int i = 0; i < n - 1; ++i)
	{
		for (double f : { 0.25, 0.75 })
		{
			const double y = (i + f) * going, top = nosing(y) + 880;
			rail.push_back(a.box(-6, y - 15, (i + 1) * riser, 6, y + 15, top, "graphite"));
		}
	}
	rail.push_back(a.tube({ { 0, 40, nosing(40) + 900 }, { 0, run - 10, nosing(run - 10) + 900 } }, 21, "stainless"));
	PartDef* railing = a.part(Kind::RAILING, "Stair railing", "flat bars 30 x 12, handrail 42.4 mm", "S235", "graphite", rail);
	railing->height = 900;
	railing->length = std::round(std::hypot(run, run * slope));
	std::vector<Body> wall_rail = { a.tube({ { 0, 40, nosing(40) + 900 }, { 0, run - 10, nosing(run - 10) + 900 } }, 21, "stainless") };
	for (double f : { 0.1, 0.5, 0.9 })
	{
		const double y = f * run;
		wall_rail.push_back(a.tube({ { 0, y, nosing(y) + 880 }, { 0, y, nosing(y) + 840 }, { -59, y, nosing(y) + 840 } }, 7, "stainless"));
	}
	PartDef* handrail = a.part(Kind::HANDRAIL, "Handrail", "42.4 mm, brackets on the wall", "1.4301", "stainless", wall_rail);
	handrail->length = railing->length;

	auto landingPart = [&](double depth)
	{
		PartDef* part = a.part(Kind::LANDING, "Stair landing", fmt("%.0f mm, on brackets in the core walls", thickness), "C35/45", "concrete fair-faced", { a.box(0, 0, -thickness, shaft_width - 2 * joint, depth - joint, 0) });
		part->width = thickness;
		return part;
	};
	for (int f = 0; f < flights; ++f)
	{
		const bool back = f % 2 == 1;	// every second flight comes back
		const double z = f * n * riser;
		const Frame lower = back ? Frame{ corner.point({ shaft_width - joint, landing + run, z }), -corner.x, -corner.y, corner.z } : corner.at(joint, landing, z);
		a.place(flight, lower, stair);
		// the well is on the right side of every flight
		a.place(railing, lower.at(flight_width - 25, 0, 0), stair);
		a.place(handrail, lower.at(joint * -1 + 65, 0, 0), stair);
		if (f + 1 < flights)
		{
			const Frame l = back ? corner.at(joint, joint, z + n * riser) : Frame{ corner.point({ shaft_width - joint, shaft_length - joint, z + n * riser }), -corner.x, -corner.y, corner.z };
			a.place(landingPart(back ? landing : far_landing), l, stair);
		}
	}
	// the landing at the upper floor
	a.place(landingPart(landing), corner.at(joint, joint, height), stair);
}

void placeLiftDoor(Author& a, const Element& wall, double thickness, const Frame& at, double width, int storey)
{
	// centre opening panels on the shaft side, stainless steel frame around the opening. y points into the shaft
	const double h = 2200, w = width / 2, d = thickness / 2, f = 60;
	std::vector<Body> bodies = { a.box(-w - f, -d - 15, 0, -w, d, h + f), a.box(w, -d - 15, 0, w + f, d, h + f), a.box(-w, -d - 15, h, w, d, h + f), a.box(-w - f, d - 80, -20, w + f, d, 0) };
	for (double side : { -1.0, 1.0 })
	{
		const double x0 = side < 0 ? -w : 1.5, x1 = side < 0 ? -1.5 : w;
		bodies.push_back(a.box(x0, d - 45, 5, x1, d - 15, h, "chrome"));
	}
	bodies.push_back(a.box(w + f, -d - 15, 1000, w + f + 90, -d, 1250, "black"));				// call button
	bodies.push_back(a.box(w + f + 25, -d - 18, 1150, w + f + 65, -d - 15, 1190, "led"));
	PartDef* part = a.part(Kind::LIFT_DOOR, fmt("Lift door %.0f x %.0f", width, h), "centre opening, two leaves, EI 60", "1.4301", "stainless", bodies);
	part->width = width;
	part->height = h;
	part->operation = "DOUBLE_DOOR_SLIDING";
	part->with({ "Pset_DoorCommon", "FireRating", "EI 60" });
	const Element opening = a.opening(wall, at.at(-w - f, -d, -20), width + 2 * f, thickness, h + f + 20);
	a.fill(opening, a.place(part, at, storey));
}

void placeLift(Building& t, const Frame& pit, double width, double depth, const LiftData& lift)
{
	Author& a = t.a;
	const double car_w = std::min(2000.0, width - 500), car_d = depth - 700, car_h = 2400, x0 = (width - car_w) / 2, y0 = 30, z = 0, t_wall = 30;
	std::vector<Body> car = {
		a.box(x0, y0, z - 60, x0 + car_w, y0 + car_d, z, "graphite"), a.box(x0, y0, z + car_h, x0 + car_w, y0 + car_d, z + car_h + 60, "stainless"),
		a.box(x0, y0 + 80, z, x0 + t_wall, y0 + car_d, z + car_h, "stainless"), a.box(x0 + car_w - t_wall, y0 + 80, z, x0 + car_w, y0 + car_d, z + car_h, "stainless"),
		a.box(x0 + t_wall, y0 + car_d - t_wall, z, x0 + car_w - t_wall, y0 + car_d, z + car_h, "oak"),
		a.box(x0 + 200, y0 + 300, z + car_h - 12, x0 + car_w - 200, y0 + car_d - 300, z + car_h, "light white"),
		a.box(x0 + t_wall, y0 + car_d - t_wall - 6, z + 1000, x0 + car_w - t_wall, y0 + car_d - t_wall, z + 2100, "mirror"),
		a.tube({ { x0 + 200, y0 + car_d - 85, z + 900 }, { x0 + car_w - 200, y0 + car_d - 85, z + 900 } }, 19, "stainless"),
		a.box(x0, y0, z, x0 + car_w / 2 - 552, y0 + 60, z + car_h, "stainless"), a.box(x0 + car_w / 2 + 552, y0, z, x0 + car_w, y0 + 60, z + car_h, "stainless") };
	PartDef* part = a.part(Kind::LIFT, lift.fire_lift ? "Fire fighting and goods lift" : "Passenger lift", fmt("machine room less, car %.0f x %.0f mm, %s", car_w, car_d, fmt(lift.fire_lift ? "1600 kg, %s" : "1275 kg, 17 persons, %s", lift.speed).c_str()), "1.4301", "stainless", car);
	part->weight = 1700;
	part->with({ "Pset_TransportElementElevator", "FireFightingLift", lift.fire_lift })->with({ "Pset_TransportElementElevator", "ClearWidth", Property::LENGTH, car_w - 60 })->with({ "Pset_TransportElementElevator", "ClearDepth", Property::LENGTH, car_d - 90 })
		->with({ "Pset_TransportElementCommon", "CapacityPeople", Property::INTEGER, lift.fire_lift ? 21.0 : 17.0 });
	const Element element = a.place(part, pit.at(0, 0, lift.car), lift.storey, lift.name);
	a.assign(t.system(Flow::CONVEYING, t.top()), element);
	const double height = lift.rails;
	auto rail = [&](double x, double y, double side)
	{
		const Polygon section = { { 0, -45 }, { 12, -45 }, { 12, -5 }, { 62, -5 }, { 62, 5 }, { 12, 5 }, { 12, 45 }, { 0, 45 } };
		return a.extrude(a.polygon(section), side > 0 ? frameAt(x, y, 0) : frameAt(x, y, 0).turned(180), height);
	};
	PartDef* rails = a.part(Kind::GUIDE_RAIL, "Guide rails T90", "for the car and the counterweight", "S235", "steel",
		{ rail(20, y0 + car_d / 2, 1), rail(width - 20, y0 + car_d / 2, -1), rail(width / 2 - 780, depth - 130, 1), rail(width / 2 + 780, depth - 130, -1) });
	rails->length = height;
	a.place(rails, pit, element);
	PartDef* counterweight = a.part(Kind::GUIDE_RAIL, "Counterweight", "steel plates in a frame", "S235", "graphite", { a.box(-690, -90, 0, 690, 90, 3200), a.box(-700, -95, 1200, 700, -90, 1400, "red") });
	a.place(counterweight, pit.at(width / 2, depth - 130, lift.counterweight), element);
}

// ---- photovoltaics -------------------------------------------------------------------------------------------------
PartDef* entranceDoor(Author& a)
{
	const double h = 2600 - 30;
	std::vector<Body> bodies = { a.box(-698, 0, 0, -650, 100, h), a.box(650, 0, 0, 698, 100, h), a.box(-650, 0, h - 60, 650, 100, h) };
	for (double s : { -1.0, 1.0 })
	{
		const double x0 = s < 0 ? -644 : 3, x1 = s < 0 ? -3 : 644;
		for (const Rect& r : { Rect{ x0, 8, x0 + 55, h - 66 }, Rect{ x1 - 55, 8, x1, h - 66 }, Rect{ x0 + 55, 8, x1 - 55, 110 }, Rect{ x0 + 55, h - 130, x1 - 55, h - 66 } })
		{
			bodies.push_back(a.box(r.x0, 25, r.y0, r.x1, 75, r.y1, "bronze"));
		}
		bodies.push_back(a.box(x0 + 55, 40, 110, x1 - 55, 60, h - 130, "glass clear"));
		for (double y : { -30.0, 130.0 })
		{
			const double edge = y < 0 ? 25 : 75, x = s * 90;
			bodies.push_back(a.tube({ { x, edge, 700 }, { x, y, 700 }, { x, y, 1900 }, { x, edge, 1900 } }, 14, "stainless"));
		}
	}
	PartDef* swing = a.part(Kind::ENTRANCE_DOOR, "Entrance door 1500 x 2600", "glass, two leaves, automatic opener", "Laminated glass", "bronze", bodies);
	swing->width = 1396;
	swing->height = h;
	swing->operation = "DOUBLE_DOOR_SINGLE_SWING";
	swing->with({ "Pset_DoorCommon", "HandicapAccessible", true })->with({ "Pset_DoorCommon", "FireExit", true });
	return swing;
}

std::vector<Body> solarModule(Author& a, const Frame& corner, double width, double height, double thickness)
{
	std::vector<Body> bodies = { a.extrude(a.rectangle(width, height), corner.at(width / 2, height / 2, 0), thickness, "solar") };
	const int nx = std::max(1, static_cast<int>(std::lround(width / 182))), ny = std::max(1, static_cast<int>(std::lround(height / 182)));
	for (int i = 1; i < nx; ++i) { bodies.push_back(a.extrude(a.rectangle(4, height - 24), corner.at(width * i / nx, height / 2, thickness), 0.5, "solar line")); }
	for (int i = 1; i < ny; ++i) { bodies.push_back(a.extrude(a.rectangle(width - 24, 4), corner.at(width / 2, height * i / ny, thickness), 0.5, "solar line")); }
	return bodies;
}
