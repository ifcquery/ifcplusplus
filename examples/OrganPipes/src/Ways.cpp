#include <algorithm>
#include <queue>
#include <set>

#include "OrganPipes.h"

// Ways through a floor, on a raster of 200 mm. They go through the doors, not through walls. Furniture is not considered

namespace
{
	const double CELL = 200;

	struct Raster
	{
		double x0 = -1000, y0 = -14400;
		int nx = 260, ny = 280;
		std::vector<int> room = std::vector<int>(nx * ny, -1);		// index in OrganPipes::rooms, -2: door, -1: no floor or a wall

		Pt at(int i) const { return { x0 + (i % nx + 0.5) * CELL, y0 + (i / nx + 0.5) * CELL }; }
		// calls f for all cells whose middle is less than r away from the line p q
		template <class F> void near(const Pt& p, const Pt& q, double r, F f)
		{
			const double dx = q.x - p.x, dy = q.y - p.y, l2 = std::max(1.0, dx * dx + dy * dy);
			for (int i = 0; i < nx * ny; ++i)
			{
				const Pt c = at(i);
				const double s = std::clamp(((c.x - p.x) * dx + (c.y - p.y) * dy) / l2, 0.0, 1.0);
				if (std::hypot(c.x - p.x - s * dx, c.y - p.y - s * dy) < r) { f(i); }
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

Ways longestWays(const OrganPipes& t, int level)
{
	std::map<int, std::string> names;
	for (const auto& [id, space] : t.a.spaces()) { names[id] = space.info.name; }
	Raster r;
	for (size_t k = 0; k < t.rooms.size(); ++k)
	{
		if (t.rooms[k].level != level) { continue; }
		const Region& region = t.rooms[k].region;
		for (size_t i = 0; i < r.room.size(); ++i)
		{
			const Pt p = r.at(static_cast<int>(i));
			if (contains(region.outline, p.x, p.y) && std::none_of(region.voids.begin(), region.voids.end(), [&](const Polygon& v) { return contains(v, p.x, p.y); })) { r.room[i] = static_cast<int>(k); }
		}
	}
	for (const Building::Partition& w : t.partitions) { if (w.level == level) { r.near(w.from, w.to, 150, [&](int i) { r.room[i] = -1; }); } }
	for (const Building::DoorPlace& d : t.doors) { if (d.level == level) { r.near({ d.x, d.y }, { d.x, d.y }, std::max(d.width / 2 - 50, 320.0), [&](int i) { r.room[i] = -2; }); } }

	// to a vestibule of a safety stair, on the ground floor to the outside, on the plant floor and in the basement to a stair
	std::vector<int> exits, lobby;
	auto name = [&](int i) { return r.room[i] < 0 ? std::string() : names[t.rooms[r.room[i]].space]; };
	for (int i = 0; i < static_cast<int>(r.room.size()); ++i)
	{
		const std::string room = name(i);
		if (room == "Lift lobby") { lobby.push_back(i); }
		if (level != L1 && room.rfind(level == PLANT ? "Stair" : "Vestibule", 0) == 0) { exits.push_back(i); }
	}
	if (level == L1) { for (const FacadeDoor& d : t.facade_doors) { if (d.level == L1) { r.near(d.at, d.at, 900, [&](int i) { if (r.room[i] != -1) { exits.push_back(i); } }); } } }
	const std::vector<double> to_exit = r.distances(exits), to_lift = r.distances(lobby);
	Ways w;
	std::set<int> all, reached;
	for (int i = 0; i < static_cast<int>(r.room.size()); ++i)
	{
		if (r.room[i] < 0) { continue; }
		all.insert(r.room[i]);
		if (to_exit[i] > 1e8 || to_lift[i] > 1e8) { continue; }
		reached.insert(r.room[i]);
		if (to_exit[i] > w.exit) { w.exit = to_exit[i]; w.exit_from = r.at(i); }
		if (to_lift[i] > w.lift) { w.lift = to_lift[i]; w.lift_from = r.at(i); }
	}
	for (int k : all) { if (!reached.count(k)) { w.closed.push_back(names[t.rooms[k].space]); } }
	return w;
}
