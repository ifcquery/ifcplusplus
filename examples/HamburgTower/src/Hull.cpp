// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Stringers.h"

// The hull: a translucent mesh of stainless steel wires. It hangs from the rim outside of the stair and reaches down to the inner stringer one turn below,
// so that the tower looks like cones that stand in each other. The rim goes up in one continuous curve, also beside the landings. The hull has flat facets between the 32 corners of the stringers. It is made of panels of a quarter turn, up to 9 m wide and 13 m high, that are rolled up for the transport.
// The rim comes in segments as the stringer that carries it.

namespace
{
	constexpr double ENTRANCE_HALF = 1670;
	constexpr double RIM_RADIUS = 30;
	constexpr double SHEET = 4;
	constexpr int MODEL = 40;				// the first facet of the quarter that is repeated. Before it the hull stands on the levelling ring
	constexpr int FIRST = 1, LAST = static_cast<int>(PLATFORM_END / FACET);		// facets with a hull

	class Hull
	{
	public:
		explicit Hull(Tower& tower) : t(tower), a(tower.a) {}
		void build();

	private:
		static Frame turn(int facet) { return frameAt(0, 0, STOREY * (facet / 8)).turned(-90 * (facet / 8)); }
		static bool isRegular(int facet) { return facet >= MODEL && facet < 8 * QUARTERS; }		// up to the platform all quarters are equal
		PartDef* panel(double from, double to, double low, const Frame& local);
		void panels();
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
			const bool regular = isRegular(k * 8);
			const Frame local = regular ? turn(MODEL) : Frame();
			const double from = regular ? MODEL * FACET : k == 3 ? 270 + south : std::max(90. * k, FIRST * FACET), to = regular ? MODEL * FACET + 90 : k == 2 ? 270 - south : std::min(90. * (k + 1), PLATFORM_END);
			const std::string name = "Hull panel " + std::to_string(k / 4 + 1) + "." + std::to_string(k % 4 + 1);
			if (k == 0)
			{
				// the first one is much wider, so it is divided
				a.place(panel(from, 45, -1e9, local), Frame(), turns[0], name + " a");
				a.place(panel(45, to, -1e9, local), Frame(), turns[0], name + " b");
				continue;
			}
			a.place(panel(from, to, -1e9, local), regular ? turn(k * 8) : Frame(), turns[k / 4], name);
		}
		a.place(panel(270 - south, 270 + south, ENTRANCE_TOP, Frame()), Frame(), turns[0], "Hull panel above the entrance");
		// the lower edge is fixed at angles, which are bolted to the inner stringer
		constexpr double LEG = 40, BESIDE = 6, BOLT = BESIDE + 24, PAD = 8;
		PartDef* pad = a.part(Kind::GROUT, "Pad 32x7", "Below the angle at the lower edge of the hull", "EPDM", "anthracite", { a.extrude(a.ring(32, 11), Frame(), PAD - 1) });
		for (int k = 8; k < 2 * QUARTERS + 8; ++k)
		{
			const bool regular = k > 8 && k < 2 * QUARTERS;
			const int model = !regular ? k : k % 2 == 0 ? 10 : 9;
			const Frame local = regular ? turn(model * 4) : Frame();
			const double from = model == 8 ? 360 + 2 * FACET : 45 * model, to = std::min(45. * (model + 1), TURN + 326.25);
			if (to < from + 1) { continue; }
			auto level = [](double angle) { return stringerLevel(angle - 360); };
			const double height = k < 2 * QUARTERS ? 80 : 60;		// the lower hull of the platform leans outwards
			Mesh angle = sweepFacets({ { BESIDE, PAD }, { BESIDE + LEG, PAD }, { BESIDE + LEG, PAD + 5 }, { BESIDE + 5, PAD + 5 }, { BESIDE + 5, height }, { BESIDE, height } }, from, to, [](double) { return HULL_FOOT; }, level);
			angle.place(local.inverse());
			PartDef* part = a.part(Kind::MEMBER, k < 2 * QUARTERS ? "L72x40x5" : "L52x40x5", "Holds the hull at the inner stringer", "1.4401", "stainless", { a.mesh(angle) });
			part->length = std::round(HULL_FOOT * (to - from) * PI / 180);
			const Frame world = regular ? turn(k * 4) : Frame();
			a.place(part, world, turns[k / 8]);
			for (double corner = std::floor(from / FACET + 1e-6) * FACET; corner < to - 1e-6; corner += FACET)
			{
				const double at = corner + 90 / HULL_FOOT * 180 / PI;
				if (at < from + 1 || at > to - 1) { continue; }
				const Frame f = world * local.inverse() * flangeFrame(false, at - 360, HULL_FOOT + BOLT - (INNER_WEB - STRINGER_WIDTH), true);
				a.place(pad, f, turns[k / 8]);
				t.bolts(10, "A4-70", PAD + 5 + 16 * f.z.z, Frame{ f.point({ 0, 0, PAD + 5 }), f.x, -f.y, -f.z }, { { 0, 0 } }, turns[k / 8]);
			}
		}
	}

	void Hull::rim()
	{
		// a tube along the upper edge, bent at the corners. The joints are in the middle of a facet, where it is straight
		std::vector<double> ends = { 14 };
		ends.insert(ends.end(), stringerJoints(true).begin(), stringerJoints(true).end());
		ends.push_back(PLATFORM_END);
		auto point = [](double angle)
		{
			const double corner = std::floor(angle / FACET + 1e-9) * FACET;
			return onFacet(angle, rimRadius, mix(rimLevel(corner), rimLevel(corner + FACET), (angle - corner) / FACET));
		};
		PartDef* sleeve = a.part(Kind::MEMBER, "Sleeve 51x4", "Joint of the rim, secured with set screws", "1.4401", "stainless", { a.tube({ { 0, 0, -80 }, { 0, 0, 80 } }, 25.5, "", 21.5) });
		sleeve->length = 160;
		for (size_t i = 0; i + 1 < ends.size(); ++i)
		{
			const int k = static_cast<int>(ends[i] / 90);
			const bool regular = ends[i] > 180 && ends[i + 1] < TURN;
			const double shift = regular ? 90 * (k - 2) : 0;
			const Frame local = regular ? turn(16) : Frame();
			std::vector<Vec3> path;
			for (double angle : facetAngles(ends[i] - shift, ends[i + 1] - shift)) { path.push_back(local.inverse().point(point(angle))); }
			PartDef* tube = a.part(t.rim, "CHS60x4", "Rim of the hull", "1.4401", "rim", { a.tube(path, RIM_RADIUS, "", RIM_RADIUS - 4) });
			tube->length = std::round(pathLength(path));
			const Element& where = turns[static_cast<int>(ends[i] / 360)];
			a.place(tube, regular ? turn(k * 8) : Frame(), where, "Rim " + std::to_string(i + 1));
			if (i > 0) { a.place(sleeve, frameZY(point(ends[i]), normalized(point(ends[i] + 0.1) - point(ends[i])), { 0, 0, 1 }), where); }
		}
	}

	void Hull::rods()
	{
		// round bars DN 20 of up to 5 m that follow the hull as a helix. The joints are between the corners
		PartDef* sleeve = a.part(Kind::MEMBER, "Sleeve 32x5.5", "Joint of the rods, secured with set screws", "1.4401", "stainless", { a.tube({ { 0, 0, -50 }, { 0, 0, 50 } }, 16, "", 10.5) });
		sleeve->length = 100;
		auto point = [](double corner, int storeys) { return onCircle(corner * FACET, rodRadius(corner * FACET, storeys), rodLevel(corner * FACET, storeys)); };
		for (int storeys = 1; storeys <= 3; ++storeys)
		{
			auto rod = [&](int corner) { return corner >= FIRST && corner <= LAST && hasRod(corner * FACET, storeys); };
			for (int k = 0; k < QUARTERS + 4; ++k)
			{
				// from the middle of the first facet of a quarter to the middle of the first one of the next quarter
				const bool regular = isRegular(8 * k) && isRegular(8 * k + 8);
				const int first = regular ? MODEL : 8 * k;
				const Frame local = regular ? turn(MODEL) : Frame();
				std::vector<std::vector<Vec3> > runs(1);
				for (int i = 0; i <= 8; ++i)
				{
					if (i == 8 && !rod(8 * k + 7)) { continue; }
					if (!rod(8 * k + i)) { if (!runs.back().empty()) { runs.push_back({}); } continue; }
					const bool next = rod(8 * k + i + 1);
					const Vec3 p = point(first + i, storeys);
					if (i > 0 || !rod(8 * k - 1)) { runs.back().push_back(local.inverse().point(p)); }
					if ((i == 0 || i == 8) && next) { runs.back().push_back(local.inverse().point(mix(p, point(first + i + 1, storeys), 0.5))); }
				}
				const Frame world = regular ? turn(k * 8) : Frame();
				for (std::vector<Vec3>& path : runs)
				{
					if (path.size() < 2) { continue; }
					PartDef* part = a.part(Kind::TIE, "Rod behind the hull", "Round bar DN 20 that follows the hull as a helix, the mesh is fixed on it with U bolts", "1.4401", "stainless", { a.tube(path, 10) });
					part->length = std::round(pathLength(path));
					a.place(part, world, turns[k / 4]);
				}
				if (rod(8 * k) && rod(8 * k + 1) && rod(8 * k - 1))
				{
					const Vec3 p = local.inverse().point(point(first, storeys)), q = local.inverse().point(point(first + 1, storeys));
					a.place(sleeve, world * frameZY(mix(p, q, 0.5), normalized(q - p), { 0, 0, 1 }), turns[k / 4]);
				}
			}
		}
	}

	void Hull::spacers()
	{
		// tubes from the nodes of the lattice to these rods. A plate at one end is bolted to the plate of the node, an eye bolt at the other end adjusts the hull
		constexpr double LUG = 35, HOLE = 55, TUBE = 95, IN_TUBE = 70, DISC = 12, OUTER = 24.15, INNER = 20.15;
		for (int m = 1; m < 8 * 5; ++m)
		{
			for (int storeys = 1; storeys <= 3; ++storeys)
			{
				const double l = spacerLength(m, storeys);
				if (l == 0) { continue; }
				const Element& where = turns[std::min(m / 8, 4)];
				const double angle = 45 * m;
				const Frame node = frameZX(onCircle(angle, COLUMN_RADIUS + COLUMN_DIAMETER / 2, rodLevel(angle, storeys)), { 0, 0, 1 }, outwards(angle));		// x points outwards
				const bool with_tube = l > 320;
				const double thickness = with_tube ? 10 : 20, aside = 5 + thickness / 2, end = l - (with_tube ? 75 : 50);
				// coordinates of the piece: z outwards
				const Frame axis = node * Frame{ { 0, aside, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, flat = Frame{ { -thickness / 2, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }.at(0, 0, -thickness);
				Workpiece piece(t, "Spacer of the hull", "SP");
				if (with_tube)
				{
					const int lug = piece.add(a.plate(Kind::CLEAT, "End of the spacer", rect(LUG, -30, TUBE + IN_TUBE, 30), thickness, "S355", "steel plate", { { HOLE, 0, 18 } }), flat);
					// the tube has slots for this plate
					std::vector<Body> bodies;
					for (int side : { -1, 1 })
					{
						Polygon half;
						const double a0 = std::asin((thickness / 2 + 0.3) / OUTER), a1 = std::asin((thickness / 2 + 0.3) / INNER);
						for (int i = 0; i <= 12; ++i) { const double w = mix(a0, PI - a0, i / 12.0); half.push_back({ side * OUTER * std::sin(w), side * -OUTER * std::cos(w) }); }
						for (int i = 0; i <= 12; ++i) { const double w = mix(PI - a1, a1, i / 12.0); half.push_back({ side * INNER * std::sin(w), side * -INNER * std::cos(w) }); }
						bodies.push_back(a.extrude(a.polygon(half), frameAt(0, 0, TUBE), IN_TUBE));
					}
					bodies.push_back(a.extrude(a.ring(2 * OUTER, 2 * INNER), frameAt(0, 0, TUBE + IN_TUBE), end - TUBE - IN_TUBE));
					PartDef* tube = a.part(Kind::STRUT, "CHS48.3x4", "Spacer of the hull", "S355", "steel light", bodies);
					tube->length = std::round(end - TUBE);
					const int steel = piece.add(tube), disc = piece.add(a.part(Kind::CLEAT, "PL12x60", "End of the spacer with a thread M16", "S355", "steel plate", { a.extrude(a.ring(60, 16.5), Frame(), DISC) }), frameAt(0, 0, end));
					std::vector<Mesh> beads = plateOnTube(OUTER, thickness, TUBE + 2, TUBE + IN_TUBE - 2, piece.leg("spacer lug"));
					for (const Mesh& bead : plateOnTube(OUTER, thickness, TUBE + 2, TUBE + IN_TUBE - 2, piece.leg("spacer lug")))
					{
						beads.push_back(bead);
						beads.back().place(Frame{ {}, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } });
					}
					piece.weld("spacer lug", steel, lug, Frame{ {}, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, beads, 4 * (IN_TUBE - 4));
					piece.weld("spacer head", steel, disc, Frame{ { 0, 0, end }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } }, std::vector<Body>{ filletRing(a, OUTER, piece.leg("spacer head")) }, 2 * PI * OUTER);
				}
				else
				{
					PartDef* bar = a.plate(Kind::STRUT, "Short spacer of the hull, with a thread M16 at its end", rect(LUG, -30, end, 30), thickness, "S355", "steel light", { { HOLE, 0, 18 } });
					piece.add(bar, flat);
				}
				piece.place(axis, where);
				t.bolts(16, "8.8", 10 + thickness, node * Frame{ { HOLE, -5, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }, { { 0, 0 } }, where);
				// eye bolt around the rod. It is parallel to the chord of the two facets that meet here
				const Vec3 p = onCircle(angle - 1, rodRadius(angle - 1, storeys), rodLevel(angle - 1, storeys)), q = onCircle(angle + 1, rodRadius(angle + 1, storeys), rodLevel(angle + 1, storeys));
				const Vec3 along = axis.inverse().direction(normalized(q - p));
				const Vec3 centre = Vec3{ 0, 0, l } + along * (aside / along.x * -1);
				PartDef* eye = a.part(Kind::BOLT, "M16 eye bolt", "Holds the rod behind the hull", "1.4401", "stainless", { a.cylinder({ 0, centre.y * 0, end - 25 }, { 0, 0, l - 18 }, 16), a.extrude(a.ring(42, 24), frameZY(Vec3{ 0, centre.y + along.y * 0, l } - along * 8, along, { 0, 1, 0 }), 16),
					a.extrude(a.polygon(regularPolygon(24 / std::sqrt(3.0), 6), {}, { { 0, 0, 16 } }), frameAt(0, 0, end + (with_tube ? DISC : 0)), 13) });
				eye->diameter = 16;
				eye->length = std::round(l + 21 - end + 25);
				eye->clash = Clash::NONE;
				a.place(eye, axis, where);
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
		rim();
		rods();
		spacers();
		for (int corner = 2; corner < LAST; ++corner) { rimBolts(t, corner * FACET, turns[corner / 32]); }
	}
}

void buildHull(Tower& t) { Hull(t).build(); }
