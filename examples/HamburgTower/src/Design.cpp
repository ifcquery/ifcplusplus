// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Design.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <sstream>
#include <stdexcept>

#include "Frame3D.h"
#include "RoofSteel.h"

namespace
{
	std::string fmt(const char* format, ...)
	{
		char buffer[1024];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		return buffer;
	}

	// ---- structure and loads -------------------------------------------------------------------------------------------
	// Load cases. The vertical ones exist a second and a third time as horizontal loads in x and y, for the initial inclination of the tower
	enum Load { DEAD, IMPOSED, SNOW, MESH, VERTICAL, DEAD_X = VERTICAL, DEAD_Y = 2 * VERTICAL, WIND_X = 3 * VERTICAL, WIND_Y, LOADS };
	const char* const LOAD_NAMES[] = { "dead load", "imposed load", "snow and ice", "tension of the mesh", "wind" };

	// Characteristic loads of the analysis of 2005 (DIN 1055)
	constexpr double FLOOR = 1.0, CROWD = 7.5, SNOW_LOAD = 0.75;				// kN/m2
	constexpr double MESH_WEIGHT = 1.4, MESH_ICE = 2.8, MESH_TENSION = 6.0;		// kN/m along the stringers
	constexpr double WIND_WIDTH = 11.04;										// m, width of the tower times its force coefficient
	double windPressure(double height) { return height < 8 ? 0.5 : height < 20 ? 0.8 : 1.1; }		// kN/m2
	constexpr double WIND_PLATFORM = 30.4;										// kN, platform and lift head
	constexpr double LIFTS = 80;												// kN, two lifts at the head of the shaft
	constexpr double INCLINATION = 1.0 / 200;
	constexpr double CROSS_BEAM_BELOW = STRINGER_HEIGHT / 2 - 62;				// axis of the cross beams below the axis of the stringers
	constexpr double PLATFORM_BEAM_BELOW = 70;									// and of the beams of the platform

	struct Model
	{
		Frame3D frame;
		std::vector<int> feet;
		std::map<std::string, BarSection> sections;
		double hull_lever = 0;			// m, from the web of the outer stringer to the rim

		Model();
		const BarSection& section(const std::string& name)
		{
			auto it = sections.find(name);
			return it != sections.end() ? it->second : sections.emplace(name, BarSection(name)).first->second;
		}
		// a vertical load, together with the horizontal ones for the inclination
		void vertical(int load, int bar, double kN_per_m)
		{
			frame.load(load, bar, { 0, 0, -kN_per_m });
			frame.load(load + DEAD_X, bar, { kN_per_m, 0, 0 });
			frame.load(load + DEAD_Y, bar, { 0, kN_per_m, 0 });
		}
		void vertical(int load, int node, double kN, const Vec3& lever_m)
		{
			frame.force(load, node, { 0, 0, -kN }, cross(lever_m, { 0, 0, -kN }));
			frame.force(load + DEAD_X, node, { kN, 0, 0 });
			frame.force(load + DEAD_Y, node, { 0, kN, 0 });
		}
	};

	Model::Model()
	{
		for (int i = 0; i < LOADS; ++i) { frame.loadCase(std::to_string(i)); }
		sections.emplace("box", BarSection("box 510x300x25", 2 * 510 * 25 + 2 * 250 * 25, 2 * 510 * 25 * 137.5 * 137.5 + 2 * 25 * std::pow(250, 3) / 12, 2 * 25 * std::pow(510, 3) / 12 + 2 * 250 * 25 * 227.5 * 227.5, 4 * std::pow(455.0 * 275, 2) * 25 / (2 * (455 + 275))));
		sections.emplace("bracket", BarSection("FL 200x20", 4000, 20 * std::pow(200, 3) / 12, 200 * std::pow(20, 3) / 12, 200 * std::pow(20, 3) / 3));
		sections.emplace("U300", BarSection("U300", 5880, 8.03e7, 4.95e6, 3.74e5));		// DIN 1026-1
		sections.emplace("stiff", BarSection("stiff", 1, 1e8, 1e8, 1e8));
		sections.emplace("pin", BarSection("pin", 1, 1e8, 1e8, 1));				// a group of bolts, which does not carry a moment
		const Vec3 up = { 0, 0, 1 };

		// columns and lattice. The levelling ring is held by the jacks at the columns
		std::vector<std::map<int, int> > column(8);		// node of the frame for each node of the lattice
		for (int c = 0; c < 8; ++c)
		{
			int below = frame.node(columnAxis(c, -RING_HEIGHT / 2));
			feet.push_back(below);
			frame.support(below, true, true, true);
			for (int n = c % 2 == 0 ? 2 : 1; n <= 2 * QUARTERS; n += 2)
			{
				const int node = frame.node(columnAxis(c, nodeLevel(n)));
				column[c][n] = node;
				const bool foot = n < 3;
				frame.bar(foot ? "column foot" : lower(n - 2) ? "column low" : "column top", 100 * c + n, below, node, section(foot ? "CHS300x40" : lower(n - 2) ? "CHS200x40" : "CHS200x10"), outwards(45 * c));
				below = node;
			}
			if (c % 2 == 1)
			{
				column[c][2 * QUARTERS] = frame.node(columnAxis(c, nodeLevel(2 * QUARTERS)));
				frame.bar("column top", 100 * c + 2 * QUARTERS, below, column[c][2 * QUARTERS], section("CHS200x10"), outwards(45 * c));
			}
		}
		for (int c = 0; c < 8; ++c)
		{
			const int middle = frame.node(onCircle(45 * c + 22.5, COLUMN_RADIUS, -RING_HEIGHT / 2));
			frame.bar("ring", 2 * c, feet[c], middle, section("box"), up);
			frame.bar("ring", 2 * c + 1, middle, feet[(c + 1) % 8], section("box"), up);
			for (int n = 1; n < 2 * QUARTERS; ++n)
			{
				const bool here = n % 2 == c % 2;
				const int next = (c + 1) % 8;
				frame.bar(lower(n) ? "diagonal low" : "diagonal top", 100 * c + n, column[here ? c : next].at(n), column[here ? next : c].at(n + 1), section(lower(n) ? "CHS100x20" : "CHS100x10"), outwards(45 * c + 22.5), true, true);
			}
		}

		// lift shaft. It stands on its own jacks and is held by the horizontal tubes at each node
		auto shaft_node = [&](int x, int y, double z) { return frame.node({ x * CORE_X, y * CORE_Y, z }); };
		for (int x : { -1, 0, 1 })
		{
			for (int y : { -1, 1 })
			{
				int below = shaft_node(x, y, -60);
				frame.support(below, true, true, true);
				for (int n = 1; n <= 2 * QUARTERS + 1; ++n)
				{
					if (n % 2 == 1 && x == 0 && n < 2 * QUARTERS) { continue; }
					const int node = shaft_node(x, y, n > 2 * QUARTERS ? LIFT_HEAD - 120 : nodeLevel(n));
					frame.bar("shaft column", n, below, node, section("HEA160"), { 0, 1, 0 });
					below = node;
				}
				vertical(IMPOSED, below, LIFTS / 6, {});
			}
		}
		for (int k = 1; k <= QUARTERS + 1; ++k)
		{
			const double z = k > QUARTERS ? LIFT_HEAD - 120 : nodeLevel(2 * k);
			for (int side : { -1, 1 })
			{
				for (int x : { -1, 0 }) { frame.bar("shaft beam", k, shaft_node(x, side, z), shaft_node(x + 1, side, z), section("IPE160"), up, true, true); }
				const int middle = frame.node({ side * CORE_X, 0, z });
				frame.bar("shaft beam", k, shaft_node(side, -1, z), middle, section("IPE160"), up, true, false);
				frame.bar("shaft beam", k, middle, shaft_node(side, 1, z), section("IPE160"), up, false, true);
			}
			frame.bar("shaft beam", k, shaft_node(0, -1, z), shaft_node(0, 1, z), section("IPE160"), up, true, true);
		}
		for (int c = 0; c < 8; ++c)
		{
			const Vec3 out = outwards(45 * c);
			for (int n = c % 2 == 0 ? 2 : 1; n < 2 * QUARTERS; n += 2)
			{
				const int end = frame.node({ c % 4 == 2 ? 0 : out.x > 0 ? CORE_X : -CORE_X, c % 4 == 0 ? 0 : out.y > 0 ? CORE_Y : -CORE_Y, nodeLevel(n) });
				frame.bar("spoke", 100 * c + n, column[c].at(n), end, section("CHS100x5"), up, true, true);
			}
		}

		// stair. The nodes of the outer stringer are in its web, those of the inner one on its back. In the first turn the stair stands on the ground up to the first landing
		const int first_inner = 2, first_outer = 8, stair_end = static_cast<int>(TURN / FACET) + 1, platform_end = static_cast<int>(PLATFORM_END / FACET);
		std::map<int, int> inner, outer;
		for (int i = first_inner; i <= platform_end; ++i)
		{
			const double angle = FACET * i, z = stringerLevel(angle) - STRINGER_HEIGHT / 2;
			if (i <= stair_end) { inner[i] = frame.node(onCircle(angle, INNER_WEB - 5, z)); }
			if (i >= first_outer) { outer[i] = frame.node(onCircle(angle, outerEdge(angle) - 95, z)); }
		}
		frame.support(inner[first_inner], false, false, true);
		for (int i : { first_outer, first_outer + 2 }) { frame.support(outer[i], false, false, true); }		// posts below the first landing
		hull_lever = (RIM_OFFSET + 95) / 1000;
		for (int i = first_inner; i <= platform_end; ++i)
		{
			const double angle = FACET * i;
			const Vec3 out = outwards(angle);
			const bool stair = i <= stair_end;
			const double width = (outerEdge(angle) - 100 - (stair ? INNER_WEB : COLUMN_RADIUS)) / 2000;		// that each stringer carries
			if (i < stair_end)
			{
				const int bar = frame.bar("inner stringer", i, inner[i], inner[i + 1], section("U300"), up);
				vertical(DEAD, bar, FLOOR * std::min(width, 1.0));
				vertical(IMPOSED, bar, CROWD * std::min(width, 1.0));
				vertical(SNOW, bar, SNOW_LOAD * std::min(width, 1.0));
				vertical(MESH, bar, -MESH_TENSION);
			}
			if (i >= first_outer && i < platform_end)
			{
				const int bar = frame.bar(stair ? "outer stringer" : "edge channel", i, outer[i], outer[i + 1], section("U300"), up);
				vertical(DEAD, bar, FLOOR * width);
				vertical(IMPOSED, bar, CROWD * width);
				vertical(SNOW, bar, SNOW_LOAD * width);
			}
			if (i >= first_outer)
			{
				// the hull hangs on a bracket at each corner
				const double part = i == first_outer || i == platform_end ? 0.5 : 1, l = outerEdge(angle) * FACET * PI / 180 / 1000 * part;
				vertical(DEAD, outer[i], MESH_WEIGHT * l, out * hull_lever);
				vertical(SNOW, outer[i], MESH_ICE * l, out * hull_lever);
				vertical(MESH, outer[i], MESH_TENSION * l, out * hull_lever);
				if (stair)
				{
					// it lies at the lower flanges
					const Vec3 lower = up * -CROSS_BEAM_BELOW;
					const int from = frame.node(frame.point(inner[i]) + lower), to = frame.node(frame.point(outer[i]) + lower);
					frame.bar("stiff", 1000 + i, inner[i], from, section("stiff"), out);
					frame.bar("stiff", 2000 + i, outer[i], to, section("stiff"), out);
					frame.bar("cross beam", i, from, to, section("HEB100"), up, true, false);
				}
			}
		}
		for (int m = 1; m <= 2 * QUARTERS; ++m) { frame.bar("bracket", m, column[m % 8].at(m), inner[4 * m], section("bracket"), up, false, true); }
		for (int m = FIRST_STRUT; m <= LAST_STRUT; ++m)
		{
			const StrutData s = strutAt(m);
			const Vec3 foot = columnAxis(s.column, nodeLevel(s.node)), head = foot + outwards(s.angle) * s.run + up * s.rise;
			const int top = frame.node(head);
			frame.bar("strut", m, column[s.column].at(s.node), top, section("CHS100x10"), up, true, true);
			frame.bar("stiff", m, outer[4 * m], top, section("stiff"), outwards(s.angle));
		}

		// platform: beams from the shaft over the columns to the edge, a ring of beams between the columns, and beams from this ring to the edge at the other corners.
		// Where there are no struts, the beams are fixed at the columns
		const double z = nodeLevel(2 * QUARTERS);
		const Vec3 lower_beam = up * -PLATFORM_BEAM_BELOW;
		std::map<int, int> beam_end;
		auto below = [&](int node, int number)
		{
			const int other = frame.node(frame.point(node) + lower_beam);
			frame.bar("stiff", number, node, other, section("stiff"), { 1, 0, 0 });
			return other;
		};
		for (int i = stair_end + 1; i <= platform_end; ++i) { beam_end[i] = below(outer[i], 3000 + i); }
		// the edge channel ends beside the inner stringer and is bolted to it
		frame.bar("edge end", 1, inner[platform_end - 32], outer[platform_end], section("pin"), up, true, false);
		std::vector<int> head;
		for (int c = 0; c < 8; ++c) { head.push_back(below(column[c].at(2 * QUARTERS), 4000 + c)); }
		for (int c = 0; c < 8; ++c)
		{
			const Vec3 out = outwards(45 * c);
			const int core = frame.node({ c % 4 == 2 ? 0 : out.x > 0 ? CORE_X : -CORE_X, c % 4 == 0 ? 0 : out.y > 0 ? CORE_Y : -CORE_Y, z });
			const int bar = frame.bar("platform beam", c, core, head[c], section("IPE160"), up, true, true);
			for (const auto& [load, value] : { std::pair<int, double>{ DEAD, FLOOR }, { IMPOSED, CROWD }, { SNOW, SNOW_LOAD } }) { vertical(load, bar, value); }
			if (c > 0) { frame.bar(c > 5 ? "fixed cantilever" : "cantilever", 4 * c, head[c], beam_end[stair_end - 1 + 4 * c], section("HEB160"), up, c <= 5, false); }
			int before = head[c];
			const Vec3 p = columnAxis(c, z), q = columnAxis(c + 1, z);
			for (int i = 1; i <= 4; ++i)
			{
				const int corner = stair_end - 1 + 4 * c + i;
				const Vec3 d = outwards(FACET * corner), n = normalized(cross(q - p, up));
				const int node = i == 4 ? head[(c + 1) % 8] : frame.node(d * (dot(p, n) / dot(d, n)) + up * z + lower_beam);
				const int ring = frame.bar("ring beam", 10 * c + i, before, node, section("IPE160"), up, i == 1, i == 4);
				const double width = 0.7 + (platformEdge(std::min(FACET * corner, PLATFORM_END)) - 100 - COLUMN_RADIUS) / 2000;
				for (const auto& [load, value] : { std::pair<int, double>{ DEAD, FLOOR }, { IMPOSED, CROWD }, { SNOW, SNOW_LOAD } }) { vertical(load, ring, value * width); }
				if (i < 4 && corner > stair_end && corner < platform_end) { frame.bar("secondary beam", 4 * c + i, node, beam_end[corner], section("IPE160"), up, true, false); }
				before = node;
			}
		}
		for (size_t b = 0; b < frame.bars().size(); ++b)
		{
			if (frame.bars()[b].section->name != "stiff") { vertical(DEAD, static_cast<int>(b), frame.bars()[b].section->weight); }
		}

		// wind on the hull, in equal parts on the columns
		for (int direction : { 0, 1 })
		{
			auto wind = [&](double w) { return direction == 0 ? Vec3{ w, 0, 0 } : Vec3{ 0, w, 0 }; };
			for (size_t b = 0; b < frame.bars().size(); ++b)
			{
				const Frame3D::Bar& bar = frame.bars()[b];
				if (bar.group.rfind("column", 0) == 0) { frame.load(WIND_X + direction, static_cast<int>(b), wind(WIND_WIDTH / 8 * windPressure((frame.point(bar.a).z + frame.point(bar.b).z) / 2000))); }
			}
			for (int c = 0; c < 8; ++c) { frame.force(WIND_X + direction, column[c].at(2 * QUARTERS), wind(WIND_PLATFORM / 8)); }
		}
		frame.solve();
	}
}

std::string WeldDesign::text() const
{
	return type == BUTT ? "butt weld, full penetration" : type == BEVEL ? fmt("single bevel butt weld %g mm", throat) : fmt("fillet weld a = %g mm", throat);
}

const WeldDesign& TowerDesign::weld(const std::string& name) const
{
	const auto it = welds.find(name);
	if (it == welds.end()) { throw std::runtime_error("The design has no weld with the name " + name); }
	return it->second;
}

namespace
{
	// ---- resistances, EN 1993-1-1 and EN 1993-1-8. S355, and 1.4401 for the railing (EN 1993-1-4) -------------------------
	constexpr double FU = 490, GAMMA_M2 = 1.25;
	double yield(double thickness) { return thickness <= 16 ? 355 : thickness <= 40 ? 345 : thickness <= 63 ? 335 : 325; }
	// directional method: a (N/mm2) is the strength for the stress in the direction of the resultant
	constexpr double WELD_S355 = FU / (0.9 * GAMMA_M2), WELD_STAINLESS = 530 / GAMMA_M2;
	double throatFor(double n, double v, double strength = WELD_S355) { return std::sqrt(2 * n * n + 3 * v * v) / strength; }		// n, v in N/mm of each bead: across and along it
	double minimumThroat(double thickest, double thinnest) { return std::min(std::max(3.0, std::ceil(std::sqrt(thickest) - 0.5)), std::floor(0.7 * thinnest)); }

	struct Bolt
	{
		double tension, shear, shank;		// kN, shear in the thread or in the shank
		Bolt(double diameter, const std::string& grade)
		{
			static const std::map<int, double> areas = { { 12, 84.3 }, { 16, 157 }, { 20, 245 }, { 24, 353 }, { 27, 459 }, { 30, 561 }, { 36, 817 } };
			const double area = areas.at(static_cast<int>(diameter)), fub = grade == "10.9" ? 1000 : grade == "A4-70" ? 700 : 800;
			tension = 0.9 * fub * area / GAMMA_M2 / 1000;
			shear = (grade == "10.9" ? 0.5 : 0.6) * fub * area / GAMMA_M2 / 1000;
			shank = 0.6 * fub * PI * diameter * diameter / 4 / GAMMA_M2 / 1000;
		}
	};
	double bearing(double diameter, double thickness, double end_distance)		// kN
	{
		return 2.5 * std::min(1.0, end_distance / (3 * (diameter + 2))) * FU * diameter * thickness / GAMMA_M2 / 1000;
	}

	struct Section : BarSection
	{
		double Wy, Wz, NRd, MyRd, MzRd, imperfection;
		bool rolled;
		explicit Section(const std::string& steel_name, const BarSection* own = nullptr) : BarSection(own ? *own : BarSection(steel_name))
		{
			const SteelSection& s = steelSection(steel_name == "U300" ? "IPE300" : steel_name);
			const bool tube = steel_name.rfind("CHS", 0) == 0, channel = steel_name == "U300";
			// elastic for the tubes, else plastic
			Wy = channel ? 632e3 : tube ? s.Iy / (s.h / 2) : s.b * s.tf * (s.h - s.tf) + s.tw * std::pow(s.h - 2 * s.tf, 2) / 4;
			Wz = channel ? 130e3 : tube ? s.Iz / (s.b / 2) : s.tf * s.b * s.b / 2;
			rolled = !channel && !tube;
			const double fy = yield(tube ? s.tw : channel ? 16 : s.tf);
			NRd = A * 1e6 * fy / 1000;
			MyRd = Wy * fy / 1e6;
			MzRd = Wz * fy / 1e6;
			imperfection = tube ? 0.21 : 0.49;
		}
		double chi(double length_m) const
		{
			const double slenderness = std::sqrt(NRd / (PI * PI * 210e6 * std::min(Iy, Iz) / (length_m * length_m))), phi = 0.5 * (1 + imperfection * (slenderness - 0.2) + slenderness * slenderness);
			return std::min(1.0, 1 / (phi + std::sqrt(std::max(0.0, phi * phi - slenderness * slenderness))));
		}
		// Linear interaction. The moments of tubes are added as vectors. I sections: EN 1993-1-1, 6.2.9.1 (6)
		double use(const Frame3D::Forces& f, double buckling_length) const
		{
			if (rolled)
			{
				const double my = std::abs(f.My) / MyRd, other = std::abs(f.Mz) / MzRd + (f.N < 0 ? -f.N / chi(buckling_length) : f.N) / NRd;
				return other / 2 + std::sqrt(other * other / 4 + my * my);
			}
			const double m = imperfection < 0.3 ? std::hypot(f.My, f.Mz) / MyRd : std::abs(f.My) / MyRd + std::abs(f.Mz) / MzRd;
			return (f.N < 0 ? -f.N / chi(buckling_length) : f.N) / NRd + m;
		}
	};

	// ---- roof of the restaurant ------------------------------------------------------------------------------------
	// Ribs, beams, purlins and columns as a frame in space. The skin, which would make it stiffer, is not used
	struct RoofModel
	{
		enum Load { DEAD, SNOW, WIND };
		struct Place
		{
			int line;				// or the number of the purlin
			double from, to;
		};
		Frame3D frame;
		std::vector<Place> places;	// of the bars
		std::vector<int> feet;		// of the ribs
		std::map<std::string, BarSection> sections;

		RoofModel()
		{
			const RoofSteel& r = roofSteel();
			const Vec3 up = { 0, 0, 1 };
			for (const char* name : { "dead load", "snow", "wind" }) { frame.loadCase(name); }
			auto welded = [&](const std::string& name, double h, double b, double tf, double tw)
			{
				const double in = h - 2 * tf;
				return &sections.emplace(name, BarSection(name, 2 * b * tf + in * tw, (b * h * h * h - (b - tw) * in * in * in) / 12, 2 * tf * b * b * b / 12, (2 * b * tf * tf * tf + in * tw * tw * tw) / 3)).first->second;
			};
			const BarSection *rib = welded("rib", 255, 150, 12, 10), *edge = welded("edge beam", 255, 96, 10, 8), *column = &sections.emplace("CHS200x10", BarSection("CHS200x10")).first->second;

			// places of the nodes on the lines
			const int last = static_cast<int>(r.lines.size()) - 1;
			std::vector<std::map<double, int> > nodes(r.lines.size());
			for (int i = 0; i <= last; ++i)
			{
				const RoofLine& line = r.lines[i];
				for (double s : line.joints) { nodes[i][s] = 0; }
				nodes[i][line.begin] = nodes[i][line.end] = 0;
				if (line.type == RoofLine::RIB) { for (int k = 2; k < 13; k += 2) { nodes[i][NOSE * k / 13] = 0; } }
			}
			for (const RoofSteel::Purlin& p : r.purlins) { nodes[p.from][p.at_from] = nodes[p.to][p.at_to] = 0; }
			for (const RoofSteel::Column& c : r.columns) { nodes[c.line][c.at] = 0; }
			for (const RoofSteel::End& end : r.ends) { nodes[last][end.edge] = 0; }
			for (double s = 0; s < r.edge().end; s += 1600)
			{
				if (std::none_of(nodes[last].begin(), nodes[last].end(), [s](const auto& node) { return std::abs(node.first - s) < 700; })) { nodes[last][s] = 0; }
			}
			for (int i = last; i >= 0; --i)
			{
				for (auto& [s, node] : nodes[i])
				{
					node = -1;
					for (const RoofSteel::End& end : r.ends) { if (end.line == i && end.at == s) { node = nodes[last].at(end.edge); } }
					if (node < 0) { node = frame.node(r.lines[i].world(s)); }
				}
			}
			for (int i = 0; i <= last; ++i)
			{
				const RoofLine& line = r.lines[i];
				for (auto from = nodes[i].begin(), to = std::next(from); to != nodes[i].end(); from = to++)
				{
					const bool hinge_a = line.type == RoofLine::BEAM && from->first == line.begin, hinge_b = line.type != RoofLine::EDGE && to->first == line.end;
					frame.bar(i == last ? "edge beam" : "rib", i, from->second, to->second, i == last ? *edge : *rib, up, hinge_a, hinge_b);
					places.push_back({ i, from->first, to->first });
				}
				if (line.type == RoofLine::RIB)
				{
					feet.push_back(nodes[i].begin()->second);
					frame.support(feet.back(), true, true, true);
				}
			}
			for (size_t i = 0; i < r.purlins.size(); ++i)
			{
				const RoofSteel::Purlin& p = r.purlins[i];
				const BarSection& section = sections.emplace(p.section, BarSection(p.section)).first->second;
				frame.bar("purlin", static_cast<int>(i), nodes[p.from].at(p.at_from), nodes[p.to].at(p.at_to), section, p.up, true, true);
				places.push_back({ static_cast<int>(i), 0, 0 });
			}
			for (const RoofSteel::Column& c : r.columns)
			{
				// it passes through the floor, which holds it, and stands on the footing
				const int foot = frame.node({ c.p.x, c.p.y, FOOTING }), floor = frame.node({ c.p.x, c.p.y, (SLAB_TOP + SLAB_LOW) / 2 });
				frame.support(foot, true, true, true);
				frame.support(floor, true, true, false);
				for (int part : { 0, 1 })
				{
					frame.bar(part == 0 ? "column low" : "column", 0, part == 0 ? foot : floor, part == 0 ? floor : nodes[c.line].at(c.at), *column, r.lines[c.line].frame.x, false, part == 1);
					places.push_back({ c.line, 0, 0 });
				}
			}

			// each part of the roof hangs on the nearest bar
			constexpr double SHELL_WEIGHT = 1.0, WIND_PRESSURE = 0.5, STEP = 0.25;		// kN/m2: skin with its substructure, insulation, boards and installations; m
			Polygon area = deeper(shellOutline(), NOSE, NOSE);
			const double south = shellAzimuth(area.front()), north = shellAzimuth(area.back());
			for (int i = 0; i <= 40; ++i) { area.push_back(shellPoint(mix(north, south, i / 40.0), NOSE)); }
			const std::vector<Frame3D::Bar>& bars = frame.bars();
			std::vector<double> square(bars.size(), 0.0);
			auto curved = [&](size_t b) { return places[b].line < RIBS && bars[b].group == "rib" && places[b].to <= NOSE; };
			for (double x = -32; x < -6; x += STEP) for (double y = -21; y < 14; y += STEP)
			{
				if (!contains(area, x * 1000, y * 1000)) { continue; }
				double nearest = 1e30;
				size_t best = 0;
				for (size_t b = 0; b < bars.size(); ++b)
				{
					if (bars[b].group.rfind("column", 0) == 0 || curved(b)) { continue; }
					const Vec3 &p = frame.point(bars[b].a), &q = frame.point(bars[b].b);
					const double distance = distanceTo({ { p.x, p.y }, { q.x, q.y } }, x * 1000, y * 1000);
					if (distance < nearest) { nearest = distance; best = b; }
				}
				square[best] += STEP * STEP;
			}
			for (size_t b = 0; b < bars.size(); ++b)
			{
				const Vec3 &p = frame.point(bars[b].a), &q = frame.point(bars[b].b);
				const double l = bars[b].length, plan = std::hypot(p.x - q.x, p.y - q.y) / 1000;
				const int number = static_cast<int>(b);
				double dead = square[b] / l, snow = dead;
				if (curved(b))
				{
					// a strip of the nose, with the wind from the side
					const double width = RIB_STEP * PI / 180 * (SHELL_RADIUS - 500) / 1000;
					dead = width;
					snow = p.z > 500 ? width * plan / l : 0;
					frame.load(WIND, number, r.lines[places[b].line].frame.x * (0.8 * WIND_PRESSURE * width * std::abs(p.z - q.z) / 1000 / l));
				}
				else { frame.load(WIND, number, up * (0.6 * WIND_PRESSURE * square[b] / l)); }
				frame.load(DEAD, number, up * -(dead * SHELL_WEIGHT + bars[b].section->weight));
				frame.load(SNOW, number, up * -(snow * SNOW_LOAD));
			}
			frame.solve();
		}
	};

	std::vector<std::vector<double> > combinations()
	{
		// EN 1990: imposed load, snow and wind, one of them is the leading action. The dead load and the tension of the mesh can also be favourable. Wind from 8 directions
		const double variable[5][3] = { { 1.05, 0.75, 1.5 }, { 1.5, 0.75, 0.9 }, { 1.05, 1.5, 0.9 }, { 0, 0, 1.5 }, { 1.5, 0, 0 } };
		std::vector<std::vector<double> > all;
		for (double dead : { 1.35, 1.0 }) for (double mesh : { 1.35, 0.0 }) for (const auto& v : variable) for (int direction = 0; direction < 8; ++direction)
		{
			const double vertical[VERTICAL] = { dead, v[0], v[1], mesh }, x = std::cos(direction * PI / 4), y = std::sin(direction * PI / 4);
			std::vector<double> f(LOADS, 0.0);
			for (int i = 0; i < VERTICAL; ++i)
			{
				f[i] = vertical[i];
				f[DEAD_X + i] = vertical[i] * INCLINATION * x;
				f[DEAD_Y + i] = vertical[i] * INCLINATION * y;
			}
			f[WIND_X] = v[2] * x;
			f[WIND_Y] = v[2] * y;
			all.push_back(f);
		}
		return all;
	}

	class Designer
	{
	public:
		TowerDesign run();

	private:
		using Forces = Frame3D::Forces;
		struct Peak
		{
			double value = 0;
			std::string basis;
		};
		void collect(double value, Peak& peak, const std::function<std::string()>& basis) { if (value > peak.value) { peak = { value, basis() }; } }
		static std::string text(const Forces& f)
		{
			std::string s = fmt("N = %.0f kN", f.N);
			if (std::abs(f.Vz) > 0.5) { s += fmt(", V = %.0f kN", std::abs(f.Vz)); }
			if (std::hypot(f.My, f.Mz) > 0.5) { s += fmt(", M = %.0f kNm", std::hypot(f.My, f.Mz)); }
			if (std::abs(f.Mt) > 1) { s += fmt(", T = %.0f kNm", std::abs(f.Mt)); }
			return s;
		}
		// for each bar of a group, both ends and all combinations
		void each(const std::string& group, const std::function<void(const Frame3D::Bar&, const Forces&)>& f) const
		{
			for (int b : groups.at(group)) { for (const auto& c : combos) { for (int end : { 0, 1 }) { f(model.frame.bars()[b], model.frame.forces(b, end, c)); } } }
		}
		// number of a bar in the frame, -1 if there is none
		int bar(const std::string& group, int number) const
		{
			for (int b : groups.at(group)) { if (model.frame.bars()[b].number == number) { return b; } }
			return -1;
		}
		void member(const std::string& group, const std::string& name, const std::string& section_name, double buckling_length);
		void check(const std::string& group, const std::string& name, const std::string& detail, double utilisation);
		void check(const std::string& group, const std::string& name, const std::string& detail, const Peak& peak) { check(group, name, detail + "; " + peak.basis, peak.value); }
		void fillet(const std::string& key, const std::string& joint, const Peak& need, double thickest, double thinnest, WeldDesign::Type type = WeldDesign::FILLET, bool stainless = false);
		void butt(const std::string& key, const std::string& joint, double thickness, const Peak& utilisation, WeldDesign::Type type = WeldDesign::BUTT);
		void columns();
		void lattice();
		void ring();
		void stair();
		void platform();
		void shaft();
		void railing();
		void smallStructures();
		void restaurant();
		void openStair();
		void hull();
		void report();

		Model model;
		std::vector<std::vector<double> > combos = combinations();
		std::map<std::string, std::vector<int> > groups;
		TowerDesign d;
	};

	void Designer::check(const std::string& group, const std::string& name, const std::string& detail, double utilisation)
	{
		d.checks.push_back({ group, name, detail, utilisation });
		d.maxUtilisation = std::max(d.maxUtilisation, utilisation);
	}

	void Designer::fillet(const std::string& key, const std::string& joint, const Peak& need, double thickest, double thinnest, WeldDesign::Type type, bool stainless)
	{
		WeldDesign w;
		w.type = type;
		w.joint = joint;
		w.required = need.value;
		w.throat = std::max(minimumThroat(thickest, thinnest), std::ceil(need.value));
		w.utilisation = need.value / w.throat;
		w.basis = need.basis;
		w.stainless = stainless;
		if (w.throat > 0.7 * thinnest + 0.5) { throw std::runtime_error("The fillet weld is too thick for its plate: " + joint); }
		d.maxUtilisation = std::max(d.maxUtilisation, w.utilisation);
		d.welds[key] = w;
	}

	void Designer::butt(const std::string& key, const std::string& joint, double thickness, const Peak& utilisation, WeldDesign::Type type)
	{
		// a butt weld with full penetration is as strong as the thinner part. BEVEL: 'utilisation' is the depth that is needed
		WeldDesign w;
		w.type = type;
		w.joint = joint;
		w.throat = thickness;
		w.utilisation = type == WeldDesign::BEVEL ? utilisation.value / thickness : utilisation.value;
		w.required = w.utilisation * thickness;
		w.basis = utilisation.basis;
		d.maxUtilisation = std::max(d.maxUtilisation, w.utilisation);
		d.welds[key] = w;
	}

	void Designer::member(const std::string& group, const std::string& name, const std::string& section_name, double buckling_length)
	{
		const BarSection* own = section_name == "U300" ? &model.section("U300") : nullptr;
		const Section s(section_name, own);
		Peak peak;
		each(group, [&](const Frame3D::Bar&, const Forces& f) { collect(s.use(f, buckling_length), peak, [&] { return text(f); }); });
		check("Members", name, section_name, peak);
	}

	void Designer::columns()
	{
		member("column foot", "lowest piece of the columns", "CHS300x40", 3.24);
		member("column low", "columns, lower half", "CHS200x40", 3.24);
		member("column top", "columns, upper half", "CHS200x10", 3.24);
		const Section foot("CHS300x40"), low("CHS200x40"), top("CHS200x10");
		Peak tube, rods, disc, node;
		each("column foot", [&](const Frame3D::Bar& bar, const Forces& f)
		{
			collect(std::abs(f.N) / foot.NRd + std::hypot(f.My, f.Mz) / foot.MyRd, tube, [&] { return text(f); });
			// 8 rods, 165 / 125 and 55 / 205 mm from the axis
			const double pull = f.N / 8 + std::abs(f.My) * 165 / 121.0 + std::abs(f.Mz) * 205 / 230.6;
			collect(pull / Bolt(36, "10.9").tension, rods, [&] { return fmt("%.0f kN for each rod, ", pull) + text(f); });
			if (bar.b >= 0)
			{
				collect(std::abs(f.N) / low.NRd + std::min(std::hypot(f.My, f.Mz), 60.0) / low.MyRd, node, [&] { return text(f); });
				// load on a ring with the radius 80 mm, support on a ring with the radius 130 mm
				collect(std::abs(f.N) / (4 * PI) * (2 * 1.3 * std::log(130.0 / 80) + 0.7 * (1 - 80.0 * 80 / (130 * 130))) / (0.25 * 80 * 80 * yield(80) / 1000), disc, [&] { return text(f); });
			}
		});
		butt("column foot", "lowest piece of the column to its foot plate", 40, tube);
		butt("column head disc", "lowest piece of the column to the disc", 40, tube);
		butt("column node", "node of the column to the disc", 40, node);
		check("Joints of the site", "foot of the column", "8 rods M36 10.9 through the levelling ring into the slab", rods);
		// EN 1993-1-8, table 6.2, without prying forces: the rods are 57 mm from the tube
		check("Members", "foot plate of the columns", "50 mm", { rods.value * Bolt(36, "10.9").tension / (2 * 0.25 * 257 * 50 * 50 * yield(50) / 47 / 1000), rods.basis });
		check("Members", "disc on the lowest piece of the columns", "80 mm", disc);

		// the columns are plugged on the nodes: contact for the compression, the plug and through bolts for the rest
		for (const bool thick : { true, false })
		{
			const double outside = thick ? 118 : 178, inside = thick ? 0 : 146, bolt = thick ? 30 : 24, hole = bolt + 3, wall = thick ? 40 : 10;
			const int number = thick ? 3 : 2;
			// plastic resistance in the joint, and 70 mm further at the first bolt, where a part of the moment has gone over to the tube by contact
			const double fy = thick ? 295 : 355, fu = thick ? 450 : FU, area = PI / 4 * (outside * outside - inside * inside), W = (std::pow(outside, 3) - std::pow(inside, 3)) / 6;
			const double net = area - hole * (outside - inside), W_net = W - hole * (outside * outside - inside * inside) / 4, rest = std::pow(1 - 70 / (thick ? 330.0 : 250.0), 2);
			auto solid = [](double n, double m) { return m / 2 + std::sqrt(m * m / 4 + n * n); };		// m + n^2 = 1
			Peak plug, through, weld;
			each(thick ? "column low" : "column top", [&](const Frame3D::Bar& bar, const Forces& f)
			{
				const double M = std::max(0.0, std::hypot(f.My, f.Mz) - std::hypot(f.Vy, f.Vz) * 0.3 - std::max(0.0, -f.N) * 0.06), N = std::max(0.0, f.N);
				if (!thick && bar.number % 100 == 2 * QUARTERS && std::hypot(f.My, f.Mz) > 20) { return; }		// the moment of the platform does not reach the joint, it is checked with the member
				collect(std::max(solid(N * 1000 / area / fy, M * 1e6 / W / fy), solid(N * 1000 / net / (0.9 * fu / GAMMA_M2), M * 1e6 * rest / W_net / (0.9 * fu / GAMMA_M2))), plug, [&] { return text(f); });
				collect(N / number / std::min(2 * Bolt(bolt, "10.9").shank, 2 * bearing(bolt, wall, 70)), through, [&] { return text(f); });
				const double line = PI * outside;
				collect(std::sqrt(3.0) * (N * 1000 / line + M * 1e6 / (line * outside / 4)) / WELD_S355, weld, [&] { return text(f); });
			});
			const std::string part = thick ? "columns, lower half" : "columns, upper half";
			check("Joints of the site", "plug in the " + part, thick ? "round bar 118 mm" : "CHS178x16", plug);
			check("Joints of the site", "bolts through the plug, " + part, fmt("%d M%g 10.9", number, bolt), through);
			butt(thick ? "plug low" : "plug top", "plug in the end of the node, " + part, thick ? 30 : 7, weld, WeldDesign::BEVEL);
		}
		fillet("column cap", "cap plate on the column", { 0.5, "closes the tube" }, 10, 10, WeldDesign::SINGLE);
	}

	void Designer::lattice()
	{
		const double chord = 2 * COLUMN_RADIUS * std::sin(PI / 8), slope = std::atan2(STOREY / 2, chord), c = std::cos(slope), s = std::sin(slope), l = std::hypot(chord, STOREY / 2) / 1000;
		member("diagonal low", "diagonals, lower half", "CHS100x20", l);
		member("diagonal top", "diagonals, upper half", "CHS100x10", l);
		member("strut", "struts", "CHS100x10", 3.9);
		member("spoke", "tubes to the lift shaft", "CHS100x5", 1.7);
		auto ends = [&](const std::string& group, const std::string& key, const std::string& joint, const std::string& section_name, double wall, int bolt, const std::string& grade)
		{
			const Section tube(section_name);
			Peak weld, bolts;
			each(group, [&](const Frame3D::Bar&, const Forces& f)
			{
				collect(std::abs(f.N) / tube.NRd, weld, [&] { return text(f); });
				collect(std::abs(f.N) / 2 / std::min(2 * Bolt(bolt, grade).shear, bearing(bolt, 15, 50)), bolts, [&] { return text(f); });
			});
			butt(key, joint + " to the slotted end piece", wall, weld);
			check("Joints of the site", joint, fmt("2 M%d ", bolt) + grade + " in double shear", bolts);
		};
		ends("diagonal low", "brace low", "diagonal of the lower half", "CHS100x20", 20, 20, "10.9");
		ends("diagonal top", "brace top", "diagonal of the upper half", "CHS100x10", 10, 20, "10.9");
		ends("strut", "strut", "strut", "CHS100x10", 10, 20, "10.9");
		ends("spoke", "spoke", "tube to the lift shaft", "CHS100x5", 5, 16, "8.8");

		// gusset plates: two diagonals meet at each of them
		for (const bool thick : { true, false })
		{
			Peak weld, wall;
			for (int column = 0; column < 8; ++column)
			{
				for (int n = column % 2 == 0 ? 2 : 1; n <= 2 * QUARTERS; n += 2)
				{
					if (lower(n) != thick) { continue; }
					for (int side : { column, (column + 7) % 8 })
					{
						const int above = bar(lower(n) ? "diagonal low" : "diagonal top", 100 * side + n), under = bar(lower(n - 1) ? "diagonal low" : "diagonal top", 100 * side + n - 1);
						const double length = n == 1 ? 290 : n == 2 * QUARTERS ? 215 : 460, aside = n == 1 ? 85 : n == 2 * QUARTERS ? 122 : 0;
						for (const auto& f : combos)
						{
							const double up = above >= 0 ? model.frame.forces(above, 0, f).N : 0, down = under >= 0 ? model.frame.forces(under, 0, f).N : 0;
							const double H = std::abs(up + down) * c, V = std::abs(up - down) * s, M = V * 100 + H * aside;
							auto basis = [&] { return fmt("%.0f kN across and %.0f kN along the tube", H, V); };
							collect(throatFor((H * 1000 / length + 6000 * M / (length * length)) / 2, V * 1000 / length / 2), weld, basis);
							// EN 1993-1-8, table 7.3: plate along a round tube
							const double t = thick ? 40 : 10;
							collect(H / (5 * 0.85 * yield(t) * t * t * (1 + 0.25 * length / 200) / 1000), wall, basis);
						}
					}
				}
			}
			fillet(thick ? "gusset low" : "gusset top", std::string("gusset plate of the lattice to the ") + (thick ? "thick" : "thin") + " node", weld, thick ? 40 : 15, thick ? 15 : 10);
			check("Joints of the workshop", std::string("wall of the ") + (thick ? "thick" : "thin") + " node at the gusset plate", thick ? "40 mm" : "10 mm", wall);
		}
		Peak foot, head, head_bolts;
		each("strut", [&](const Frame3D::Bar& bar, const Forces& f)
		{
			const StrutData strut = strutAt(bar.number);
			const double H = std::abs(f.N) * std::cos(strut.slope), V = std::abs(f.N) * std::sin(strut.slope);
			auto basis = [&] { return text(f); };
			collect(throatFor((H * 1000 / 245 + 6000 * H * std::abs(100 * std::tan(strut.slope) - 167) / (245 * 245)) / 2, V * 1000 / 245 / 2), foot, basis);
			collect(throatFor((V * 1000 / 94 + 6000 * H * 35 / (94 * 94)) / 2, H * 1000 / 94 / 2), head, basis);
			// the axis of the strut meets the middle of the flange 55 mm below it
			collect(H / 4 / Bolt(16, "10.9").shear + std::max(0.0, H * 55 - V * 40) / 85 / 2 / (1.4 * Bolt(16, "10.9").tension), head_bolts, basis);
		});
		fillet("strut foot", "foot of the strut to the node", foot, 15, 10);
		fillet("strut head", "gusset plate to the head plate of the strut", head, 15, 15);
		check("Joints of the site", "head of the strut at the stringer", "4 M16 10.9", head_bolts);
		Peak bracket, stringer_plate, bracket_bolts, bracket_plate;
		for (int b : groups.at("bracket"))
		{
			for (const auto& c0 : combos)
			{
				const Forces f = model.frame.forces(b, 0, c0);
				const double M = std::abs(f.My) - std::abs(f.Vz) * 0.1;
				auto basis = [&] { return fmt("N = %.0f kN, V = %.0f kN, M = %.0f kNm", f.N, std::abs(f.Vz), M); };
				collect(throatFor((std::abs(f.N) * 1000 / 200 + 6e6 * M / 4e4) / 2, std::abs(f.Vz) * 1000 / 200 / 2), bracket, basis);
				collect(throatFor(std::abs(f.N) * 1000 / 200 / 2, std::abs(f.Vz) * 1000 / 200 / 2), stringer_plate, basis);
				collect(std::abs(f.Vz) / 3 / Bolt(16, "8.8").shear + std::max(0.0, f.N) / 3 / (1.4 * Bolt(16, "8.8").tension), bracket_bolts, basis);
				collect((std::abs(f.N) * 1000 / 4000 + 6e6 * M / (20 * 200 * 200)) / 345, bracket_plate, basis);
			}
		}
		fillet("stair bracket", "bracket of the stair to the node", bracket, 20, 10);
		fillet("stair bracket plate", "bracket of the stair to the plate at the stringer", stringer_plate, 20, 12);
		check("Joints of the site", "inner stringer at the bracket", "3 M16 8.8", bracket_bolts);
		check("Members", "bracket of the stair", "FL 200x20", bracket_plate);
		Peak fin;
		each("spoke", [&](const Frame3D::Bar&, const Forces& f) { collect(throatFor(std::abs(f.N) * 1000 / 110 / 2, 0), fin, [&] { return text(f); }); });
		fillet("spoke fin", "plate for the tube to the lift shaft", fin, 15, 10);
	}

	void Designer::ring()
	{
		const double W = model.section("box").Iy * 1e9 / 150, area = 0.455 * 0.275;		// 1e3 mm3, m2
		Peak box, seam, joint, plate;
		each("ring", [&](const Frame3D::Bar&, const Forces& f)
		{
			const double flow = std::abs(f.Mt) / (2 * area) + std::abs(f.Vz) / (2 * 0.275);		// N/mm
			collect(std::sqrt(std::pow(std::abs(f.My) * 1000 / W, 2) + 3 * std::pow(flow / 25, 2)) / 345, box, [&] { return text(f); });
			collect(throatFor(0, flow), seam, [&] { return text(f); });
		});
		for (int c : { 0, 2, 4, 6 })
		{
			for (const auto& c0 : combos)
			{
				Forces f = {};
				const int b = bar("ring", 2 * c);
				f.add(model.frame.forces(b, 0, c0), 0.25).add(model.frame.forces(b, 1, c0), 0.75);
				// rows of bolts 180, 110 and 40 mm above the lower edge
				const double pull = std::abs(f.My) * 1000 * 180 / (2 * (180 * 180 + 110 * 110 + 40 * 40)), shear = std::abs(f.Mt) / 0.58 / 3 + std::abs(f.Vz) / 6;
				const Bolt m24(24, "10.9");
				collect(shear / m24.shear + pull / (1.4 * m24.tension), joint, [&] { return text(f); });
				collect(throatFor(std::abs(f.My) * 1e6 / (275 * 480), std::abs(f.Mt) / (2 * area) + std::abs(f.Vz) / 0.5), plate, [&] { return text(f); });
			}
		}
		check("Members", "levelling ring", "welded box 510x300x25", box);
		fillet("ring seam", "web to the flange of the levelling ring", seam, 25, 25, WeldDesign::SINGLE);
		fillet("ring end", "levelling ring to its end plate", plate, 25, 25, WeldDesign::SINGLE);
		check("Joints of the site", "joint of the levelling ring", "6 M24 10.9", joint);
		fillet("ring ledge", "support of the floor to the levelling ring", { 0.3, "floor panels" }, 25, 6);
		fillet("ring tube", "tube below the column in the levelling ring", { 1, "contact, the weld holds it in place" }, 25, 25, WeldDesign::SINGLE);
		Peak jacks;
		double uplift = 0;
		for (int foot : model.feet)
		{
			for (const auto& c0 : combos)
			{
				const Vec3 r = model.frame.reaction(foot, c0);
				collect(r.z / 4000, jacks, [&] { return fmt("%.0f kN", r.z); });
				uplift = std::min(uplift, r.z);
			}
		}
		check("Joints of the site", "hydraulic jacks below the columns", "4000 kN", jacks);
		check("Joints of the site", "uplift at the slab", fmt("8 rods M36 10.9; %.0f kN", -uplift), -uplift / 8 / Bolt(36, "10.9").tension);
	}

	void Designer::stair()
	{
		const Section channel("U300", &model.section("U300"));
		member("outer stringer", "outer stringer", "U300", 1.1);
		member("inner stringer", "inner stringer", "U300", 0.7);
		member("cross beam", "cross beams of the stair", "HEB100", 1.9);
		Peak mitre, flange_bolts, flange_plate, web_bolts, inner_joint;
		for (const char* group : { "outer stringer", "edge channel", "inner stringer" })
		{
			each(group, [&](const Frame3D::Bar&, const Forces& f) { collect(channel.use(f, 0.1), mitre, [&] { return text(f); }); });
			for (int b : groups.at(group))
			{
				if (model.frame.bars()[b].number % 4 != 1) { continue; }		// the joints are in the middle of these facets
				for (const auto& c0 : combos)
				{
					Forces f = {};
					f.add(model.frame.forces(b, 0, c0), 0.5).add(model.frame.forces(b, 1, c0), 0.5);
					auto basis = [&] { return text(f); };
					const Bolt m20(20, "8.8");
					const double V = std::abs(f.Vz);
					if (std::string(group) == "inner stringer")
					{
						// web plate only: 4 bolts at each side, 30 / 60 mm from their centre
						const double M = std::abs(f.My) * 1000 + V * 65, polar = 4 * (30 * 30 + 60 * 60);
						collect(std::hypot(M * 60 / polar + std::abs(f.N) / 4, M * 30 / polar + V / 4) / std::min(m20.shear, bearing(20, 10, 40)), inner_joint, basis);
						continue;
					}
					const double flange = std::abs(f.My) * 1000 / 300 + std::abs(f.N) / 2 + std::abs(f.Mz) * 1000 / 300 / 2;
					collect(flange / 4 / std::min(m20.shear, bearing(20, 14, 45)), flange_bolts, basis);
					collect(flange * 1000 / std::min(90 * 15 * 355.0, 0.9 * (90 - 22) * 15 * FU / GAMMA_M2), flange_plate, basis);
					const double M = V * 65, polar = 4 * (30 * 30 + 60 * 60);
					collect(std::hypot(M * 60 / polar, M * 30 / polar + V / 4) / std::min(m20.shear, bearing(20, 10, 40)), web_bolts, basis);
				}
			}
		}
		butt("stringer", "corner of the stringer, both pieces are cut to a mitre", 16, mitre);
		check("Joints of the site", "outer stringer, flanges", "2 x 4 M20 8.8 in each flange", flange_bolts);
		check("Joints of the site", "outer stringer, plates on the flanges", "FL 90x15", flange_plate);
		check("Joints of the site", "outer stringer, web", "2 x 4 M20 8.8", web_bolts);
		check("Joints of the site", "inner stringer", "2 x 4 M20 8.8 in the web", inner_joint);
		Peak beam, fin, fin_bolts;
		each("cross beam", [&](const Frame3D::Bar&, const Forces& f)
		{
			auto basis = [&] { return text(f); };
			const double flange = std::abs(f.My) * 1000 / 90 + std::abs(f.N) / 2;
			if (std::hypot(f.My, f.Mz) > 0.5) { collect(throatFor(flange * 1000 / 100 / 1.9, 0), beam, basis); }
			collect(throatFor(std::abs(f.N) * 1000 / 76 / 2, std::abs(f.Vz) * 1000 / 76 / 2), fin, basis);
			collect(std::hypot(std::abs(f.N) / 2, std::abs(f.Vz) * (0.5 + 75.0 / 50)) / std::min(Bolt(16, "8.8").shear, bearing(16, 6, 40)), fin_bolts, basis);
		});
		fillet("cross beam", "cross beam to the web of the outer stringer", beam, 10, 10);
		fillet("cross beam fin", "fin plate of the cross beam to the inner stringer", fin, 10, 8);
		check("Joints of the site", "cross beam at the inner stringer", "2 M16 8.8", fin_bolts);
		// bracket that carries the hull: its weight, ice and the tension of the mesh
		Peak end, web, tip;
		for (double angle = 2 * FACET; angle < PLATFORM_END; angle += FACET)
		{
			const double P = (1.35 * MESH_WEIGHT + 1.5 * MESH_ICE + 1.35 * MESH_TENSION) * outerEdge(angle) * FACET * PI / 180 / 1000, lever = std::max(100.0, rimRadius(angle) - outerEdge(angle)), M = P * lever;		// kN mm
			auto basis = [&] { return fmt("%.0f kN with a lever of %.0f mm", P, lever); };
			collect(throatFor(M * 1000 / 285 / 100, P * 1000 / 200), end, basis);
			collect(throatFor((6000 * M / (280 * 280)) / 2, P * 1000 / 280 / 2), web, basis);
			collect(throatFor(P * 1000 / 60 / 2, P * 1000 / 60 / 2), tip, basis);
		}
		fillet("rim bracket end", "end plate of the rim bracket to the flanges of the stringer", end, 16, 10, WeldDesign::SINGLE);
		fillet("rim bracket", "web of the rim bracket to its end plate and its flange", web, 10, 10);
		fillet("rim bracket tip", "plate below the rim to the bracket", tip, 10, 8);
		fillet("stiffener", "stiffener in the stringer behind the rim bracket", web, 16, 10);
	}

	void Designer::platform()
	{
		member("edge channel", "edge channel of the platform", "U300", 1.1);
		member("cantilever", "beams of the platform at the struts", "HEB160", 2.0);
		member("secondary beam", "beams of the platform between the columns", "IPE160", 2.0);
		member("fixed cantilever", "beams of the platform that are fixed at the columns", "HEB160", 1.2);
		member("ring beam", "ring beam of the platform", "IPE160", 2.3);
		member("platform beam", "beams from the lift shaft to the columns", "IPE160", 1.7);
		Peak edge, edge_strong, fins, fin_bolts, ring_fins, ring_bolts, fixed, fixed_plate;
		each("secondary beam", [&](const Frame3D::Bar&, const Forces& f)
		{
			collect(throatFor((std::abs(f.My) * 1000 / 152 + std::abs(f.N) / 2) * 1000 / 82 / 1.9, 0), edge, [&] { return text(f); });
		});
		each("cantilever", [&](const Frame3D::Bar&, const Forces& f)
		{
			collect(throatFor((std::abs(f.My) * 1000 / 147 + std::abs(f.N) / 2) * 1000 / 160 / 1.9, 0), edge_strong, [&] { return text(f); });
		});
		each("fixed cantilever", [&](const Frame3D::Bar&, const Forces& f)
		{
			const double flange = std::abs(f.My) * 1000 / 147 + std::abs(f.N) / 2;
			collect(throatFor(flange * 1000 / 160 / 1.9, 0), fixed, [&] { return text(f); });
			// EN 1993-1-8, table 7.4: I section on a round tube
			const double plate = 0.85 * 355 * 100 * (4 + 20 * 0.64) / 1000;
			collect(std::abs(f.N) / (plate * (1 + 0.25 * 0.8)) + std::abs(f.My) / (0.16 * plate), fixed_plate, [&] { return text(f); });
		});
		// joint of the fixed beams, near the edge: flush end plates 20 mm with a row of bolts at a distance of 111 mm from the other flange
		Peak joint, joint_weld, bracket;
		for (int b : groups.at("fixed cantilever"))
		{
			const Frame3D::Bar& bar = model.frame.bars()[b];
			const double at = 1 - FIXED_BEAM_JOINT / length(model.frame.point(bar.b) - model.frame.point(bar.a));
			for (const auto& c : combos)
			{
				Forces f = {};
				f.add(model.frame.forces(b, 0, c), 1 - at).add(model.frame.forces(b, 1, c), at);
				const Bolt m20(20, "10.9");
				const double flange = std::abs(f.My) * 1000 / 147 + std::abs(f.N) / 2;
				collect((std::abs(f.My) * 1000 / 111 + std::max(0.0, f.N) / 2 + std::abs(f.Mz) * 1000 / 125) / 2 / m20.tension, joint, [&] { return text(f); });
				collect(throatFor(flange * 1000 / 160 / 1.9, 0), joint_weld, [&] { return text(f); });
			}
		}
		// brackets at the lift shaft: plates 240 x 15 with a lever of 110 mm. The beams in the west and the east lie between two of them
		each("platform beam", [&](const Frame3D::Bar&, const Forces& f)
		{
			const double V = 1.5 * std::abs(f.Vz);
			collect(throatFor((std::abs(f.N) * 1000 / 240 + 6000 * V * 110 / (240 * 240)) / 2, V * 1000 / 240 / 2), bracket, [&] { return fmt("V = %.0f kN, lever 110 mm", V); });
		});
		auto fin = [&](const std::string& group, Peak& weld, Peak& bolts, int number, double height, double row, double lever)
		{
			each(group, [&](const Frame3D::Bar&, const Forces& f)
			{
				if (std::hypot(f.My, f.Mz) > 0.5) { return; }		// only the hinged ends
				auto basis = [&] { return text(f); };
				collect(throatFor((std::abs(f.N) * 1000 / height + 6000 * std::abs(f.Vz) * lever / (height * height)) / 2, std::abs(f.Vz) * 1000 / height / 2), weld, basis);
				// rows at a distance of 'row', columns of bolts at 70 mm
				const double M = std::abs(f.Vz) * lever, x = number > 2 ? 35 : 0, polar = number * (row * row / 4 + x * x);
				const double resistance = group == "cantilever" ? bearing(16, 8, 35) : bearing(16, 5, group == "ring beam" ? 45 : 35);
				collect(std::hypot(std::abs(f.N) / number + M * row / 2 / polar, std::abs(f.Vz) / number + M * x / polar) / std::min(Bolt(16, "8.8").shear, resistance), bolts, basis);
			});
		};
		fin("platform beam", fins, fin_bolts, 2, 120, 70, 90);
		fin("secondary beam", fins, fin_bolts, 2, 120, 70, 100);
		fin("cantilever", ring_fins, ring_bolts, 4, 104, 54, 95);
		fin("ring beam", ring_fins, ring_bolts, 4, 120, 70, 115);
		fillet("platform beam", "beam between the columns to the web of the edge channel", edge, 10, 7);
		fillet("platform beam strong", "beam at a strut to the web of the edge channel", edge_strong, 13, 10);
		fillet("platform fin", "fin plates of the platform", fins, 15, 10);
		fillet("platform fin strong", "fin plates for the ring beam and the beams at the struts", ring_fins, 15, 10);
		fillet("fixed cantilever", "fixed beam of the platform to the head of the column", fixed, 13, 10);
		check("Joints of the workshop", "wall of the column at the fixed beam", "CHS200x10", fixed_plate);
		check("Joints of the site", "fin plates of the platform", "2 M16 8.8", fin_bolts);
		check("Joints of the site", "ring beam and beams at the struts", "4 M16 8.8", ring_bolts);
		fillet("fixed beam joint", "fixed beam of the platform to its end plate", joint_weld, 20, 13);
		check("Joints of the site", "joint of the fixed beams of the platform", "4 M20 10.9 in end plates 20 mm", joint);
		Peak end_bolts;
		each("edge end", [&](const Frame3D::Bar&, const Forces& f) { collect((std::hypot(f.Vy, f.Vz) / 4) / Bolt(16, "8.8").shear + std::max(0.0, f.N) / 4 / (1.4 * Bolt(16, "8.8").tension), end_bolts, [&] { return text(f); }); });
		check("Joints of the site", "end of the edge channel at the inner stringer", "4 M16 8.8", end_bolts);
		fillet("shaft bracket", "bracket at the lift shaft", bracket, 15, 9);
		butt("shaft frame", "corner of the frame around the lift shaft", 16, { 0.3, "beams of the platform" });
	}

	void Designer::shaft()
	{
		member("shaft column", "columns of the lift shaft", "HEA160", 3.24);
		member("shaft beam", "beams of the lift shaft", "IPE160", 2.8);
		Peak column, joint, beam, beam_bolts;
		each("shaft column", [&](const Frame3D::Bar&, const Forces& f)
		{
			auto basis = [&] { return text(f); };
			const double flange = std::abs(f.My) * 1000 / 143 + std::abs(f.Mz) * 6000 / 160 / 2;
			collect(throatFor(flange * 1000 / 160 / 1.9, 0), column, basis);
			collect((std::abs(f.My) * 1000 / 180 / 2 + std::abs(f.Mz) * 1000 / 130 / 2) / Bolt(16, "8.8").tension, joint, basis);
		});
		each("shaft beam", [&](const Frame3D::Bar&, const Forces& f)
		{
			auto basis = [&] { return text(f); };
			collect(throatFor(std::abs(f.N) * 1000 / 400, std::abs(f.Vz) * 1000 / 254), beam, basis);
			collect(std::max(0.0, f.N) / 4 / (1.4 * Bolt(12, "8.8").tension) + std::abs(f.Vz) / 4 / Bolt(12, "8.8").shear, beam_bolts, basis);
		});
		fillet("shaft column", "column of the lift shaft to its end plate", column, 20, 6);
		fillet("shaft beam", "beam of the lift shaft to its end plate", beam, 10, 5);
		fillet("base frame", "beam of the base frame to its end plate", { 1, "66 kN from each column of the shaft" }, 16, 9.5);
		check("Joints of the site", "columns of the lift shaft", "4 M16 8.8", joint);
		check("Joints of the site", "beams of the lift shaft", "4 M12 8.8", beam_bolts);
	}

	void Designer::railing()
	{
		// horizontal load of a crowd, 1.0 kN/m on the handrail
		const double spacing = 1.25, H = 1.5 * 1.0 * spacing, M = H * 1.1;
		const std::string basis = fmt("H = %.1f kN on the handrail, M = %.1f kNm", H, M);
		check("Members", "post of the railing", "FL 60x15, 1.4401; " + basis, M * 1e6 / (60 * 60 * 15 / 4.0) / (220 / 1.1));
		check("Joints of the site", "base plate of the post", "2 M12 A4-70; " + basis, M * 1000 / 38 / 2 / Bolt(12, "A4-70").tension);
		check("Members", "handrail", "50x3, 1.4401; " + fmt("M = %.2f kNm", H * spacing / 8), H * spacing / 8 * 1e6 / (PI / 32 * (std::pow(50, 4) - std::pow(44, 4)) / 50) / (220 / 1.1));
		// weld all around the post
		fillet("railing post", "post of the railing to its base plate", { throatFor(M * 1e6 / (60 * 60 / 3.0 + 60 * 15), H * 1000 / 150, WELD_STAINLESS), basis }, 15, 15, WeldDesign::FILLET, true);
		fillet("railing arm", "arm of the handrail to the post", { throatFor(H * 1000 / 70 + H * 1000 * 60 / (2 * 30 * 12), 0, WELD_STAINLESS), basis }, 12, 12, WeldDesign::FILLET, true);
		fillet("railing saddle", "handrail to its arm", { throatFor(H * 1000 / 50, 0, WELD_STAINLESS), basis }, 6, 4.5, WeldDesign::FILLET, true);
	}

	void Designer::openStair()
	{
		// the first flight stands on the ground: stringers RHS160x80x6 at a distance of 2.5 m, posts at each facet of the outer ones
		const double q = (1.35 * FLOOR + 1.5 * CROWD) * 2.5, span = 2.45, M = q * span * span / 8, N = q * span;
		const std::string basis = fmt("q = %.0f kN/m, span %.2f m", q, span);
		const double W = (80 * std::pow(160, 3) - 68 * std::pow(148, 3)) / 12 / 80;
		check("Members", "stringers of the open stair", "RHS160x80x6; " + basis, M * 1e6 / W / 355);
		butt("ground stringer", "corner of the stringer below the open stair", 6, { M * 1e6 / W / 355, basis });
		fillet("ground post", "post of the open stair", { throatFor(N * 1000 / (4 * 70), 0), fmt("N = %.0f kN", N) }, 15, 5);
		fillet("ground plate", "stepped plate on the stringer of the open stair", { throatFor(q * 0.4 * 1000 / 2 / 200, 0), basis }, 10, 6);
		// the cross beams hold the outer stringer against the torsion of the hull, which hangs on it. The raking posts carry it at each second corner
		const double hull = 1.35 * MESH_WEIGHT + 1.5 * MESH_ICE + 1.35 * MESH_TENSION, facet = stairEdge(2 * FACET) * FACET * PI / 180 / 1000, torsion = hull * facet * (RIM_OFFSET + 95) / 1000;
		const double line = hull + (1.35 * FLOOR + 1.5 * CROWD) * 1.6, rake = line * 2 * facet / 0.94;
		const std::string from_hull = fmt("M = %.0f kNm from the hull", torsion);
		check("Members", "cross beams of the open stair", "HEB100; " + from_hull, torsion * 1e6 / 104200 / 355);
		check("Members", "outer stringer of the open stair", "U300; " + fmt("q = %.0f kN/m, span %.2f m", line, 2 * facet), line * 4 * facet * facet / 8 * 1000 / 632 / 355);
		check("Members", "raking posts of the open stair", "CHS100x10; " + fmt("N = %.0f kN", -rake), rake / 470);
		check("Members", "posts of the open stair", "SHS60x5; " + fmt("N = %.0f kN", N), N / 150);
		fillet("cross beam end", "cross beam of the open stair to its end plate", { throatFor(0, torsion / 2.2 * 1000 / 112), from_hull }, 10, 6);
		fillet("ground joint", "end plate in the stringer of the open stair", { throatFor(M * 1e6 / (154 * 80 + 154 * 154 / 3.0), 0), basis }, 12, 6);
	}

	void Designer::hull()
	{
		// the spacers hold the hull against the wind: an eighth of its circumference and the height of a storey
		double area = 0, longest = 0;
		for (int m = 1; m < 8 * 5; ++m)
		{
			for (int storeys = 1; storeys <= 3; ++storeys)
			{
				const double l = spacerLength(m, storeys) / 1000;
				if (l == 0) { continue; }
				area = std::max(area, rodRadius(45 * m, storeys) / 1000 * PI / 4 * STOREY / 1000);
				longest = std::max(longest, l);
			}
		}
		const double N = 1.5 * windPressure(50) * area, A = PI / 4 * (48.3 * 48.3 - 40.3 * 40.3), i = std::hypot(48.3, 40.3) / 4;
		const double slenderness = longest * 1000 / i / 76.4, phi = 0.5 * (1 + 0.21 * (slenderness - 0.2) + slenderness * slenderness), chi = 1 / (phi + std::sqrt(phi * phi - slenderness * slenderness));
		const std::string basis = fmt("N = %.0f kN from %.0f m2 of the hull", N, area);
		check("Members", "spacers of the hull", "CHS48.3x4; " + basis, N * 1000 / (chi * A * 355));
		check("Joints of the site", "spacers of the hull", "1 M16 8.8, plate 60x10 with an eccentricity of 10 mm; " + basis, std::max(N / Bolt(16, "8.8").shear, (N * 1000 / 600 + N * 1000 * 10 / 1500) / 355));
		fillet("spacer fin", "plate for a spacer of the hull to the node", { throatFor(N * 1000 / 60 / 2, 0), basis }, 15, 10);
		fillet("spacer lug", "plate in the end of a spacer", { throatFor(0, N * 1000 / (4 * 66)), basis }, 10, 5.8);
		fillet("spacer head", "disc on the end of a spacer", { throatFor(N * 1000 / (PI * 48.3), 0), basis }, 10, 5.8);
	}

	void Designer::restaurant()
	{
		const RoofSteel& r = roofSteel();
		const RoofModel roof;
		const std::vector<std::vector<double> > cases = { { 1.35, 1.5, 0.9 }, { 1.35, 0.75, 1.5 }, { 1.35, 1.5, 0 }, { 1, 0, 1.5 } };
		auto each_bar = [&](const std::string& group, const std::function<void(const Frame3D::Bar&, const RoofModel::Place&, const Forces&, int)>& f)
		{
			for (size_t b = 0; b < roof.places.size(); ++b)
			{
				if (roof.frame.bars()[b].group != group) { continue; }
				for (const auto& c : cases) { for (int end : { 0, 1 }) { f(roof.frame.bars()[b], roof.places[b], roof.frame.forces(static_cast<int>(b), end, c), end); } }
			}
		};
		// welded sections: plastic resistance with the height at this place
		auto welded = [&](const std::string& group, const std::string& name, const std::string& flange_key)
		{
			struct Joint
			{
				RoofJoint type;
				Peak bolts, weld;
			};
			std::map<double, Joint> joints;		// by the thickness of the end plate and the diameter
			Peak use, shear;
			const bool edge = group == "edge beam";
			each_bar(group, [&](const Frame3D::Bar&, const RoofModel::Place& place, const Forces& f, int end)
			{
				const RoofLine& line = r.lines[place.line];
				const double s = end == 0 ? place.from : place.to, h = line.height(s), inner = h - 2 * line.flange, area = 2 * line.width * line.flange + inner * line.web;
				const double W = line.width * line.flange * (h - line.flange) + line.web * inner * inner / 4;
				auto basis = [&] { return fmt("h = %.0f mm, ", h) + text(f); };
				collect(std::abs(f.My) * 1e6 / W / 355 + std::abs(f.Mz) * 1e6 / (line.flange * line.width * line.width / 2) / 355 + std::abs(f.N) * 1000 / area / 355, use, basis);
				// shear between a flange and the web
				collect(throatFor(0, std::abs(f.Vz) * 1000 / (h - line.flange) / 2), shear, basis);
				if (std::none_of(line.joints.begin(), line.joints.end(), [&](double joint) { return std::abs(joint - s) < 1; })) { return; }
				const RoofJoint type = roofJoint(line, s);
				Joint& joint = joints[type.plate * 100 + type.bolt];
				joint.type = type;
				const double force = std::abs(f.My) * 1000 / (h - line.flange) + std::abs(f.N) / 2;		// of a flange, kN
				collect(throatFor(force * 1000 / line.width / 1.9, 0), joint.weld, basis);
				// pairs of bolts from the flange in tension to the one in compression. T-stub with a yield line around each bolt (EN 1993-1-8, 6.2.4)
				const Bolt bolt(type.bolt, type.grade);
				const double m = type.x - line.web / 2 - 0.8 * 5, n = std::min(1.25 * m, line.width / 2 + 8 - type.x), Mpl = 0.25 * 2 * PI * m * type.plate * type.plate * yield(type.plate) / 1e6;		// kNm
				const double pair = std::min({ 4 * Mpl * 1000 / m, (2 * Mpl * 1000 + n * 2 * bolt.tension) / (m + n), 2 * bolt.tension });
				const double first = h - 1.5 * line.flange - RoofJoint::ROW, distance = (inner - 2 * RoofJoint::ROW) / (type.rows - 1);
				double sum = 0;
				for (int row = 0; row < type.rows; ++row) { const double lever = first - row * distance; sum += lever * lever; }
				collect((std::abs(f.My) * 1000 * first / sum + std::max(0.0, f.N) / type.rows) / pair + std::hypot(f.Vz, f.Vy) / (2 * type.rows * bolt.shear) / 1.4, joint.bolts, basis);
			});
			check("Restaurant", name, fmt("welded I section, flanges %.0fx%.0f", edge ? 96.0 : 150.0, edge ? 10.0 : 12.0), use);
			fillet(flange_key, "flange to the web: " + name, shear, edge ? 10 : 12, edge ? 8 : 10);
			for (const auto& [key, joint] : joints)
			{
				const bool knee = !edge && joint.type.rows == 2;
				const std::string place = edge ? "edge beam" : knee ? "ribs behind the nose" : "ribs and beams between the supports";
				check("Restaurant", "joint: " + place, fmt("%d M%d %s in end plates %.0f mm", 2 * joint.type.rows, joint.type.bolt, joint.type.grade.c_str(), joint.type.plate), joint.bolts);
				fillet(edge ? "edge end plate" : knee ? "roof knee plate" : "roof end plate", "end plate: " + place, joint.weld, joint.type.plate, edge ? 10 : 12);
			}
		};
		welded("rib", "ribs and beams of the roof", "roof flange");
		welded("edge beam", "edge beam of the roof", "edge flange");

		Peak purlin, purlin_bolts, purlin_weld;
		each_bar("purlin", [&](const Frame3D::Bar& bar, const RoofModel::Place& place, const Forces& f, int)
		{
			// the moment in the middle of the span from the shear force at its end
			const SteelSection& s = steelSection(r.purlins[place.line].section);
			const double W = s.b * s.h * s.h / 4 - (s.b - 2 * s.tf) * std::pow(s.h - 2 * s.tf, 2) / 4, M = std::abs(f.Vz) * bar.length / 4, lever = 75, height = 2 * purlinPlate(s.h);
			auto basis = [&] { return r.purlins[place.line].section + fmt(", span %.1f m, ", bar.length) + text(f); };
			collect(M * 1e6 / W / 355 + std::abs(f.N) * 1000 / s.A / 355, purlin, [&] { return basis() + fmt(", M = %.0f kNm", M); });
			collect(std::hypot(std::abs(f.N) / 2 + std::abs(f.Vz) * 35 / (2 * purlinBolt(s.h)), f.Vz / 2) / std::min(Bolt(12, "8.8").shear, bearing(12, s.tw, 35)), purlin_bolts, basis);
			collect(throatFor((std::abs(f.N) * 1000 / height + 6000 * std::abs(f.Vz) * lever / (height * height)) / 2, std::abs(f.Vz) * 1000 / height / 2), purlin_weld, basis);
		});
		check("Restaurant", "purlins", "hinged at both ends", purlin);
		check("Restaurant", "joint: purlins", "2 M12 8.8 in a plate 8 mm", purlin_bolts);
		fillet("purlin fin", "plate for a purlin to the web of a rib", purlin_weld, 10, 8);

		// ends of the ribs at the edge beam. Its web cannot carry a moment, so the bolts carry it
		Peak end_bolts, end_plate, end_weld;
		for (size_t b = 0; b < roof.places.size(); ++b)
		{
			for (const RoofSteel::End& end : r.ends)
			{
				const RoofModel::Place& place = roof.places[b];
				if (roof.frame.bars()[b].group != "rib" || place.line != end.line || (place.from != end.at && place.to != end.at)) { continue; }
				for (const auto& c : cases)
				{
					const Forces f = roof.frame.forces(static_cast<int>(b), place.from == end.at ? 0 : 1, c);
					const double lever = ribToEdge(end) + FIN_BOLT + 30, M = std::abs(f.Vz) * lever, polar = 6 * 30 * 30 + 4 * 50 * 50;
					auto basis = [&] { return text(f) + fmt(", lever %.0f mm", lever); };
					collect(std::hypot(std::abs(f.N) / 6 + M * 50 / polar, std::abs(f.Vz) / 6 + M * 30 / polar) / std::min(Bolt(16, "8.8").shear, bearing(16, 10, 35)), end_bolts, basis);
					collect((M * 1000 / (12 * 160 * 160 / 4.0) + std::abs(f.N) * 1000 / (12 * 160)) / 355, end_plate, basis);
					collect(throatFor((std::abs(f.N) * 1000 / 160 + 1500 * M / (160 * 160)) / 2, std::abs(f.Vz) * 1000 / 160 / 2), end_weld, basis);		// a quarter of the moment, if the edge beam is held against torsion
				}
			}
		}
		check("Restaurant", "joint: ribs and edge beam", "6 M16 8.8", end_bolts);
		check("Restaurant", "plate between a rib and the edge beam", "FL 160x12", end_plate);
		fillet("roof edge fin", "plate for a rib to the web of the edge beam", end_weld, 12, 8);

		// columns, fixed between the floor and the footing
		Peak column, foot_weld, head_weld, foot_bolts;
		const Section tube("CHS200x10");
		for (const char* group : { "column", "column low" })
		{
			each_bar(group, [&](const Frame3D::Bar& bar, const RoofModel::Place&, const Forces& f, int end)
			{
				auto basis = [&] { return text(f); };
				const double V = std::hypot(f.Vy, f.Vz);
				collect(tube.use(f, 2 * 4.4), column, basis);
				if (bar.group == "column low" && end == 0)
				{
					collect(throatFor(std::max(0.0, f.N) * 1000 / (PI * 200), V * 1000 / (PI * 100)), foot_weld, [&] { return fmt("N = %.0f kN, V = %.0f kN", f.N, V); });
					collect(V / 4 / Bolt(16, "8.8").shear + std::max(0.0, f.N) / 4 / Bolt(16, "8.8").tension, foot_bolts, [&] { return fmt("N = %.0f kN, V = %.0f kN", f.N, V); });
				}
				if (bar.group == "column" && end == 1) { collect(throatFor(std::abs(f.N) * 1000 / (PI * 200), V * 1000 / (PI * 100)), head_weld, [&] { return fmt("N = %.0f kN, V = %.0f kN", f.N, V); }); }
			});
		}
		check("Restaurant", "columns", "CHS200x10, held by the floor and the footing", column);
		check("Restaurant", "feet of the columns", "4 anchors M16 8.8", foot_bolts);
		fillet("roof column foot", "column of the restaurant to its foot", foot_weld, 20, 10);
		fillet("roof column head", "column of the restaurant to its head", head_weld, 15, 10);

		// feet of the ribs
		Peak rib_foot, shoe, studs, edge_plate, post_weld;
		for (int i = 0; i < RIBS; ++i)
		{
			for (const auto& c : cases)
			{
				const Vec3 R = roof.frame.reaction(roof.feet[i], c);
				const double V = std::abs(R.z), H = std::hypot(R.x, R.y);
				auto basis = [&] { return fmt("V = %.0f kN, H = %.0f kN", V, H); };
				collect(throatFor(H * 1000 / 900, V * 1000 / 292), rib_foot, basis);
				if (onPosts(i))
				{
					collect(std::hypot(V, H) / 4 / Bolt(16, "8.8").shear, studs, basis);
					collect(V * 1.09 / 4 * 1e6 / (10 * 311 * 311 / 6.0) / 355, edge_plate, basis);
					collect(throatFor(V * 1000 / 230, H * 1000 / 230), post_weld, basis);
				}
				else { collect(throatFor((H * 1000 / 60 + V * 1000 * 36 * 6 / 3600) / 4, V * 1000 / 60 / 4), shoe, basis); }		// two plates, the floor carries the load at a distance of 36 mm
			}
		}
		check("Restaurant", "feet of the ribs above the basement", "4 studs M16 8.8", studs);
		check("Restaurant", "folded plate at the edge of the floor", "311x70x10, span 1.09 m", edge_plate);
		fillet("rib foot", "foot of a rib to its end plate", rib_foot, 12, 10);
		fillet("rib shoe", "gusset plates at the foot of a rib", shoe, 15, 10);
		fillet("facade post", "post behind the glass of the basement", post_weld, 12, 5);
	}

	void Designer::smallStructures()
	{
		// stairs to the basement, 5 kN/m2. Each string carries one half of the stair, 1 m wide
		const double q = (1.35 * 0.6 + 1.5 * 5) * 0.5, span = 4.05, V = q * span / 2, M = q * span * span / 8;
		const std::string basis = fmt("q = %.1f kN/m, span %.2f m", q, span);
		check("Restaurant", "strings of the stairs to the basement", "FL 270x10; " + basis, M * 1e6 / (10 * 224 * 224 / 6.0) / 355);
		check("Restaurant", "head of a string", "2 M12 8.8; " + fmt("V = %.0f kN, lever 67 mm", V), std::hypot(V / 2, V * 67 / 100) / Bolt(12, "8.8").shear);
		fillet("string head", "string of a stair to its head", { throatFor(6 * V * 1000 * 67 / (168 * 168) / 2, V * 1000 / 168 / 2), fmt("V = %.0f kN, lever 67 mm", V) }, 10, 10);
		fillet("string foot", "string of a stair to its foot", { throatFor(V * 1000 / 190 / 2, 0), fmt("N = %.0f kN", V) }, 10, 10);
		const double wheel = 1.5 * 2;		// a single load at the edge of a tread
		fillet("tread support", "support of a tread to the string", { throatFor(wheel * 1000 * 28 / 8 / 200, wheel * 1000 / 200 / 2), fmt("F = %.0f kN, lever 28 mm", wheel) }, 10, 8);
		const double H = 1.5 * 1.0 * 1.4;	// of the handrail on one bracket
		const std::string rail = fmt("F = %.1f kN on the handrail", H);
		fillet("handrail bracket", "handrail to its bracket", { throatFor(H * 1000 / 31 / 2 * 1.5, 0, WELD_STAINLESS), rail }, 8, 4.5, WeldDesign::FILLET, true);
		fillet("handrail plate", "bracket of the handrail to the plate at the wall", { throatFor(6 * H * 1000 * 61 / (44 * 44) / 2 + H * 1000 / 44 / 2, 0, WELD_STAINLESS), rail }, 8, 8, WeldDesign::FILLET, true);

		// terrace: a post carries 2.4 x 2.1 m, and a tenth of the load as a horizontal force
		const double N = (1.35 * 0.8 + 1.5 * 5) * 2.4 * 2.1, across = 0.1 * N, moment = across * 0.145;
		const std::string post = fmt("N = %.0f kN, H = %.1f kN", -N, across);
		check("Terrace", "posts of the terrace", "SHS100x5; " + post, N * 1000 / 1900 / 355 + moment * 1e6 / 57000 / 355);
		check("Terrace", "feet of the posts", "2 anchors M12 8.8; " + post, across / 2 / Bolt(12, "8.8").shear);
		fillet("terrace post", "post of the terrace to its plates", { throatFor(N * 1000 / 400 + moment * 1e6 / (100 * 100 + 100 * 100 / 3.0), across * 1000 / 200), post }, 10, 5);
	}

	void Designer::report()
	{
		std::ostringstream s;
		s << "# Hamburg Tower: structural design\n\n";
		s << "Preliminary design of the steel structure according to the Eurocodes. This report is written by the program that creates the IFC model, from the same dimensions, and the model takes the throats of its welds from here. ";
		s << "It shows that the sections, the joints and the welds of the model are reasonable. It does not replace the structural analysis and the independent check that a building permit requires.\n\n";

		s << "## 1 Loads and analysis\n\n";
		s << "- Standards: EN 1990, EN 1993-1-1, EN 1993-1-8, for stainless steel EN 1993-1-4. Execution class EXC3 (EN 1090-2)\n";
		s << "- Steel S355, handrails and hull of stainless steel 1.4401, bolts 8.8, 10.9 and A4-70\n";
		s << fmt("- Tower: linear elastic analysis as a frame in space with %zu nodes and %zu bars, with an initial inclination of 1/200. %zu combinations of the loads, wind from 8 directions\n", model.frame.nodes(), model.frame.bars().size(), combos.size());
		s << "- Restaurant: the same for the ribs, beams, purlins and columns below the shell\n";
		s << "- The loads are those of the analysis of 2005 (DIN 1055)\n\n";
		s << "| Load | Characteristic value |\n|---|---|\n";
		s << fmt("| Floors, stairs | dead load %.1f kN/m2 in addition to the steel, imposed load %.1f kN/m2 |\n", FLOOR, CROWD);
		s << fmt("| Snow | %.2f kN/m2 |\n", SNOW_LOAD);
		s << fmt("| Hull, along the stringers | weight %.1f, ice %.1f, tension %.1f kN/m |\n", MESH_WEIGHT, MESH_ICE, MESH_TENSION);
		s << fmt("| Wind on the tower | %.1f kN/m2 up to 8 m, %.1f up to 20 m, %.1f above, on a width of %.2f m (with the force coefficient), %.1f kN on the platform |\n", windPressure(5), windPressure(15), windPressure(40), WIND_WIDTH, WIND_PLATFORM);
		s << fmt("| Lifts | %.0f kN at the head of the shaft |\n", LIFTS);
		s << "| Shell of the restaurant | dead load 1.0 kN/m2, wind 0.5 kN/m2 |\n";
		s << "| Railings | 1.0 kN/m at the handrail |\n";
		s << "| Stairs to the basement, terrace | imposed load 5.0 kN/m2 |\n\n";
		s << "Sums of the characteristic loads on the tower: ";
		for (int i = 0; i < VERTICAL; ++i) { s << fmt("%s %.0f kN, ", LOAD_NAMES[i], -model.frame.sumOfLoads(i).z); }
		s << fmt("%s %.0f kN.\n", LOAD_NAMES[VERTICAL], model.frame.sumOfLoads(WIND_X).x);
		std::vector<double> wind(LOADS, 0.0);
		wind[WIND_X] = 1;
		double most = 0, level = 0;
		for (size_t i = 0; i < model.frame.nodes(); ++i)
		{
			const Vec3 u = model.frame.displacement(static_cast<int>(i), wind);
			if (std::hypot(u.x, u.y) > most) { most = std::hypot(u.x, u.y); level = model.frame.point(static_cast<int>(i)).z; }
		}
		s << fmt("The characteristic wind moves the top of the tower by %.0f mm, that is 1/%.0f of its height.\n", most, level / most);

		std::vector<std::string> names;
		for (const DesignCheck& c : d.checks) { if (std::find(names.begin(), names.end(), c.group) == names.end()) { names.push_back(c.group); } }
		int chapter = 1;
		for (const std::string& group : names)
		{
			s << fmt("\n## %d %s\n\n| Part | Design values | Utilisation |\n|---|---|---|\n", ++chapter, group.c_str());
			for (const DesignCheck& c : d.checks) { if (c.group == group) { s << fmt("| %s | %s | %.2f |\n", c.name.c_str(), c.detail.c_str(), c.utilisation); } }
		}
		s << fmt("\n## %d Welds of the workshop\n\n", ++chapter);
		s << "All welds are made in the workshop, the pieces are bolted together on the site. Only the segments of the skin of the shell are welded there.\n";
		s << "Fillet welds: directional method, EN 1993-1-8, 4.5.3.2. The throat is at least 3 mm and at least the square root of the thicker plate minus 0.5 mm. Butt welds have full penetration and are as strong as the thinner part.\n\n";
		s << "| Joint | Weld | Needed [mm] | Design values | Utilisation |\n|---|---|---|---|---|\n";
		for (const auto& [key, w] : d.welds) { s << fmt("| %s | %s | %.1f | %s | %.2f |\n", w.joint.c_str(), w.text().c_str(), w.required, w.basis.c_str(), w.utilisation); }
		s << fmt("\n## %d Not covered\n\n", ++chapter);
		s << "- Second order effects of the whole tower, vibrations by wind and visitors, fatigue, fire, earthquake\n";
		s << "- Local bending of plates and flanges beside the welds and bolts, where it is not listed above\n";
		s << "- Wire mesh of the hull with its clamps, glass, timber parts and their screws\n";
		s << "- Foundation, ground and settlement, anchors in the concrete, reinforcement\n";
		s << "- States during the assembly\n";
		d.report = s.str();
	}

	TowerDesign Designer::run()
	{
		for (size_t b = 0; b < model.frame.bars().size(); ++b) { groups[model.frame.bars()[b].group].push_back(static_cast<int>(b)); }
		columns();
		lattice();
		ring();
		stair();
		platform();
		shaft();
		railing();
		openStair();
		hull();
		restaurant();
		smallStructures();
		report();
		return d;
	}
}

TowerDesign designTower() { return Designer().run(); }
