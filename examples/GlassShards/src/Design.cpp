#include "Design.h"

#include <algorithm>
#include <sstream>

#include "GlassShards.h"

// Units in this file: kN, m, and N/mm2 for stresses

namespace
{
	const double FACADE = 1.0;			// kN/m2: triple glazing with frame and blind
	const double SNOW = 0.68;			// kN/m2: 0.8 x 0.85 (zone 2, 110 m above sea level)
	const double STEEL = 0.55;			// kN/m2: beams and connections
	const double GARDEN = 5.5;			// kN/m2: soil and plants in the beds
	const double TERRACE = 4.0;			// kN/m2: insulation, paving and planters
	const double PARAPET = 1.5;			// kN/m
	const double CORE_REBAR = 0.012;	// vertical reinforcement of the outer walls of the core in the lower storeys

	class Design : public FrameDesign
	{
	public:
		explicit Design(GlassShards& shards) : FrameDesign(shards, false, L2), t(shards) { tips_of_girders = true; }
		DesignResult run();

	private:
		static const Shard& shardAt(double y) { return y < 5000 ? NORTH_SHARD : y > 30800 ? SOUTH_SHARD : MIDDLE; }
		double edgeShare(int level, double x, double y) const;
		Load load(int level, double x, double y) const override;
		double facadeWeight(int level, double x, double y) const;
		double facade(int level, double x, double y) const override;
		double spacing(int level, double line, double side) const override;
		double moreRebars(int level) const override { return level == PLANT ? 8.0 : 0; }		// 4 x 16 mm
		double coreTie(int level, double line) const override { return level == PLANT && line >= 15000 && line <= 30000 ? 4 * bolt(36, false) : 0; }
		double tipLoad(int level, const FrameBeam& beam, bool end) const override;
		std::vector<std::pair<double, Action> > pointLoads(int level, bool along_x, double line, bool first_tip) const override;
		double webOpening(bool along_x, double line, double at) const override;
		std::vector<double> tipsAlong(int level, const Pt& a, const Pt& b) const;
		void edgeBeams();
		void columns();
		void slabs();
		void stability();
		void foundation();
		void outsideStair();
		void regulations();

		GlassShards& t;
		std::vector<double> column_force;			// at the foot, design value
		double column_g = 0, column_q = 0, core_g = 0, core_q = 0, core_walls = 0;		// characteristic values above the basement, weight of the walls of the core
		double overturning = 0;						// MNm at the ground floor, characteristic value
	};
}

Load Design::load(int level, double x, double y) const
{
	const Shard& s = shardAt(y);
	const double floor = SLAB_WEIGHT + STEEL;
	const bool wing = x > REAR && ((level == WING_N_ROOF && y < 5000) || (level == WING_S_ROOF && y > 30800));
	if (level == NORTH_SHARD.top && s.top == level)
	{
		return { floor + 0.7 + (std::any_of(gardenBeds().begin(), gardenBeds().end(), [&](const Polygon& bed) { return contains(bed, x, y); }) ? GARDEN : 2.0), 5.0 };
	}
	if (wing || (level == SOUTH_SHARD.top && s.top == level)) { return { floor + 0.7 + TERRACE, 5.0 }; }
	if (level == ROOF) { return { floor + 0.7 + 1.2, 1.0 }; }		// gravel and solar modules, maintenance or snow
	if (level == PLANT) { return x > CORE_1.x0 ? Load{ floor + 1.6, x > CORE_1.x1 ? 7.5 : 5.0 } : Load{ floor + FINISHES, 5.0 }; }		// the machines stand behind the core
	const bool bridge = y > NORTH_SHARD.outline[0].y && (y < lowerEdge(x) || (y > upperEdge(x) && y < SOUTH_SHARD.outline[0].y));
	return { floor + FINISHES, level == L2 || bridge ? 5.0 : 3.8 };		// offices 3.0 with light partitions 0.8, places of assembly and escape ways 5.0
}

double Design::facadeWeight(int level, double x, double y) const
{
	const Shard& s = shardAt(y);
	if (x > REAR + 100 && ((level == WING_N_ROOF && y < 5000) || (level == WING_S_ROOF && y > 30800))) { return PARAPET; }
	if (level == s.top) { return PARAPET; }
	return FACADE * storeyHeight(level) / 1000;
}

// Along the secondary beams next to an edge of the floor. At the slanting edges it stands on the edge beams, they take it to the ends of the beams: see tipLoad()
double Design::facade(int level, double x, double y) const
{
	auto edges = [&](double at) { std::vector<double> d; for (const auto& s : t.floorLine(level, false, at)) { d.push_back(std::abs(s.first - y)); d.push_back(std::abs(s.second - y)); } return d.empty() ? 0.0 : *std::min_element(d.begin(), d.end()); };
	return std::abs(edges(x - 100) - edges(x + 100)) > 1 ? 0 : facadeWeight(level, x, y);
}

double Design::spacing(int level, double line, double side) const
{
	double result = 0;
	for (const Plate& p : plates(level))
	{
		for (double at : { 0.0, 33000.0 })		// west and east of the core
		{
			auto active = [&](const BeamLine& b) { return at > b.x0 && at < b.x1; };
			double next = 1e9;
			bool found = false;
			for (const BeamLine& b : p.secondaries)
			{
				if (!active(b)) { continue; }
				if (b.y == line) { found = true; }
				else if ((b.y - line) * side > 0) { next = std::min(next, std::abs(b.y - line)); }
			}
			if (found && next < 1e9) { result = std::max(result, next); }
		}
	}
	return result > 0 ? result : 3000;
}

// Ends of beams that carry the edge beam from a to b: distances from a
std::vector<double> Design::tipsAlong(int level, const Pt& a, const Pt& b) const
{
	const double l = std::hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / l, dy = (b.y - a.y) / l;
	std::vector<double> at;
	for (const FrameBeam& beam : t.beams)
	{
		if (beam.level != level) { continue; }
		for (int end = 0; end < 2; ++end)
		{
			if ((end ? beam.end : beam.start) != BeamEnd::TIP) { continue; }
			const double v = end ? beam.to : beam.from, x = beam.along_x ? v : beam.line, y = beam.along_x ? beam.line : v, s = (x - a.x) * dx + (y - a.y) * dy, d = std::abs((x - a.x) * dy - (y - a.y) * dx);
			if (d < 700 && s > 0 && s < l && std::none_of(edge_reactions.begin(), edge_reactions.end(), [&](const EdgeReaction& r) { return r.level == level && std::hypot(r.x - x, r.y - y) < 1; })) { at.push_back(s); }
		}
	}
	std::sort(at.begin(), at.end());
	return at;
}

// Length of the facade that this end of a beam carries, in m
double Design::edgeShare(int level, double x, double y) const
{
	double length = 0;
	for (const Polygon& p : t.floorEdges(level))
	{
		for (size_t i = 0; i < p.size(); ++i)
		{
			const Pt &a = p[i], &b = p[(i + 1) % p.size()];
			const double l = std::hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / l, dy = (b.y - a.y) / l, s = (x - a.x) * dx + (y - a.y) * dy, d = std::abs((x - a.x) * dy - (y - a.y) * dx);
			if (d > 700 || s < 0 || s > l || std::abs(dy) < 0.01) { continue; }		// along x, the outermost secondary beam carries the facade
			double before = 2 * s, after = 2 * (l - s);
			for (double q : tipsAlong(level, a, b)) { if (q < s - 1) { before = std::min(before, s - q); } if (q > s + 1) { after = std::min(after, q - s); } }
			length += (before + after) / 2000;
		}
	}
	return length;
}

double Design::tipLoad(int level, const FrameBeam& beam, bool end) const
{
	const double v = end ? beam.to : beam.from, x = beam.along_x ? v : beam.line, y = beam.along_x ? beam.line : v;
	return edgeShare(level, x, y) * facadeWeight(level, x, y);
}

std::vector<std::pair<double, Action> > Design::pointLoads(int level, bool along_x, double line, bool) const
{
	// the upper end of the main stair hangs on the girder
	if (level == L2 && !along_x && line == 7500) { return { { 18000, { 25, 40 } } }; }
	// the rear side of the outer shards stands on the roofs of the wings
	if (along_x && ((level == WING_N_ROOF && line < 600) || (level == WING_S_ROOF && line > SOUTH_SHARD.outline[0].y && line < WING_S[3].y))) { return { { REAR, { 2.7 * FACADE * STOREY / 1000, 0 } } }; }
	return {};
}

double Design::webOpening(bool along_x, double line, double at) const
{
	for (int level : { L2, L3, L8 }) { for (const DuctOpening& o : ductOpenings(level)) { if (o.along_x == along_x && o.line == line && std::abs(o.at - at) < 400) { return WEB_OPENING; } } }
	return 0;
}

// The edge beams span between the ends of the beams along the slanting edges
void Design::edgeBeams()
{
	std::map<std::string, Worst> worst;
	const double I = (0.1 * std::pow(0.3, 3) - 0.084 * std::pow(0.284, 3)) / 12, W_pl = (0.1 * std::pow(0.3, 2) - 0.084 * std::pow(0.284, 2)) / 4, M_Rd = W_pl * FY * 1000;
	for (int level = L2; level <= MIDDLE.top; ++level)
	{
		const std::vector<Plate> all = plates(level);
		for (const Polygon& p : t.floorEdges(level))
		{
			for (size_t i = 0; i < p.size(); ++i)
			{
				const Pt &a = p[i], &b = p[(i + 1) % p.size()];
				const double l = std::hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / l, dy = (b.y - a.y) / l;
				if (std::abs(dy) < 0.01) { continue; }		// the slab cantilevers over the outermost beam
				const std::vector<double> at = tipsAlong(level, a, b);
				for (size_t k = 0; k + 1 < at.size(); ++k)
				{
					const double span = (at[k + 1] - at[k]) / 1000, x = a.x + dx * (at[k] + at[k + 1]) / 2, y = a.y + dy * (at[k] + at[k + 1]) / 2;
					// half of the slab up to the next secondary beam
					double next = 3000;
					for (const Plate& plate : all) { for (const BeamLine& line : plate.secondaries) { if (x > line.x0 && x < line.x1 && (line.y - y) * dx > 0) { next = std::min(next, std::abs(line.y - y)); } } }
					if (std::abs(dx) < 0.01) { next = 0; }		// the ribs of the deck are parallel to this edge
					const Load area_load = load(level, x - dy * 500, y + dx * 500);
					const double strip = next / 2000 + 0.25, g = facadeWeight(level, x, y) + strip * area_load.g + 0.5, q = strip * area_load.q, w = G_FACTOR * g + Q_FACTOR * q;
					double M = w * span * span / 10, f = 3 * (q + 0.3 * g) * std::pow(span, 4) / (384 * E_STEEL * I);
					std::string more;
					for (const EdgeReaction& r : edge_reactions)
					{
						const double s = ((r.x - a.x) * dx + (r.y - a.y) * dy), d = std::abs((r.x - a.x) * dy - (r.y - a.y) * dx);
						if (r.level != level || d > 700 || s < at[k] || s > at[k + 1]) { continue; }
						const double u = (s - at[k]) / 1000, v = span - u, P = r.action.design();
						M += 0.8 * P * u * v / span;
						f += 0.6 * (r.action.q + 0.3 * r.action.g) * 1.0 * std::pow(span, 3) / (48 * E_STEEL * I);
						more = fmt(", %.0f kN from the beam y = %.1f m", P, r.y / 1000);
					}
					const std::string where = fmt("floor %s, span %.2f m at x = %.1f m, y = %.1f m", t.levelName(level).c_str(), span, x / 1000, y / 1000);
					worst["RHS 300x100x8: bending"].add(M / M_Rd, where + fmt(": w_Ed = %.1f kN/m%s, M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm", w, more.c_str(), M, M_Rd));
					worst["RHS 300x100x8: deflection"].add(f / (span / 300), where + fmt(": %.1f mm, limit l / 300 = %.1f mm", f * 1000, span * 1000 / 300));
				}
			}
		}
	}
	for (const auto& [name, w] : worst) { check("Edge beams", name, w); }
}

void Design::columns()
{
	column_force.assign(t.columns.size(), 0);
	std::map<std::string, Worst> worst;
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		double g = 0, q = 0;
		int floors = 0;
		for (int level = c.to - 1; level >= c.from; --level)
		{
			const Tube size = t.columnSize(c, level);
			const double d = size.diameter / 1000, di = d - 2 * size.thickness / 1000, Aa = PI / 4 * (d * d - di * di), Ac = PI / 4 * di * di, As = 0.015 * Ac, L = storeyHeight(level) / 1000;
			g += column_loads[i][level + 1].g + (Aa * 7850 + Ac * 2500) * 9.81e-3 * L;
			q += column_loads[i][level + 1].q;
			++floors;
			const double reduction = floors > 2 ? 0.7 + 0.6 / floors : 1, N = G_FACTOR * g + Q_FACTOR * reduction * q;
			// composite column, EN 1994-1-1 6.7.3, buckling curve a
			const double fcd = 50 / 1.5, N_pl = (Aa * FY + Ac * fcd + As * FYD_REBAR) * 1000, N_plk = (Aa * FY + Ac * 50 + As * 500) * 1000;
			const double EI = E_STEEL * PI / 64 * (std::pow(d, 4) - std::pow(di, 4)) + 0.6 * 3.7e7 / 1.8 * PI / 64 * std::pow(di, 4), N_cr = PI * PI * EI / (L * L), X = chi(std::sqrt(N_plk / N_cr), 0.21);
			// bending from the beams on one side only: half of the variable load of the floor with a lever arm of half the diameter and the ring, and from cantilevers that are not equal
			const double M = 0.5 * Q_FACTOR * column_loads[i][level + 1].q * (d / 2 + 0.15) + N * L / 300 + 0.5 * std::max(column_moments[{ i, level }], column_moments[{ i, level + 1 }]);
			const double W = (std::pow(d, 3) - std::pow(di, 3)) / 6, M_pl = W * FY * 1000 + 0.5 * std::pow(di, 3) / 12 * fcd * 1000;
			const double u = std::max(N / (X * N_pl), N / N_pl + M / (0.9 * M_pl) * 0.8);
			worst[fmt("CHS %gx%g", size.diameter, size.thickness)].add(u, fmt("column %s on floor %s: N_Ed = %.0f kN, N_b,Rd = %.0f kN, M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm, L = %.2f m", c.axis.c_str(), t.levelName(level).c_str(), N, X * N_pl, M, M_pl, L));
			column_force[i] = N;
		}
		column_g += g;
		column_q += q;
	}
	for (const auto& [name, w] : worst) { check("Columns", name + ", filled with C50/60", w); }

	const size_t most = std::max_element(column_force.begin(), column_force.end()) - column_force.begin();
	const double N = column_force[most], w = (t.columnSize(t.columns[most], L1).diameter + 260) / 1000;
	const double joint = 2 * 0.85 * 35 / 1.5 * 1000 * w * w * 0.9;		// the slab of C35/45 is confined by the concrete around it
	check("Columns", fmt("Base plate %.0f x %.0f x 50", w * 1000, w * 1000), fmt("column %s: N_Ed = %.0f kN, bearing on the slab C35/45 with partial area loading %.0f kN", t.columns[most].axis.c_str(), N, joint), N / joint);
	const double b = BASEMENT_COLUMN / 1000, Nb = N + 2 * (1.35 * (10 + 2) * 81 + 1.5 * 5 * 81 * 0.7) + 1.35 * 25 * b * b * 8, Rd = (b * b * 0.85 * 50 / 1.5 + 24 * PI / 4 * 0.032 * 0.032 * FYD_REBAR) * 1000 * 0.95;
	check("Columns", fmt("Concrete column %.0fx%.0f in the basements", BASEMENT_COLUMN, BASEMENT_COLUMN), fmt("N_Ed = %.0f kN with the floors of B1 and L1, N_Rd = %.0f kN (C50/60, 24 bars 32 mm, 5 %% for the second order effects)", Nb, Rd), Nb / Rd);
	for (size_t i = 0; i < t.columns.size(); ++i) { if (contains(BASEMENT, t.columns[i].x, t.columns[i].y)) { column_force[i] += Nb - N; } }
}

void Design::slabs()
{
	const double p = 1.35 * (SLAB_WEIGHT + FINISHES) + 1.5 * 5.0, l = 3.0, M = p * l * l / 10, As = 1.2e-3, x = As * 320 / SLAB_FCD, M_Rd = As * 320e3 * (0.150 - 0.030 - x / 2);
	check("Slabs", "Composite slab 150 mm, span 3.0 m", fmt("m_Ed = %.1f kNm/m with 5 kN/m2, m_Rd = %.1f kNm/m (deck 1200 mm2/m as reinforcement)", M, M_Rd), M / M_Rd);
	const double p2 = 1.35 * (SLAB_WEIGHT + 0.7 + GARDEN) + 1.5 * 5.0, M2 = p2 * l * l / 10, As2 = 1.7e-3, M2_Rd = As2 * 320e3 * (0.150 - 0.030 - As2 * 320 / SLAB_FCD / 2);
	check("Slabs", "Composite slab below the garden", fmt("m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m (deck and rebars in the ribs, 1700 mm2/m)", M2, M2_Rd), M2 / M2_Rd);
	check("Slabs", "Composite slab, slenderness", "l / d = 25, limit 32 for a continuous slab", 3000 / 120.0 / 32);
	const double wet = 1.35 * 2.9 + 1.5 * 0.75, Mw = wet * 9 / 10, Mw_Rd = 1.0 * 25e-6 * 320e3;
	check("Slabs", "Steel deck 60 mm while the concrete is placed, without props", fmt("m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m", Mw, Mw_Rd), Mw / Mw_Rd);
	const double edge = (FRONT_1 - FRONT_0) / 2000 - SLAB_EDGE / 1000, Me = p * edge * edge / 2 + 1.35 * FACADE * 4.05 * edge, Me_Rd = 7.7e-4 * 435e3 * 0.9 * 0.115;
	check("Slabs", "Slab edge of the bridges and in front of the outermost beams", fmt("cantilever %.2f m: m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m (10 mm at 100 mm at the top)", edge, Me, Me_Rd), Me / Me_Rd);
	const double e_d = 1.35 * (10 + 2.5) + 1.5 * 5, d = 0.34, A = 9.0 * 9.0, V = e_d * A, u1 = 4 * BASEMENT_COLUMN / 1000 + 4 * PI * d, v = 1.1 * V / (u1 * d) / 1000, v_c = 0.12 * (1 + std::sqrt(0.2 / d)) * std::cbrt(100 * 0.012 * 35);
	check("Slabs", "Flat slab 400 mm above the basement, punching", fmt("V_Ed = %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", V, v, 1.4 * v_c), v / (1.4 * v_c));
	const double Ms = 0.21 * e_d * A, As_top = Ms / (0.9 * d * FYD_REBAR) * 10;
	check("Slabs", "Flat slab 400 mm, bending over the column", fmt("m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 25 mm at 100 mm = 49.1 cm2/m", Ms, As_top), As_top / 49.1);
}

void Design::stability()
{
	// wind zone 2, inland, EN 1991-1-4 with the German annex, building higher than 50 m
	auto pressure = [](double z) { const double qb = 0.39; return z <= 7 ? 1.5 * qb : z <= 50 ? 1.7 * qb * std::pow(z / 10, 0.37) : 2.1 * qb * std::pow(z / 10, 0.24); };
	const double cf = 1.35;		// sharp edges, slenderness 2
	struct Wall { double x0, y0, x1, y1; };
	const std::vector<Wall> walls = { { 13.3, 13.1, 13.7, 22.9 }, { 31.3, 13.1, 31.7, 22.9 }, { 13.7, 13.1, 19.65, 13.7 }, { 22.05, 13.1, 31.3, 13.7 }, { 13.7, 22.3, 19.65, 22.9 }, { 22.05, 22.3, 31.3, 22.9 }, { 16.45, 13.7, 16.7, 22.3 }, { 19, 13.7, 19.25, 22.3 }, { 22.45, 13.7, 22.7, 22.3 }, { 25, 13.7, 25.25, 22.3 }, { 28, 13.7, 28.25, 22.3 } };
	struct { double A = 0, Ix = 0, Iy = 0, x = 0, y = 0; } s;
	for (const Wall& w : walls) { const double part = (w.x1 - w.x0) * (w.y1 - w.y0); s.A += part; s.x += part * (w.x0 + w.x1) / 2; s.y += part * (w.y0 + w.y1) / 2; }
	s.x /= s.A; s.y /= s.A;
	for (const Wall& w : walls) { const double dx = w.x1 - w.x0, dy = w.y1 - w.y0, part = dx * dy, cx = (w.x0 + w.x1) / 2 - s.x, cy = (w.y0 + w.y1) / 2 - s.y; s.Ix += dx * dy * dy * dy / 12 + part * cy * cy; s.Iy += dy * dx * dx * dx / 12 + part * cx * cx; }
	s.Ix *= 0.9; s.Iy *= 0.8;		// doors in every storey, the lintels are more than 1.2 m high
	const double H = (floorLevel(PLANT) + CORE_TOP) / 1000, E = 3.8e7 * 0.7, G = E / 2.4;		// partly cracked
	const double J = 0.35 * 4 * std::pow(18.0 * 9.2, 2) / (2 * 18.0 / 0.6 + 2 * 9.2 / 0.4);		// closed box, with the soft rows of doors in the north and in the south
	struct Direction { const char* name; double F = 0, M = 0, T = 0, top = 0, twist = 0; } y_wind = { "wind on the long sides (y)" }, x_wind = { "wind on the sharp edges and the rear sides (x)" };
	double vertical = 0;
	struct { double F = 0; int level = 0; } worst[2];		// wind on an outer shard at one floor
	for (int level = MIDDLE.top; level >= L2; --level)
	{
		const double z = floorLevel(level) / 1000, below = storeyHeight(level - 1) / 2000;
		const Rect m = bounds(MIDDLE.outline), n = bounds(NORTH_SHARD.outline), o = bounds(SOUTH_SHARD.outline);
		auto high = [&](const Shard& shard) { return level > shard.top ? 0 : below + (level == shard.top ? 1.15 : storeyHeight(level) / 2000); };
		const double b = (m.x1 - m.x0) / 1000, qp = pressure(std::max(z + high(MIDDLE) / 2, b)), tilt = 1.0 / 400 * area[level] * 9.0;		// the columns are not exactly vertical
		const double Fy = cf * qp * high(MIDDLE) * b + tilt;		// the middle shard is as long as all shards together
		double Fx = 0, moment = 0;
		for (const auto& [shard, box] : { std::make_pair(&MIDDLE, m), std::make_pair(&NORTH_SHARD, n), std::make_pair(&SOUTH_SHARD, o) })
		{
			const double F = cf * qp * high(*shard) * (box.y1 - box.y0) / 1000;
			Fx += F;
			moment += F * (box.y0 + box.y1) / 2000;
			const int k = shard == &NORTH_SHARD ? 0 : 1;
			if (shard != &MIDDLE && cf * qp * high(*shard) > worst[k].F) { worst[k] = { cf * qp * high(*shard), level }; }
		}
		const double Ty = Fy * (std::abs((m.x0 + m.x1) / 2000 - s.x) + 0.1 * b), Tx = Fx * (std::abs(moment / Fx - s.y) + 2.5);
		Fx += tilt;
		for (const auto& [d, F, T, I] : { std::make_tuple(&y_wind, Fy, Ty, s.Ix), std::make_tuple(&x_wind, Fx, Tx, s.Iy) })
		{
			d->F += F;
			d->M += F * z;
			d->T += T;
			d->top += F * z * z * (3 * H - z) / (6 * E * I);
			d->twist += T * z / (G * J);
		}
		core_walls += 25 * s.A * (level > PLANT ? 0 : level == PLANT ? CORE_TOP / 1000 : storeyHeight(level) / 1000);
		vertical += core_loads[level].g + 60 * 5.0;		// stairs, lobby and landings: 60 m2
		core_g += core_loads[level].g;
		core_q += core_loads[level].q;
	}
	core_walls += 25 * s.A * 6.0;
	vertical += core_walls;
	overturning = y_wind.M / 1000;
	const double fcd = 0.85 * 60 / 1.5, tube = 2 * 18.0 * 9.2 * 0.4;
	for (const auto& [d, I, edge, web] : { std::make_tuple(&y_wind, s.Ix, std::max(22.9 - s.y, s.y - 13.1), 2 * 0.4 * 9.8 + 5 * 0.25 * 8.6), std::make_tuple(&x_wind, s.Iy, std::max(31.7 - s.x, s.x - 13.3), 2 * 0.6 * 15.2) })
	{
		const double bending = 1.5 * d->M * edge / I / 1000, compression = 1.35 * vertical / s.A / 1000 + bending, tension = std::max(0.0, bending - vertical / s.A / 1000);
		check("Stability", std::string("Core, ") + d->name + ", compression", fmt("M_Ed = %.0f MNm at the ground floor, N_Ed = %.0f MN, stress %.1f N/mm2, f_cd = %.1f N/mm2", 1.5 * d->M / 1000, 1.35 * vertical / 1000, compression, fcd), compression / fcd);
		check("Stability", std::string("Core, ") + d->name + ", vertical reinforcement", fmt("tension at the edge %.1f N/mm2, required %.2f %%, provided %.2f %% in the lower storeys", tension, tension / FYD_REBAR * 100, CORE_REBAR * 100), tension / FYD_REBAR / CORE_REBAR);
		const double v = 1.5 * d->F / (0.8 * web) / 1000, tau = 1.5 * d->T / tube / 1000;
		check("Stability", std::string("Core, ") + d->name + ", shear and torsion", fmt("V_Ed = %.0f kN: %.2f N/mm2, T_Ed = %.0f MNm: %.2f N/mm2 in the outer walls, limit 3.6 N/mm2 for the horizontal reinforcement 0.9 %%", 1.5 * d->F, v, 1.5 * d->T / 1000, tau), (v + tau) / 3.6);
	}
	// the sharp edge of the middle shard is 37 m away from the core
	const double arm = s.x - MIDDLE.outline[0].x / 1000, twist = y_wind.twist * arm;
	check("Stability", std::string("Displacement of the sharp edge at the top, ") + y_wind.name, fmt("%.0f mm and %.0f mm from the torsion, limit H / 500 = %.0f mm", y_wind.top * 1000, twist * 1000, H * 2), (y_wind.top + twist) / (H / 500));
	check("Stability", std::string("Displacement at the top, ") + x_wind.name, fmt("%.0f mm, limit H / 500 = %.0f mm", x_wind.top * 1000, H * 2), x_wind.top / (H / 500));
	const double all = 1.35 * (column_g + vertical) + 1.5 * (0.7 + 0.6 / (ROOF - L1)) * (column_q + core_q), limit = 0.31 * 17 / 18.6 * 3.8e7 / 1.2 * std::min(s.Ix, s.Iy) / (H * H);
	check("Stability", "Global second order effects may be neglected", fmt("F_V,Ed = %.0f MN, limit %.0f MN (EN 1992-1-1, 5.8.3.3)", all / 1000, limit / 1000), all / limit);
	// each outer shard hangs on two bridges, 15 m apart: they take the wind in their direction and across it
	const double front = 15.0, rear = 30.0, width = (FRONT_1 - FRONT_0) / 1000;
	for (const Shard* shard : { &NORTH_SHARD, &SOUTH_SHARD })
	{
		const Rect box = bounds(shard->outline);
		const auto& [f, level] = worst[shard == &NORTH_SHARD ? 0 : 1];
		const double x = (box.x0 + box.x1) / 2000, l = (box.x1 - box.x0) / 1000, N = 1.5 * f * l * std::max((rear - x) / (rear - front), 0.5), across = 1.5 * f * (box.y1 - box.y0) / 1000;
		const double gap = (shard == &NORTH_SHARD ? lowerEdge(15000) - NORTH_SHARD.outline[0].y : SOUTH_SHARD.outline[0].y - upperEdge(15000)) / 1000, y = (box.y0 + box.y1) / 2000, torsion = across * std::abs(y - (shard == &NORTH_SHARD ? NORTH_SHARD.outline[0].y : SOUTH_SHARD.outline[0].y) / 1000);
		const double V = across / 2, tie = V * gap / 2 / (0.8 * width), total = N + torsion / (rear - front), As = tie / FYD_REBAR * 10;
		check("Stability", std::string("Bridges of the ") + (shard == &NORTH_SHARD ? "northern" : "southern") + " shard, wind along the bridges", fmt("floor %s: %.0f kN in the front bridge, taken by the girder and its splices, N_Rd = %.0f kN", t.levelName(level).c_str(), total, 2 * 8 * bolt(27, true)), total / (2 * 8 * bolt(27, true)));
		check("Stability", std::string("Bridges of the ") + (shard == &NORTH_SHARD ? "northern" : "southern") + " shard, wind across the bridges", fmt("V_Ed = %.0f kN in each bridge, tie at its edges %.0f kN, required %.1f cm2, provided 4 bars 20 mm = 12.6 cm2, and v_Ed = %.2f N/mm2 in 90 mm of concrete with a mesh of 335 mm2/m, limit 1.6 N/mm2", V, tie, As, V / (width * SLAB_CONCRETE) / 1000), std::max(As / 12.6, V / (width * SLAB_CONCRETE) / 1000 / 1.6));
	}
}

// Steel stair behind the northern wing, 14 m high: escape load 5 kN/m2 on all flights and landings, steel 1.0 kN/m2
void Design::outsideStair()
{
	const double q = 1.35 * 1.0 + 1.5 * 5.0, run = 11 * 0.28, rise = STOREY / 2000, l = std::hypot(run, rise);
	const double line = q * 0.65, M = line * run * run / 8, W = 1.2 * 30 * 30 / 6;		// FL 300x12
	check("Outside stair", "Stringer FL 300x12", fmt("M_Ed = %.1f kNm on %.1f m, %.0f N/mm2", M, l, M / W * 1000), M / W * 1000 / FY);
	const double area = (6.0 * 2.7 * 3 + 6.0 * 2.7) , N = q * area / 8 * 1.5;		// three storeys and the lowest one with a landing more, the inner columns get more
	const double A = 34.6, i = 4.55, L = 3.0, X = chi(L * 100 / i / 76.4, 0.21), N_Rd = X * A * FY / 10 / 1.1;
	const double wind = 1.5 * 0.9 * 0.4 * 5.4 * 14.1, V = wind / 8, Mc = V * L / 2, M_Rd = 149.0 * FY / 1000;
	check("Outside stair", "Column SHS 120x8", fmt("N_Ed = %.0f kN, buckling length 3.0 m, N_b,Rd = %.0f kN. Wind across the stair on the frames of columns and landings: M_Ed = %.1f kNm, M_Rd = %.0f kNm", N, N_Rd, Mc, M_Rd), N / N_Rd + 1.1 * Mc / M_Rd);
}

void Design::foundation()
{
	const double A = std::abs(signedArea(offsetPolygon(BASEMENT, { -600 }))) / 1e6, bottom = (RAFT_TOP - RAFT) / 1000, water = 10 * (GROUND_WATER / 1000 - bottom);
	// bored piles in dense sand and gravel: assumption for the characteristic values, to be confirmed by the soil report and by load tests
	const double d = PILE / 1000, L = PILE_LENGTH / 1000, R = (PI * d * L * 90 + PI / 4 * d * d * 3500) / 1.4, soil = 200;
	const double basement = 2 * 12.0 * A + 25 * RAFT / 1000 * A + 25 * 0.4 * 8.2 * 160 + 25 * 26 * 8.5, g = column_g + core_g + core_walls + basement, q = 0.75 * (column_q + core_q) + 2 * 5.0 * A * 0.7;
	const double E = 1.35 * g + 1.5 * q - 0.9 * water * A, Rd = t.piles.size() * R + soil * A;
	check("Foundation", fmt("Piled raft, %zu bored piles %.0f mm, %.0f m long", t.piles.size(), PILE, L), fmt("E_d = %.0f MN with the uplift of the water, R_d = %.0f MN: %.1f MN for each pile and %.0f kN/m2 below the raft (assumption: dense sand and gravel, to be confirmed by the soil report)", E / 1000, Rd / 1000, R / 1000, soil), E / Rd);
	const double Ac = 24.0 * 15.0, Ec = 1.35 * (core_walls + core_g + 25 * 26 * 8.5 + (24 + 25 * RAFT_DEEP / 1000) * Ac) + 1.5 * 0.75 * core_q - 0.9 * water * Ac, Rc = 24 * R + soil * Ac, wind = 1.5 * overturning * 1000 / (4 * 7.2) / 24 * 2;
	check("Foundation", "Piles below the core with the wind", fmt("E_d = %.0f MN on 24 piles and 360 m2 of the raft, R_d = %.0f MN, and %.0f kN for the outer piles from the overturning moment", Ec / 1000, Rc / 1000, wind), Ec / Rc + wind / R * 0.5);
	const double N = *std::max_element(column_force.begin(), column_force.end()), dr = RAFT / 1000 - 0.1, crit = 0.75 * dr, b = BASEMENT_COLUMN / 1000, u = 4 * b + 2 * PI * crit, relief = 220.0 * (b * b + 4 * b * crit + PI * crit * crit) + 0.25 * R;		// parts of the two piles stand inside of the section
	const double v = 1.1 * (N - relief) / (u * dr) / 1000, v_c = 0.15 / 1.5 * (1 + std::sqrt(0.2 / dr)) * std::cbrt(100 * 0.008 * 35) * 2 * dr / crit;
	check("Foundation", fmt("Raft %.0f mm, punching below the column", RAFT), fmt("N_Ed = %.0f kN, relief by soil and piles %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", N, relief, v, 1.4 * v_c), v / (1.4 * v_c));
	double wing = 0;
	for (size_t i = 0; i < t.columns.size(); ++i) { if (t.columns[i].to <= WING_S_ROOF) { wing = std::max(wing, column_force[i]); } }
	const double dw = WING_PILE / 1000, Rw = (PI * dw * WING_PILE_LENGTH / 1000 * 90 + PI / 4 * dw * dw * 3500) / 1.4;
	check("Foundation", fmt("Bored pile %.0f mm below a column of the wings, %.0f m long", WING_PILE, WING_PILE_LENGTH / 1000), fmt("N_Ed = %.0f kN, R_d = %.0f kN", wing, Rw), wing / Rw);
	// uplift next to the river: while the building is not finished, and the finished building
	const double light = 0.9 * (25 * RAFT / 1000 + 25 * 0.75), floors = 0.9 * column_g / A, needed = 1.1 * water;
	check("Foundation", "Uplift by ground water, finished building", fmt("%.0f kN/m2 against %.0f kN/m2. The raft and the slabs of the basement alone have %.0f kN/m2: the ground water has to be lowered until the floor of L4 is complete", needed, light + floors + 0.9 * (core_walls + core_g) / A, light), needed / (light + floors + 0.9 * (core_walls + core_g) / A));
	// no floors stand on the raft between the sharp edges: it carries the water to the columns on both sides
	const double span = 15.3, net = 1.35 * water - 0.9 * (25 * RAFT / 1000), Mg = net * span * span / 10, As = Mg / (0.9 * dr * FYD_REBAR) * 10;
	check("Foundation", "Raft below the plaza between the sharp edges, uplift", fmt("%.0f kN/m2 upwards on a span of %.1f m: m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 28 mm at 150 mm = 41 cm2/m", net, span, Mg, As), As / 41);
	const double depth = -floorLevel(B2) / 1000, pw = 10 * (depth + GROUND_WATER / 1000) + 0.5 * (19 * 2.5 + 11 * (depth - 2.5)) + 0.5 * 10, l = storeyHeight(B2) / 1000, Mw = 1.35 * pw * l * l / 10, Aw = Mw / (0.9 * 0.34 * FYD_REBAR) * 10;
	check("Foundation", "Basement wall 400 mm, water and earth pressure", fmt("%.0f kN/m2 at the raft: m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 20 mm at 125 mm = 25.1 cm2/m", pw, Mw, Aw), Aw / 25.1);
}

// Rules of the German guideline for high-rise buildings (MHHR), of the Saxon building code and of the rules for workplaces, as far as the model can show them
void Design::regulations()
{
	const std::string rules = "Building regulations";
	check(rules, "Safety stairs", fmt("the floor of L24 is %.2f m above the ground. Two independent safety stairs with vestibules and overpressure, 2 are required above 60 m", floorLevel(L24) / 1000), 2.0 / 2);
	Worst exit, lift;
	for (int level = B2; level <= PLANT; ++level)
	{
		const Ways w = longestWays(t, level);
		if (!w.closed.empty()) { check(rules, "Rooms with a way out", fmt("%s on floor %s has no door to an exit", w.closed.front().c_str(), t.levelName(level).c_str()), 9.99); }
		exit.add(w.exit / 35000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s, through the doors and around the walls. Limit 35 m", w.exit / 1000, w.exit_from.x / 1000, w.exit_from.y / 1000, t.levelName(level).c_str()));
		lift.add(w.lift / 50000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s to the lobby of the lift. Limit 50 m", w.lift / 1000, w.lift_from.x / 1000, w.lift_from.y / 1000, t.levelName(level).c_str()));
	}
	check(rules, "Longest way to a vestibule of a safety stair or to the outside, also over the outside stair of the northern wing", exit);
	check(rules, "Longest way to the fire fighting lift", lift);
	check(rules, "Vestibule of the fire fighting lift", "the lift lobby has 30 m2, 6 m2 are required. Its only other doors are the ones of the lifts", 6.0 / 30);
	double least = 1e9;		// clear distance between the frames of the doors of each vestibule
	for (const Rect& v : { VESTIBULE_1, VESTIBULE_2 })
	{
		std::vector<std::vector<Pt> > doors;		// both ends of the frames
		for (const Building::DoorPlace& door : t.doors)
		{
			if (door.level != L4 || door.x < v.x0 - 450 || door.x > v.x1 + 450 || door.y < v.y0 - 650 || door.y > v.y1 + 100) { continue; }
			const double half = door.width / 2 + 60;
			const bool along_y = std::min(std::abs(door.x - v.x0), std::abs(door.x - v.x1)) < 450;
			doors.push_back({ { door.x - (along_y ? 0 : half), door.y - (along_y ? half : 0) }, { door.x + (along_y ? 0 : half), door.y + (along_y ? half : 0) } });
		}
		for (size_t i = 0; i < doors.size(); ++i) { for (size_t k = 0; k < i; ++k) { for (const Pt& p : doors[i]) { for (const Pt& q : doors[k]) { least = std::min(least, std::hypot(p.x - q.x, p.y - q.y)); } } } }
	}
	check(rules, "Vestibules of the stairs", fmt("%.2f m between two doors, 3.00 m are required", least / 1000), 3000 / least);

	std::map<int, const SpaceInfo*> info;
	std::map<int, int> storey;
	for (const auto& [id, space] : a.spaces()) { info[id] = &space.info; storey[id] = space.storey; }
	Worst unit, step, persons, toilets, daylight, distance, spacing, area;
	for (int level = L1; level <= L23; ++level)
	{
		const std::string floor = t.levelName(level);
		// units without a corridor: the three shards, and the wings with their shards
		double size[3] = { 0, 0, 0 };
		for (const RoomArea& r : t.rooms)
		{
			const std::string& use = info[r.space]->occupancy;
			if (r.level != level || level < L3 || (use != "Open office" && use != "Office" && use != "Meeting")) { continue; }
			double m2 = std::abs(signedArea(r.region.outline)) / 1e6;
			for (const Polygon& v : r.region.voids) { m2 -= std::abs(signedArea(v)) / 1e6; }
			const Rect box = bounds(r.region.outline);
			const double x = (box.x0 + box.x1) / 2, y = (box.y0 + box.y1) / 2;
			size[y < lowerEdge(x) - 100 ? 0 : y > upperEdge(x) + 100 ? 2 : 1] += m2;
		}
		for (double m2 : size) { unit.add(m2 / 400, fmt("%.0f m2 on floor %s. Units of up to 400 m2 need no corridor", m2, floor.c_str())); }
		int people = 0;
		for (const auto& [id, i] : info) { if (storey[id] == t.storey[level]) { people += i->persons; } }
		if (level > L1) { persons.add(people / 400.0, fmt("floor %s: %d persons in all rooms, two stairs with a clear width of 1.2 m for 200 persons each", floor.c_str(), people)); }
		if (t.workplaces[level] > 0) { const double required = 2 * std::ceil(t.workplaces[level] / 2.0 / 25 + 1); toilets.add(required / t.toilets[level], fmt("floor %s: %d work places, %d toilets, required %.0f (one for every 25 persons and one more, for women and for men)", floor.c_str(), t.workplaces[level], t.toilets[level], required)); }
		double net = std::abs(signedArea(t.glass[level])) / 1e6 - (CORE_1.x1 - CORE_1.x0) * (CORE_1.y1 - CORE_1.y0) / 1e6;
		daylight.add(0.125 * net / t.daylight[level], fmt("floor %s: %.0f m2 of glass for %.0f m2 outside of the cores: %.0f %%, 12.5 %% are required", floor.c_str(), t.daylight[level], net, 100 * t.daylight[level] / net));
	}
	for (int level = B2; level < PLANT; ++level)
	{
		const double n = level == B1 ? 26 : level == L1 ? 36 : 24, riser = storeyHeight(level) / n;
		step.add(std::max({ riser / 190, 260 / 280.0, std::abs(2 * riser + 280 - 620) / 30 }), fmt("floor %s: riser %.1f mm, going 280 mm: 2 r + g = %.0f mm (590 to 650), riser 190 mm at most", t.levelName(level).c_str(), riser, 2 * riser + 280));
	}
	int heads = 0;
	for (const GlassShards::Sprinklers& s : t.sprinklers)
	{
		const std::string room = s.room + " on floor " + t.levelName(s.level);
		distance.add(s.distance / 2830, fmt("%.2f m from x = %.1f m, y = %.1f m, %s, without a wall between them. Limit 2.83 m: a grid of 4 x 4 m", s.distance / 1000, s.at.x / 1000, s.at.y / 1000, room.c_str()));
		spacing.add(2000 / s.spacing, fmt("%.2f m in %s, 2.00 m are required so that they do not wet each other", s.spacing / 1000, room.c_str()));
		area.add(s.area / s.heads / 12, fmt("%.1f m2 for each of the %d heads in %s, limit 12 m2 (ordinary hazard, EN 12845)", s.area / s.heads, s.heads, room.c_str()));
		heads += s.heads;
	}
	check(rules, "Office units without a corridor", unit);
	check(rules, "Stairs: risers and going", step);
	check(rules, "Stairs: width", persons);
	check(rules, fmt("Sprinklers (%d heads): farthest point of a floor", heads), distance);
	check(rules, "Sprinklers: distance between two heads", spacing);
	check(rules, "Sprinklers: area of a head", area);
	check(rules, "Daylight", daylight);
	check(rules, "Clear height of the offices", "3.00 m at the work places, 2.75 m are required. 2.70 m in the walkways below the main ducts", 2.75 / 3.0);
	check(rules, "Toilets", toilets);
	check(rules, "Accessible toilets", "one on every floor with work places, 1 is required", 1);
}

DesignResult Design::run()
{
	frame();
	edgeBeams();
	columns();
	slabs();
	stability();
	foundation();
	outsideStair();
	regulations();

	std::ostringstream out;
	out << "# Glass shards: preliminary design\n\n";
	out << "Written by the generator together with the model. The generator refuses to write the model if one of the checks fails.\n\n";
	out << "The design shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the fire protection concept and the independent checks that are required for a building permit.\n\n";
	out << "## 1 Structure\n\n";
	out << "- Steel frame S355: girders 600 mm high in one direction and secondary beams 600 mm high at 3.0 m, composite with a slab of 150 mm C30/37 (60 mm steel deck)\n";
	out << fmt("- %zu columns: circular hollow sections filled with C50/60, %.0f mm at the ground floor. They stand behind the glass, the sharp edges are carried by cantilevers of up to 6.4 m\n", t.columns.size(), t.columnSize(t.columns.front(), L1).diameter);
	out << fmt("- One concrete core in the middle shard carries the wind on all three shards. Its long walls have %.0f mm, the others 400 mm\n", LONG_WALL);
	out << "- Two bridges on each floor connect each outer shard with the middle one. Their slabs and girders transfer the wind on the outer shards into the core\n- Two low wings with their own columns and piles close the gaps to the existing blocks. Fire walls of 200 mm stand beside the blocks, with a joint of at least 60 mm\n- A steel stair in the yard, on its own foundations, is the second way out of the northern wing\n";
	out << fmt("- Two basements of watertight concrete on a raft of %.1f m and %zu bored piles, another %zu below the wings\n", RAFT / 1000, t.piles.size(), t.wingPiles.size());
	out << fmt("- The facade is glass from the ground to the edge of the roof: panes on %.0f m2 of %.0f m2, the rest are joints and the frames of the doors\n\n", t.glass_area, t.facade_area);
	out << "## 2 Loads\n\n| Load | Value |\n|---|---|\n";
	out << fmt("| Composite slab with steel deck | %.1f kN/m2 |\n| Steel beams | %.2f kN/m2 |\n| Raised floor, ceiling, services | %.1f kN/m2 |\n| Facade | %.2f kN/m2 of facade |\n", SLAB_WEIGHT, STEEL, FINISHES, FACADE);
	out << fmt("| Offices, with light partitions | 3.0 + 0.8 kN/m2 |\n| Conference floor, halls, basement ceilings | 5.0 kN/m2 |\n| Garden on the northern shard: soil, people | %.1f + 5.0 kN/m2 |\n| Plant floor | 7.5 kN/m2 |\n| Snow | %.2f kN/m2 |\n| Wind | zone 2, inland, q_p = 1.42 kN/m2 at 100 m, c_f = 1.35 |\n", GARDEN, SNOW);
	out << "\nPartial factors: 1.35 for permanent loads, 1.5 for variable loads. Each beam line is calculated as a continuous beam, with the variable load on the spans that are unfavourable. The spans and the loaded widths come from the model.\n";
	out << "\n## 3 Checks\n";
	out << checkTables(result);
	out << fmt("\nHighest utilisation: %.2f\n\n", result.maxUtilisation);
	out << "## 4 Fire protection\n\n";
	out << "- Columns, beams, floors, cores and the walls of the stairs and vestibules: 120 minutes. Shafts: 90 minutes, with fire dampers. Walls to the hall: 30 minutes, with doors that close by themselves\n";
	out << "- Both safety stairs and the shaft of the fire fighting lift have fans that keep them free of smoke\n";
	out << "- Sprinklers on all floors, fed by two risers in different shafts, with a tank of 45 m3 and two pumps. No sprinklers in the stairs, vestibules, shafts, toilets and electrical rooms, which have no fire load or walls of 90 minutes\n- The panes beside the outside stair have a fire resistance of 60 minutes\n";
	out << "- Hose reels on two wet risers, smoke detectors, voice alarm, emergency power for 8 hours and emergency lighting for 3 hours\n\n";
	out << "## 5 Not part of this design\n\n";
	out << "- Soil report, pile load tests, excavation pit and the lowering of the ground water next to the river\n- Foundations of the existing blocks, their underpinning, and the settlements beside them\n- Wind tunnel test, vibration and comfort at the top, shortening of the columns, seismic design\n- Structural fire design: the steel has an intumescent coating or a casing, the columns are filled with reinforced concrete, R 120 has to be proved\n- Welds, plates of the connections in detail and at the slanted edges. The model shows the bolts, plates and stiffeners. Reinforcement ratios are properties of the concrete parts, the bars are not modelled\n- Heating and cooling loads, pressure losses and the hydraulic calculation of the sprinklers. The sizes of ducts and pipes are typical values\n- Not modelled: rainwater pipes below the roof drains, hot water, heating pipes on the office floors, cable trays in the vertical shafts, the cables of the solar cells, the pipes of the cafe and of the pantries, the ventilation of the basements, smoke extraction, lightning protection\n- The building permit: a tower at this place needs a development plan, and the distances to the neighbours have to be fixed in it\n";
	result.report = out.str();
	return result;
}

DesignResult runDesign(GlassShards& t)
{
	return Design(t).run();
}
