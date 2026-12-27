#include "Tower.h"

#include <algorithm>
#include <set>

// The envelope: curtain walls storey by storey, the glass wall of the lobby, the frames with light strips around the boxes that stand out,
// soffits, canopy and roofs. Each wall has a frame: x along the wall (counter clockwise around the building), y inwards, z up from the finished floor.

namespace
{
	enum class Type { GRID, FIN, FIN_WIDE, SMOOTH, DARK, PANEL, SHOP, SOLAR, NONE };
	enum class Corner { CONVEX, CONCAVE, STRAIGHT };

	const char* ALU = "Aluminium, anodised bronze";
	const char* IGU = "Insulating glass unit";
	const double MULLION = 60, FRAME_0 = 45, FRAME_1 = 195;		// width of the mullions, and their position behind the glass

	class Facade
	{
	public:
		explicit Facade(Tower& tower) : t(tower), a(tower.a), random(20), pattern(7) {}
		void build();

	private:
		struct Run { int level; Frame f; double length; Corner start, end; double bottom, top, next_floor; bool skirt, parapet; Type type; };

		void storey(int level);
		void wall(const Run& r);
		void corner(int level, const Pt& before, const Pt& at, const Pt& after, double bottom, double top, bool pilaster);
		void lobby();
		void entrance();
		void canopy();
		void boxFrame(const std::vector<Pt>& path, double z0, double z1, bool end_posts_both);
		void soffits();
		void roofs();
		Type typeOf(int level, const Pt& p, const Pt& q) const;
		std::vector<bool> solarWindows(const Run& r, int n);
		void solarWedge(const Run& r, double x0, double x1, double z0, double z1, double depth, const Element& curtain);
		void solarElement(PartDef* part, double area, const Frame& at, int level, const Element& curtain);

		Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "") { return a.box(x0, y0, z0, x1, y1, z1, style); }
		void panel(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const Run& r, double x0, double x1, double z0, double z1, double y0, double y1, In where, const std::vector<Body>& more = {});
		Tower& t;
		Author& a;
		Random random, pattern;
		std::set<std::pair<int, int> > solar_below, solar_level;		// positions of the closed windows of the storey below and of this one, in dm
	};

	Pt along(const Pt& p, const Pt& q, double f) { return { p.x + (q.x - p.x) * f, p.y + (q.y - p.y) * f }; }
	Frame wallFrame(const Pt& p, const Pt& q, double z)
	{
		const Vec3 d = normalized({ q.x - p.x, q.y - p.y, 0 });
		return { { p.x, p.y, z }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
	}
	double turnAngle(const Pt& a, const Pt& b, const Pt& c)
	{
		return std::atan2((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x), (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y));
	}
	Corner cornerType(const Pt& a, const Pt& b, const Pt& c)
	{
		const double turn = turnAngle(a, b, c);
		return turn > 0.01 ? Corner::CONVEX : turn < -0.01 ? Corner::CONCAVE : Corner::STRAIGHT;
	}
}

Type Facade::typeOf(int level, const Pt& p, const Pt& q) const
{
	const double x = (p.x + q.x) / 2, y = (p.y + q.y) / 2;
	const bool runs_in_y = std::abs(q.x - p.x) < 1;
	if (level == L1)
	{
		return x < 27001 && y < 21001 && y > 1600 && x > 2900 ? Type::NONE : Type::SHOP;	// the lobby has its own wall
	}
	if (level == L2 && ((std::abs(x - 3000) < 1 && y < 21000) || std::abs(y - 3000) < 1))
	{
		return Type::NONE;
	}
	if ((runs_in_y && y < 1000) || (!runs_in_y && std::abs(y - 21000) < 1))
	{
		return Type::PANEL;		// the sides of the boxes
	}
	if (y < -100)
	{
		return Type::FIN;
	}
	if (t.setBack(level) && (std::abs(y - SETBACK_Y) < 1 || (std::abs(x - SETBACK_X) < 1 && y > SETBACK_Y)))
	{
		return Type::SMOOTH;	// behind the roof garden
	}
	const bool wing = y > 36001 || x < -1;
	if (wing)
	{
		return std::abs(x - 24000) < 1 ? Type::SOLAR : level >= L6 ? Type::SMOOTH : std::abs(x + 3000) < 1 ? Type::FIN_WIDE : Type::FIN;
	}
	return y > 35999 ? Type::GRID : std::abs(y) < 1 && x > 18000 && level == L5 ? Type::DARK : Type::SOLAR;
}

void Facade::panel(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const Run& r, double x0, double x1, double z0, double z1, double y0, double y1, In where, const std::vector<Body>& more)
{
	const double w = x1 - x0, h = z1 - z0;
	std::vector<Body> bodies = { bx(0, 0, 0, w, y1 - y0, h) };
	bodies.insert(bodies.end(), more.begin(), more.end());
	PartDef* part = a.part(kind, name, description, material, style, bodies);
	part->width = y1 - y0;
	part->length = h;
	a.place(part, r.f.at(x0, y0, z0), where);
}

void Facade::solarElement(PartDef* part, double area, const Frame& at, int level, const Element& curtain)
{
	part->with({ "Photovoltaics", "PeakPower", Property::POWER, std::round(area * SOLAR_POWER) })->with({ "Photovoltaics", "ModuleArea", Property::AREA, std::round(area * 100) / 100 });
	a.assign(t.system(Flow::ELECTRICAL, level), a.place(part, at, curtain));
	t.solar.area += area;
	t.solar.power += area * SOLAR_POWER / 1000;
	++t.solar.modules;
}

// Windows that are closed with a solar module: every second to fifth one at random, never two side by side, and not above one of the storey below.
// Every room keeps its daylight, because at least every second window is of glass
std::vector<bool> Facade::solarWindows(const Run& r, int n)
{
	std::vector<bool> closed(n, false);
	std::set<std::pair<int, int> > here;
	auto position = [&](int k) { const Vec3 p = r.f.point({ (k + 0.5) * r.length / n, 0, 0 }); return std::make_pair(static_cast<int>(std::lround(p.x / 100)), static_cast<int>(std::lround(p.y / 100))); };
	auto close = [&](int k) { closed[k] = true; here.insert(position(k)); };
	// the southern half of the west facade was chosen by hand: numbers of the windows, counted from the south
	const std::map<int, std::vector<int> > chosen = { { L7, { 6, 8 } }, { L8, { 2, 5, 8 } }, { L9, { 3, 6, 9, 11 } }, { L10, { 0, 4, 7, 9 } }, { L11, { 3, 6, 8 } } };
	const auto hand = chosen.find(r.level);
	const bool west = std::abs(r.f.o.x) < 1 && std::abs(r.f.point({ r.length, 0, 0 }).y) < 1 && hand != chosen.end();	// this wall runs from north to south
	const int end = west ? n - 13 : n;		// 12 windows are chosen by hand, one stays between them and the others
	if (west) { for (int j : hand->second) { close(n - 1 - j); } }
	for (int k = 1 + pattern.below(3); k < end; k += 2 + pattern.below(4))
	{
		if (solar_below.count(position(k)) && ++k >= end) { break; }
		close(k);
	}
	solar_level.insert(here.begin(), here.end());
	return closed;
}

// Solar module that leans out above the window: it faces the sun and shades the glass below it
void Facade::solarWedge(const Run& r, double x0, double x1, double z0, double z1, double depth, const Element& curtain)
{
	const double w = x1 - x0, h = z1 - z0, length = std::hypot(depth - 30, h), thickness = 14;
	const Vec3 up = normalized({ 0, depth - 30, h });
	const Frame slope = { { 0, -depth, 0 }, { 1, 0, 0 }, up, cross({ 1, 0, 0 }, up) };
	std::vector<Body> bodies = { a.extrude(a.polygon({ { -30, h }, { -depth, 0 }, { -5, 0 }, { -5, h } }), Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, w, "bronze") };
	for (const Body& b : solarModule(a, slope.at(6, 6, 3), w - 12, length - 12, thickness)) { bodies.push_back(b); }
	PartDef* part = a.part(Kind::SOLAR_PANEL, "Solar awning", fmt("glass-glass module in front of the spandrel, leans out by %.0f mm and shades the window, aluminium sheet below it", depth), "Glass", "solar", bodies);
	part->length = w; part->width = depth; part->height = h;
	part->weight = w * length * 1e-6 * 32;
	solarElement(part, (w - 12) * (length - 12) * 1e-6, r.f.at(x0, 0, z0), r.level, curtain);
}

void Facade::wall(const Run& r)
{
	const int n = std::max(1, static_cast<int>(std::lround(r.length / 1500)));
	const double module = r.length / n, H = storeyHeight(r.level), vision_top = r.level == L1 ? r.top - 700 : H - 1050;
	const bool ground = r.level == L1;
	const int storey = t.storey[r.level];
	const char* names[] = { "Curtain wall with bronze grid", "Curtain wall with narrow fins", "Curtain wall with vertical fins", "Flush curtain wall", "Recessed curtain wall", "Metal cladding", "Shop front", "Curtain wall with solar awnings" };
	const char* glass_styles[] = { "glass", "glass", "glass", "glass blue", "glass dark", "", "glass dark", "glass" };
	const Element curtain = a.group(Kind::CURTAIN_WALL, names[static_cast<int>(r.type)], "unitised, triple glazing, module 1.5 m", r.f, storey, CURTAIN_WALL_PROPERTIES);
	const std::string glass_style = r.level == L1 && r.f.o.y > 36000 ? "glass" : glass_styles[static_cast<int>(r.type)], spandrel_style = r.type == Type::SMOOTH ? "spandrel blue" : "spandrel dark";
	const double c0 = r.start == Corner::CONVEX ? 50 : 8, c1 = r.end == Corner::CONVEX ? 50 : 8;
	// photovoltaics on all sides except the north, and not below the overhang
	const bool solar = !ground && r.f.y.y > -0.5 && r.type != Type::DARK && r.type != Type::PANEL && !(t.setBack(r.level) && std::abs(r.f.o.x - SETBACK_X) < 1);

	const std::vector<bool> closed = solar ? solarWindows(r, n) : std::vector<bool>(n, false);

	if (r.type == Type::PANEL)
	{
		for (int k = 0; k < n; ++k)
		{
			const double x0 = k == 0 ? c0 : k * module + 5, x1 = k == n - 1 ? r.length - c1 : (k + 1) * module - 5, in0 = k == 0 && r.start == Corner::CONVEX ? 150 : 0, in1 = k < n - 1 ? 0 : r.end == Corner::CONVEX ? 150 : r.end == Corner::STRAIGHT ? 40 : 0;
			panel(Kind::CLADDING, "Metal panel", "aluminium cassette 4 mm with mineral wool 140 mm", ALU, "bronze", r, x0, x1, r.bottom, r.top, 0, 40, curtain, { bx(in0, 50, 5, x1 - x0 - in1, 190, r.top - r.bottom - 5, "insulation") });
		}
		return;
	}

	// horizontal joints: sill, head, floor of the roof above
	std::vector<double> z = { r.bottom };
	if (r.skirt) { z.push_back(100); }
	const size_t vision = z.size() - 1;
	if (r.top > vision_top + 60) { z.push_back(vision_top); }
	if (r.parapet && r.top > r.next_floor + 200) { z.push_back(r.next_floor + 100); }
	z.push_back(r.top);

	struct TerraceDoor { Element element; double x0, x1; };
	std::vector<TerraceDoor> terrace_doors;
	// a girder passes through the facade in front of L8 to the column of the overhang
	const double girder = r.level == L8 && std::abs(r.f.o.x - SETBACK_X) < 1 && r.f.x.y < -0.9 ? r.f.o.y - 31500 : -1e5, girder_0 = steelTop(L9) - GIRDER.h - floorLevel(L8), girder_1 = steelTop(L9) - floorLevel(L8), beside = GIRDER.b / 2 + 10;
	auto lineAt = [&](int k) { return k == 0 && r.start == Corner::CONCAVE ? 30.0 : k == n && r.end == Corner::CONCAVE ? r.length - 30 : k * module; };
	// mullions
	for (int k = 0; k <= n; ++k)
	{
		if ((k == 0 && r.start == Corner::CONVEX) || (k == n && r.end != Corner::CONCAVE))
		{
			continue;		// a corner post, or the first mullion of the next wall
		}
		const double length = r.top - r.bottom - 10;
		std::vector<Body> bodies = { a.extrude(a.hollow(MULLION, FRAME_1 - FRAME_0, 3, 0), frameAt(0, (FRAME_0 + FRAME_1) / 2, 0), length) };
		if (lineAt(k) == k * module)
		{
			bodies.push_back(bx(-6, 4, 0, 6, FRAME_0, length, "black"));	// gasket in the joint
		}
		if (!r.skirt && !ground)
		{
			bodies.push_back(bx(-45, FRAME_1, 0, 45, FRAME_1 + 8, 0 + 120, "galvanised"));
		}
		if (std::abs(lineAt(k) - girder) < 1)
		{
			for (const auto& [from, to] : { std::make_pair(r.bottom + 5, girder_0 - 10), std::make_pair(girder_1 + 10, r.top - 5) })
			{
				PartDef* piece = a.part(Kind::MULLION, "Mullion 60x150", "aluminium hollow profile with thermal break, interrupted by a girder", ALU, "dark frame", { a.extrude(a.hollow(MULLION, FRAME_1 - FRAME_0, 3, 0), frameAt(0, (FRAME_0 + FRAME_1) / 2, 0), to - from), bx(-6, 4, 0, 6, FRAME_0, to - from, "black") });
				piece->length = to - from;
				a.place(piece, r.f.at(lineAt(k), 0, from), curtain);
			}
			continue;
		}
		PartDef* part = a.part(Kind::MULLION, "Mullion 60x150", "aluminium hollow profile with thermal break", ALU, "dark frame", bodies);
		part->length = length;
		a.place(part, r.f.at(lineAt(k), 0, r.bottom + 5), curtain);
	}
	for (int k = 0; k < n; ++k)
	{
		const double x0 = k == 0 ? c0 : k * module + 8, x1 = k == n - 1 ? r.length - c1 : (k + 1) * module - 8;
		const double m0 = k == 0 && r.start == Corner::CONVEX ? FRAME_1 : lineAt(k) + MULLION / 2, m1 = k == n - 1 && r.end == Corner::CONVEX ? r.length - FRAME_1 : lineAt(k + 1) - MULLION / 2;
		// doors to the terrace and to the roof garden
		const Vec3 middle = r.f.point({ (x0 + x1) / 2, 0, 0 });
		const bool door = (r.level == L6 && std::abs(middle.x) < 1 && std::abs(middle.y - 24750) < 700) || (r.level == L8 && std::abs(middle.y - SETBACK_Y) < 1 && (std::abs(middle.x - 18000) < 800 || std::abs(middle.x - 6000) < 800));
		for (size_t i = 0; i + 1 < z.size(); ++i)
		{
			const double z0 = z[i] + (i == 0 ? 0 : 8), z1 = z[i + 1] - (i + 2 == z.size() ? 0 : 8);
			if (i == vision && door)
			{
				const double w = m1 - m0, sill = 15, h = vision_top - 30 - sill;	// without a step: the upstand is cut out below the door
				PartDef* part = a.part(Kind::ENTRANCE_DOOR, "Terrace door", "glass door in the curtain wall, one leaf", IGU, "dark frame",
					{ bx(0, 0, 0, 70, 90, h), bx(w - 70, 0, 0, w, 90, h), bx(70, 0, h - 70, w - 70, 90, h), bx(70, 0, 0, w - 70, 90, 30), bx(78, 20, 35, w - 78, 60, h - 78, "glass"), a.tube({ { w - 130, 60, 900 }, { w - 130, 110, 900 }, { w - 130, 110, 1300 }, { w - 130, 60, 1300 } }, 12, "stainless") });
				part->width = w;
				part->height = h;
				terrace_doors.push_back({ a.place(part, r.f.at(m0, -5, sill), curtain), m0, m1 });
				continue;
			}
			if (i == vision && closed[k])
			{
				// the same construction as the solar spandrel, with a lining for the office
				const double w = x1 - x0, h = z1 - z0, area = w * h * 1e-6, head = h - (i + 2 == z.size() ? 60 : 20);		// below the transom
				std::vector<Body> bodies = solarModule(a, Frame{ { 0, 14, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, w, h, 14);
				bodies.push_back(bx(m0 - x0 + 3, 60, 60, m1 - x0 - 3, 160, head, "insulation"));
				bodies.push_back(bx(m0 - x0 + 3, 160, 60, m1 - x0 - 3, 162, head, "galvanised"));
				bodies.push_back(bx(m0 - x0 + 3, 166, 60, m1 - x0 - 3, 190, std::min(head, CEILING - z0), "fabric sand"));
				PartDef* part = a.part(Kind::SOLAR_PANEL, "Solar window panel", "glass-glass module 14 mm in place of a window, flush with the glazing, mineral wool 100 mm, steel back pan, acoustic lining inside", "Glass", "solar", bodies);
				part->length = w; part->width = 190; part->height = h;
				part->weight = area * 57;
				solarElement(part, area, r.f.at(x0, 0, z0), r.level, curtain);
				t.solar.window_area += area;
				++t.solar.windows;
				continue;
			}
			if (i == vision)
			{
				t.daylight[r.level] += (x1 - x0) * (z1 - z0) * 1e-6;
				panel(Kind::GLASS_PANEL, "Triple glazing", ground ? "laminated outside, Ug 0.7" : "8 / 12 / 6 / 12 / 8 mm, Ug 0.6, g 0.32", IGU, glass_style, r, x0, x1, z0, z1, 0, 40, curtain);
			}
			else if (z0 < girder_0 && z1 > girder_1 && (std::abs(k * module - girder) < 1 || std::abs((k + 1) * module - girder) < 1))
			{
				// beside the girder, and the covers above and below it
				const bool left = std::abs((k + 1) * module - girder) < 1;
				const double p0 = left ? x0 : girder + beside, p1 = left ? girder - beside : x1, i0 = left ? m0 : p0, i1 = left ? p1 : m1;
				panel(Kind::SPANDREL, "Spandrel panel", "enamelled glass 10 mm, mineral wool 100 mm, steel back pan", "Glass", spandrel_style, r, p0, p1, z0, z1, 0, 10, curtain, { bx(i0 - p0 + 3, 60, 60, i1 - p0 - 3, 160, z1 - z0 - 60, "insulation"), bx(i0 - p0 + 3, 160, 60, i1 - p0 - 3, 162, z1 - z0 - 60, "galvanised") });
				if (left)
				{
					panel(Kind::CLADDING, "Cover at the girder", "aluminium sheet 4 mm with mineral wool, elastic joint to the steel", ALU, "dark frame", r, p1 + 4, girder + beside - 4, z0, girder_0 - 8, 0, 4, curtain);
					panel(Kind::CLADDING, "Cover at the girder", "aluminium sheet 4 mm with mineral wool, elastic joint to the steel", ALU, "dark frame", r, p1 + 4, girder + beside - 4, girder_1 + 8, z1, 0, 4, curtain);
				}
			}
			else if (solar && z1 - z0 > 500 && !(r.type == Type::SOLAR && i == vision + 1))
			{
				std::vector<Body> bodies = solarModule(a, Frame{ { 0, 14, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, x1 - x0, z1 - z0, 14);
				bodies.push_back(bx(m0 - x0 + 3, 60, 60, m1 - x0 - 3, 160, z1 - z0 - 60, "insulation"));
				bodies.push_back(bx(m0 - x0 + 3, 160, 60, m1 - x0 - 3, 162, z1 - z0 - 60, "galvanised"));
				PartDef* part = a.part(Kind::SOLAR_PANEL, "Solar spandrel panel", "glass-glass module flush with the glazing, mineral wool 100 mm, steel back pan", "Glass", "solar", bodies);
				part->length = x1 - x0; part->width = 162; part->height = z1 - z0;
				part->weight = (x1 - x0) * (z1 - z0) * 1e-6 * 52;
				solarElement(part, (x1 - x0) * (z1 - z0) * 1e-6, r.f.at(x0, 0, z0), r.level, curtain);
			}
			else
			{
				panel(Kind::SPANDREL, "Spandrel panel", "enamelled glass 10 mm, mineral wool 100 mm, steel back pan", "Glass", spandrel_style, r, x0, x1, z0, z1, 0, 10, curtain,
					{ bx(m0 - x0 + 3, 60, 60, m1 - x0 - 3, 160, z1 - z0 - 60, "insulation"), bx(m0 - x0 + 3, 160, 60, m1 - x0 - 3, 162, z1 - z0 - 60, "galvanised") });
			}
		}
		for (size_t i = 0; i < z.size(); ++i)
		{
			const double at = i == 0 ? z[i] + 30 : i + 1 == z.size() ? z[i] - 30 : z[i];
			PartDef* part = a.part(Kind::TRANSOM, "Transom 50x150", "aluminium hollow profile with thermal break", ALU, "dark frame",
				{ a.extrude(a.hollow(FRAME_1 - FRAME_0, 50, 3, 0), Frame{ { 0, (FRAME_0 + FRAME_1) / 2, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, m1 - m0) });
			part->length = m1 - m0;
			if (!(door && i == vision))
			{
				a.place(part, r.f.at(m0, 0, at), curtain);
			}
		}
		if (r.type == Type::SOLAR && r.top > r.next_floor + 50)
		{
			// the depth follows a wave that runs around the corners of the building and climbs from floor to floor. It is flat at the corners
			const double at = (k + 0.5) * module, from_end = std::min(r.start == Corner::STRAIGHT ? 1e9 : at, r.end == Corner::STRAIGHT ? 1e9 : r.length - at);
			const double around = std::abs(r.f.x.x) > 0.5 ? middle.x : middle.x < 1000 ? -middle.y : 45000 + middle.y;
			const double wave = 0.5 + 0.5 * std::sin(2 * PI * around / 25500 + 0.75 * r.level), depth = 110 + 40 * std::round(12 * std::pow(wave, 1.4) * std::min(1.0, from_end / 5250));
			// clear of the fins and the pilasters of the north facade
			const double first = std::abs(r.f.o.y - 36000) > 1 ? 12 : r.start == Corner::CONCAVE ? 270 : 52;
			solarWedge(r, k == 0 && r.start != Corner::STRAIGHT ? first : k * module + 4, k == n - 1 && r.end != Corner::STRAIGHT ? r.length - 12 : (k + 1) * module - 4, vision_top - (door ? 30 : 310), r.next_floor + 95, depth, curtain);	// 2.7 m above the floor
		}
		// roller blind on the inside
		if (!ground && !door && !closed[k])
		{
			const double b0 = m0 + (k == 0 && r.start == Corner::CONVEX ? 110 : 10), b1 = m1 - (k == n - 1 && r.end == Corner::CONVEX ? 110 : 10), w = b1 - b0;
			const double drop = random.next() < 0.13 ? 300 * (1 + random.below(6)) : 0;
			std::vector<Body> bodies = { bx(0, 0, -80, w, 80, 0, "dark frame") };
			if (drop > 0)
			{
				bodies.push_back(bx(15, 38, -80 - drop, w - 15, 40, -80, "fabric sand"));
				bodies.push_back(bx(15, 32, -100 - drop, w - 15, 46, -80 - drop, "dark frame"));
			}
			PartDef* part = a.part(Kind::BLIND, "Roller blind", drop > 0 ? fmt("lowered by %.0f mm", drop) : "open", "Fabric", "fabric sand", bodies);
			a.place(part, r.f.at(b0, FRAME_1 + 15, vision_top - 30), curtain);
		}
		// outside
		if (r.type == Type::GRID)
		{
			const double e0 = k == 0 && r.start != Corner::STRAIGHT ? 50 : k * module + 50, e1 = k == n - 1 && r.end == Corner::CONVEX && !t.setBack(r.level) ? r.length - 5 : (k + 1) * module - 50;
			for (double at : { vision_top, r.parapet ? r.top - 60 : r.next_floor + 100 })
			{
				PartDef* part = a.part(Kind::FIN, "Horizontal ledge 180x120", "between the vertical fins", ALU, "bronze", { bx(0, -180, -60, e1 - e0, -5, 60) });
				part->length = e1 - e0;
				a.place(part, r.f.at(e0, 0, at), curtain);
			}
		}
	}
	const double fin_length = r.top - r.bottom - 10;
	if (r.type == Type::GRID)
	{
		PartDef* fin = a.part(Kind::FIN, "Vertical fin 80x250", "aluminium box, brackets at every floor", ALU, "bronze", { bx(-40, -250, 0, 40, -5, fin_length) });
		fin->length = fin_length;
		for (int k = r.start == Corner::STRAIGHT ? 0 : 1; k < n; ++k)
		{
			a.place(fin, r.f.at(k * module, 0, r.bottom + 5), curtain);
		}
	}
	if (r.type == Type::FIN || r.type == Type::FIN_WIDE)
	{
		const double depth = r.type == Type::FIN ? 350 : 220;
		const int step = r.type == Type::FIN ? 1 : 2;
		// the lowest and the highest fins end at the frame of the box
		const double z0 = r.bottom + (r.skirt ? 200 : 5), z1 = r.level == L5 ? r.next_floor - SOFFIT_DEPTH - 310 : r.top - (r.level == L4 || r.level == L8 ? 250 : 5);
		PartDef* fin = a.part(Kind::FIN, fmt("Vertical fin 60x%.0f", depth), "aluminium box, brackets at every floor", ALU, "bronze light", { bx(-30, -depth, 0, 30, -40, z1 - z0), bx(-15, -40, 400, 15, 0, 520, "dark frame"), bx(-15, -40, z1 - z0 - 520, 15, 0, z1 - z0 - 400, "dark frame") });
		fin->length = z1 - z0;
		for (int k = r.start == Corner::STRAIGHT ? 0 : step; k < 2 * n; k += step)
		{
			const double x = k * module / 2;
			if (k == 0 || (x > 320 && x < r.length - 320))
			{
				a.place(fin, r.f.at(x, 0, z0), curtain);
			}
		}
	}
	// mineral wool between the slab edge and the facade
	if (!ground && !r.skirt && r.bottom == 100)
	{
		const double x0 = r.start == Corner::CONVEX ? SLAB_EDGE : r.level == L6 && r.f.o.x < -2000 ? 200 : 0, x1 = r.length - (r.end == Corner::CONVEX ? SLAB_EDGE : 0);
		const int pieces = std::max(1, static_cast<int>(std::ceil((x1 - x0) / 9000)));
		const Vec3 outside = r.f.point({ r.length / 2, -300, 0 });
		const bool setback = contains(t.slab[r.level], outside.x, outside.y);
		for (int i = 0; i < pieces; ++i)
		{
			const double l = (x1 - x0) / pieces;
			if (setback)
			{
				PartDef* base = a.part(Kind::UPSTAND, "Upstand 170x240", "below the curtain wall", "C30/37", "concrete", { bx(0, 20, -BUILD_UP, l, 190, 90) });
				base->width = 170;
				const Element element = a.place(base, r.f.at(x0 + i * l, 0, 0), storey);
				for (const TerraceDoor& door : terrace_doors)
				{
					if (door.x0 >= x0 + i * l && door.x1 <= x0 + (i + 1) * l) { a.fill(a.opening(element, r.f.at(door.x0, -10, 15), door.x1 - door.x0, 210, 80), door.element); }
				}
			}
			else
			{
				PartDef* stop = a.part(Kind::FIRE_STOP, "Fire stop", "mineral wool between slab and facade, EI 90", "Mineral wool", "insulation", { bx(0, FRAME_1 + 9, -BUILD_UP - SLAB, l, SLAB_EDGE, -BUILD_UP) });
				stop->width = SLAB;
				stop->with({ "Pset_CoveringCommon", "FireRating", "EI 90" });
				a.place(stop, r.f.at(x0 + i * l, 0, 0), storey);
			}
		}
	}
}

void Facade::corner(int level, const Pt& before, const Pt& at, const Pt& after, double bottom, double top, bool pilaster)
{
	const Frame f = wallFrame(at, after, floorLevel(level) + bottom);
	const double h = top - bottom, turn = turnAngle(before, at, after);
	std::vector<Body> bodies;
	if (turn < 0)
	{
		bodies = { bx(-FRAME_1, 0, 0, 0, FRAME_1, h) };
	}
	else if (std::abs(turn - PI / 2) < 0.01)
	{
		bodies = { bx(FRAME_0, FRAME_0, 0, FRAME_1, FRAME_1, h), bx(0, 0, 0, FRAME_0, FRAME_0, h) };
	}
	else
	{
		// slanting corner: a post between the two planes of the glass and the inner faces of the frames
		const Vec3 d = f.inverse().direction(normalized({ before.x - at.x, before.y - at.y, 0 })), inward = { d.y, -d.x, 0 };
		const double tangent = FRAME_1 * std::tan(turn / 2), e = std::max(50.0, tangent + 2), g = 48;
		const auto other = [&](double u, double v) { return Pt{ d.x * u + inward.x * v, d.y * u + inward.y * v }; };
		const Polygon outline = { { 0, 0 }, { g, 0 }, { g, FRAME_0 }, { e, FRAME_0 }, { e, FRAME_1 }, { tangent, FRAME_1 }, other(e, FRAME_1), other(e, FRAME_0), other(g, FRAME_0), other(g, 0) };
		bodies = { a.extrude(a.polygon(outline), Frame{}, h) };
	}
	PartDef* post = a.part(Kind::MULLION, "Corner post", "of the curtain wall", ALU, "dark frame", bodies);
	post->length = h;
	a.place(post, f, t.storey[level]);
	if (pilaster)
	{
		PartDef* fin = a.part(Kind::CLADDING, "Corner pilaster", "aluminium sheet 4 mm on brackets", ALU, "bronze", at.x < 1 && at.y < 1 ? std::vector<Body>{ bx(-250, -130, 0, 750, -5, h) } : std::vector<Body>{ bx(-250, -250, 0, 45, -5, h) });
		fin->width = 4;
		a.place(fin, f, t.storey[level]);
	}
}

void Facade::storey(int level)
{
	const Polygon& p = t.glass[level];
	const size_t n = p.size();
	std::vector<Run> runs(n);
	for (size_t i = 0; i < n; ++i)
	{
		const Pt &u = p[i], &v = p[(i + 1) % n];
		Run& r = runs[i];
		r.level = level;
		r.f = wallFrame(u, v, floorLevel(level));
		r.length = std::hypot(v.x - u.x, v.y - u.y);
		r.start = cornerType(p[(i + n - 1) % n], u, v);
		r.end = cornerType(u, v, p[(i + 2) % n]);
		r.type = typeOf(level, u, v);
		r.next_floor = storeyHeight(level);
		const Vec3 inside = r.f.point({ r.length / 2, 300, 0 }), outside = r.f.point({ r.length / 2, -300, 0 });
		r.skirt = level > L1 && !contains(t.glass[level - 1], inside.x, inside.y);
		const bool top_storey = level == L12;
		r.parapet = top_storey || !contains(t.glass[level + 1], inside.x, inside.y);
		const bool below_overhang = !top_storey && contains(t.glass[level + 1], outside.x, outside.y);
		r.bottom = level == L1 ? 30 : r.skirt ? -SOFFIT_DEPTH : 100;
		// the roofs of the boxes in the south and the terrace have low edges, the roof of the tower and the garden a parapet
		const bool low = level == L4 || (level == L8 && r.f.o.y < 100);
		r.top = below_overhang ? r.next_floor - SOFFIT_DEPTH : r.parapet && level != L5 ? r.next_floor + (low ? 200 : level == L7 ? GARDEN + 1100 : 1200) : r.next_floor + 100;
	}
	for (size_t i = 0; i < n; ++i)
	{
		if (runs[i].f.y.y > -0.5) { t.solar.facade += runs[i].length * (runs[i].top - runs[i].bottom) * 1e-6; }		// south, east and west
		if (runs[i].type != Type::NONE)
		{
			if (level == L1 && std::abs(runs[i].f.o.y - 1500) < 1 && runs[i].f.x.x > 0.9)
			{
				// the ground floor facade east of the lobby: a stone wall and a shop front
				Run shop = runs[i];
				shop.f = shop.f.at(4500, 0, 0);
				shop.length -= 4500;
				shop.start = Corner::CONCAVE;
				wall(shop);
			}
			else if (!(level == L1 && runs[i].length < 1600))
			{
				wall(runs[i]);
			}
		}
		const Run& before = runs[(i + n - 1) % n];
		if (runs[i].start != Corner::STRAIGHT && !(before.type == Type::NONE && runs[i].type == Type::NONE) && !(level == L1 && std::abs(p[i].x - 27000) < 1))
		{
			const bool any = before.type != Type::NONE && runs[i].type != Type::NONE;
			const double bottom = any ? std::min(before.bottom, runs[i].bottom) : before.type == Type::NONE ? runs[i].bottom : before.bottom, top = any ? std::min(before.top, runs[i].top) : before.type == Type::NONE ? runs[i].top : before.top;
			// in an inner corner below a roof the post ends at the slab
			const bool roof = runs[i].start == Corner::CONCAVE && level > L1 && (before.parapet || runs[i].parapet);
			corner(level, p[(i + n - 1) % n], p[i], p[(i + 1) % n], bottom + 5, roof ? std::min(top, before.next_floor - BUILD_UP) - 5 : top - 5, runs[i].start == Corner::CONVEX && p[i].x != SETBACK_X && (before.type == Type::GRID || runs[i].type == Type::GRID));
		}
	}
}

// ---- lobby --------------------------------------------------------------------------------------------------------
// Glass wall in front of the lobby, two storeys high. Steel posts stand behind the glass, a canopy band runs around it at half height
void Facade::lobby()
{
	const double high = floorLevel(L3) - SOFFIT_DEPTH, low = floorLevel(L2) - SOFFIT_DEPTH, band_0 = 4700, band_1 = 5000, door_height = 2600;
	struct Side { Pt p, q; };
	for (const Side& side : { Side{ { 3000, 21000 }, { 3000, 3000 } }, Side{ { 3000, 3000 }, { 27000, 3000 } } })
	{
		const bool south = side.p.y == side.q.y;
		const Frame f = wallFrame(side.p, side.q, 0);
		const double length = std::hypot(side.q.x - side.p.x, side.q.y - side.p.y);
		const int n = static_cast<int>(std::lround(length / 1500));
		const Element curtain = a.group(Kind::CURTAIN_WALL, south ? "Lobby facade south" : "Lobby facade west", "steel posts with structural glazing, 9.4 m high", f, t.storey[L1], CURTAIN_WALL_PROPERTIES);
		auto isDoor = [&](int k) { return south && (k == 4 || k == 5 || k == 7 || k == 8 || k == 10 || k == 11); };	// module: swing doors, two revolving doors
		for (int k = 0; k <= n; ++k)
		{
			const double x = k * 1500.0, top = south && x > 18001 ? low : high;
			if (k == 0 || (south && x == 18000))
			{
				continue;		// corner post, and the line where the box above begins
			}
			const bool revolving = south && (k == 8 || k == 11);	// middle of a revolving door
			const double z0 = revolving ? door_height + 160 : -BUILD_UP;
			PartDef* post = a.part(Kind::FACADE_POST, "Post RHS 250x100x10", revolving ? "above a revolving door" : "with glazing bar", "S355J2", "dark frame", k == n ? std::vector<Body>{ a.extrude(a.hollow(100, 250, 10, 15), frameAt(-55, 180, 0), top - z0) } : std::vector<Body>{ a.extrude(a.hollow(100, 250, 10, 15), frameAt(0, 180, 0), top - z0), bx(-6, 4, revolving ? 0 : BUILD_UP + 30, 6, 55, top - z0, "black") });
			post->length = top - z0;
			if (south || k < n)		// the corner post belongs to both sides
			{
				a.place(post, f.at(x, 0, z0), curtain);
			}
		}
		for (int k = 0; k < n; ++k)
		{
			const double x0 = k == 0 && south ? 50 : k * 1500.0 + 8, x1 = k == n - 1 && !south ? length - 50 : (k + 1) * 1500.0 - 8, top = south && k >= 12 ? low : high;
			const double t0 = k == 0 && south ? 305 : k * 1500.0 + 50, t1 = k == n - 1 ? length - (south ? 105 : 305) : (k + 1) * 1500.0 - 50;
			std::vector<double> z = { 30, door_height, std::min(band_0, top) };
			if (top > band_1) { z.insert(z.end(), { band_1, 7200, top }); }
			for (size_t i = 0; i + 1 < z.size(); ++i)
			{
				if (i == 2 || (i == 0 && isDoor(k)))
				{
					continue;		// canopy band, door
				}
				Run r;
				r.f = f;
				panel(Kind::GLASS_PANEL, "Lobby glazing", "triple glazing, low iron glass, laminated on both sides", IGU, "glass clear", r, x0, x1, z[i] + (i == 0 ? 0 : 8), z[i + 1] - 8, 0, 40, curtain);
			}
			for (double at : z)
			{
				if (at == 30 && isDoor(k))
				{
					continue;
				}
				PartDef* part = a.part(Kind::TRANSOM, "Transom RHS 100x60x5", "between the posts", "S355J2", "dark frame", { a.extrude(a.hollow(100, 60, 5, 8), Frame{ { 0, 105, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, t1 - t0) });
				part->length = t1 - t0;
				a.place(part, f.at(t0, 0, at == 30 ? 60 : at == top ? at - 30 : at), curtain);
			}
		}
	}
	// corner post where the two sides meet: visible from the outside, dark
	PartDef* post = a.part(Kind::FACADE_POST, "Corner post SHS 250x250x12.5", "of the lobby", "S355J2", "dark frame", { bx(50, 50, 0, 300, 300, high + BUILD_UP), bx(0, 0, BUILD_UP + 30, 50, 50, high + BUILD_UP) });
	post->length = high + BUILD_UP;
	a.place(post, frameAt(3000, 3000, -BUILD_UP), t.storey[L1]);

	// canopy band along the west side and around the corner, with downlights
	const Polygon west = { { 3000 - 5, 21000 }, { 1500, 21000 }, { 1500, 1500 }, { 3000 - 5, 3000 - 5 } }, south = { { 1500, 1500 }, { 4400, 1500 }, { 4400, 3000 - 5 }, { 3000 - 5, 3000 - 5 } };
	for (const Polygon& outline : { west, south })
	{
		PartDef* part = a.part(Kind::CLADDING, "Canopy band", "steel brackets with aluminium sheet", ALU, "bronze", { a.extrude(a.polygon(outline), Frame{}, band_1 - band_0) });
		part->width = 4;
		a.place(part, frameAt(0, 0, band_0), t.storey[L1]);
	}
	PartDef* filler = a.part(Kind::CLADDING, "Canopy band, inner side", "insulated panel between the glazing", ALU, "bronze", { bx(8, 0, 0, 1492, 40, band_1 - band_0 - 16) });
	filler->width = 40;
	for (int k = 0; k < 12; ++k)
	{
		if (k > 0) { a.place(filler, frameAt(3000 + k * 1500.0, 3000, band_0 + 8), t.storey[L1]); }
		if (k < 11) { a.place(filler, Frame{ { 3000, 21000 - k * 1500.0, band_0 + 8 }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, t.storey[L1]); }
	}
	PartDef* light = a.part(Kind::LIGHT_POINT, "Downlight 100", "recessed, 12 W, 3000 K, IP 65", "Aluminium", "stainless", { a.cylinder({ 0, 0, -6 }, { 0, 0, 0 }, 120, "stainless"), a.cylinder({ 0, 0, -9 }, { 0, 0, -6 }, 90, "light warm") });
	for (double y = 2250; y < 21000; y += 1500)
	{
		a.place(light, frameAt(2250, y, band_0), t.storey[L1]);
	}
	a.place(light, frameAt(3750, 2250, band_0), t.storey[L1]);
}

void Facade::entrance()
{
	const int storey = t.storey[L1];
	// two double swing doors, one leaf 1.2 m wide in the clear for wheelchairs
	const double h = 2600 - 30;
	std::vector<Body> bodies = { bx(-698, 0, 0, -650, 100, h), bx(650, 0, 0, 698, 100, h), bx(-650, 0, h - 60, 650, 100, h) };
	for (double s : { -1.0, 1.0 })
	{
		const double x0 = s < 0 ? -644 : 3, x1 = s < 0 ? -3 : 644;
		for (const Rect& r : { Rect{ x0, 8, x0 + 55, h - 66 }, Rect{ x1 - 55, 8, x1, h - 66 }, Rect{ x0 + 55, 8, x1 - 55, 110 }, Rect{ x0 + 55, h - 130, x1 - 55, h - 66 } })
		{
			bodies.push_back(bx(r.x0, 25, r.y0, r.x1, 75, r.y1, "bronze"));
		}
		bodies.push_back(bx(x0 + 55, 40, 110, x1 - 55, 60, h - 130, "glass clear"));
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
	for (double x : { 9750.0, 11250.0 })
	{
		a.place(swing, frameAt(x, 3000, 0), storey);
	}
	// revolving doors: curved glass on both sides, four leaves, canopy ring with lights
	const double r = 1390;
	std::vector<Body> drum;
	const int segments = 7;
	for (double side : { 0.0, PI })
	{
		for (int i = 0; i < segments; ++i)
		{
			const double a0 = side - 0.72 + 1.44 * i / segments, a1 = side - 0.72 + 1.44 * (i + 1) / segments, am = (a0 + a1) / 2, l = 2 * r * std::sin((a1 - a0) / 2), d = r * std::cos((a1 - a0) / 2);
			const Frame f = { { d * std::cos(am), d * std::sin(am), 0 }, { -std::sin(am), std::cos(am), 0 }, { -std::cos(am), -std::sin(am), 0 }, { 0, 0, 1 } };
			drum.push_back(a.extrude(a.rectangle(l - 4, 13), f.at(0, 10, 40), 2310, "glass clear"));
			drum.push_back(a.extrude(a.rectangle(l, 30), f.at(0, 15, 0), 40, "bronze"));
		}
		for (double end : { -0.74, 0.74 })
		{
			drum.push_back(a.extrude(a.circle(60), frameAt((r - 15) * std::cos(side + end), (r - 15) * std::sin(side + end), 0), 2350, "bronze"));
		}
	}
	drum.push_back(a.cylinder({ 0, 0, 2350 }, { 0, 0, 2565 }, 2 * r + 20, "bronze"));
	drum.push_back(a.cylinder({ 0, 0, 0 }, { 0, 0, 2350 }, 70, "stainless"));
	for (int i = 0; i < 4; ++i)
	{
		const Frame f = Frame{}.turned(25 + 90 * i);
		drum.push_back(a.extrude(a.rectangle(1240, 12), f.at(35 + 40 + 620, 0, 90), 2200, "glass clear"));
		drum.push_back(a.extrude(a.rectangle(40, 40), f.at(55, 0, 20), 2300, "bronze"));
		drum.push_back(a.extrude(a.rectangle(40, 40), f.at(35 + 40 + 1260, 0, 20), 2300, "bronze"));
		drum.push_back(a.extrude(a.rectangle(1240, 40), f.at(35 + 40 + 620, 0, 20), 70, "bronze"));
	}
	for (double angle : { 0.8, 2.34, 3.94, 5.48 })
	{
		drum.push_back(a.cylinder({ 850 * std::cos(angle), 850 * std::sin(angle), 2342 }, { 850 * std::cos(angle), 850 * std::sin(angle), 2350 }, 110, "light warm"));
	}
	for (double s : { -1.0, 1.0 })
	{
		drum.push_back(bx(s < 0 ? -1448 : 1395, -30, 0, s < 0 ? -1395 : 1448, 30, 2565, "bronze"));
	}
	PartDef* revolving = a.part(Kind::ENTRANCE_DOOR, "Revolving door 2800", "Revolving door, four leaves, break-out function", "Laminated glass", "bronze", drum);
	revolving->width = 2896;
	revolving->height = 2565;
	revolving->operation = "REVOLVING";
	revolving->with({ "Pset_DoorCommon", "FireExit", false })->with({ "Pset_DoorCommon", "SecurityRating", "RC2" });
	for (double x : { 15000.0, 19500.0 })
	{
		a.place(revolving, frameAt(x, 3040, 0), storey);
	}
	// stone wall next to the lobby: concrete wall with limestone panels
	const double top = floorLevel(L2) - SOFFIT_DEPTH, z0 = 0;
	PartDef* backing = a.part(Kind::PARTITION, "Concrete wall 200", "behind the natural stone", "C30/37", "concrete", { a.extrude(a.polygon({ { 27190, 1690 }, { 31300, 1690 }, { 31300, 1890 }, { 27390, 1890 }, { 27390, 2990 }, { 27190, 2990 } }), Frame{}, top + BUILD_UP) });
	backing->width = 200;
	a.place(backing, frameAt(0, 0, -BUILD_UP), storey);
	const double rows[] = { 0, 920, 1840, 2760, 3680, top };
	for (int row = 0; row < 5; ++row)
	{
		const double hs = rows[row + 1] - rows[row] - 6;
		for (int k = 0; k < 3; ++k)
		{
			PartDef* stone = a.part(Kind::CLADDING, "Limestone panel", "40 mm, ventilated, stainless steel anchors", "Limestone", "limestone", { bx(3, 0, 0, 1497, 40, hs), bx(k == 0 ? 190 : 3, 60, 0, 1497, 180, hs, "insulation") });
			stone->width = 40;
			a.place(stone, frameAt(27000 + k * 1500.0, 1500, z0 + rows[row]), storey);
		}
		PartDef* side = a.part(Kind::CLADDING, "Limestone panel", "40 mm, ventilated, stainless steel anchors", "Limestone", "limestone", { bx(0, 45, 0, 40, 1490, hs), bx(60, 190, 0, 180, 1490, hs, "insulation") });
		side->width = 40;
		a.place(side, frameAt(27000, 1500, z0 + rows[row]), storey);
	}
}

// ---- entrance canopy ----------------------------------------------------------------------------------------------
void Facade::canopy()
{
	const int storey = t.storey[L1];
	const double y0 = 2990, y1 = -5200, top = 4980;
	const Element group = a.assembly("CAN", "Steel assembly", "Entrance canopy", frameAt(0, 0, top), storey, STEEL_FABRICATION);
	// tapered beams, bolted to the posts of the lobby
	const Polygon side = { { 0, 0 }, { 0, -430 }, { 6000, -230 }, { y0 - y1, -150 }, { y0 - y1, 0 } };
	PartDef* beam = a.part(Kind::BEAM, "Canopy beam", "welded box, tapered 430 - 150 mm", "S355J2", "bronze", { a.extrude(a.polygon({ side[4], side[3], side[2], side[1], side[0] }), Frame{ { -60, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } }.at(0, 0, -120), 120) });
	beam->length = y0 - y1;
	std::vector<double> xs;
	const double right_end = 20400;		// next to the frame of the box above the shops
	for (double x = 6000; x < 18001; x += 3000)
	{
		xs.push_back(x);
		a.place(beam, frameAt(x, y0, top), group);
	}
	PartDef* end_beam = a.part(Kind::BEAM, "Canopy edge beam", "welded box 150 x 120", "S355J2", "bronze", { bx(-1560, -120, -150, right_end - 6000, 0, 0) });
	end_beam->length = right_end - 4440;
	a.place(end_beam, frameAt(6000, y1, top), group);
	for (double y : { -3600.0, -2000.0, -400.0, 1200.0, 2600.0 })
	{
		for (size_t i = 0; i <= xs.size(); ++i)
		{
			const double x0 = i == 0 ? 4460 : xs[i - 1] + 60, x1 = i == xs.size() ? right_end : xs[i] - 60;
			if (i == 0 && y > 1400)
			{
				continue;		// next to the canopy band
			}
			PartDef* purlin = a.part(Kind::BEAM, "Purlin RHS 80x60x4", "carries the glass", "S355J2", "bronze", { a.extrude(a.hollow(80, 60, 4, 6), Frame{ { 0, 0, -40 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, x1 - x0) });
			purlin->length = x1 - x0;
			a.place(purlin, frameAt(x0, y, top - 10), group);
		}
	}
	// laminated glass on top, with wider joints at the tie rods, light strips below
	auto isRod = [](double x) { return std::any_of(std::begin(TIE_RODS), std::end(TIE_RODS), [&](double rod) { return std::abs(x - rod) < 1; }); };
	const double lines[] = { -5180, -3600, -2000, -400, 1200, 2960 };
	for (double x = 4440; x < right_end - 100; x += x < 5000 ? 1560 : 1500)
	{
		const double x1 = std::min(x + (x < 5000 ? 1560 : 1500), right_end);
		for (int i = 0; i < 5; ++i)
		{
			if (x < 5000 && i == 4)
			{
				continue;
			}
			PartDef* pane = a.part(Kind::CANOPY_GLASS, "Canopy glass", "2 x 10 mm laminated, partly toughened", "Laminated glass", "glass", { bx(isRod(x) ? 15 : 5, 5, 0, x1 - x - (isRod(x1) ? 15 : 5), lines[i + 1] - lines[i] - 5, 21) });
			pane->width = 21;
			a.place(pane, frameAt(x, lines[i], top + 5), group);
		}
	}
	PartDef* strip = a.part(Kind::LIGHT, "Light strip 6000", "LED profile 60 x 50 mm, 18 W/m, 3000 K, IP 65", "Aluminium", "bronze", { bx(-30, 0, -50, 30, 6000, 0, "bronze"), bx(-22, 10, -54, 22, 5990, -50, "led") });
	strip->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SURFACE" });
	for (double x = 7500; x < right_end; x += 3000)
	{
		a.place(strip, frameAt(x, -4000, top - 95), group);
	}
	// Tie rods up to the edge beam of the storey above. Each fork head holds a plate of 20 mm with a pin:
	// the lower plate stands on the canopy beam, in the joint between two panes, the upper one hangs below the edge beam and passes through a slot of the soffit
	const double pin = 95, z_upper = floorLevel(L3) - SOFFIT_DEPTH - 95, edge_beam = steelTop(L3) - 300 - z_upper;
	const Frame upright = { { -10, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
	PartDef* gusset = a.part(Kind::PLATE, "Gusset plate 20", "welded to the canopy beam, for the pin of the tie rod", "S355J2", "bronze", { a.extrude(a.polygon({ { -90, -pin }, { 90, -pin }, { 40, 40 }, { -40, 40 } }, {}, { { 0, 0, 32 } }), upright, 20) });
	PartDef* hanger = a.part(Kind::PLATE, "Hanger plate 20", "welded to the edge beam, for the pin of the tie rod", "S355J2", "bronze",
		{ a.extrude(a.polygon({ { -45, -45 }, { 45, -45 }, { 130, edge_beam }, { 130, edge_beam + 220 }, { 50, edge_beam + 220 }, { 50, edge_beam }, { -50, edge_beam } }, {}, { { 0, 0, 32 } }), upright, 20) });
	gusset->width = hanger->width = 20;
	for (double x : TIE_RODS)
	{
		const Vec3 lower = { x, -2400, top + pin }, upper = { x, BEAM_TIP - 50, z_upper };
		const double l = length(upper - lower);
		std::vector<Body> rod_bodies = { a.cylinder({ 0, 0, 118 }, { 0, 0, l - 118 }, 42) };
		for (double end : { 0.0, l })
		{
			const double inwards = end > 0 ? -1 : 1;
			auto block = [&](double x0, double x1, double z0, double z1) { rod_bodies.push_back(a.box(x0, -35, std::min(end + inwards * z0, end + inwards * z1), x1, 35, std::max(end + inwards * z0, end + inwards * z1))); };
			block(-30, 30, 80, 118);
			block(-30, -12, -38, 80);
			block(12, 30, -38, 80);
			for (const Pt& p : { Pt{ -36, -30 }, Pt{ -12, 12 }, Pt{ 30, 36 } }) { rod_bodies.push_back(a.cylinder({ p.x, 0, end }, { p.y, 0, end }, std::abs(p.x) > 12 || p.y > 12 ? 46 : 30)); }
		}
		PartDef* rod = a.part(Kind::TIE, "Tie rod 42", "with fork heads and pins 30", "S460", "stainless", rod_bodies);
		rod->length = l;
		a.place(gusset, frameAt(lower), group);
		a.place(hanger, frameAt(upper), group);
		a.place(rod, frameZX(lower, upper - lower, { 1, 0, 0 }), group);
	}
}

// ---- frames of the boxes ------------------------------------------------------------------------------------------
void Facade::boxFrame(const std::vector<Pt>& path, double z0, double z1, bool end_posts_both)
{
	const int level = z0 > 10000 ? L6 : L2;
	const double depth = 520, inner = 8;
	auto offset = [&](size_t i, double d)		// point outside of the path, with a mitre
	{
		const bool first = i == 0, last = i + 1 == path.size();
		const Pt& p = path[i];
		const Vec3 d0 = first ? Vec3{} : normalized({ p.x - path[i - 1].x, p.y - path[i - 1].y, 0 }), d1 = last ? Vec3{} : normalized({ path[i + 1].x - p.x, path[i + 1].y - p.y, 0 });
		const Vec3 n0 = { d0.y, -d0.x, 0 }, n1 = { d1.y, -d1.x, 0 };		// outwards
		if (first) { return Pt{ p.x + n1.x * d, p.y + n1.y * d }; }
		if (last) { return Pt{ p.x + n0.x * d, p.y + n0.y * d }; }
		const double f = d / (1 + dot(n0, n1));
		return Pt{ p.x + (n0.x + n1.x) * f, p.y + (n0.y + n1.y) * f };
	};
	for (size_t i = 0; i + 1 < path.size(); ++i)
	{
		const Polygon ledge = { offset(i, depth), offset(i + 1, depth), offset(i + 1, inner), offset(i, inner) }, strip = { offset(i, depth + 14), offset(i + 1, depth + 14), offset(i + 1, depth), offset(i, depth) };
		const double l = std::hypot(path[i + 1].x - path[i].x, path[i + 1].y - path[i].y);
		for (bool top : { true, false })
		{
			const double h = top ? 240 : 190, z = top ? z1 - h : z0;
			PartDef* part = a.part(Kind::CLADDING, "Frame of the box", "aluminium sheet 4 mm on steel brackets, depth 520 mm", ALU, "bronze", { a.extrude(a.polygon(ledge), Frame{}, h) });
			part->width = 4;
			const int storey = t.storey[t.levelAt(level, z)];
			a.place(part, frameAt(0, 0, z), storey);
			PartDef* led = a.part(Kind::LIGHT, "Light strip in the facade", "LED profile, 14 W/m, 2700 K, IP 67", "Aluminium", "led", { a.extrude(a.polygon(strip), Frame{}, 45) });
			led->length = l;
			a.place(led, frameAt(0, 0, top ? z + 20 : z + h - 65), storey);
		}
	}
	// vertical posts at the ends
	for (size_t i : { size_t(0), path.size() - 1 })
	{
		if (i == 0 && !end_posts_both)
		{
			continue;
		}
		const bool first = i == 0;
		const Frame f = first ? wallFrame(path[0], path[1], z0) : wallFrame(path[i - 1], path[i], z0).at(std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y), 0, 0);
		const double h = z1 - z0, x0 = first ? 0 : -300, x1 = first ? 300 : 0, led = first ? 235 : -280;
		PartDef* part = a.part(Kind::CLADDING, "Frame of the box, vertical", "aluminium sheet 4 mm on steel brackets", ALU, "bronze", { bx(x0, -depth, 190, x1, -inner, h - 240) });
		part->width = 4;
		a.place(part, f, t.storey[level]);
		PartDef* strip = a.part(Kind::LIGHT, "Light strip in the facade", "LED profile, 14 W/m, 2700 K, IP 67", "Aluminium", "led", { bx(led, -depth - 14, 190, led + 45, -depth, h - 240) });
		strip->length = h;
		a.place(strip, f, t.storey[level]);
	}
}

// ---- soffits below the storeys that stand out ---------------------------------------------------------------------
void Facade::soffits()
{
	// insulation: between the beams, below the slab. The panels are cut out around the columns
	struct Area { int level; Pt a, b, c, d; int nu, nv; bool timber = false; };	// a - b along the outer edge, d - c along the inner edge
	const double k = 1000;
	const std::vector<Area> areas = {
		{ L2, { 21 * k, -1.5 * k }, { 27 * k, -1.5 * k }, { 27 * k, 3 * k }, { 21 * k, 3 * k }, 4, 3 },
		{ L2, { 27 * k, -1.5 * k }, { 43.5 * k, -1.5 * k }, { 43.5 * k, 1.5 * k }, { 27 * k, 1.5 * k }, 11, 2 },
		{ L2, { 45 * k, -1.5 * k }, { 45 * k, 36 * k }, { 43.5 * k, 36 * k }, { 43.5 * k, -1.5 * k }, 25, 1 },
		{ L2, { 43.5 * k, 36 * k }, { 24 * k, 36 * k }, { 24 * k, 34.5 * k }, { 43.5 * k, 34.5 * k }, 13, 1 },
		{ L2, { 24 * k, 34.5 * k }, { 24 * k, 60 * k }, { 23.4 * k, 59.4 * k }, { 23.4 * k, 34.5 * k }, 17, 1 },
		{ L2, { 24 * k, 60 * k }, { 1.5 * k, 60 * k }, { 3.66 * k, 59.4 * k }, { 23.4 * k, 59.4 * k }, 15, 1 },
		{ L2, { 1.5 * k, 60 * k }, { -3 * k, 51 * k }, { 0, 52.08 * k }, { 3.66 * k, 59.4 * k }, 7, 2 },
		{ L2, { -3 * k, 51 * k }, { -3 * k, 49.5 * k }, { 0, 49.5 * k }, { 0, 52.08 * k }, 1, 2 },
		{ L2, { -3 * k, 49.5 * k }, { -3 * k, 21 * k }, { 0, 21 * k }, { 0, 49.5 * k }, 19, 2 },
		{ L3, { 0, 21 * k }, { 0, 0 }, { 3 * k, 3 * k }, { 3 * k, 21 * k }, 14, 2 },
		{ L3, { 0, 0 }, { 21 * k, 0 }, { 21 * k, 3 * k }, { 3 * k, 3 * k }, 14, 2 },
		{ L6, { 18 * k, -2.4 * k }, { 45 * k, -2.4 * k }, { 45 * k, 0 }, { 18 * k, 0 }, 18, 2 },
		{ L6, { -4.5 * k, 51 * k }, { -4.5 * k, 28.5 * k }, { -3 * k, 28.5 * k }, { -3 * k, 51 * k }, 15, 1 },
		{ L6, { -4.5 * k, 60 * k }, { -4.5 * k, 51 * k }, { -3 * k, 51 * k }, { 1.5 * k, 60 * k }, 6, 2 },
		{ L10, { 24 * k, 36 * k }, { 0, 36 * k }, { 0, 28.5 * k }, { 24 * k, 28.5 * k }, 16, 5, true } };
	PartDef* light = a.part(Kind::LIGHT_POINT, "Downlight 100", "recessed, 12 W, 3000 K, IP 65", "Aluminium", "stainless", { a.cylinder({ 0, 0, -6 }, { 0, 0, 0 }, 120, "stainless"), a.cylinder({ 0, 0, -9 }, { 0, 0, -6 }, 90, "light warm") });
	for (const Area& s : areas)
	{
		const double z = floorLevel(s.level) - SOFFIT_DEPTH;
		// clear of the skirt of the curtain wall and of the glass below
		for (int i = 0; i < s.nu; ++i)
		{
			for (int j = 0; j < s.nv; ++j)
			{
				auto at = [&](double u, double v) { return along(along(s.a, s.b, u / s.nu), along(s.d, s.c, u / s.nu), v / s.nv); };
				Polygon outline = { at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1) };
				Pt centre = at(i + 0.5, j + 0.5);
				const double width = std::hypot(at(i, j).x - at(i, j + 1).x, at(i, j).y - at(i, j + 1).y);
				for (Pt& p : outline)
				{
					p.x -= centre.x;
					p.y -= centre.y;
				}
				outline = offsetPolygon(outline, { 5 });
				Polygon rounded;
				for (size_t c = 0; c < outline.size(); ++c)
				{
					const Pt p = { std::round(outline[c].x), std::round(outline[c].y) };
					const auto column = std::find_if(t.columns.begin(), t.columns.end(), [&](const Column& q) { return !q.post && q.from < s.level && s.level <= q.to && std::hypot(q.x - p.x - centre.x, q.y - p.y - centre.y) < 60; });
					if (column == t.columns.end())
					{
						rounded.push_back(p);
						continue;
					}
					const double cut = t.columnSize(*column, s.level - 1).diameter / 2 + 20;
					const Pt &before = outline[(c + 3) % 4], &after = outline[(c + 1) % 4];
					const Vec3 u = normalized({ before.x - p.x, before.y - p.y, 0 }) * cut, v = normalized({ after.x - p.x, after.y - p.y, 0 }) * cut;
					rounded.insert(rounded.end(), { { p.x + u.x, p.y + u.y }, { p.x + u.x + v.x, p.y + u.y + v.y }, { p.x + v.x, p.y + v.y } });
				}
				std::vector<Polygon> slots;		// for the plates of the tie rods
				for (double x : TIE_RODS)
				{
					const Polygon slot = rect(x - 16 - centre.x, BEAM_TIP - 115 - centre.y, x + 16 - centre.x, BEAM_TIP + 30 - centre.y);
					if (s.level == L3 && std::all_of(slot.begin(), slot.end(), [&](const Pt& p) { return contains(rounded, p.x, p.y); })) { slots.push_back(slot); }
				}
				std::vector<Body> bodies = { a.extrude(a.polygon(rounded, slots), Frame{}, 30) };
				const bool lamp = width > 700 && (i + j) % 2 == 0;
				if (s.timber)
				{
					// slats below the black panel, with a gap for the lamp
					bodies = { a.extrude(a.polygon(rounded), Frame{}, 30, "black") };
					for (int slat = 0; slat < 10; ++slat)
					{
						const double y = -742 + 15 + slat * 151.5, half = 45;
						for (const auto& p : clipLine(rounded, true, y - half + (y < 0 ? 0 : 2 * half)))
						{
							if (lamp && std::abs(y) < 120) { bodies.push_back(bx(p.first, y - half, -40, -75, y + half, 0)); bodies.push_back(bx(75, y - half, -40, p.second, y + half, 0)); }
							else { bodies.push_back(bx(p.first, y - half, -40, p.second, y + half, 0)); }
						}
					}
				}
				PartDef* part = s.timber ? a.part(Kind::SOFFIT, "Timber soffit", "larch slats 90 x 40 mm on black panels, fire retardant", "Wood", "timber warm", bodies) : a.part(Kind::SOFFIT, "Soffit panel", "aluminium 4 mm, open joints 10 mm", ALU, "bronze", bodies);
				part->width = s.timber ? 70 : 4;
				a.place(part, frameAt(centre.x, centre.y, z - 30), t.storey[s.level]);
				if (lamp)
				{
					a.place(light, frameAt(centre.x, centre.y, z - 30), t.storey[s.level]);
				}
			}
		}
	}
}

// ---- roofs --------------------------------------------------------------------------------------------------------
void Facade::roofs()
{
	auto roofing = [&](int level, const Region& region, const std::string& name, const std::string& top_material, const std::string& style, double insulation, double top)
	{
		PartDef* layers = a.part(Kind::ROOFING, name, fmt("vapour barrier, insulation %.0f mm, membrane, %s %.0f mm", insulation, top_material.c_str(), top), top_material, style,
			{ a.extrude(a.polygon(region.outline, region.voids), Frame{}, insulation, "insulation"), a.extrude(a.polygon(region.outline, region.voids), frameAt(0, 0, insulation), 10, "membrane"), a.extrude(a.polygon(region.outline, region.voids), frameAt(0, 0, insulation + 10), top, style) });
		layers->width = insulation + 10 + top;
		layers->layers = { { top_material, top, "Surface" }, { "Bitumen membrane", 10, "Membrane" }, { "Mineral wool", insulation, "Insulation" } };
		layers->with({ "Pset_CoveringCommon", "ThermalTransmittance", Property::U_VALUE, 0.14 });
		a.place(layers, frameAt(0, 0, slabTop(level)), t.storey[level]);
	};
	const double e = SLAB_EDGE + 160;		// behind the upstand
	// upstands along the edges, between the slab and the coping
	auto parapet = [&](int level, const std::vector<Pt>& path, double height)
	{
		const bool closed = path.front().x == path.back().x && path.front().y == path.back().y;
		for (size_t i = 0; i + 1 < path.size(); ++i)
		{
			const Frame f = wallFrame(path[i], path[i + 1], floorLevel(level));
			const double l = std::hypot(path[i + 1].x - path[i].x, path[i + 1].y - path[i].y), x0 = i == 0 && !closed ? 265 : SLAB_EDGE + 160, x1 = l - (i + 2 == path.size() && !closed ? 265 : SLAB_EDGE + 10);
			PartDef* wall = a.part(Kind::UPSTAND, "Upstand 150", "steel studs with sheathing and insulation", "S235", "membrane", { bx(0, SLAB_EDGE + 10, -BUILD_UP, x1 - x0, SLAB_EDGE + 160, height - 10) });
			wall->width = 150;
			wall->height = height;
			a.place(wall, f.at(x0, 0, 0), t.storey[level]);
			const double c0 = i == 0 && !closed ? 265 : 425, c1 = i + 2 == path.size() && !closed ? l - 265 : l + 20;
			PartDef* coping = a.part(Kind::COPING, "Coping", "aluminium sheet 3 mm, slope to the inside", ALU, "bronze", { bx(0, -20, 0, c1 - c0, 420, 25) });
			coping->width = 3;
			a.place(coping, f.at(c0, 0, height), t.storey[level]);
		}
	};
	std::vector<Polygon> penthouse = { rect(CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1) };
	for (const Vec3& hole : SLAB_HOLES)
	{
		penthouse.push_back(regularPolygon(hole.z / 2, 16));
		for (Pt& p : penthouse.back()) { p = { p.x + hole.x, p.y + hole.y }; }
	}
	for (const Pt& p : screenPosts()) { penthouse.push_back(rect(p.x - 205, p.y - 205, p.x + 205, p.y + 205)); }
	roofing(ROOF, { rect(e, e, 45000 - e, 36000 - e), penthouse }, "Roof of the tower", "Gravel", "gravel", 240, 60);
	parapet(ROOF, { { 0, 0 }, { 45000, 0 }, { 45000, 36000 }, { 0, 36000 }, { 0, 0 } }, 1200);
	// the garden on it is in RoofGarden.cpp
	const Region wing = rectRegion({ { -4500 + e, SETBACK_Y + e, -5, 36020 }, { -4500 + e, 36020, SETBACK_X - e, 60000 - e } }, {}).front();
	roofing(L8, { wing.outline, { rect(CORE_2.x0 - 2, CORE_2.y0 - 2, CORE_2.x1 + 2, CORE_2.y1 + 2) } }, "Roof of the wing", "Drainage board", "membrane", 160, 30);
	std::vector<Polygon> colonnade;
	for (double x : { 4500.0, 13500.0, 22500.0 })
	{
		colonnade.push_back(regularPolygon(310, 32));
		for (Pt& p : colonnade.back()) { p = { p.x + x, p.y + 31500 }; }
	}
	roofing(L8, { rect(5, SETBACK_Y + 5, SETBACK_X - 5, 35995), colonnade }, "Roof below the terrace", "Drainage board", "membrane", 120, 4);		// its boards are in RoofGarden.cpp
	parapet(L8, { { 24000, 36000 }, { 24000, 60000 }, { -4500, 60000 }, { -4500, 28500 }, { 0, 28500 } }, GARDEN + 1100);
	roofing(L6, { rect(-3000 + e, 21000 + e, -20, 28500 - 10), {} }, "Terrace", "Wood", "timber outside", 120, 30);
	roofing(L5, { rect(21000 + e, -1500 + e, 45000 - e, -20), {} }, "Roof of the box", "Gravel", "gravel", 120, 50);
	roofing(L9, { rect(18000 + e, -2400 + e, 45000 - e, -20), {} }, "Roof of the box", "Gravel", "gravel", 120, 50);
}

void Facade::build()
{
	for (int level = L1; level <= L12; ++level)
	{
		storey(level);
		solar_below.swap(solar_level);
		solar_level.clear();
	}
	lobby();
	entrance();
	canopy();
	boxFrame({ { 21000, -1500 }, { 45000, -1500 } }, floorLevel(L2) - SOFFIT_DEPTH, floorLevel(L5) + 200, true);
	boxFrame({ { 18000, -2400 }, { 45000, -2400 } }, floorLevel(L6) - SOFFIT_DEPTH, floorLevel(L9) + 200, true);
	boxFrame({ { 24000, 60000 }, { 1500, 60000 }, { -3000, 51000 }, { -3000, 21000 } }, floorLevel(L2) - SOFFIT_DEPTH, floorLevel(L6) - SOFFIT_DEPTH - 60, true);
	soffits();
	roofs();
}

void buildFacade(Tower& t)
{
	Facade(t).build();
}
