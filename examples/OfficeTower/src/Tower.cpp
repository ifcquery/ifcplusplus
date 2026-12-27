#include "Tower.h"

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

namespace
{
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
}

Polygon Tower::interior(int level, double distance) const { return offsetPolygon(withoutStraightCorners(glass[level]), { distance }); }

int Tower::levelAt(int level, double z) const
{
	if (z > floorLevel(level) - 1500 && (level == ROOF || z < floorLevel(level + 1)))
	{
		return level;
	}
	int at = B1;
	while (at < ROOF && z >= floorLevel(at + 1) - BUILD_UP)
	{
		++at;
	}
	return at;
}

int Tower::where(int level, double x, double y) const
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

int Tower::system(Flow flow, int level)
{
	const auto it = systems.find({ flow, level });
	if (it != systems.end())
	{
		return it->second;
	}
	const std::map<Flow, std::string> names = { { Flow::SUPPLY_AIR, "Supply air" }, { Flow::EXTRACT_AIR, "Extract air" }, { Flow::CHILLED_WATER, "Chilled water" }, { Flow::HEATING, "Heating" }, { Flow::SPRINKLER, "Sprinklers" }, { Flow::COLD_WATER, "Cold water" }, { Flow::HOT_WATER, "Hot water" },
		{ Flow::WASTE_WATER, "Waste water" }, { Flow::RAINWATER, "Rainwater" }, { Flow::ELECTRICAL, "Power" }, { Flow::LIGHTING, "Lighting" }, { Flow::DATA, "Data" }, { Flow::FIRE_ALARM, "Fire alarm" }, { Flow::CONVEYING, "Lifts" } };
	const std::string floor = level == ROOF ? "central" : level == B1 ? "B1" : "L" + std::to_string(level);
	return systems[{ flow, level }] = a.addSystem(flow, names.at(flow) + " " + floor, names.at(flow) + (level == ROOF ? ", central plant and vertical mains" : ", distribution on floor " + floor));
}

Tower::Tower(Author& author) : a(author)
{
	// ---- outlines of the storeys
	const Polygon box_1 = { { 0, 0 }, { 21000, 0 }, { 21000, -1500 }, { 45000, -1500 }, { 45000, 0 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 21000 }, { 0, 21000 } };
	// some edges are divided, because they stand above a roof or below a cantilever only in part
	const Polygon box_2 = { { 0, 0 }, { 18000, 0 }, { 18000, -2400 }, { 45000, -2400 }, { 45000, 0 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -4500, 60000 }, { -4500, 28500 }, { -3000, 28500 }, { 0, 28500 }, { 0, 21000 } };
	const Polygon tower = rect(0, 0, 45000, 36000);
	glass[B1] = { { 0, 0 }, { 45000, 0 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 21000 }, { 0, 21000 } };
	glass[L1] = { { 3000, 3000 }, { 27000, 3000 }, { 27000, 1500 }, { 43500, 1500 }, { 43500, 34500 }, { 23400, 34500 }, { 23400, 59400 }, { 3660, 59400 }, { 0, 52080 }, { 0, 21000 }, { 3000, 21000 } };
	glass[L2] = { { 3000, 3000 }, { 21000, 3000 }, { 21000, -1500 }, { 45000, -1500 }, { 45000, 0 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 21000 }, { 3000, 21000 } };
	glass[L3] = glass[L4] = box_1;
	glass[L5] = { { 0, 0 }, { 18000, 0 }, { 21000, 0 }, { 45000, 0 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 28500 }, { -3000, 21000 }, { 0, 21000 } };
	glass[L6] = glass[L7] = box_2;
	glass[L8] = { { 0, 0 }, { 18000, 0 }, { 18000, -2400 }, { 45000, -2400 }, { 45000, 0 }, { 45000, 36000 }, { SETBACK_X, 36000 }, { SETBACK_X, SETBACK_Y }, { 0, SETBACK_Y } };
	glass[L9] = { { 0, 0 }, { 18000, 0 }, { 45000, 0 }, { 45000, 36000 }, { SETBACK_X, 36000 }, { SETBACK_X, SETBACK_Y }, { 0, SETBACK_Y } };
	glass[L10] = { { 0, 0 }, { 45000, 0 }, { 45000, 36000 }, { SETBACK_X, 36000 }, { 0, 36000 }, { 0, SETBACK_Y } };
	glass[L11] = glass[L12] = tower;

	// ---- outlines of the floors. The floor of L2 leaves the lobby open
	slab[L1] = glass[B1];
	slab[L2] = { { 3120, 12000 }, { 18300, 12000 }, { 18300, 9300 }, { 21000, 9300 }, { 21000, -1500 }, { 45000, -1500 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 21000 }, { 3120, 21000 } };	// behind the posts of the lobby facade
	slab[L3] = slab[L4] = slab[L5] = withoutStraightCorners(box_1);
	slab[L6] = { { 0, 0 }, { 18000, 0 }, { 18000, -2400 }, { 45000, -2400 }, { 45000, 36000 }, { 24000, 36000 }, { 24000, 60000 }, { -4500, 60000 }, { -4500, 28500 }, { -3000, 28500 }, { -3000, 21000 }, { 0, 21000 } };
	slab[L7] = slab[L8] = withoutStraightCorners(box_2);
	slab[L9] = withoutStraightCorners(glass[L8]);
	for (int level = L10; level <= ROOF; ++level)
	{
		slab[level] = tower;
	}

	// ---- columns: a ring around the core, and the wing
	const double xs[] = { 4500, 13500, 22500, 31500, 40500 }, ys[] = { 4500, 13500, 22500, 31500 };
	auto axis = [&](double x, double y) { return std::string(1, static_cast<char>('A' + std::lround((x + 4500) / 9000 + 0.01))) + std::to_string(std::lround((y - 4500) / 9000 + 1)); };
	for (double x : xs)
	{
		for (double y : ys)
		{
			if (y == 4500 || y == 31500 || x == 4500 || x == 40500)
			{
				columns.push_back({ axis(x, y), x, y, L1, ROOF });
			}
		}
	}
	columns.push_back({ "A3", -1500, 22500, L1, L6, true });
	for (double y : { 31500.0, 40500.0, 49500.0 })
	{
		columns.push_back({ "A" + std::to_string(std::lround((y - 4500) / 9000 + 1)), -1500, y, L1, L8, true });
	}
	for (const Pt& p : { Pt{ 4500, 40500 }, Pt{ 4500, 49500 }, Pt{ 4500, 58500 }, Pt{ 13500, 49500 }, Pt{ 13500, 58500 }, Pt{ 22500, 40500 }, Pt{ 22500, 49500 }, Pt{ 22500, 58500 } })
	{
		columns.push_back({ axis(p.x, p.y), p.x, p.y, L1, L8, true });
	}
	columns.push_back({ "A7", -1500, 58500, L6, L8, true, true });
}

Tube Tower::columnSize(const Column& c, int level) const
{
	if (c.post)
	{
		return { 406.4, 12.5 };
	}
	const int step = (level >= L8 ? 2 : level >= L3 ? 1 : 0) + (c.wing ? 1 : 0);
	return step == 0 ? Tube{ 711, 20 } : step == 1 ? Tube{ 610, 16 } : Tube{ 508, 12.5 };
}

double Tower::southEdge(int level, double x) const
{
	const std::vector<std::pair<double, double> > inside = clipLine(glass[level], false, x);
	return inside.empty() ? 0 : inside.front().first;
}

Body hexagon(Author& a, const Vec3& from, const Vec3& axis, double across_flats, const std::string& style)
{
	const double depth = length(axis);
	return a.extrude(a.polygon(regularPolygon(across_flats / std::sqrt(3.0), 6)), frameZX(from, axis, std::abs(axis.x) / depth < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }), depth, style);
}

// ---- doors --------------------------------------------------------------------------------------------------------
Element placeDoor(Tower& t, const Element& wall, double wall_thickness, const Frame& at, DoorType type, double width, double height, In where, const std::string& fire_rating)
{
	Author& a = t.a;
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

// ---- stairs in the cores ------------------------------------------------------------------------------------------
std::vector<Body> solarModule(Author& a, const Frame& corner, double width, double height, double thickness)
{
	std::vector<Body> bodies = { a.extrude(a.rectangle(width, height), corner.at(width / 2, height / 2, 0), thickness, "solar") };
	const int nx = std::max(1, static_cast<int>(std::lround(width / 182))), ny = std::max(1, static_cast<int>(std::lround(height / 182)));
	for (int i = 1; i < nx; ++i) { bodies.push_back(a.extrude(a.rectangle(4, height - 24), corner.at(width * i / nx, height / 2, thickness), 0.5, "solar line")); }
	for (int i = 1; i < ny; ++i) { bodies.push_back(a.extrude(a.rectangle(width - 24, 4), corner.at(width / 2, height * i / ny, thickness), 0.5, "solar line")); }
	return bodies;
}

std::vector<Pt> screenPosts()
{
	const Rect& s = ROOF_SCREEN;
	std::vector<Pt> posts;
	const int nx = static_cast<int>(std::lround((s.x1 - s.x0) / 3000)), ny = static_cast<int>(std::lround((s.y1 - s.y0) / 3000));
	for (int i = 0; i < nx; ++i) { posts.push_back({ s.x0 + (s.x1 - s.x0) * i / nx, s.y0 }); }
	for (int i = 0; i < ny; ++i) { posts.push_back({ s.x1, s.y0 + (s.y1 - s.y0) * i / ny }); }
	for (int i = nx; i > 0; --i) { posts.push_back({ s.x0 + (s.x1 - s.x0) * i / nx, s.y1 }); }
	for (int i = ny; i > 0; --i) { posts.push_back({ s.x0, s.y0 + (s.y1 - s.y0) * i / ny }); }
	return posts;
}

void placeStair(Tower& t, int level, const Frame& corner, double shaft_width, double shaft_length, int flights, int n, const std::string& name, double height)
{
	Author& a = t.a;
	const int storey = t.storey[level];
	const double going = 280, flight_width = 1300, joint = 5, thickness = 180, waist = 175;
	if (height == 0) { height = storeyHeight(level); }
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
