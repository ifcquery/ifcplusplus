#include <algorithm>
#include <functional>

#include "Interior.h"
#include "OrganPipes.h"

// The rooms. The pipes at the ends of the arms are closed with a glass wall where they meet the next pipe, the others form one flowing space around the cores.
// Desks, tables and lamps follow the circles.

namespace
{
	const Pt AROUND_NORTH = { 27000, 5700 }, AROUND_SOUTH = { 27000, 28300 }, AROUND_CORE = { 27000, 35200 };		// where the glass wall of an arm goes around the corner of its core
	const double INSET = 205;		// of the floors behind the glass

	class FitOut : Interior
	{
	public:
		explicit FitOut(OrganPipes& pipes) : Interior(pipes, 5), t(pipes) {}
		void build();

	private:
		double ceilingHeight(int level) const override { return clearHeight(level); }
		double mainHeight(int level) const override { return clearHeight(level); }
		int floorNumber(int level) const override { return level == B1 ? -1 : level; }

		// ---- plan of a storey
		void begin(int level);
		void cutOff(size_t i, size_t j, const std::string& name, const std::string& use, int persons, bool public_area, const std::string& floor, const Pt* bend = nullptr);		// the part of the outline between two posts, behind a glass wall
		void cutOff(int from, int to, const std::string& name, const std::string& use, int persons, bool public_area, const std::string& floor) { const auto [i, j] = neck(level, from, to); cutOff(i, j, name, use, persons, public_area, floor); }
		double outlineArea(const Polygon& p) const { return std::abs(signedArea(p)) / 1e6; }
		void remaining(const std::string& name, const std::string& use, int persons, bool public_area, const std::string& floor);
		void floor(const Region& region, const std::string& style);
		void coreRooms();
		void vestibules();
		void toilets();
		void lamps();

		// ---- furniture. A piece is only placed where nothing else stands
		bool isFree(const Frame& at, const Rect& r) const;
		bool take(const Frame& at, const Rect& r) { if (!isFree(at, r)) { return false; } taken.push_back({ at.inverse(), r }); return true; }
		Frame outwards(int pipe, double radius, double degrees) const;		// on the finished floor, y points away from the middle of the pipe
		void desks(int pipe);
		void middle(int pipe, int variant);
		void meeting(int pipe);
		void tables(int pipe, double diameter);
		void plants(int pipe, int number);
		void ground();
		void office();
		void lounge23();

		OrganPipes& t;
		int level = 0;
		Polygon inset, wall_line;			// the corners belong to the ones of the outline
		std::map<size_t, Pt> bends;			// of a glass wall that begins at this corner
		std::set<size_t> used;				// corners with a glass wall
		std::vector<size_t> rest;			// corners of the part that is not cut off yet
		std::vector<Rect> blocks;			// cores, vestibules, toilets
		std::vector<std::pair<Frame, Rect> > taken;
	};
}

void FitOut::begin(int l)
{
	level = l;
	taken.clear();
	const Polygon& glass = t.glass[level];
	std::vector<double> distance;
	for (size_t i = 0; i < glass.size(); ++i) { distance.push_back(level == B1 ? BASEMENT_WALL + 5 : atNeighbour(glass[i], glass[(i + 1) % glass.size()]) ? 225 : INSET); }		// 225: fire walls
	// where a pipe has ended, the glass stands up to some centimetres in front of the one below: the floor keeps its distance from the frames of both
	for (size_t i = 0; i < glass.size() && level > L1; ++i)
	{
		const Pt &p = glass[i], &q = glass[(i + 1) % glass.size()];
		double front = 0;
		for (int k = 0; k <= 8; ++k) { front = std::max(front, -behind(t.glass[level - 1], p.x + (q.x - p.x) * k / 8, p.y + (q.y - p.y) * k / 8)); }
		if (front > 1) { distance[i] += front + 40; }
		// the posts of the storey below in its concave corners reach further into the building
		const Polygon& below = t.glass[level - 1];
		const double l = std::hypot(q.x - p.x, q.y - p.y);
		for (size_t k = 0; k < below.size(); ++k)
		{
			const Pt &a = below[(k + below.size() - 1) % below.size()], &c = below[k], &b = below[(k + 1) % below.size()];
			const double turn = std::atan2((c.x - a.x) * (b.y - c.y) - (c.y - a.y) * (b.x - c.x), (c.x - a.x) * (b.x - c.x) + (c.y - a.y) * (b.y - c.y));
			const double along = ((c.x - p.x) * (q.x - p.x) + (c.y - p.y) * (q.y - p.y)) / l, deep = ((q.x - p.x) * (c.y - p.y) - (q.y - p.y) * (c.x - p.x)) / l;
			if (turn < 0 && along > 5 && along < l - 5 && std::abs(deep) < 400) { distance[i] = std::max(distance[i], deep + INSET / std::cos(turn / 2) + 20); }
		}
	}
	inset = offsetPolygon(glass, distance);
	wall_line = offsetPolygon(glass, { INSET + 40 });
	bends.clear();
	used.clear();
	rest.clear();
	for (size_t i = 0; i < inset.size(); ++i) { rest.push_back(i); }
	blocks = coresAt(level);
	if (level < PLANT) { blocks.push_back(VESTIBULE_1); blocks.push_back(VESTIBULE_2); }
	if (level <= LOW_LIFTS) { blocks.push_back(NORTH_LOBBY); if (level == B1) { blocks.back().y0 = 10700; } }
	if (level >= L1 && level <= TOILETS_TOP) { blocks.push_back(TOILETS); }
}

void FitOut::floor(const Region& region, const std::string& style)
{
	if (level == B1 || level == PLANT) { solidFloor(level, region, "Screed", "screed", 5); return; }
	if (level == L1) { solidFloor(level, region, "Limestone", "limestone", 20); return; }
	const Profile* p = a.polygon(region.outline, region.voids);
	PartDef* part = a.part(Kind::FLOORING, "Raised floor 150", "calcium sulphate panels 34 mm on pedestals, carpet tiles 8 mm", "Gypsum board", style, { a.extrude(p, frameAt(0, 0, -42), 34, "screed"), a.extrude(p, frameAt(0, 0, -8), 8, style) });
	part->width = BUILD_UP;
	a.place(part, frameAt(0, 0, z(level)), t.storey[level]);
}

void FitOut::cutOff(size_t i, size_t j, const std::string& name, const std::string& use, int persons, bool public_area, const std::string& style, const Pt* bend)
{
	// a part that has been cut off before may begin at the same place
	while (!std::count(rest.begin(), rest.end(), i)) { i = (i + inset.size() - 1) % inset.size(); }
	while (!std::count(rest.begin(), rest.end(), j)) { j = (j + 1) % inset.size(); }
	Region region;
	for (size_t k = i;; k = (k + 1) % inset.size()) { if (std::count(rest.begin(), rest.end(), k)) { region.outline.push_back(inset[k]); if (k != j && bends.count(k)) { region.outline.push_back(bends[k]); bends.erase(k); } } if (k == j) { break; } }
	if (bend) { region.outline.push_back(*bend); bends[i] = *bend; }
	rest.erase(std::remove_if(rest.begin(), rest.end(), [&](size_t k) { return i < j ? k > i && k < j : k > i || k < j; }), rest.end());
	for (const Column& c : t.columns) { if (c.from <= std::max<int>(level, L1) && c.to > level && contains(region.outline, c.x, c.y)) { Polygon p = regularPolygon(t.columnSize(c, level).diameter / 2 + 45, 24); for (Pt& q : p) { q.x += c.x; q.y += c.y; } region.voids.push_back(p); } }
	for (const Region& r : rectRegion(blocks, {})) { if (contains(region.outline, r.outline[0].x, r.outline[0].y)) { region.voids.push_back(r.outline); } }
	room(level, name, use, region, persons > 0 ? persons : static_cast<int>(outlineArea(region.outline) / 14), 0, public_area);
	floor(region, style);
	// where two of them meet at a post, the second one ends beside the first one
	auto end = [&](size_t k, const Pt& to) { const Pt& p = wall_line[k]; const double l = std::hypot(to.x - p.x, to.y - p.y), s = used.insert(k).second ? 0 : 160 / l; return Pt{ p.x + s * (to.x - p.x), p.y + s * (to.y - p.y) }; };
	const Pt p = end(i, bend ? *bend : wall_line[j]), q = end(j, bend ? *bend : wall_line[i]), r = bend ? *bend : q;
	wall(level, p, r, WallType::GLASS, { { std::hypot(r.x - p.x, r.y - p.y) / 2, DoorType::GLASS_DOUBLE, "", 1600 } });
	if (bend) { const double l = std::hypot(q.x - r.x, q.y - r.y); wall(level, { r.x + 70 * (q.x - r.x) / l, r.y + 70 * (q.y - r.y) / l }, q, WallType::GLASS); }
}

void FitOut::remaining(const std::string& name, const std::string& use, int persons, bool public_area, const std::string& style)
{
	Region region;
	for (size_t k : rest) { region.outline.push_back(inset[k]); if (bends.count(k)) { region.outline.push_back(bends[k]); } }
	for (const Region& r : rectRegion(blocks, {})) { if (contains(region.outline, r.outline[0].x, r.outline[0].y)) { region.voids.push_back(r.outline); } }
	for (const Column& c : t.columns)
	{
		if (c.from > std::max<int>(level, L1) || c.to <= level || !contains(region.outline, c.x, c.y)) { continue; }
		Polygon p = regularPolygon(level == B1 ? 355 : t.columnSize(c, level).diameter / 2 + 45, 24);
		for (Pt& q : p) { q.x += c.x; q.y += c.y; }
		if (level == B1 && std::any_of(p.begin(), p.end(), [&](const Pt& q) { return !contains(region.outline, q.x, q.y); })) { continue; }		// it stands on the wall
		region.voids.push_back(p);
	}
	room(level, name, use, region, persons, 0, public_area);
	floor(region, style);
}

// ---- cores --------------------------------------------------------------------------------------------------------
void FitOut::coreRooms()
{
	const double h = clearHeight(level);
	auto lobby = [&](const std::string& name, const Rect& r, bool ceiling)
	{
		room(level, name, "Lift lobby", r, 0, 2900);
		solidFloor(level, { rect(r.x0, r.y0, r.x1, r.y1), {} }, "Limestone", "limestone");
		if (!ceiling) { return; }
		plainCeiling(level, { r.x0 + 5, r.y0 + 5, r.x1 - 5, r.y1 - 5 }, 2900, "white");
		const int n = std::max(1, static_cast<int>((r.x1 - r.x0) / 1600));
		for (int i = 0; i < n; ++i) { downlight(level, r.x0 + (i + 0.5) * (r.x1 - r.x0) / n, (r.y0 + r.y1) / 2, 2900); }
	};
	auto technical = [&](const std::string& name, const Rect& r) { room(level, name, "Technical room", r, 0, h); solidFloor(level, { rect(r.x0, r.y0, r.x1, r.y1), {} }, "Screed", "screed", 5); };
	auto stair = [&](const std::string& name, const Rect& r) { room(level, name, "Escape stair", r, 0, h); };
	lobby("Lift lobby", { 30475, 17350, 35525, 20000 }, true);
	stair("Stair 1", { 27475, 14000, 30225, 20000 });
	stair("Stair 2", { 35775, 14000, 38525, 20000 });
	if (level > LOW_LIFTS + 1) { technical("Electrical room", { 30475, 12250, 32875, 14550 }); technical("Data room", { 33125, 12250, 35525, 14550 }); }
	for (bool south : { false, true })
	{
		if (level > CORES[south ? 2 : 1].top) { continue; }
		auto at = [&](double x0, double y0, double x1, double y1) { const double u = mirroredY(south, y0), v = mirroredY(south, y1); return Rect{ x0, std::min(u, v), x1, std::max(u, v) }; };
		lobby(south ? "Lift lobby of the southern arm" : "Lift lobby of the northern arm", at(21315, 2500, 23535, 4900), true);
		lobby(south ? "Vestibule 4" : "Vestibule 3", at(23785, 2500, 26235, 4900), true);
		stair(south ? "Stair 4" : "Stair 3", at(20515, -500, 26235, 2250));
		technical(south ? "Service shaft south" : "Service shaft north", at(18765, -500, 20265, 2250));
	}
}

void FitOut::vestibules()
{
	const std::string rating = "EI2 30-C5-S200";
	auto net = [&](const std::string& name, const Rect& r) { room(level, name, "Vestibule", r, 0, 2900); solidFloor(level, { rect(r.x0, r.y0, r.x1, r.y1), {} }, "Limestone", "limestone"); plainCeiling(level, { r.x0 + 5, r.y0 + 5, r.x1 - 5, r.y1 - 5 }, 2900, "white"); downlight(level, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, 2900); };
	const double half = 63;		// of the walls
	for (const auto& [v, name, exit] : { std::make_tuple(VESTIBULE_1, "Vestibule 1", 30550.0), std::make_tuple(VESTIBULE_2, "Vestibule 2", 34420.0) })
	{
		// 3 m between the doors
		net(name, { v.x0 + 2 * half, v.y0 + 1, v.x1 - 2 * half, v.y1 - 2 * half });
		wall(level, { v.x0, v.y1 - half }, { v.x1, v.y1 - half }, WallType::FIRE, { { exit - v.x0, DoorType::STEEL, rating } });
		for (double x : { v.x0 + half, v.x1 - half }) { wall(level, { x, v.y0 + 1 }, { x, v.y1 - 2 * half }, WallType::FIRE); }
	}
	if (level > LOW_LIFTS) { return; }
	const Rect l = blocks[blocks.size() - (level >= L1 ? 2 : 1)];
	net("Lift lobby north", { l.x0 + 2 * half, l.y0 + 2 * half, l.x1 - (level == B1 ? 2 * half : 0), l.y1 - 1 });
	wall(level, { l.x0, l.y0 + half }, { l.x1, l.y0 + half }, WallType::FIRE);
	wall(level, { l.x0 + half, l.y0 + 2 * half }, { l.x0 + half, l.y1 - 1 }, WallType::FIRE, { { (l.y1 - l.y0) / 2 - half, DoorType::STEEL, rating } });
	if (level == B1) { wall(level, { l.x1 - half, l.y0 + 2 * half }, { l.x1 - half, l.y1 - 1 }, WallType::FIRE); }
}

void FitOut::toilets()
{
	const Rect& r = TOILETS;
	const double half = 63, h = 2700, floor_z = z(level);
	const Rect women = { r.x0 + 126, r.y0 + 126, r.x1 - 126, 11237 }, men = { r.x0 + 126, 11363, 38887, r.y1 - 127 }, front = { 39013, 11363, r.x1 - 126, r.y1 - 127 };
	for (const auto& [room_name, q] : { std::make_pair("Toilets women", women), std::make_pair("Toilets men", men), std::make_pair("Anteroom", front) })
	{
		room(level, room_name, "Toilets", q, 0, h);
		solidFloor(level, { rect(q.x0, q.y0, q.x1, q.y1), {} }, "Ceramic", "tile dark", 12);
		plainCeiling(level, { q.x0 + 5, q.y0 + 5, q.x1 - 5, q.y1 - 5 }, h, "white");
		for (double s : { 0.25, 0.75 }) { downlight(level, q.x0 + s * (q.x1 - q.x0), (q.y0 + q.y1) / 2, h); }
	}
	wall(level, { r.x0 + half, r.y0 }, { r.x0 + half, r.y1 - 1 }, WallType::FIRE);
	wall(level, { r.x1 - half, r.y0 }, { r.x1 - half, r.y1 - 1 }, WallType::FIRE);
	wall(level, { r.x0 + 126, r.y0 + half }, { r.x1 - 126, r.y0 + half }, WallType::FIRE);
	wall(level, { r.x0 + 126, r.y1 - 1 - half }, { r.x1 - 126, r.y1 - 1 - half }, WallType::FIRE, { { 39900 - r.x0 - 126, DoorType::TIMBER, "" } });
	wall(level, { r.x0 + 126, 11300 }, { r.x1 - 126, 11300 }, WallType::FIRE, { { 40250 - r.x0 - 126, DoorType::TIMBER, "" } });
	wall(level, { 38950, 11363 }, { 38950, r.y1 - 127 }, WallType::FIRE, { { 1450, DoorType::TIMBER, "" } });
	// women: four toilets along the outer wall, wash table beside them. y of the frame points into the wall
	const Frame north = { { women.x0, women.y0 + 1, floor_z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
	for (int i = 0; i < 3; ++i)
	{
		put(f.cubicle(1000, 1420), level, north.at(-1010 - 1005.0 * i, -1450, 0));
		sanitaryDevice(level, f.toilet(), north.at(-1010 - 1005.0 * i + 486, 0, 0));
	}
	sanitaryDevice(level, f.basins(2, 1500), north.at(-4180, 0, 0), 375);
	put(f.mirror(1500), level, north.at(-4180, 0, 0));
	const Frame west = { { men.x0 + 1, men.y1, floor_z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
	put(f.cubicle(1000, 1420), level, west.at(-1010, -1450, 0));
	sanitaryDevice(level, f.toilet(), west.at(-524, 0, 0));
	const Frame low = { { 0, men.y0 + 1, floor_z }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
	for (double x : { 36600.0, 37400.0 }) { sanitaryDevice(level, f.urinal(), low.at(-x, 0, 0)); }
	sanitaryDevice(level, f.basins(1, 700), frameAt(38150, men.y1 - 1, floor_z));
	put(f.mirror(700), level, frameAt(38150, men.y1 - 1, floor_z));
	t.toilets[level] += 4;
}

// Lines of light below the slab, 1.9 m behind the glass
void FitOut::lamps()
{
	const double behind = 1900, height = clearHeight(level);
	for (int i = 0; i < NUM_PIPES; ++i)
	{
		if (!exists(i, level)) { continue; }
		const Pipe& p = PIPES[i];
		const double radius = p.r - behind;
		const int n = static_cast<int>(std::lround(2 * PI * radius / 1200));
		const double l = 2 * (radius * std::cos(PI / n) - 35) * std::tan(PI / n) - 6;		// up to the next one at their inner side
		PartDef* lamp = a.part(Kind::LIGHT, fmt("Light line %.0f", l), "LED profile below the slab, 35 W/m, 3000 K", "Aluminium", "white", { a.box(-l / 2, -35, -60, l / 2, 35, 0, "white"), a.box(-l / 2 + 4, -28, -64, l / 2 - 4, 28, -60, "light warm") });
		for (int k = 0; k < n; ++k)
		{
			const Frame at = outwards(i, radius * std::cos(PI / n), 360.0 * (k + 0.5) / n).at(0, 0, height - 0.5);
			auto good = [&](double x)
			{
				const Vec3 q = at.point({ x, 0, 0 });
				return distanceTo(level, q.x, q.y) < -behind + 150 && std::abs(distanceTo(level, q.x, q.y) + behind) < 160
					&& std::none_of(blocks.begin(), blocks.end(), [&](const Rect& r) { return Rect{ r.x0 - 60, r.y0 - 60, r.x1 + 60, r.y1 + 60 }.contains(q.x, q.y); })
					&& std::none_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return c.from <= std::max<int>(level, L1) && c.to > level && std::hypot(c.x - q.x, c.y - q.y) < 350; })
					&& std::none_of(t.partitions.begin(), t.partitions.end(), [&](const Building::Partition& w)
					{
						if (w.level != level) { return false; }
						const double dx = w.to.x - w.from.x, dy = w.to.y - w.from.y, s = std::clamp(((q.x - w.from.x) * dx + (q.y - w.from.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
						return std::hypot(q.x - w.from.x - s * dx, q.y - w.from.y - s * dy) < 120;
					});
			};
			bool all = true;
			for (int s = -4; s <= 4; ++s) { all = all && good(s * l / 8); }
			if (all) { a.assign(t.system(Flow::LIGHTING, level), put(lamp, level, at)); }
		}
	}
}

// ---- furniture ----------------------------------------------------------------------------------------------------
bool FitOut::isFree(const Frame& at, const Rect& r) const
{
	const int nx = static_cast<int>(std::ceil((r.x1 - r.x0) / 150)), ny = static_cast<int>(std::ceil((r.y1 - r.y0) / 150));
	auto within = [](const Rect& r, double d, double x, double y) { return x > r.x0 - d && x < r.x1 + d && y > r.y0 - d && y < r.y1 + d; };
	for (int i = 0; i <= nx; ++i)
	{
		for (int k = 0; k <= ny; ++k)
		{
			const Vec3 p = at.point({ r.x0 + (r.x1 - r.x0) * i / nx, r.y0 + (r.y1 - r.y0) * k / ny, 0 });
			if (distanceTo(level, p.x, p.y) > -345) { return false; }
			for (const Rect& b : blocks) { if (within(b, 40, p.x, p.y)) { return false; } }
			for (const Column& c : t.columns) { if (c.from <= std::max<int>(level, L1) && c.to > level && std::hypot(c.x - p.x, c.y - p.y) < 330) { return false; } }
			for (const Building::DoorPlace& d : t.doors) { if (d.level == level && std::hypot(d.x - p.x, d.y - p.y) < 1250) { return false; } }
			for (const FacadeDoor& d : t.facade_doors) { if (d.level == level && std::hypot(d.at.x - p.x, d.at.y - p.y) < 1900) { return false; } }
			for (const Building::Partition& w : t.partitions)
			{
				if (w.level != level) { continue; }
				const double dx = w.to.x - w.from.x, dy = w.to.y - w.from.y, s = std::clamp(((p.x - w.from.x) * dx + (p.y - w.from.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
				if (std::hypot(p.x - w.from.x - s * dx, p.y - w.from.y - s * dy) < 170) { return false; }
			}
			for (const auto& [inverse, q] : taken) { const Vec3 l = inverse.point(p); if (within(q, 30, l.x, l.y)) { return false; } }
		}
	}
	return true;
}

Frame FitOut::outwards(int pipe, double radius, double degrees) const
{
	const double c = std::cos(degrees * PI / 180), s = std::sin(degrees * PI / 180);
	return { { PIPES[pipe].x + radius * c, PIPES[pipe].y + radius * s, z(level) }, { s, -c, 0 }, { c, s, 0 }, { 0, 0, 1 } };
}

void FitOut::desks(int pipe)
{
	const double radius = PIPES[pipe].r - 1150;
	const int steps = 72;
	for (int k = 0; k < steps; ++k)
	{
		const Frame at = outwards(pipe, radius, 360.0 * k / steps);
		if (!take(at, { -830, -1300, 830, 430 })) { continue; }
		put(f.desk(random.below(4) == 0), level, at);
		put(f.monitor(random.below(3) == 0 ? 0 : 1), level, at);
		put(f.deskSet(random.below(4)), level, at);
		const double back = random.between(660, 780), side = random.between(-140, 40);
		put(f.taskChair(), level, at.at(side, -back, 0).turned(random.between(-30, 30)));
		if (random.below(5) < 3) { put(f.pedestal(), level, at.at(385, -20, 0)); }
		++t.workplaces[level];
	}
}

void FitOut::middle(int pipe, int variant)
{
	const Frame at = outwards(pipe, 0, 40.0 * variant + 90);
	if (variant % 3 == 0 && take(at, { -1700, -1350, 1700, 1350 })) { lounge(level, at, variant); return; }
	if (variant % 3 == 1 && take(at, { -1450, -950, 1450, 950 })) { highTable(level, at, false); return; }
	if (!take(at, { -1050, -1050, 1050, 1050 })) { return; }
	put(f.roundTable(1200, 740, "oak"), level, at);
	const std::string colour = fabric();
	for (int k = 0; k < 4; ++k) { put(f.visitorChair(colour), level, at.turned(90.0 * k).at(0, -760, 0)); }
}

void FitOut::meeting(int pipe)
{
	const double r = PIPES[pipe].r > 5000 ? 1500 : 1200;
	const Frame at = outwards(pipe, 0, 0);
	if (take(at, { -r - 600, -r - 600, r + 600, r + 600 }))
	{
		put(f.roundTable(2 * r, 740, "oak"), level, at);
		const int n = static_cast<int>(2 * PI * (r + 150) / 800);
		const std::string colour = fabric();
		for (int k = 0; k < n; ++k) { put(f.visitorChair(colour), level, at.turned(360.0 * k / n).at(0, -r - 170, 0)); }
	}
	plants(pipe, 3);
}

void FitOut::tables(int pipe, double diameter)
{
	const double half = diameter / 2 + 420;
	for (double radius : { PIPES[pipe].r - 1500, PIPES[pipe].r - 3700, 0.0 })
	{
		if (radius < 0) { continue; }
		for (int k = 0; k < 36; ++k)
		{
			const Frame at = outwards(pipe, radius, 10.0 * k);
			if (!take(at, { -half, -half, half, half })) { continue; }
			put(f.roundTable(diameter, 740, "oak"), level, at);
			const std::string colour = fabric();
			for (int c = 0; c < 4; ++c) { put(f.visitorChair(colour), level, at.turned(45 + 90.0 * c).at(0, -diameter / 2 - 130, 0)); }
		}
	}
}

void FitOut::plants(int pipe, int number)
{
	for (int k = 0; k < 24 && number > 0; ++k)
	{
		const Frame at = outwards(pipe, PIPES[pipe].r - 850, 15.0 * ((k * 7) % 24) + 5);
		if (take(at, { -330, -330, 330, 330 })) { put(f.plant(number % 3), level, at); --number; }
	}
}

// ---- storeys -------------------------------------------------------------------------------------------------------
void FitOut::ground()
{
	cutOff(N1, N2, "Exhibition", "Exhibition", 60, true, "");
	cutOff(S1, S2, "Cafe", "Cafe", 60, true, "");
	cutOff(E1, E2, "Shop", "Shop", 50, true, "");
	cutOff(F1, F2, "Restaurant", "Restaurant", 80, true, "");
	remaining("Entrance hall", "Public area", 100, true, "");
	coreRooms();
	vestibules();
	toilets();
	lamps();
	// a model of the building stands in the exhibition
	std::vector<Body> model = { a.box(-450, -500, 0, 450, 500, 900, "white") };
	for (const Pipe& p : PIPES) { model.push_back(a.cylinder({ (p.x - 24000) / 60, (p.y - 14000) / 60, 900 }, { (p.x - 24000) / 60, (p.y - 14000) / 60, 900 + floorLevel(p.roof()) / 60 }, p.r / 30 - 6, "glass clear")); }
	model.push_back(a.box(-450, -500, 900, 450, 500, 903, "oak"));
	for (size_t i = 1; i + 1 < model.size(); ++i) { model[i].position.o.z += 3; }
	PartDef* stand = a.part(Kind::FURNITURE, "Model of the building", "acrylic glass, scale 1:60, on a stand", "Plastic", "white", model);
	const Frame place = outwards(N2, 0, 90);
	if (take(place, { -900, -900, 900, 900 })) { put(stand, level, place); }
	for (int k = 0; k < 12; ++k)
	{
		for (int pipe : { N2, N3 }) { const Frame at = outwards(pipe, PIPES[pipe].r - 1700, 30.0 * k); if (k % 2 == 0 && take(at, { -950, -350, 950, 350 })) { put(f.bench(1800), level, at); } }
		for (int pipe : { E2, E3 }) { const Frame at = outwards(pipe, PIPES[pipe].r - 1900, 30.0 * k); if (take(at, { -930, -300, 930, 300 })) { put(f.bookShelf(1800, k + 10 * pipe), level, at); } }
	}
	const Frame bar = outwards(S2, 0, 0);
	if (take(bar, { -1600, -500, 1600, 500 })) { put(f.counter(3000, 700, 1100, "oak", "white"), level, bar); }
	for (int pipe : { S2, S3 }) { tables(pipe, 800); }
	for (int pipe : { F2, F3 }) { tables(pipe, 900); }
	const Frame desk = outwards(P2, 200, 180);
	if (take(desk, { -2300, -1100, 2300, 1100 })) { put(f.receptionDesk(), level, desk); }
	middle(P1, 0);
	middle(E1, 3);
	middle(F1, 6);
	for (int pipe : { P1, P2, P4, E1, F1, N1, S1, N3, E3 }) { plants(pipe, 2); }
}

void FitOut::office()
{
	const char* carpets[] = { "carpet sand", "carpet green", "carpet grey" };
	const std::string carpet = carpets[level % 3], other = carpets[(level + 1) % 3];
	// the ends of the four rows: every second one is a closed room
	struct End { int from, to; std::vector<int> pipes; const Pt* bend = nullptr; };
	std::vector<End> ends;
	auto add = [&](std::initializer_list<End> list) { for (const End& e : list) { if (exists(e.to, level)) { ends.push_back(e); return; } } };
	add({ { N2, N3, { N3 } }, { N1, N2, { N2 } } });
	add({ { S2, S3, { S3 } }, { S1, S2, { S2 } } });
	add({ { E2, E3, { E3 } }, { E1, E2, { E2 } }, { N1, E1, { E1 } } });
	add({ { F1, F2, exists(F3, level) ? std::vector<int>{ F2, F3 } : std::vector<int>{ F2 } }, { S1, F1, { F1 }, &AROUND_CORE } });
	std::vector<int> closed;
	for (size_t i = 0; i < ends.size(); ++i)
	{
		if ((level + static_cast<int>(i)) % 2) { continue; }
		const bool large = ends[i].pipes.size() > 1;
		const auto [first, last] = neck(level, ends[i].from, ends[i].to);
		cutOff(first, last, large ? "Conference room" : "Meeting room", "Meeting", large ? 24 : 12, false, other, ends[i].bend);
		closed.insert(closed.end(), ends[i].pipes.begin(), ends[i].pipes.end());
	}
	// units of less than 400 m2: the arms and the middle, each with its own stairs
	if (exists(N1, level)) { cutOff(neck(level, P2, N1).first, exists(E1, level) ? neck(level, P2, E1).second : neck(level, P2, N1).second, "Open office north", "Office", 0, false, carpet, exists(E1, level) ? nullptr : &AROUND_NORTH); }
	if (exists(S1, level)) { cutOff(exists(F1, level) ? neck(level, P1, F1).first : neck(level, P1, S1).first, neck(level, P1, S1).second, "Open office south", "Office", 0, false, carpet, exists(F1, level) ? nullptr : &AROUND_SOUTH); }
	Polygon middle_part;
	for (size_t k : rest) { middle_part.push_back(inset[k]); }
	remaining("Open office", "Office", static_cast<int>(outlineArea(middle_part) / 14), false, carpet);
	coreRooms();
	vestibules();
	if (level <= TOILETS_TOP) { toilets(); }
	lamps();
	if (exists(P2, level))
	{
		const Frame kitchen = frameAt(28600, 13600 - 365, z(level));
		if (take(kitchen, { -1250, -900, 1250, 300 })) { put(f.pantry(2400), level, kitchen); }
	}
	for (int i : closed) { meeting(i); }
	for (int i = 0; i < NUM_PIPES; ++i)
	{
		if (!exists(i, level) || i == P0 || i == P3 || std::count(closed.begin(), closed.end(), i)) { continue; }
		desks(i);
		middle(i, level + i);
		plants(i, 1);
	}
}

void FitOut::lounge23()
{
	remaining("Sky lounge", "Public area", 80, true, "carpet green");
	coreRooms();
	vestibules();
	lamps();
	const Frame bar = frameAt(24900, 24700, z(level)).turned(70);
	if (take(bar, { -1600, -500, 1600, 500 })) { put(f.counter(3000, 700, 1100, "oak", "white"), level, bar); }
	tables(P1, 800);
	tables(P0, 800);
	plants(P0, 3);
	plants(P1, 3);
}

void FitOut::build()
{
	begin(B1);
	remaining("Bicycles, storage and technical area", "Technical room", 0, false, "");
	coreRooms();
	vestibules();
	for (double x = 27000; x < 30000; x += 1100) { a.place(f.bicycleStand(), frameAt(x, 33500, z(B1)), t.storey[B1]); }
	for (double x = 19000; x < 26000; x += 1500) { for (double y : { 7800.0, 26300.0 }) { if (contains(offsetPolygon(BASEMENT, { 1000 }), x, y) && contains(offsetPolygon(BASEMENT, { 1000 }), x + 750, y)) { tubeLight(B1, x + 400, y, z(B1) + clearHeight(B1)); } } }
	begin(L1);
	ground();
	for (int l = L2; l < LOUNGE; ++l) { begin(l); office(); }
	begin(LOUNGE);
	lounge23();
	begin(PLANT);
	remaining("Plant", "Technical room", 0, false, "");
	coreRooms();
	lamps();
}

void buildFitOut(OrganPipes& t)
{
	FitOut(t).build();
}
