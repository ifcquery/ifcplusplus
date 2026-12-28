#include <algorithm>
#include <queue>
#include <set>

#include "GlassTower.h"

// Ways through a floor, on a raster of 200 mm. They go through the doors, not through walls. Furniture is not considered

namespace
{
	const double CELL = 200;

	struct Raster
	{
		double x0 = 5000, y0 = 2400;
		int nx = 192, ny = 236;
		std::vector<int> room = std::vector<int>(nx * ny, -1);		// index in GlassTower::rooms, -2: door, -1: no floor or a wall

		Pt at(int i) const { return { x0 + (i % nx + 0.5) * CELL, y0 + (i / nx + 0.5) * CELL }; }
		// calls f for all cells whose middle is less than r away from the line p q
		template <class F> void near(const Pt& p, const Pt& q, double r, F f)
		{
			const int i0 = std::max(0, static_cast<int>((std::min(p.x, q.x) - r - x0) / CELL)), i1 = std::min(nx - 1, static_cast<int>((std::max(p.x, q.x) + r - x0) / CELL));
			const int j0 = std::max(0, static_cast<int>((std::min(p.y, q.y) - r - y0) / CELL)), j1 = std::min(ny - 1, static_cast<int>((std::max(p.y, q.y) + r - y0) / CELL));
			const double dx = q.x - p.x, dy = q.y - p.y, l2 = std::max(1.0, dx * dx + dy * dy);
			for (int j = j0; j <= j1; ++j)
			{
				for (int i = i0; i <= i1; ++i)
				{
					const Pt c = at(j * nx + i);
					const double s = std::clamp(((c.x - p.x) * dx + (c.y - p.y) * dy) / l2, 0.0, 1.0);
					if (std::hypot(c.x - p.x - s * dx, c.y - p.y - s * dy) < r) { f(j * nx + i); }
				}
			}
		}
		std::vector<double> distances(const std::vector<int>& from) const
		{
			std::vector<double> d(room.size(), 1e9);
			std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int> >, std::greater<> > queue;
			for (int i : from) { d[i] = 0; queue.push({ 0, i }); }
			while (!queue.empty())
			{
				const auto [l, i] = queue.top();
				queue.pop();
				if (l > d[i]) { continue; }
				const int x = i % nx, y = i / nx;
				auto open = [&](int u, int v) { return u >= 0 && v >= 0 && u < nx && v < ny && room[v * nx + u] != -1; };
				for (int dx = -2; dx <= 2; ++dx)
				{
					for (int dy = -2; dy <= 2; ++dy)
					{
						const int longer = std::max(std::abs(dx), std::abs(dy));
						if (longer == 0 || (longer == 2 && std::abs(dx) + std::abs(dy) != 3) || !open(x + dx, y + dy)) { continue; }
						if (longer == 2 && (!open(x + dx / 2, y + dy / 2) || !open(x + dx - dx / 2, y + dy - dy / 2))) { continue; }
						const int k = (y + dy) * nx + x + dx;
						const double way = l + CELL * std::hypot(dx, dy);
						if (way < d[k]) { d[k] = way; queue.push({ way, k }); }
					}
				}
			}
			return d;
		}
	};
}

Ways longestWays(const GlassTower& t, int level)
{
	std::map<int, std::string> names;
	for (const auto& [id, space] : t.a.spaces()) { names[id] = space.info.name; }
	Raster r;
	for (size_t k = 0; k < t.rooms.size(); ++k)
	{
		const Region& region = t.rooms[k].region;
		const Rect box = bounds(region.outline);
		if (t.rooms[k].level != level) { continue; }
		for (size_t i = 0; i < r.room.size(); ++i)
		{
			const Pt p = r.at(static_cast<int>(i));
			if (p.x > box.x0 && p.x < box.x1 && p.y > box.y0 && p.y < box.y1 && contains(region.outline, p.x, p.y) && std::none_of(region.voids.begin(), region.voids.end(), [&](const Polygon& v) { return contains(v, p.x, p.y); })) { r.room[i] = static_cast<int>(k); }
		}
	}
	for (const Building::Partition& w : t.partitions) { if (w.level == level) { r.near(w.from, w.to, 150, [&](int i) { r.room[i] = -1; }); } }
	for (const Building::DoorPlace& d : t.doors) { if (d.level == level) { r.near({ d.x, d.y }, { d.x, d.y }, std::max(d.width / 2 - 50, 320.0), [&](int i) { r.room[i] = -2; }); } }

	std::vector<int> exits, lobby;
	auto name = [&](int i) { return r.room[i] < 0 ? std::string() : names[t.rooms[r.room[i]].space]; };
	const bool vestibules = level > L1 && level < PLANT;
	for (size_t i = 0; i < r.room.size(); ++i)
	{
		const int k = static_cast<int>(i);
		if (r.room[i] < 0) { continue; }
		const std::string room = name(k);
		if (room == "Lift lobby") { lobby.push_back(k); }
		if (vestibules ? room.rfind("Vestibule", 0) == 0 : level != L1 && room.rfind("Stair", 0) == 0) { exits.push_back(k); }
	}
	if (level == L1)
	{
		std::vector<Pt> doors(std::begin(FACADE_DOORS), std::end(FACADE_DOORS));
		for (double x : { BRIDGE_0, BRIDGE_1 }) { doors.push_back({ x, (GAP_0 + GAP_1) / 2 }); }
		for (const Pt& p : doors) { r.near(p, p, 900, [&](int i) { if (r.room[i] != -1) { exits.push_back(i); } }); }
	}
	const std::vector<double> to_exit = r.distances(exits), to_lift = r.distances(lobby);
	Ways w;
	std::set<int> all, reached;
	const std::set<std::string> without = { "Air shaft south", "Air shaft north", "Pipe shaft", "Riser shaft", "Installation shaft" };
	for (size_t i = 0; i < r.room.size(); ++i)
	{
		if (r.room[i] < 0 || without.count(name(static_cast<int>(i)))) { continue; }
		all.insert(r.room[i]);
		if (to_exit[i] > 1e8 || to_lift[i] > 1e8) { continue; }
		reached.insert(r.room[i]);
		if (to_exit[i] > w.exit) { w.exit = to_exit[i]; w.exit_from = r.at(static_cast<int>(i)); }
		if (to_lift[i] > w.lift) { w.lift = to_lift[i]; w.lift_from = r.at(static_cast<int>(i)); }
	}
	for (int k : all) { if (!reached.count(k)) { w.closed.push_back(names[t.rooms[k].space]); } }
	return w;
}
