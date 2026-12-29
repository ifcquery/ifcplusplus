// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

// The hull: a translucent mesh of stainless steel wires. It hangs from the rim outside of the stair and reaches down to the inner stringer one turn below,
// so that the tower looks like cones that stand in each other. The rim goes up in one continuous curve, also beside the landings. The hull has flat facets between the 32 corners of the stringers. It is made of panels of a quarter turn.

namespace
{
	constexpr double ENTRANCE_HALF = 1670, ENTRANCE_TOP = 2720;		// the hull is open where the entrance passes through
	constexpr double RIM_RADIUS = 30;
	constexpr double SHEET = 4;
	constexpr double ROD_INSIDE = 29;		// axis of the rods behind the hull
	constexpr int FIRST = 1, LAST = static_cast<int>(PLATFORM_END / FACET);		// facets with a hull

	class Hull
	{
	public:
		explicit Hull(Tower& tower) : t(tower), a(tower.a) {}
		void build();

	private:
		static Frame turn(int facet) { return frameAt(0, 0, STOREY * (facet / 8)).turned(-90 * (facet / 8)); }
		static bool isRegular(int facet) { return facet >= 32 && facet < 8 * QUARTERS; }		// from the second turn up to the platform all quarters are equal
		PartDef* panel(double from, double to, double low, const Frame& local);
		void panels();
		void brackets();
		void rim();
		void rods();
		void spacers();

		Tower& t;
		Author& a;
		std::vector<Element> turns;
	};

	PartDef* Hull::panel(double from, double to, double low, const Frame& local)
	{
		const Frame inverse = local.inverse();
		auto top = [](double angle) { return rimLevel(angle); };
		auto bottom = [&](double angle) { return std::max(low, hullFoot(angle).y); };
		auto point = [&](double angle, double v, double inside)
		{
			const double z = mix(top(angle), bottom(angle), v);
			return inverse.point(onFacet(angle, [&](double at) { return hullRadius(at, top(at) - top(angle) + z) - inside; }, z));
		};
		const std::vector<double> corners = facetAngles(from, to);
		double height = 0;
		for (double angle : corners) { height = std::max(height, top(angle) - bottom(angle)); }
		const int rows = std::max(2, static_cast<int>(std::ceil(height / 830)));
		std::vector<std::vector<Vec3> > grid(rows + 1);
		for (int i = 0; i <= rows; ++i)
		{
			for (double angle : corners) { grid[i].push_back(point(angle, i / static_cast<double>(rows), 0)); }
		}
		std::vector<Body> bodies = { a.mesh(sheet(grid, SHEET)) };
		// stronger wires in the mesh, they carry the tension from the rim to the inner stringer. There are 6 in each facet
		for (int wire = static_cast<int>(std::ceil(from / FACET * 6)); (wire + 0.05) / 6 * FACET < to; ++wire)
		{
			const bool strong = wire % 6 == 0;
			std::vector<Vec3> path;
			for (int i = 0; i <= rows; ++i) { path.push_back(point((wire + 0.05) / 6 * FACET, i / static_cast<double>(rows), strong ? 10 : 7)); }
			bodies.push_back(a.tube(path, strong ? 5 : 2.5, "wire"));
		}
		PartDef* part = a.part(Kind::MEMBRANE, "Hull panel", "Woven wire mesh of stainless steel, tensioned between the rim and the inner stringer", "Wire mesh 1.4401", "wire mesh", bodies);
		part->width = SHEET;
		part->length = height;
		addMeshTexture(t, part, grid);
		return part;
	}

	void Hull::panels()
	{
		const double south = std::asin(ENTRANCE_HALF / HULL_FOOT) * 180 / PI + 1;		// half of the opening for the entrance
		for (int k = 0; k < QUARTERS + 4; ++k)
		{
			const Frame local = isRegular(k * 8) ? turn(32) : Frame();
			const double from = isRegular(k * 8) ? 360 : k == 3 ? 270 + south : std::max(90. * k, FIRST * FACET), to = isRegular(k * 8) ? 450 : k == 2 ? 270 - south : std::min(90. * (k + 1), PLATFORM_END);
			a.place(panel(from, to, -1e9, local), isRegular(k * 8) ? turn(k * 8) : Frame(), turns[k / 4], "Hull panel " + std::to_string(k / 4 + 1) + "." + std::to_string(k % 4 + 1));
		}
		a.place(panel(270 - south, 270 + south, ENTRANCE_TOP, Frame()), Frame(), turns[0], "Hull panel above the entrance");
		// clamping bar at the lower edge, on the inner stringer
		for (int k = 4; k < QUARTERS + 4; ++k)
		{
			const bool regular = k < QUARTERS + 3;
			const Frame local = regular ? turn(32) : Frame();
			const double from = regular ? 360 : 90 * k, to = regular ? 450 : TURN + 326.25;
			Mesh bar = sweepFacets(rect(3, 7, 30, 58), from, to, [](double) { return HULL_FOOT; }, [](double angle) { return stringerLevel(angle - 360); });
			bar.place(local.inverse());
			PartDef* part = a.part(Kind::MEMBER, "Clamping bar", "Holds the hull at the inner stringer", "1.4401", "stainless", { a.mesh(bar) });
			part->length = HULL_FOOT * (to - from) * PI / 180;
			a.place(part, regular ? turn(k * 8) : Frame(), turns[k / 4]);
		}
	}

	void Hull::brackets()
	{
		// welded T sections: an end plate at the tips of the stringer, a flange that rises to the rim, and a web that gets narrower
		const double thickness = 10, width = 100;
		PartDef* end = a.plate(Kind::FLANGE_PLATE, "End plate of the bracket", rect(-width / 2, 0, width / 2, STRINGER_HEIGHT), thickness, "S355", "steel light");
		for (int i = FIRST; i < LAST; ++i)
		{
			const double angle = i * FACET, edge = angle > TURN ? platformEdge(angle) : stairEdge(angle), x = rimRadius(angle) - edge, y = rimLevel(angle) - stringerLevel(angle);
			if (y < 150)
			{
				continue;		// the first steps, where the rim comes out of the ground
			}
			const double l = std::hypot(x - thickness, y);
			const Pt u = { (x - thickness) / l, y / l }, down = { u.y, -u.x };
			auto at = [&](double along, double below) { return Pt{ thickness + u.x * along + down.x * below, u.y * along + down.y * below }; };
			Assembly bracket = { "Bracket of the rim", "RB" };
			const Pt end_web = at(l - 45, thickness), start = at(0, thickness), tip = at(l - 45, thickness + 12);
			bracket.add(a.plate(Kind::WEB_PLATE, "Web of the bracket", { { thickness + 2, start.y - (start.x - thickness - 2) * u.y / u.x }, { thickness + 2, 10 - STRINGER_HEIGHT }, tip, end_web }, thickness, "S355", "steel light"), Frame{ { 0, thickness / 2, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } });
			// where the stair gets narrower the stringer is not tangential
			const Radius tips = angle > TURN ? Radius(platformEdge) : Radius(stairEdge);
			const Vec3 chord = normalized(onCircle(angle - FACET, tips(angle - FACET)) - onCircle(angle + FACET, tips(angle + FACET)));
			const double skew = std::asin(std::clamp(dot(chord, outwards(angle)), -1.0, 1.0));
			bracket.add(end, Frame{ { 0, 0, -STRINGER_HEIGHT }, { std::sin(skew), std::cos(skew), 0 }, { 0, 0, 1 }, { std::cos(skew), -std::sin(skew), 0 } });
			bracket.add(a.plate(Kind::FLANGE_PLATE, "Flange of the bracket", rect(12 + width / 2 * std::abs(std::sin(skew)), -width / 2, l - RIM_RADIUS - 29, width / 2), thickness, "S355", "steel light"), Frame{ { start.x, 0, start.y }, { u.x, 0, u.y }, { 0, 1, 0 }, { -u.y, 0, u.x } });
			a.place(bracket, frameZX(onCircle(angle, edge + 0.5, stringerLevel(angle)), { 0, 0, 1 }, outwards(angle)), turns[std::min(i / 32, 4)]);
		}
	}

	void Hull::rim()
	{
		// a tube along the upper edge, in pieces of a quarter turn. The joints are in the middle of a facet, where it is straight
		for (int k = 0; k < QUARTERS + 4; ++k)
		{
			const bool regular = k >= 2 && k < QUARTERS - 1;
			const int model = regular ? 2 : k;
			const Frame local = regular ? turn(model * 8) : Frame();
			std::vector<Vec3> path;
			for (double angle : facetAngles(k == 0 ? 14 : 90 * model + FACET / 2, k == QUARTERS + 3 ? PLATFORM_END : 90 * (model + 1) + FACET / 2))
			{
				const double corner = std::floor(angle / FACET + 1e-9) * FACET;
				path.push_back(local.inverse().point(onFacet(angle, rimRadius, mix(rimLevel(corner), rimLevel(corner + FACET), (angle - corner) / FACET))));
			}
			PartDef* tube = a.part(t.rim, "CHS60x4", "Rim of the hull", "1.4401", "rim", { a.tube(path, RIM_RADIUS, "", RIM_RADIUS - 4) });
			tube->length = pathLength(path);
			a.place(tube, regular ? turn(k * 8) : Frame(), turns[k / 4], "Rim " + std::to_string(k + 1));
		}
	}

	// The hull is held in its shape at the nodes of the lattice, which are 1, 2 and 3 storeys below the stringer. Level of the rod there
	double rodLevel(double angle, int storeys)
	{
		return helixLevel(angle) - STOREY * storeys - STRINGER_HEIGHT / 2;
	}
	bool hasRod(double angle, int storeys)
	{
		const double z = rodLevel(angle, storeys);
		return z > 400 && z < rimLevel(angle) - 1800 && angle < TURN + 280 && (std::abs(std::remainder(angle - 270, 360)) > 36 || z > ENTRANCE_TOP + 100);
	}

	void Hull::rods()
	{
		for (int storeys = 1; storeys <= 3; ++storeys)
		{
			for (int i = FIRST; i < LAST; ++i)
			{
				// one piece for each quarter, with the facets that have a rod
				if (i % 8 != 0 && i != FIRST && hasRod((i - 1) * FACET, storeys) && hasRod(i * FACET, storeys))
				{
					continue;
				}
				const int model = isRegular(i) ? 32 + i % 8 : i;
				const Frame local = isRegular(i) ? turn(model) : Frame();
				std::vector<Vec3> path;
				for (int j = i; j <= (i / 8 + 1) * 8 && hasRod(j * FACET, storeys); ++j)
				{
					const double angle = (model + j - i) * FACET, z = rodLevel(angle, storeys);
					path.push_back(local.inverse().point(onCircle(angle, hullRadius(angle, z) - ROD_INSIDE, z)));
				}
				if (path.size() > 1)
				{
					PartDef* rod = a.part(Kind::TIE, "Rod behind the hull", "Round bar DN 20 that follows the hull as a helix, the mesh is fixed on it with U bolts", "1.4401", "stainless", { a.tube(path, 10) });
					rod->length = pathLength(path);
					a.place(rod, isRegular(i) ? turn(i) : Frame(), turns[i / 32]);
				}
			}
		}
	}

	void Hull::spacers()
	{
		// tubes from the nodes to these rods
		for (int m = 1; m < 8 * 5; ++m)
		{
			const double angle = 45 * m;
			for (int storeys = 1; storeys <= 3; ++storeys)
			{
				if (!hasRod(angle, storeys))
				{
					continue;
				}
				const double z = rodLevel(angle, storeys), start = COLUMN_RADIUS + COLUMN_DIAMETER / 2, l = hullRadius(angle, z) - ROD_INSIDE - 11 - start;
				if (l < 120)
				{
					continue;
				}
				std::vector<Body> bodies = { a.box(0, -5, -30, 100, 5, 30, "steel plate") };
				if (l > 200)
				{
					bodies.push_back(a.extrude(a.ring(48.3, 40.3), Frame{ { 100, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, l - 150));
					bodies.push_back(a.cylinder({ l - 50, 0, 0 }, { l - 42, 0, 0 }, 48.3));
					bodies.push_back(a.cylinder({ l - 42, 0, 0 }, { l, 0, 0 }, 16, "stainless"));
				}
				else
				{
					bodies.push_back(a.cylinder({ 100, 0, 0 }, { l, 0, 0 }, 16, "stainless"));
				}
				PartDef* part = a.part(Kind::STRUT, "Spacer", "From a node of the lattice to the hull, a tube with an eye at its end", "S355", "steel light", bodies);
				part->length = l;
				a.place(part, frameZX(onCircle(angle, start, z), { 0, 0, 1 }, outwards(angle)), turns[std::min(m / 8, 4)]);
			}
		}
	}

	void Hull::build()
	{
		for (int i = 0; i <= 4; ++i)
		{
			turns.push_back(a.group(t.hull, i < 4 ? "Hull, turn " + std::to_string(i + 1) : "Hull, platform", "Wire mesh with rim, brackets and spacers", Frame(), t.level[i * 4]));
		}
		panels();
		brackets();
		rim();
		rods();
		spacers();
	}
}

void buildHull(Tower& t) { Hull(t).build(); }
