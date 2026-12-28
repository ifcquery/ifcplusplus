#include "Interior.h"

#include <algorithm>

namespace
{
	const double ACCESSIBLE_X = 34800;		// middle of the accessible toilet
	// height of the wall in front of the pipes: below the mirrors, and above the flush valves of the urinals. 0: none
	double lowWall(bool women, bool men, bool north) { return men && north ? 1400 : (men || women) && !north ? 1060 : 0; }
	const double WALL_GAP = 2;		// between the top of a wall and the ceiling
}

// ---- rooms and walls ------------------------------------------------------------------------------------------------
int Interior::room(int level, const std::string& name, const std::string& use, const Region& region, int persons, double height, bool public_area)
{
	SpaceInfo info;
	info.number = fmt("%s.%02d", floorNumber(level) < 0 ? fmt("B%d", -floorNumber(level)).c_str() : fmt("%d", floorNumber(level)).c_str(), ++room_number[level]);
	info.name = name;
	info.occupancy = use;
	info.persons = persons;
	info.publicArea = public_area;
	info.accessible = use != "Shaft" && use != "Technical room";
	const int space = a.addSpace(t.storey[level], info, region, z(level), height > 0 ? height : ceilingHeight(level));
	t.rooms.push_back({ level, space, region });
	return space;
}

Element Interior::wall(int level, const Pt& from, const Pt& to, WallType type, const std::vector<DoorAt>& doors, double height, const Cut* end)
{
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	const Frame w = { { from.x, from.y, z(level) }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
	const double l = std::hypot(to.x - from.x, to.y - from.y);
	const double h = height > 0 ? height : ceilingHeight(level) - WALL_GAP;
	const In where = t.storey[level];
	if (!built.insert(fmt("%d %.0f %.0f %.0f %.0f", level, std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y))).second)
	{
		return {};		// two rooms share this wall
	}
	PartDef* part = nullptr;
	double thickness = 100, z0 = 0;
	// box along the wall. At a slanting end it is cut parallel to the facade
	const Vec3 normal = end ? w.inverse().direction(end->normal) : Vec3{ 1, 0, 0 };
	auto box = [&](double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "")
	{
		if (!end || x1 < l) { return a.box(x0, y0, z0, x1, y1, z1, style); }
		const double k = -normal.y / normal.x;
		return a.extrude(a.polygon({ { x0, y0 }, { l + k * y0, y0 }, { l + k * y1, y1 }, { x0, y1 } }), frameAt(0, 0, z0), z1 - z0, style);
	};
	if (type == WallType::FIRE_GLASS)
	{
		thickness = 70;
		const int n = std::max(1, static_cast<int>(std::lround(l / 1500)));
		std::vector<Body> b = { box(0, -35, 0, l, 35, 70, "dark frame"), box(0, -35, h - 70, l, 35, h, "dark frame") };
		for (int i = 0; i <= n; ++i) { b.push_back(box(i == 0 ? 0 : i * l / n - (i == n ? 60 : 25), -35, 70, i == n ? l : i * l / n + (i == 0 ? 50 : 25), 35, h - 70, "dark frame")); }
		for (int i = 0; i < n; ++i) { b.push_back(box(i * l / n + (i == 0 ? 50 : 25), -14, 70, (i + 1) * l / n - (i + 1 == n ? 60 : 25), 14, h - 70, "glass clear")); }
		part = a.part(Kind::GLASS_PARTITION, "Fire-resistant glazing", "steel frame, glass 28 mm, EI 30", "Laminated glass", "glass clear", b);
		part->constituents = { { "Glazing", "Laminated glass" }, { "Framing", "S235" } };
		part->with({ "Pset_WallCommon", "FireRating", "EI 30" });
	}
	else if (type == WallType::GLASS)
	{
		thickness = 50;
		const int n = std::max(1, static_cast<int>(std::lround(l / 1150)));
		const double pane = l / n, post = end ? 60 : 25;
		std::vector<Body> b = { box(0, -25, 0, l, 25, 40, "dark frame"), box(0, -25, h - 40, l, 25, h, "dark frame"), box(0, -25, 40, 25, 25, h - 40, "dark frame"), box(l - post, -25, 40, l, 25, h - 40, "dark frame") };
		for (int i = 0; i < n; ++i)
		{
			const double x0 = std::max(25.0, i * pane + 2), x1 = std::min(l - post, (i + 1) * pane - 2);
			b.push_back(box(x0, -6, 40, x1, 6, h - 40, "glass clear"));
			b.push_back(box(x0, -7, 850, x1, -6, 1450, "glass frosted"));		// makes the glass visible
		}
		part = a.part(Kind::GLASS_PARTITION, "Glass partition", "laminated safety glass 12 mm, sound insulation 37 dB, frosted band", "Laminated glass", "glass clear", b);
		part->constituents = { { "Glazing", "Laminated glass" }, { "Framing", "Aluminium" } };
	}
	else
	{
		z0 = type == WallType::PLASTER ? -BUILD_UP : 0;		// around the toilets on the slab, the others on the finished floor
		thickness = type == WallType::ACOUSTIC ? 100 : type == WallType::MASONRY ? 175 : type == WallType::FIRE_120 ? 150 : 125;
		std::vector<Body> b;
		if (wall_notches.empty()) { b.push_back(box(0, -thickness / 2, 0, l, thickness / 2, h - z0)); }
		for (Rect& r : wall_notches) { r.y0 -= z0; r.y1 -= z0; }
		for (const Region& r : wall_notches.empty() ? std::vector<Region>{} : rectRegion({ { 0, 0, end ? l + 120 : l, h - z0 } }, wall_notches))
		{
			b.push_back(a.extrude(a.polygon(r.outline, r.voids), Frame{ { 0, thickness / 2, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, thickness));
			if (end) { b.back().cuts.push_back({ { l, 0, 0 }, normal }); }
		}
		const char* style = type == WallType::ACOUSTIC ? "white" : "plaster";
		part = a.part(Kind::PARTITION, fmt(type == WallType::MASONRY ? "Masonry wall %.0f" : "Drywall %.0f", thickness), type == WallType::FIRE ? "metal studs, two layers of fire-resistant board on each side, F 90" : type == WallType::FIRE_120 ? "metal studs, three layers of fire-resistant board on each side, F 120" : type == WallType::MASONRY ? "calcium silicate units, plastered" : "metal studs, two layers of board on each side, 54 dB",
			type == WallType::MASONRY ? "Limestone" : "Gypsum board", style, b);
		if (type != WallType::MASONRY)
		{
			const double board = type == WallType::FIRE_120 ? 37.5 : 25;
			part->layers = { { "Gypsum board", board, "Lining" }, { "Mineral wool", thickness - 2 * board, "Cavity with studs" }, { "Gypsum board", board, "Lining" } };
		}
		if (type == WallType::FIRE || type == WallType::MASONRY)
		{
			part->with({ "Pset_WallCommon", "FireRating", "EI 90" });
		}
		if (type == WallType::FIRE_120) { part->with({ "Pset_WallCommon", "FireRating", "EI 120" }); }
	}
	part->length = l;
	part->width = thickness;
	part->height = h - z0;
	const Element element = a.place(part, w.at(0, 0, z0), where);
	t.partitions.push_back({ level, from, to, z(level) + h });
	for (const DoorAt& door : doors)
	{
		const Frame at = w.at(door.at, 0, 0);
		placeDoor(a, element, thickness, at, door.type, door.width, 2130, where, door.rating);
		t.doors.push_back({ level, at.o.x, at.o.y, door.width });
	}
	for (const Rect& r : wall_holes)
	{
		a.opening(element, w.at(r.x0, -thickness / 2, r.y0), r.x1 - r.x0, thickness, r.y1 - r.y0);
	}
	wall_holes.clear();
	wall_notches.clear();
	return element;
}

// ---- floors and ceilings --------------------------------------------------------------------------------------------
void Interior::solidFloor(int level, const Region& region, const std::string& material, const std::string& style, double thickness, const std::vector<Polygon>& surface_voids)
{
	std::vector<Body> b = { a.extrude(a.polygon(region.outline, region.voids), frameAt(0, 0, -BUILD_UP), BUILD_UP - thickness, "screed"), a.extrude(a.polygon(region.outline, surface_voids.empty() ? region.voids : surface_voids), frameAt(0, 0, -thickness), thickness, style) };
	PartDef* part = a.part(Kind::FLOORING, material == "Screed" ? "Screed with coating" : material + " floor", fmt("%.0f mm on screed", thickness), material == "Screed" ? "C30/37" : material, style, b);
	part->width = BUILD_UP;
	part->layers = { { material == "Screed" ? "C30/37" : material, thickness, "Surface" }, { "C30/37", BUILD_UP - thickness, "Screed" } };
	a.place(part, frameAt(0, 0, z(level)), t.storey[level]);
}

void Interior::downlight(int level, double x, double y, double height)
{
	PartDef* light = a.part(Kind::LIGHT_POINT, "Downlight 150", "recessed, LED 14 W, 3000 K", "Aluminium", "white", { a.extrude(a.ring(170, 140), frameAt(0, 0, -5), 5, "white"), a.cylinder({ 0, 0, -3 }, { 0, 0, 0 }, 140, "light warm") });
	light->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "RECESSED" })->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 14 });
	a.assign(t.system(Flow::LIGHTING, level), a.place(light, frameAt(x, y, z(level) + height), t.where(level, x, y)));
}

void Interior::plainCeiling(int level, const Rect& r, double height, const std::string& style, double thickness, const std::vector<Pt>& sprinklers)
{
	std::vector<Vec3> holes;
	for (const Pt& p : sprinklers) { holes.push_back({ p.x - r.x0, p.y - r.y0, 40 }); }
	PartDef* part = a.part(Kind::CEILING, "Plasterboard ceiling", "on a metal grid, acoustic perforation", "Gypsum board", style, { holes.empty() ? a.box(0, 0, 0, r.x1 - r.x0, r.y1 - r.y0, thickness) : a.extrude(a.polygon(rect(0, 0, r.x1 - r.x0, r.y1 - r.y0), {}, holes), Frame{}, thickness) });
	part->width = thickness;
	a.place(part, frameAt(r.x0, r.y0, z(level) + height), t.storey[level]);
}

// Lamp below a rough ceiling, z: height in the building
void Interior::tubeLight(int level, double x, double y, double z)
{
	PartDef* tube = a.part(Kind::LIGHT, "Linear luminaire 1500", "LED 40 W, IP 65, 4000 K", "Plastic", "white", { a.box(-750, -40, -60, 750, 40, 0, "white"), a.box(-735, -32, -64, 735, 32, -60, "light white") });
	a.assign(t.system(Flow::LIGHTING, level), a.place(tube, frameAt(x, y, z), t.where(level, x, y)));
}

// ---- groups of furniture --------------------------------------------------------------------------------------------
void Interior::cluster(int level, const Frame& at)
{
	const std::string screen = random.below(2) ? "felt" : "fabric petrol";
	const bool oak = random.below(4) == 0;
	PartDef* box = a.part(Kind::FLOOR_BOX, "Floor box", "6 x 230 V, 4 x data, flush with the floor", "1.4301", "stainless", { a.box(-130, -130, 0, 130, 130, 4), a.box(-90, -110, 4, 90, 60, 5, "graphite") });
	for (double y : { -805.0, 805.0 })
	{
		put(f.deskScreen(screen), level, at.at(0, y, 0).turned(90));
		const Element outlet = put(box, level, at.at(0, y, 0));
		a.assign(t.system(Flow::ELECTRICAL, level), outlet);
		a.assign(t.system(Flow::DATA, level), outlet);
		for (double s : { -1.0, 1.0 })
		{
			const Frame desk = at.at(s * 420, y, 0).turned(s < 0 ? -90 : 90);
			put(f.desk(oak), level, desk);
			put(f.monitor(random.below(3) == 0 ? 0 : 1), level, desk);
			put(f.deskSet(random.below(4)), level, desk);
			const double back = random.between(650, 800), side = random.between(-160, 0);		// one after the other: the order of arguments depends on the compiler
			put(f.taskChair(), level, desk.at(side, -back, 0).turned(random.between(-35, 35)));
			if (random.below(5) < 3)
			{
				put(f.pedestal(), level, desk.at(385, -20, 0));
			}
			++t.workplaces[level];
		}
	}
}

void Interior::chairs(int level, const Frame& table, double length, double width, const std::string& colour, bool heads)
{
	const int n = std::max(1, static_cast<int>(length / 750));
	for (int i = 0; i < n; ++i)
	{
		const double x = (i + 0.5) * length / n - length / 2;
		for (double s : { -1.0, 1.0 })
		{
			put(f.visitorChair(colour), level, table.at(x, s * (width / 2 + random.between(170, 290)), 0).turned((s < 0 ? 0 : 180) + random.between(-9, 9)));
		}
	}
	if (heads)
	{
		put(f.visitorChair(colour), level, table.at(-length / 2 - 230, 0, 0).turned(-90 + random.between(-8, 8)));
	}
}

void Interior::meetingRoom(int level, const Frame& at, double width, double depth, char door_side, int persons, const std::string& name, int facade_x, bool shared)
{
	auto p = [at](double x, double y) { const Vec3 v = at.point({ x, y, 0 }); return Pt{ v.x, v.y }; };
	const Pt c0 = p(50, 25), c1 = p(width - 50, depth - 25);
	const Rect net = { std::min(c0.x, c1.x), std::min(c0.y, c1.y), std::max(c0.x, c1.x), std::max(c0.y, c1.y) };
	room(level, name, "Meeting", net, persons);
	const Pt g0 = p(0, 0), g1 = p(width, depth);
	closed[level].push_back({ std::min(g0.x, g1.x), std::min(g0.y, g1.y), std::max(g0.x, g1.x), std::max(g0.y, g1.y) });
	later.push_back([=]
	{
		// glass at the sides of the facade and of the corridor, solid walls between the rooms
		const double w0 = facade_x == 1 ? 0 : 52, w1 = facade_x == 2 ? width : width - 52;
		wall(level, p(w0, 0), p(w1, 0), WallType::GLASS);
		wall(level, p(w0, depth), p(w1, depth), WallType::GLASS, door_side == 'N' ? std::vector<DoorAt>{ { 750, DoorType::GLASS, "" } } : std::vector<DoorAt>{});
		const double end = shared ? depth - 25 : depth + 25;
		if (facade_x != 1) { wall(level, p(0, -25), p(0, end), WallType::ACOUSTIC); }
		if (facade_x != 2) wall(level, p(width, -25), p(width, end), door_side == 'E' ? WallType::GLASS : WallType::ACOUSTIC, door_side == 'E' ? std::vector<DoorAt>{ { depth - 650, DoorType::GLASS, "" } } : std::vector<DoorAt>{});
		const Frame w = at.at(0, 0, z(level) - at.o.z);
		const double length = width - 2100, table_width = depth > 3500 ? 1300 : 1050;
		const Frame table = w.at(width / 2 + (door_side == 'N' ? 150 : -150), depth / 2 - (depth < 3500 ? 80 : 0), 0);
		put(f.table(length, table_width, 740, random.below(2) ? "oak" : "white", length > 3000), level, table);
		chairs(level, table, length - 200, table_width, fabric(), false);
		const double display = depth > 3500 ? 2200 : 1450;
		if (door_side == 'N' && facade_x != 2) { put(f.display(display, 1350), level, w.at(width - 52, depth / 2 - 80, 0).turned(-90)); }
		else { put(f.display(display, 1350), level, w.at(52, depth / 2, 0).turned(90)); }
		if (door_side == 'N' && facade_x == 0) { put(f.whiteboard(1500), level, w.at(52, 1000, 0).turned(90)); }
		put(f.plant(2), level, w.at(door_side == 'N' ? width - 420 : 420, 420, 0));
	});
}

void Interior::cellOffice(int level, const Frame& at, double width, double depth)
{
	auto p = [at](double x, double y) { const Vec3 v = at.point({ x, y, 0 }); return Pt{ v.x, v.y }; };
	const Pt c0 = p(100, 25), c1 = p(width - 25, depth - 25);
	const Rect net = { std::min(c0.x, c1.x), std::min(c0.y, c1.y), std::max(c0.x, c1.x), std::max(c0.y, c1.y) };
	room(level, "Office", "Office", net, 1);
	closed[level].push_back({ net.x0 - 25, net.y0 - 25, net.x1 + 25, net.y1 + 25 });
	later.push_back([=]
	{
		const Frame w = at.at(0, 0, z(level) - at.o.z);
		// x = 0 is the facade
		wall(level, p(width, 27), p(width, depth - 27), WallType::GLASS, { { depth - 800, DoorType::GLASS, "" } });
		const Frame desk = w.at(2300, depth / 2 - 100, 0).turned(-90);
		put(f.desk(true), level, desk);
		put(f.monitor(0), level, desk);
		put(f.deskSet(1), level, desk);
		put(f.taskChair(), level, desk.at(0, -720, 0).turned(12));
		put(f.visitorChair("leather"), level, desk.at(-400, 820, 0).turned(170));
		put(f.visitorChair("leather"), level, desk.at(400, 820, 0).turned(188));
		put(f.cabinet(2, 760, "oak", false), level, w.at(1300, 270, 0).turned(180));
		put(f.plant(2), level, w.at(4950, 420, 0));
		put(f.rug(1600, 2000, "carpet sand"), level, w.at(3350, depth / 2, 0));
		++t.workplaces[level];
	});
}

void Interior::lounge(int level, const Frame& at, int variant)
{
	const std::string main = variant % 3 == 0 ? "fabric petrol" : variant % 3 == 1 ? "fabric sand" : "fabric grey", accent = variant % 2 ? "fabric rust" : "fabric mustard";
	put(f.rug(3300, 2300, variant % 2 ? "carpet sand" : "carpet green"), level, at);
	put(f.sofa(variant % 2 ? 3 : 2, main), level, at.at(0, 850, 0).turned(180));
	put(f.armchair(accent), level, at.at(-800, -850, 0).turned(-14));
	put(f.armchair(accent), level, at.at(750, -870, 0).turned(16));
	put(f.roundTable(800, 380, "oak"), level, at.at(-60, -50, 0));
	put(f.roundTable(450, 520, "white"), level, at.at(560, 60, 0));
}

void Interior::highTable(int level, const Frame& at, bool lamps)
{
	put(f.table(2700, 900, 1050, "oak", false), level, at);
	for (int i = 0; i < 4; ++i)
	{
		for (double s : { -1.0, 1.0 })
		{
			const double back = random.between(600, 720), side = random.between(-60, 60);
			put(f.stool(740, i % 2 ? "fabric petrol" : "leather"), level, at.at(-1010 + i * 675 + side, s * back, 0).turned(random.between(0, 60)));
		}
	}
	if (lamps)
	{
		for (double x : { -750.0, 750.0 })
		{
			a.assign(t.system(Flow::LIGHTING, level), put(f.pendant(1150), level, at.at(x, 0, ceilingHeight(level) - (z(level) - at.o.z))));
		}
	}
}

// Module of the zone between the desks and the corridor, 4.5 x 3.0 m. The facade is at y = 0
void Interior::hub(int level, const Frame& at, char module, int number, int facade_x)
{
	const Frame w = at.at(0, 0, z(level) - at.o.z);
	const double size = module == 'B' ? 9000 : 4500, inset = 330;
	const Frame corner = facade_x == 1 ? at.at(inset, 0, 0) : at;
	switch (module)
	{
	case 'M': meetingRoom(level, corner, facade_x ? size - inset : size, 3000, 'N', 6, "Meeting room", facade_x); break;
	case 'B': meetingRoom(level, corner, facade_x ? size - inset : size, 3000, 'N', 16, "Conference room", facade_x); break;
	case 'P': later.push_back([=]
	{
		put(f.booth(), level, w.at(820, 1500, 0));
		put(f.booth(), level, w.at(2050, 1500, 0));
		put(f.cabinet(2, 1100, "fabric petrol", true), level, w.at(3560, 1500, 0));
	}); break;
	case 'L': later.push_back([=]
	{
		lounge(level, w.at(2250, 1420, 0), number);
		put(f.plant(0), level, w.at(600, 2400, 0));
		put(f.plant(2), level, w.at(4000, 2500, 0));
	}); break;
	case 'T': later.push_back([=] { highTable(level, w.at(2250, 1500, 0), true); put(f.plant(2), level, w.at(450, 400, 0)); }); break;
	case 'N': later.push_back([=]
	{
		put(f.highBackSofa("fabric rust"), level, w.at(900, 1500, 0));
		put(f.highBackSofa("fabric petrol"), level, w.at(2550, 1500, 0));
		put(f.plant(0), level, w.at(3900, 1500, 0));
	}); break;
	case 'K': later.push_back([=]
	{
		put(f.cabinet(2, 1100, "white", true), level, w.at(1150, 800, 0));
		put(f.cabinet(2, 1100, "white", true), level, w.at(2950, 800, 0));
		put(f.bookShelf(2700, level * 10 + number), level, w.at(1800, 2300, 0));
		put(f.pouf("fabric mustard"), level, w.at(3700, 2100, 0));
		put(f.pouf("fabric rust"), level, w.at(4050, 1600, 0));
	}); break;
	default: break;
	}
}

void Interior::liftLobby(int level, double h)
{
	const int number = floorNumber(level);
	// bright ceiling with a frame of light, stone on the walls between the lifts
	plainCeiling(level, { 19750, 13800, 21950, 22200 }, h, "white", 30, lobbySprinklers());
	PartDef* frame = a.part(Kind::LIGHT, "Light frame of the lift lobby", "LED profile all around, 3000 K, 420 W", "Aluminium", "led", { a.extrude(a.polygon(rect(-1190, -4290, 1190, 4290), { rect(-1130, -4230, 1130, 4230) }), Frame{}, 40) });
	a.assign(t.system(Flow::LIGHTING, level), a.place(frame, frameAt(20850, 18000, z(level) + h), t.where(level, 20850, 18000)));
	for (double y : { 14800.0, 18000.0, 21200.0 }) { downlight(level, 20850, y, h); }
	PartDef* sign = a.part(Kind::SIGN, fmt("Floor number %d", number), "acrylic letters, illuminated", "Plastic", "led", { a.box(-350, -12, 1500, 350, 0, 2200, "bronze"), a.box(-230, -16, 1560, -170, -12, 2140, "led"), a.box(-120, -16, 1560, -120 + 40.0 * (1 + number % 4), -12, 1640, "led"), a.box(-120, -16, 1700, 60 + 30.0 * (number / 4), -12, 1780, "led") });
	a.place(sign, Frame{ { 19250, 16525, z(level) }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, t.where(level, 20850, 18000));
}

// ---- toilets --------------------------------------------------------------------------------------------------------
Element Interior::sanitaryDevice(int level, PartDef* part, const Frame& at, double spread)
{
	const Element e = put(part, level, at);
	a.assign(t.system(Flow::COLD_WATER, level), e);
	a.assign(t.system(Flow::WASTE_WATER, level), e);
	t.sanitary.push_back({ level, at.o.x, at.o.y, e, spread });
	return e;
}

void Interior::sanitaryRooms(int level)
{
	const double x0 = 31900, x1 = WC_BLOCK.x1 - 125, h = t.steel(level + 1) - z(level) - 650, ceiling = 2700;
	closed[level].push_back(WC_BLOCK);
	const Rect women = { x0, 13425, x1, 16750 }, accessible = { 33750, 16875, x1, 19125 }, men = { x0, 19250, x1, 22575 };
	room(level, "Toilets women", "Toilets", women, 0, ceiling);
	room(level, "Accessible toilet", "Toilets", accessible, 0, ceiling);
	room(level, "Installation shaft", "Shaft", Rect{ 31725, 16875, 33625, 19125 }, 0, h);
	room(level, "Toilets men", "Toilets", men, 0, ceiling);
	later.push_back([=]
	{
		const double x = WC_BLOCK.x1 - 62.5;
		wall(level, { x, 13300 }, { x, 22700 }, WallType::PLASTER, { { 2700, DoorType::TIMBER, "" }, { 4700, DoorType::TIMBER, "" }, { 7050, DoorType::TIMBER, "" } }, h);
		// openings for the pipes above the ceilings, and for the exhaust air and the cold water
		const double pipes = mainHeight(level) + 80;
		const std::vector<Rect> outer = { floorNumber(level) < 0 ? Rect{ 8, mainHeight(level) - 110, 1300, mainHeight(level) + 120 } : Rect{ X_CHILLED - 70 - 31702, pipes - 52, X_SPRINKLER + 60 - 31702, pipes + 48 } };
		std::vector<Rect> inner = outer;
		inner.push_back({ X_EXHAUST - 100 - 31702, 2760, X_EXHAUST + 100 - 31702, 2960 });
		if (floorNumber(level) > 0) { inner.push_back({ 5, mainHeight(level) - 15, 45, mainHeight(level) + 25 }); }
		for (double y : { 13362.5, 16812.5, 19187.5, 22637.5 })
		{
			wall_holes = y < 14000 || y > 22000 ? outer : inner;
			if (floorNumber(level) < 0 && y > 14000) { wall_holes.push_back({ 5, 3660, 200, 3840 }); }		// waste water
			if (toiletsWithPipes(level) && y == 19187.5) { for (const Rect& r : { Rect{ 33, 165, 143, 275 }, Rect{ ACCESSIBLE_X - 31702 - 75, 165, ACCESSIBLE_X - 31702 + 55, 275 }, Rect{ ACCESSIBLE_X - 31702 - 16, 884, ACCESSIBLE_X - 31702 + 16, 916 } }) { wall_holes.push_back(r); } }
			wall(level, { 31702, y }, { x1, y }, WallType::PLASTER, {}, h + (floorNumber(level) < 0 ? 395 : 0));
		}
		if (toiletsWithPipes(level)) { wall_holes = { { 500, 535, 550, 585 }, { 573, 628, 597, 652 } }; }		// for the wash table
		wall(level, { 33687.5, 16875 }, { 33687.5, 19125 }, WallType::PLASTER, {}, h);
		for (const Rect& r : { women, accessible, men })
		{
			solidFloor(level, { rect(r.x0, r.y0, r.x1, r.y1), {} }, "Ceramic", "tile dark", 12);
			std::vector<Vec3> valves;
			for (double y : EXHAUST_VALVES) { if (r.contains(X_EXHAUST, y)) { valves.push_back({ X_EXHAUST - r.x0 - 5, y - r.y0 - 5, 132 }); } }
			PartDef* board = a.part(Kind::CEILING, "Plasterboard ceiling", "on a metal grid, moisture resistant", "Gypsum board", "white", { a.extrude(a.polygon(rect(0, 0, r.x1 - r.x0 - 10, r.y1 - r.y0 - 10), {}, valves), Frame{}, 15) });
			board->width = 15;
			a.place(board, frameAt(r.x0 + 5, r.y0 + 5, z(level) + ceiling), t.storey[level]);
			// tiles on the long walls, with a low wall in front of the pipes
			for (bool north : { false, true })
			{
				const double low = lowWall(r.y0 == women.y0, r.y0 == men.y0, north);
				const Frame side = north ? Frame{ { r.x1, r.y1, z(level) }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } } : frameAt(r.x0, r.y0, z(level));
				PartDef* tiles = a.part(Kind::WALL_LINING, "Wall tiles", "600 x 300 mm, 12 mm with adhesive, up to the ceiling", "Ceramic", "tile light", { a.box(0, 0, low, r.x1 - r.x0, 12, ceiling - 5) });
				tiles->width = 12;
				a.place(tiles, side, t.where(level, r.x0 + 500, r.y0 + 500));
				if (low > 0)
				{
					PartDef* front = a.part(Kind::PARTITION, "Low installation wall", fmt("%.0f mm high, frame for the wash tables or urinals, two layers of moisture resistant board, tiles", low), "Gypsum board", "tile light",
						{ a.box(0, PIPE_CAVITY, 0, r.x1 - r.x0, INSTALLATION_WALL, low), a.box(0, 0, low - 20, r.x1 - r.x0, PIPE_CAVITY, low) });
					front->width = INSTALLATION_WALL - PIPE_CAVITY;
					a.place(front, side, t.where(level, r.x0 + 500, r.y0 + 500));
				}
			}
		}
		// installation walls with the drains
		for (const Rect& r : { women, men })
		{
			// open at both ends for the pipes in the low walls
			const double length = r.y1 - r.y0 - 30, notch = INSTALLATION_WALL - 15, low = lowWall(true, false, false), high = lowWall(false, r.y0 == men.y0, true);
			Polygon outline = { { notch, 0 }, { length, 0 }, { length, ceiling - 5 }, { 0, ceiling - 5 }, { 0, low }, { notch, low } };
			if (high > 0) { outline = { { notch, 0 }, { length - notch, 0 }, { length - notch, high }, { length, high }, { length, ceiling - 5 }, { 0, ceiling - 5 }, { 0, low }, { notch, low } }; }
			PartDef* front = a.part(Kind::PARTITION, "Installation wall", "frame for the toilets, two layers of moisture resistant board, tiles", "Gypsum board", "tile light", { a.extrude(a.polygon(outline), Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, 40) });
			front->width = 40;
			a.place(front, frameAt(x0 - 40, r.y0 + 15, z(level)), t.where(level, r.x0 + 500, r.y0 + 500));
		}
		const Frame east = { { x0, 0, z(level) }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };		// the wall is behind x0, the pans stand towards +x
		// the toilets in the middle stand in front of the stacks of the waste water
		for (const auto& [y, width] : std::vector<std::pair<double, double> >{ { 13569, 1045 }, { 14614, 1000 }, { 15614, 1120 }, { 19394, 1020 }, { 20414, 1000 }, { 21414, 1017 } })
		{
			put(f.cubicle(width, 1420), level, east.at(y, -1450, 0));
			sanitaryDevice(level, f.toilet(), east.at(y + width / 2 - 14, 0, 0));
			++t.toilets[level];
		}
		const Frame south = frameAt(0, 0, z(level)).turned(180);
		const double women_front = women.y0 + INSTALLATION_WALL + 1, men_front = men.y0 + INSTALLATION_WALL + 1;
		sanitaryDevice(level, f.basins(2, 1700), south.at(-34500, -women_front, 0), 425);
		put(f.mirror(1700), level, south.at(-34500, -(women.y0 + 13), 0));
		put(f.towelDispenser(), level, frameAt(35600, women.y1 - 13, z(level)));
		sanitaryDevice(level, f.basins(2, 1500), south.at(-34250, -men_front, 0), 375);
		put(f.mirror(1500), level, south.at(-34250, -(men.y0 + 13), 0));
		put(f.towelDispenser(), level, south.at(-35500, -men_front, 0));
		for (double u : { 33800.0, 34550.0, 35300.0 }) { sanitaryDevice(level, f.urinal(), frameAt(u, men.y1 - INSTALLATION_WALL - 1, z(level))); }
		// accessible toilet: space of 900 mm on both sides of the pan, 1500 x 1500 mm in front of it
		sanitaryDevice(level, f.toilet(), frameAt(ACCESSIBLE_X, accessible.y1 - 13, z(level)));
		put(f.grabRails(), level, frameAt(ACCESSIBLE_X, accessible.y1 - 13, z(level)));
		const Frame at_shaft = { { accessible.x0 + 1, 17400, z(level) }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
		sanitaryDevice(level, f.basins(1, 700), at_shaft);
		put(f.mirror(700), level, at_shaft);
		++t.toilets[level];
		for (const Pt& p : { Pt{ 32600, 14000 }, Pt{ 32600, 16100 }, Pt{ 34500, 14300 }, Pt{ 34500, 15900 }, Pt{ 34850, 17500 }, Pt{ 34850, 18600 }, Pt{ 32600, 19900 }, Pt{ 32600, 21900 }, Pt{ 34500, 20200 }, Pt{ 34500, 21600 } })
		{
			downlight(level, p.x, p.y, ceiling);
		}
	});
}

// ---- stairs and balustrades ------------------------------------------------------------------------------------------
// Stair with two flights in a line, each with n risers. base: on the floor, x along the stair
void Interior::mainStair(int level, const Frame& base, double height, int n, double going, double landing, double width)
{
	const double riser = height / (2 * n), run = (n - 1) * going, plate = 380;
	const Element stair = a.group(Kind::MAIN_STAIR, "Main stair", fmt("two flights with %d risers %.1f mm, going %.0f mm, clear width %.1f m", n, riser, going, (width - 200) / 1000), base, t.storey[level]);
	// treads of oak on folded steel, between two stringers
	std::vector<Body> steps;
	for (int i = 0; i < n - 1; ++i)
	{
		steps.push_back(a.box(i * going - 20, 40, (i + 1) * riser - 50, (i + 1) * going, width - 40, (i + 1) * riser, "oak"));
		steps.push_back(a.box(i * going, 40, (i + 1) * riser - 62, (i + 1) * going, width - 40, (i + 1) * riser - 50, "dark frame"));
		steps.push_back(a.box(i * going, 40, i * riser, i * going + 8, width - 40, (i + 1) * riser - 62, "dark frame"));
		steps.push_back(a.box(i * going + 30, 100, (i + 1) * riser - 68, i * going + 45, width - 100, (i + 1) * riser - 62, "led"));
	}
	PartDef* flight = a.part(Kind::STAIR_FLIGHT, "Flight of the main stair", "oak treads 50 mm on folded steel plates, light below each tread", "Oak", "oak", steps);
	flight->risers = n; flight->riser = riser; flight->tread = going; flight->length = run;
	const double slope = riser / going;
	auto side = [&](double from, double to)		// stringer in the xz plane, along the slope
	{
		const double z_from = from * slope + riser, z_to = to * slope + riser;
		// it stands on the floor
		return Polygon{ { from, 0 }, { from + (plate - riser) / slope, 0 }, { to, z_to - plate }, { to, z_to + 60 }, { from, z_from + 60 } };
	};
	const Frame xz = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	PartDef* stringer = a.part(Kind::STRINGER, "Stringer 380 x 40", "flat steel, welded", "S355J2", "dark frame", { a.extrude(a.polygon(side(0, run)), xz, 40) });
	stringer->length = run / std::cos(std::atan(slope));
	std::vector<Body> glass;
	const int panes = 4;
	for (int i = 0; i < panes; ++i)
	{
		const double u0 = i * run / panes + 5, u1 = (i + 1) * run / panes - 5;
		glass.push_back(a.extrude(a.polygon({ { u0, u0 * slope + riser + 60 }, { u1, u1 * slope + riser + 60 }, { u1, u1 * slope + riser + 1000 }, { u0, u0 * slope + riser + 1000 } }), xz, 16, "glass balustrade"));
	}
	glass.push_back(a.tube({ { 20, -8, 20 * slope + riser + 1010 }, { run - 30, -8, (run - 30) * slope + riser + 1010 } }, 21, "bronze"));
	PartDef* railing = a.part(Kind::RAILING, "Glass balustrade of the stair", "laminated glass 2 x 8 mm, handrail 42 mm", "Laminated glass", "glass balustrade", glass);
	railing->length = run; railing->height = 1000;
	for (int i = 0; i < 2; ++i)
	{
		const Frame at = base.at(i * (run + landing), 0, i * n * riser);
		a.place(flight, at, stair);
		a.place(stringer, at.at(0, 40, 0), stair);
		a.place(stringer, at.at(0, width, 0), stair);
		a.place(railing, at.at(0, 28, 0), stair);
		a.place(railing, at.at(0, width - 12, 0), stair);
	}
	PartDef* deck = a.part(Kind::LANDING, "Landing of the main stair", "steel frame with oak floor", "S355J2", "oak", { a.box(2, 0, -50, landing - 2, width, 0, "oak"), a.box(2, 0, -320, landing - 2, width, -50, "dark frame") });
	deck->width = 320;
	const Frame middle = base.at(run, 0, n * riser);
	a.place(deck, middle, stair);
	PartDef* level_rail = a.part(Kind::RAILING, "Glass balustrade", "laminated glass 2 x 8 mm, clamped at the side, handrail 42 mm", "Laminated glass", "glass balustrade", { a.box(8, 0, 2, landing - 8, 16, 1000, "glass balustrade"), a.tube({ { 2, 8, 1010 }, { landing - 2, 8, 1010 } }, 21, "bronze") });
	level_rail->length = landing;
	a.place(level_rail, middle.at(0, 12, 0), stair);
	a.place(level_rail, middle.at(0, width - 28, 0), stair);
	PartDef* post = a.part(Kind::COLUMN, "Post CHS 168.3x10", "below the landing of the main stair", "S355J2", "dark frame", { a.extrude(a.ring(168.3, 148.3), Frame{}, n * riser - 320), a.box(-160, -160, 0, 160, 160, 20) });
	post->length = n * riser - 320;
	for (double y : { 500.0, width - 500 })
	{
		a.place(post, base.at(run + landing / 2, y, 0), stair);
	}
}

// Glass balustrade at the edge of a floor, it stands to the left of the line
void Interior::balustrade(int level, const Pt& from, const Pt& to)
{
	const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
	const Frame w = { { from.x, from.y, z(level) }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
	const double l = std::hypot(to.x - from.x, to.y - from.y);
	const int n = static_cast<int>(std::lround(l / 1500));
	std::vector<Body> b = { a.box(0, 0, -BUILD_UP, l, 60, 60, "bronze"), a.tube({ { 0, 30, 1120 }, { l, 30, 1120 } }, 21, "bronze") };
	for (int i = 0; i < n; ++i) { b.push_back(a.box(i * l / n + 4, 21, 60, (i + 1) * l / n - 4, 39, 1100, "glass balustrade")); }
	PartDef* part = a.part(Kind::RAILING, "Glass balustrade", "laminated glass 2 x 8 mm, clamped at the base, handrail 42 mm", "Laminated glass", "glass balustrade", b);
	part->length = l;
	part->height = 1140;
	a.place(part, w, t.storey[level]);
}
