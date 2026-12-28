#include "Tower.h"

namespace
{
	std::vector<double> heights(double (*of)(int))
	{
		std::vector<double> z;
		for (int level = B1; level <= ROOF; ++level) { z.push_back(of(level)); }
		return z;
	}
}

Tower::Tower(Author& author) : Building(author, heights(floorLevel), heights(slabTop))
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
