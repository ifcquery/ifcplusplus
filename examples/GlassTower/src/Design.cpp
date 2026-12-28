#include "Design.h"

#include <algorithm>
#include <sstream>

#include "GlassTower.h"

// Units in this file: kN, m, and N/mm2 for stresses

namespace
{
	const double FACADE = 1.0;			// kN/m2: triple glazing with frame and blind
	const double CROWN_GLASS = 1.3;		// kN/m2: sloping glass with its steel beams
	const double SNOW = 0.68;			// kN/m2: 0.8 x 0.85 (zone 2, 110 m above sea level)
	const double STEEL = 0.55;			// kN/m2: beams and connections
	const double WINTER_GARDEN = 5.5, GARDEN_PAVING = 2.0;		// kN/m2: soil and plants in the beds, and the paving along the glass
	const double CROWN_STRIP = 2.2;		// m: strip of the sloping glass that rests on the facade. The inner columns go up to it and carry the rest
	const double CROWN_HIGH = 9.6, CROWN_LOW = 7.3;		// m, mean height of the crowns above the floors PLANT and L19, for the wind

	class Design : public FrameDesign
	{
	public:
		explicit Design(GlassTower& tower) : FrameDesign(tower, false, L2), t(tower) {}
		DesignResult run();

	private:
		static bool garden(int level, double y) { return level == L18 && y > GAP_1 / 1000; }
		Load load(int level, double x, double y) const override;
		double facadeWeight(int level, double x, double y) const;
		double facade(int level, double x, double y) const override;
		double spacing(int level, double line, double side) const override;
		double tipLoad(int level, const FrameBeam& beam, bool end) const override;
		std::vector<std::pair<double, Action> > pointLoads(int level, bool along_x, double line, bool first_tip) const override;
		double webOpening(bool along_x, double line, double at) const override;
		void edgeBeams();
		void columns();
		void slabs();
		void crowns();
		void stability();
		void foundation();
		void regulations();

		GlassTower& t;
		std::vector<double> column_force;			// at the foot, design value
		double column_g = 0, column_q = 0, core_g = 0, core_q = 0, wall_1 = 0, wall_2 = 0;		// characteristic values above the basement, weight of the walls of the cores
		double overturning = 0;						// MNm at the ground floor, characteristic value
	};
}

Load Design::load(int level, double x, double y) const
{
	x /= 1000; y /= 1000;
	if (level == PLANT) { return { SLAB_WEIGHT + STEEL + 1.6, 7.5 }; }
	if (garden(level, y))
	{
		static const Polygon beds = offsetPolygon(LOW_PRISM, { GARDEN_PATH });
		return { SLAB_WEIGHT + STEEL + 0.7 + (contains(beds, 1000 * x, 1000 * y) ? WINTER_GARDEN : GARDEN_PAVING), 5.0 };
	}
	const bool hall = y > CORE_1.y1 / 1000 && y < GAP_1 / 1000;			// escape way
	return { SLAB_WEIGHT + STEEL + FINISHES, level == L2 || hall ? 5.0 : 3.8 };		// offices 3.0 with light partitions 0.8, places of assembly 5.0
}

// the crowns stand on the edges of the floors PLANT and L18. The snow on the sloping glass is added to its weight
double Design::facadeWeight(int level, double x, double y) const
{
	const double roof = CROWN_STRIP * (CROWN_GLASS + SNOW);
	if (level == PLANT) { return FACADE * 1.2 * (highRoof(x) - floorLevel(PLANT)) / 1000 + roof; }
	if (garden(level, y / 1000)) { return FACADE * 1.2 * (lowRoof(y) - floorLevel(L18)) / 1000 + roof; }
	return FACADE * storeyHeight(level) / 1000;
}

// Along the secondary beams next to an edge of the floor. At the slanting edges it stands on the edge beams, they take it to the ends of the beams: see tipLoad()
double Design::facade(int level, double x, double y) const
{
	auto edges = [&](double at) { std::vector<double> d; for (const auto& s : clipLine(t.slab[level], false, at)) { d.push_back(std::abs(s.first - y)); d.push_back(std::abs(s.second - y)); } return d.empty() ? 0.0 : *std::min_element(d.begin(), d.end()); };
	return std::abs(edges(x - 100) - edges(x + 100)) > 1 ? 0 : facadeWeight(level, x, y);
}

double Design::spacing(int, double line, double side) const
{
	for (size_t i = 0; i < SECONDARY_LINES.size(); ++i)
	{
		if (SECONDARY_LINES[i] != line) { continue; }
		if (side < 0 && i > 0) { return line - SECONDARY_LINES[i - 1]; }
		if (side > 0 && i + 1 < SECONDARY_LINES.size()) { return SECONDARY_LINES[i + 1] - line; }
	}
	return 3000;
}

// the facade 1.5 m on both sides of the beam, measured along the slanting edge
double Design::tipLoad(int level, const FrameBeam& beam, bool end) const
{
	const double x = end ? beam.to : beam.from, y = beam.line;
	double best = 1e9, length = 0;
	const Polygon& p = t.slab[level];
	for (size_t i = 0; i < p.size(); ++i)
	{
		const Pt &a = p[i], &b = p[(i + 1) % p.size()];
		const double y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
		if (y < y0 || y > y1 || y1 - y0 < 1) { continue; }
		const double at = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
		if (std::abs(at - x) < best) { best = std::abs(at - x); length = (std::min(y1, y + 1500) - std::max(y0, y - 1500)) / (y1 - y0) * std::hypot(b.x - a.x, b.y - a.y) / 1000; }
	}
	return length * facadeWeight(level, x, y);
}

// the upper end of the main stair hangs on the girder
std::vector<std::pair<double, Action> > Design::pointLoads(int level, bool along_x, double line, bool) const
{
	if (level == L2 && !along_x && line == GIRDER_LINES[1]) { return { { 6000, { 25, 40 } } }; }
	return {};
}

double Design::webOpening(bool along_x, double line, double at) const
{
	if (along_x ? line > 23000 : line > 37000 || at < GAP_1) { return 0; }
	const std::vector<double>& lines = along_x ? DUCT_LINES : LOW_DUCT_LINES;
	return std::any_of(lines.begin(), lines.end(), [&](double x) { return std::abs(x - at) < 400; }) ? WEB_OPENING : 0;
}

// The edge beams span between the ends of the beams along the slanting edges
void Design::edgeBeams()
{
	std::map<std::string, Worst> worst;
	const double I = (0.1 * std::pow(0.3, 3) - 0.084 * std::pow(0.284, 3)) / 12, W_pl = (0.1 * std::pow(0.3, 2) - 0.084 * std::pow(0.284, 2)) / 4, M_Rd = W_pl * FY * 1000;
	for (int level = L2; level <= PLANT; ++level)
	{
		const Polygon& p = t.slab[level];
		for (size_t i = 0; i < p.size(); ++i)
		{
			const Pt &a = p[i], &b = p[(i + 1) % p.size()];
			const double l = std::hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / l, dy = (b.y - a.y) / l;
			if (std::abs(dy) < 0.01) { continue; }		// the slab cantilevers over the outermost beam
			std::vector<double> at;		// supports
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
			for (size_t k = 0; k + 1 < at.size(); ++k)
			{
				const double span = (at[k + 1] - at[k]) / 1000, x = a.x + dx * (at[k] + at[k + 1]) / 2, y = a.y + dy * (at[k] + at[k + 1]) / 2;
				const Load area_load = load(level, x, y);
				const double strip = 0.75 * std::abs(dy), g = facadeWeight(level, x, y) + strip * area_load.g + 0.5, q = strip * area_load.q, w = G_FACTOR * g + Q_FACTOR * q;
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
	for (const auto& [name, w] : worst) { check("Edge beams", name, w); }
}

void Design::columns()
{
	column_force.assign(t.columns.size(), 0);
	std::map<std::string, Worst> worst;
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		const double crown = 60;		// m2 of the sloping glass
		double g = crown * CROWN_GLASS, q = crown * SNOW;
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
	for (double& force : column_force) { force += Nb - N; }
}

void Design::slabs()
{
	const double p = 1.35 * (SLAB_WEIGHT + FINISHES) + 1.5 * 5.0, l = 3.0, M = p * l * l / 10, As = 1.2e-3, x = As * 320 / SLAB_FCD, M_Rd = As * 320e3 * (0.150 - 0.030 - x / 2);
	check("Slabs", "Composite slab 150 mm, span 3.0 m", fmt("m_Ed = %.1f kNm/m with 5 kN/m2, m_Rd = %.1f kNm/m (deck 1200 mm2/m as reinforcement)", M, M_Rd), M / M_Rd);
	const double p2 = 1.35 * (SLAB_WEIGHT + 0.7 + WINTER_GARDEN) + 1.5 * 5.0, M2 = p2 * l * l / 10, As2 = 1.7e-3, M2_Rd = As2 * 320e3 * (0.150 - 0.030 - As2 * 320 / SLAB_FCD / 2);
	check("Slabs", "Composite slab below the winter garden", fmt("m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m (deck and rebars in the ribs, 1700 mm2/m)", M2, M2_Rd), M2 / M2_Rd);
	check("Slabs", "Composite slab, slenderness", "l / d = 25, limit 32 for a continuous slab", 3000 / 120.0 / 32);
	const double wet = 1.35 * 2.9 + 1.5 * 0.75, Mw = wet * 9 / 10, Mw_Rd = 1.0 * 25e-6 * 320e3;
	check("Slabs", "Steel deck 60 mm while the concrete is placed, without props", fmt("m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m", Mw, Mw_Rd), Mw / Mw_Rd);
	const double edge = (4500 - HIGH_PRISM[4].y - SLAB_EDGE) / 1000, Me = p * edge * edge / 2 + 1.35 * FACADE * 4.05 * edge, Me_Rd = 7.7e-4 * 435e3 * 0.9 * 0.115;
	check("Slabs", "Slab edge in front of the outermost beam", fmt("cantilever %.2f m: m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m (10 mm at 100 mm at the top)", edge, Me, Me_Rd), Me / Me_Rd);
	const double e_d = 1.35 * (10 + 2.5) + 1.5 * 5, d = 0.34, A = 9.0 * 9.0, V = e_d * A, u1 = 4 * BASEMENT_COLUMN / 1000 + 4 * PI * d, v = 1.1 * V / (u1 * d) / 1000, v_c = 0.12 * (1 + std::sqrt(0.2 / d)) * std::cbrt(100 * 0.012 * 35);
	check("Slabs", "Flat slab 400 mm above the basement, punching", fmt("V_Ed = %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", V, v, 1.4 * v_c), v / (1.4 * v_c));
	const double Ms = 0.21 * e_d * A, As_top = Ms / (0.9 * d * FYD_REBAR) * 10;
	check("Slabs", "Flat slab 400 mm, bending over the column", fmt("m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 25 mm at 100 mm = 49.1 cm2/m", Ms, As_top), As_top / 49.1);
}

// Sloping glass with its bars, purlins and beams, and the posts behind the glass walls. The spans come from the model
void Design::crowns()
{
	const double qp = 2.1 * 0.39 * std::pow(10, 0.24);		// kN/m2 at 100 m
	for (const CrownData& c : t.crowns)
	{
		const std::string group = c.name;
		const bool screen = c.glass < 40;
		const double cosine = std::cos(c.slope * PI / 180), glass = screen ? 0.6 : 0.95, steel = 0.35, wind = 0.4 * qp;		// pressure on the slope
		// kN/m2 of the sloping glass, at right angles to it
		const double g_pane = glass * cosine, live = SNOW * cosine * cosine + 0.6 * wind, d_pane = 1.35 * g_pane + 1.5 * live, k_pane = g_pane + live;
		const double l = 1.484, h = screen ? 12 : 8, W = 2 * h * h / 6, share = screen ? 1 : 0.55, sigma = d_pane * share * l * l / 8 * 1000 / W, f = 5 * k_pane * share * std::pow(l, 4) / (384 * 7e7 * 2 * h * h * h / 12 * 1e-9);
		check(group, "Sloping glass, stress", fmt("panes up to 1.48 x %.2f m on two sides, 2 x %.0f mm laminated without shear bond%s: %.1f N/mm2, limit 29 N/mm2 for heat strengthened glass with permanent load", c.pane / 1000, h, screen ? "" : ", 55 % of the load on the inner pane", sigma), sigma / 29);
		check(group, "Sloping glass, deflection", fmt("%.1f mm, limit l / 100 = %.1f mm", f * 1000, l * 10), f / (l / 100));
		auto beam = [&](const std::string& name, double width, double span, double I, double W_pl, double weight, double factor, double limit)
		{
			// factor: 8 for a single span, 10 for continuous beams
			const double g = (glass + weight) * cosine, d = (1.35 * g + 1.5 * live) * width, k = live * width + 0.5 * g * width, M = d * span * span / factor, M_Rd = W_pl * FY * 1000, w = (factor > 9 ? 3 : 5) * k * std::pow(span, 4) / (384 * E_STEEL * I);
			check(group, name + ", bending", fmt("%.2f kN/m on %.2f m: M_Ed = %.1f kNm, M_pl,Rd = %.1f kNm", d, span, M, M_Rd), M / M_Rd);
			check(group, name + ", deflection", fmt("%.1f mm, limit l / %.0f = %.1f mm", w * 1000, limit, span * 1000 / limit), w / (span / limit));
		};
		auto wPlastic = [](const PlateGirder& p) { return p.Wply() * 1e-9; };
		const double step = 3.0 / cosine;
		beam("Glazing bar RHS 100x60x5", 1.5, step, (0.06 * std::pow(0.1, 3) - 0.05 * std::pow(0.09, 3)) / 12, (0.06 * 0.01 - 0.05 * 0.0081) / 4, 0.1, 10, 300);
		beam(std::string("Purlin ") + CROWN_PURLIN.name, step, c.purlin / 1000, CROWN_PURLIN.Iy() * 1e-12, wPlastic(CROWN_PURLIN), 0.2, 8, 250);
		beam(std::string("Primary beam ") + CROWN_PRIMARY.name, c.strip / 1000, c.primary / 1000, CROWN_PRIMARY.Iy() * 1e-12, wPlastic(CROWN_PRIMARY), steel, 10, 250);
		// suction: the glass and the steel hold it down only in part, the rest goes through the bolts into the columns
		const double suction = 1.5 * 1.2 * qp - 0.9 * (glass + steel), anchor = suction * c.area;
		check(group, "Columns, uplift by wind suction", fmt("%.2f kN/m2 on %.0f m2: %.0f kN for 4 anchor bolts M24 with %.0f kN", suction, c.area, anchor, 4 * bolt(24, false)), anchor / (4 * bolt(24, false)));
		const double N = (1.35 * (glass + steel) / cosine + 1.5 * (SNOW + 0.6 * wind)) * c.area + 1.35 * 1.0 * c.column / 1000;
		auto tube = [](double d, double t, double& A, double& I) { const double o = d / 1000, i = o - 2 * t / 1000; A = PI / 4 * (o * o - i * i); I = PI / 64 * (std::pow(o, 4) - std::pow(i, 4)); };
		double A = 0, I = 0;
		tube(CROWN_TUBE, CROWN_TUBE_WALL, A, I);
		const double L = c.column / 1000, Nb = chi(std::sqrt(A * FY * 1000 / (PI * PI * E_STEEL * I / (L * L))), 0.21) * A * FY * 1000;
		check(group, fmt("Column CHS %gx%g", CROWN_TUBE, CROWN_TUBE_WALL), fmt("N_Ed = %.0f kN from %.0f m2, length %.1f m, N_b,Rd = %.0f kN", N, c.area, L, Nb), N / Nb);
		check(group, "Load on the columns of the frame", fmt("%.0f m2 of the crown on one column, the columns below are designed for 60 m2", c.area), c.area / 60);
		// wind on the glass walls
		const double w = 1.2 * qp;
		for (int size = 0; size < 3; ++size)
		{
			const CrownPost& p = CROWN_POSTS[size];
			const double H = c.post[size] / 1000, b = p.width / 1000, d = p.depth / 1000, i = 2 * p.thickness / 1000, Iy = (b * d * d * d - (b - i) * std::pow(d - i, 3)) / 12, Wp = (b * d * d - (b - i) * (d - i) * (d - i)) / 4;
			if (H == 0) { continue; }
			const double M = 1.5 * w * 3 * H * H / 8, M_Rd = Wp * FY * 1000, v = 5 * w * 3 * std::pow(H, 4) / (384 * E_STEEL * Iy);
			check(group, p.name, fmt("%.1f m high, wind %.2f kN/m2 on 3 m: M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm, deflection %.0f mm, limit l / 200 = %.0f mm", H, w, M, M_Rd, v * 1000, H * 5), std::max(M / M_Rd, v / (H / 200)));
		}
		tube(CROWN_CORNER, CROWN_CORNER_WALL, A, I);
		const double H = c.corner / 1000, q = w * 1.5 * std::sqrt(2.0), v = 5 * q * std::pow(H, 4) / (384 * E_STEEL * I);
		check(group, fmt("Corner post CHS %gx%g", CROWN_CORNER, CROWN_CORNER_WALL), fmt("%.1f m high, wind from both sides %.1f kN/m: deflection %.0f mm, limit l / 200 = %.0f mm", H, q, v * 1000, H * 5), v / (H / 200));
	}
}

void Design::stability()
{
	// wind zone 2, inland, EN 1991-1-4 with the German annex, building higher than 50 m
	auto pressure = [](double z) { const double qb = 0.39; return z <= 7 ? 1.5 * qb : z <= 50 ? 1.7 * qb * std::pow(z / 10, 0.37) : 2.1 * qb * std::pow(z / 10, 0.24); };
	const double cf = 1.35;		// sharp edges, slenderness 2.7
	struct Wall { double x0, y0, x1, y1; };
	const std::vector<Wall> first = { { 13.3, 13.3, 13.7, 22.7 }, { 31.3, 13.3, 31.7, 22.7 }, { 13.7, 13.3, 31.3, 13.7 }, { 13.7, 22.3, 19.65, 22.7 }, { 22.05, 22.3, 31.3, 22.7 }, { 16.45, 13.7, 16.7, 22.3 }, { 19, 13.7, 19.25, 22.3 }, { 22.45, 13.7, 22.7, 22.3 }, { 25, 13.7, 25.25, 22.3 }, { 28, 13.7, 28.25, 22.3 } };
	const std::vector<Wall> second = { { 25.95, 29.7, 26.25, 36.3 }, { 31.95, 29.7, 32.25, 36.3 }, { 26.25, 29.7, 31.95, 30 }, { 26.25, 36, 31.95, 36.3 }, { 26.25, 32.6, 31.95, 32.85 } };
	struct Section2 { double A = 0, Ix = 0, Iy = 0, x = 0, y = 0; };
	auto properties = [](const std::vector<Wall>& walls)
	{
		Section2 s;
		for (const Wall& w : walls) { const double a = (w.x1 - w.x0) * (w.y1 - w.y0); s.A += a; s.x += a * (w.x0 + w.x1) / 2; s.y += a * (w.y0 + w.y1) / 2; }
		s.x /= s.A; s.y /= s.A;
		for (const Wall& w : walls) { const double dx = w.x1 - w.x0, dy = w.y1 - w.y0, a = dx * dy, cx = (w.x0 + w.x1) / 2 - s.x, cy = (w.y0 + w.y1) / 2 - s.y; s.Ix += dx * dy * dy * dy / 12 + a * cy * cy; s.Iy += dy * dx * dx * dx / 12 + a * cx * cx; }
		return s;
	};
	Section2 one = properties(first), two = properties(second);
	one.Ix *= 0.9; one.Iy *= 0.8; two.Ix *= 0.8; two.Iy *= 0.8;		// doors in every storey, the lintels are more than 1.2 m high
	const double H = (floorLevel(PLANT) + CORE_TOP) / 1000, E = 3.7e7 * 0.7, G = E / 2.4;		// partly cracked
	const double J = 0.35 * 4 * std::pow(18.0 * 9.0, 2) / (2 * (18.0 + 9.0) / 0.4);		// closed box, with the soft row of doors in the north
	struct Direction { const char* name; double F = 0, M = 0, T = 0, top = 0, twist = 0; } y_wind = { "wind from the street (y)" }, x_wind = { "wind on the narrow sides (x)" };
	double vertical = 0, Fx_low = 0;
	for (int level = PLANT; level >= L2; --level)
	{
		const double z = floorLevel(level) / 1000;
		const bool twin = level <= L18;
		const Rect high = bounds(HIGH_PRISM), low = bounds(LOW_PRISM);
		const double height = level == PLANT ? storeyHeight(L20) / 2000 + CROWN_HIGH : (storeyHeight(level) + storeyHeight(level - 1)) / 2000, height_low = level == L18 ? storeyHeight(L18) / 1000 + CROWN_LOW : height;
		const double b = high.x1 - high.x0, qp = z + height > b / 1000 ? pressure(std::max(z + height / 2, b / 1000)) : pressure(b / 1000);
		const double tilt = 1.0 / 400 * area[level] * 9.0;		// the columns are not exactly vertical
		// the floors work as plates: the cores share the load by their stiffness, core 1 takes the torsion
		const double share_y = twin ? one.Ix / (one.Ix + two.Ix) : 1, share_x = twin ? one.Iy / (one.Iy + two.Iy) : 1;
		const double Fy = cf * qp * height * b / 1000 + tilt, Fx_high = cf * qp * height * (high.y1 - high.y0) / 1000, Fx2 = twin ? cf * qp * height_low * (low.y1 - low.y0 + GAP_1 - GAP_0) / 1000 : 0, Fx = Fx_high + Fx2 + tilt;
		if (level < L18) { Fx_low = std::max(Fx_low, Fx2 + tilt / 3); }
		const double centre_y = twin ? one.y * share_x + two.y * (1 - share_x) : one.y, at_y = (Fx_high * (high.y0 + high.y1) / 2 + Fx2 * (GAP_0 + low.y1) / 2) / (Fx_high + Fx2) / 1000;
		const double Ty = Fy * (std::abs((high.x0 + high.x1) / 2000 - one.x) + 0.1 * b / 1000), Tx = Fx * std::abs(at_y - centre_y);
		for (const auto& [d, F, share, T, I] : { std::make_tuple(&y_wind, Fy, share_y, Ty, one.Ix), std::make_tuple(&x_wind, Fx, share_x, Tx, one.Iy) })
		{
			d->F += F * share;
			d->M += F * share * z;
			d->T += T;
			d->top += F * share * z * z * (3 * H - z) / (6 * E * I);
			d->twist += T * z / (G * J);
		}
		const double walls = level == PLANT ? CORE_TOP / 1000 : storeyHeight(level) / 1000;
		wall_1 += 25 * one.A * walls;
		if (twin) { wall_2 += 25 * two.A * (level == L18 ? CORE_TOP_2 / 1000 : walls); }
		vertical += core_loads[level].g * (twin ? 0.8 : 1) + 60 * 5.0;		// one fifth goes into core 2. Stairs, lobby and landings: 60 m2
		core_g += core_loads[level].g;
		core_q += core_loads[level].q;
	}
	wall_1 += 25 * one.A * 6.0;
	wall_2 += 25 * two.A * 6.0;
	vertical += wall_1;
	overturning = std::max(y_wind.M, x_wind.M) / 1000;
	const double fcd = 0.85 * 50 / 1.5, tube = 2 * 18.0 * 9.0 * 0.4;
	const Section2& s = one;
	for (const auto& [d, I, edge, web] : { std::make_tuple(&y_wind, s.Ix, std::max(22.7 - s.y, s.y - 13.3), 2 * 0.4 * 9.4 + 5 * 0.25 * 8.6), std::make_tuple(&x_wind, s.Iy, std::max(31.7 - s.x, s.x - 13.3), 0.4 * 17.6 + 0.4 * 15.2) })
	{
		const double bending = 1.5 * d->M * edge / I / 1000, compression = 1.35 * vertical / s.A / 1000 + bending, tension = std::max(0.0, bending - vertical / s.A / 1000);
		check("Stability", std::string("Core 1, ") + d->name + ", compression", fmt("M_Ed = %.0f MNm at the ground floor, N_Ed = %.0f MN, stress %.1f N/mm2, f_cd = %.1f N/mm2", 1.5 * d->M / 1000, 1.35 * vertical / 1000, compression, fcd), compression / fcd);
		check("Stability", std::string("Core 1, ") + d->name + ", vertical reinforcement", fmt("tension at the edge %.1f N/mm2, required %.2f %%, provided 0.80 %%", tension, tension / FYD_REBAR * 100), tension / FYD_REBAR / 0.008);
		const double v = 1.5 * d->F / (0.8 * web) / 1000, tau = 1.5 * d->T / tube / 1000;
		check("Stability", std::string("Core 1, ") + d->name + ", shear and torsion", fmt("V_Ed = %.0f kN: %.2f N/mm2, T_Ed = %.0f MNm: %.2f N/mm2 in the outer walls, limit 2.5 N/mm2 for the horizontal reinforcement 0.6 %%", 1.5 * d->F, v, 1.5 * d->T / 1000, tau), (v + tau) / 2.5);
	}
	// the corner of the low prism is 30 m away from core 1
	const double arm = LOW_PRISM[2].y / 1000 - one.y, twist = x_wind.twist * arm;
	check("Stability", std::string("Displacement at the top, ") + y_wind.name, fmt("%.0f mm, limit H / 500 = %.0f mm", y_wind.top * 1000, H * 2), y_wind.top / (H / 500));
	check("Stability", std::string("Displacement at the top of the low prism, ") + x_wind.name, fmt("%.0f mm and %.0f mm from the torsion at its corner, limit H / 500 = %.0f mm", x_wind.top * 1000, twist * 1000, H * 2), (x_wind.top + twist) / (H / 500));
	const double all = column_g + column_q + vertical + core_q, limit = 0.31 * 21 / 22.6 * 3.7e7 / 1.2 * std::min(one.Ix, one.Iy) / (H * H);
	check("Stability", "Global second order effects may be neglected", fmt("F_V,Ed = %.0f MN, limit %.0f MN (EN 1992-1-1, 5.8.3.3)", 1.4 * all / 1000, limit / 1000), 1.4 * all / limit);
	// core 2 bends together with core 1
	const double M2 = y_wind.M * two.Ix / one.Ix, N2 = wall_2 + 0.2 * core_g, b2 = 1.5 * M2 * 3.3 / two.Ix / 1000, t2 = std::max(0.0, b2 - N2 / two.A / 1000), c2 = b2 + 1.35 * N2 / two.A / 1000;
	check("Stability", "Core 2", fmt("bends together with core 1: M_Ed = %.0f MNm, compression %.1f N/mm2, tension %.1f N/mm2, required reinforcement %.2f %%, provided 0.80 %%", 1.5 * M2 / 1000, c2, t2, t2 / FYD_REBAR * 100), std::max(t2 / FYD_REBAR / 0.008, c2 / fcd));
	// the slab of the bridge transfers the wind on the low prism into core 1: shear, and a pair of forces at its edges
	const double width = (BRIDGE_1 - BRIDGE_0) / 1000, V = 1.5 * Fx_low, M = V * ((LOW_PRISM[2].y - GAP_0) / 2000), tie = M / (0.8 * width), As = tie / FYD_REBAR * 10;
	check("Stability", "Bridges between the prisms, tie at the edges", fmt("V_Ed = %.0f kN on each floor, M_Ed = %.0f kNm: tie %.0f kN, required %.1f cm2, provided 6 bars 16 mm = 12.1 cm2 and the girders", V, M, tie, As), As / 12.1);
	const double v = V / (width * SLAB_CONCRETE) / 1000;
	check("Stability", "Bridges between the prisms, shear in the slab", fmt("v_Ed = %.2f N/mm2 in 90 mm of concrete, limit 1.0 N/mm2 with the mesh of the slab", v), v / 1.0);
}

void Design::foundation()
{
	const double A = std::abs(signedArea(offsetPolygon(t.glass[B1], { -600 }))) / 1e6, bottom = (RAFT_TOP - RAFT) / 1000, water = 10 * (GROUND_WATER / 1000 - bottom);
	// bored piles in dense sand and gravel: assumption for the characteristic values, to be confirmed by the soil report and by load tests
	const double d = PILE / 1000, L = PILE_LENGTH / 1000, R = (PI * d * L * 90 + PI / 4 * d * d * 3500) / 1.4, soil = 200;
	const double basement = 2 * 12.0 * A + 25 * RAFT / 1000 * A + 25 * 0.4 * 8.2 * 160 + 25 * 26 * 8.5, g = column_g + core_g + wall_1 + wall_2 + basement, q = 0.75 * (column_q + core_q) + 2 * 5.0 * A * 0.7;
	const double E = 1.35 * g + 1.5 * q - 0.9 * water * A, Rd = t.piles.size() * R + soil * A;
	check("Foundation", fmt("Piled raft, %zu bored piles %.0f mm, %.0f m long", t.piles.size(), PILE, L), fmt("E_d = %.0f MN with the uplift of the water, R_d = %.0f MN: %.1f MN for each pile and %.0f kN/m2 below the raft (assumption: dense sand and gravel, to be confirmed by the soil report)", E / 1000, Rd / 1000, R / 1000, soil), E / Rd);
	const double Ac = 24.0 * 15.0, Ec = 1.35 * (wall_1 + 0.8 * core_g + 25 * 26 * 8.5 + (24 + 25 * RAFT_DEEP / 1000) * Ac) + 1.5 * 0.75 * core_q - 0.9 * water * Ac, Rc = 24 * R + soil * Ac, wind = 1.5 * overturning * 1000 / (4 * 7.2) / 24 * 2;
	check("Foundation", "Piles below core 1 with the wind", fmt("E_d = %.0f MN on 24 piles and 360 m2 of the raft, R_d = %.0f MN, and %.0f kN for the outer piles from the overturning moment", Ec / 1000, Rc / 1000, wind), Ec / Rc + wind / R * 0.5);
	const double N = *std::max_element(column_force.begin(), column_force.end()), dr = RAFT / 1000 - 0.1, crit = 0.75 * dr, b = BASEMENT_COLUMN / 1000, u = 4 * b + 2 * PI * crit, relief = 220.0 * (b * b + 4 * b * crit + PI * crit * crit) + 0.25 * R;		// parts of the two piles stand inside of the section
	const double v = 1.1 * (N - relief) / (u * dr) / 1000, v_c = 0.15 / 1.5 * (1 + std::sqrt(0.2 / dr)) * std::cbrt(100 * 0.008 * 35) * 2 * dr / crit;
	check("Foundation", fmt("Raft %.0f mm, punching below the column", RAFT), fmt("N_Ed = %.0f kN, relief by soil and piles %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", N, relief, v, 1.4 * v_c), v / (1.4 * v_c));
	// uplift next to the river: while the building is not finished, and the finished building
	const double light = 0.9 * (25 * RAFT / 1000 + 25 * 0.75), floors = 0.9 * column_g / A, needed = 1.1 * water;
	check("Foundation", "Uplift by ground water, finished building", fmt("%.0f kN/m2 against %.0f kN/m2. The raft and the slabs of the basement alone have %.0f kN/m2: the ground water has to be lowered until the floor of L4 is complete", needed, light + floors + 0.9 * (wall_1 + wall_2 + core_g) / A, light), needed / (light + floors + 0.9 * (wall_1 + wall_2 + core_g) / A));
	// the gap has no floors above it except the bridges: the raft carries the water to the columns and cores on both sides
	const double span = 6.4, net = 1.35 * water - 0.9 * (25 * RAFT / 1000), Mg = net * span * span / 10, As = Mg / (0.9 * dr * FYD_REBAR) * 10;
	check("Foundation", "Raft below the gap between the prisms, uplift", fmt("%.0f kN/m2 upwards on a span of %.1f m: m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 28 mm at 150 mm = 41 cm2/m", net, span, Mg, As), As / 41);
	const double depth = -floorLevel(B2) / 1000, pw = 10 * (depth + GROUND_WATER / 1000) + 0.5 * (19 * 2.5 + 11 * (depth - 2.5)) + 0.5 * 10, l = storeyHeight(B2) / 1000, Mw = 1.35 * pw * l * l / 10, Aw = Mw / (0.9 * 0.34 * FYD_REBAR) * 10;
	check("Foundation", "Basement wall 400 mm, water and earth pressure", fmt("%.0f kN/m2 at the raft: m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 20 mm at 125 mm = 25.1 cm2/m", pw, Mw, Aw), Aw / 25.1);
}

// Rules of the German guideline for high-rise buildings (MHHR), of the Saxon building code and of the rules for workplaces, as far as the model can show them
void Design::regulations()
{
	const std::string rules = "Building regulations";
	check(rules, "Safety stairs", fmt("the floor of L20 is %.2f m above the ground. Two independent safety stairs with vestibules and overpressure, 2 are required above 60 m", floorLevel(L20) / 1000), 2.0 / 2);
	Worst exit, lift;
	for (int level = B2; level <= PLANT; ++level)
	{
		const Ways w = longestWays(t, level);
		if (!w.closed.empty()) { check(rules, "Rooms with a way out", fmt("%s on floor %s has no door to an exit", w.closed.front().c_str(), t.levelName(level).c_str()), 9.99); }
		exit.add(w.exit / 35000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s, through the doors and around the walls. Limit 35 m", w.exit / 1000, w.exit_from.x / 1000, w.exit_from.y / 1000, t.levelName(level).c_str()));
		lift.add(w.lift / 50000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s to the lobby of the lift. Limit 50 m", w.lift / 1000, w.lift_from.x / 1000, w.lift_from.y / 1000, t.levelName(level).c_str()));
	}
	check(rules, "Longest way to a vestibule of a safety stair or to the outside", exit);
	check(rules, "Longest way to the fire fighting lift", lift);
	check(rules, "Vestibule of the fire fighting lift", "the lift lobby has 30 m2, 6 m2 are required. Its only other doors are the ones of the lifts", 6.0 / 30);
	const double first = 18300 - 14430, second = std::hypot(30675 - 26600, 23660 - CORE_1.y1 + 200);
	check(rules, "Vestibules of the stairs", fmt("%.2f m between the door to the hall and the door of the stair, 3.00 m are required", std::min(first, second) / 1000), 3000 / std::min(first, second));

	std::map<int, const SpaceInfo*> info;
	std::map<int, int> storey;
	for (const auto& [id, space] : a.spaces()) { info[id] = &space.info; storey[id] = space.storey; }
	Worst unit, step, persons, toilets, daylight, distance, spacing, area;
	for (int level = L1; level <= L20; ++level)
	{
		const std::string floor = t.levelName(level);
		// units without a corridor: both sides of the high prism, and the low prism
		double size[3] = { 0, 0, 0 };
		for (const RoomArea& r : t.rooms)
		{
			const std::string& use = info[r.space]->occupancy;
			if (r.level != level || level < L3 || (use != "Open office" && use != "Office" && use != "Meeting" && use != "Winter garden")) { continue; }
			double m2 = std::abs(signedArea(r.region.outline)) / 1e6;
			for (const Polygon& v : r.region.voids) { m2 -= std::abs(signedArea(v)) / 1e6; }
			const Rect box = bounds(r.region.outline);
			size[box.y0 > GAP_1 ? 2 : (box.x0 + box.x1) / 2 < CORE_1.x1 - 5000 ? 0 : 1] += m2;
		}
		for (double m2 : size) { unit.add(m2 / 400, fmt("%.0f m2 on floor %s. Units of up to 400 m2 need no corridor", m2, floor.c_str())); }
		int people = 0;
		for (const auto& [id, i] : info) { if (storey[id] == t.storey[level]) { people += i->persons; } }
		if (level > L1) { persons.add(people / 400.0, fmt("floor %s: %d persons in all rooms, two stairs with a clear width of 1.2 m for 200 persons each", floor.c_str(), people)); }
		if (t.workplaces[level] > 0) { const double required = 2 * std::ceil(t.workplaces[level] / 2.0 / 25 + 1); toilets.add(required / t.toilets[level], fmt("floor %s: %d work places, %d toilets, required %.0f (one for every 25 persons and one more, for women and for men)", floor.c_str(), t.workplaces[level], t.toilets[level], required)); }
		double net = std::abs(signedArea(t.glass[level])) / 1e6 - (CORE_1.x1 - CORE_1.x0) * (CORE_1.y1 - CORE_1.y0) / 1e6;
		if (level <= CORE_2.top) { net -= (CORE_2.x1 - CORE_2.x0) * (CORE_2.y1 - CORE_2.y0) / 1e6; }
		daylight.add(0.125 * net / t.daylight[level], fmt("floor %s: %.0f m2 of glass for %.0f m2 outside of the cores: %.0f %%, 12.5 %% are required", floor.c_str(), t.daylight[level], net, 100 * t.daylight[level] / net));
	}
	for (int level = B2; level < PLANT; ++level)
	{
		const double n = level == B1 ? 26 : level == L1 ? 36 : 24, riser = storeyHeight(level) / n;
		step.add(std::max({ riser / 190, 260 / 280.0, std::abs(2 * riser + 280 - 620) / 30 }), fmt("floor %s: riser %.1f mm, going 280 mm: 2 r + g = %.0f mm (590 to 650), riser 190 mm at most", t.levelName(level).c_str(), riser, 2 * riser + 280));
	}
	int heads = 0;
	for (const GlassTower::Sprinklers& s : t.sprinklers)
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
	crowns();
	stability();
	foundation();
	regulations();

	std::ostringstream out;
	out << "# Glass tower: preliminary design\n\n";
	out << "Written by the generator together with the model. The generator refuses to write the model if one of the checks fails.\n\n";
	out << "The design shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the fire protection concept and the independent checks that are required for a building permit.\n\n";
	out << "## 1 Structure\n\n";
	out << "- Steel frame S355: girders 600 mm high in one direction and secondary beams 600 mm high at 3.0 m, composite with a slab of 150 mm C30/37 (60 mm steel deck)\n";
	out << fmt("- %zu columns: circular hollow sections filled with C50/60, %.0f mm at the ground floor. They stand behind the glass, the folded edges are carried by cantilevers of up to 6 m\n", t.columns.size(), t.columnSize(t.columns.front(), L1).diameter);
	out << "- A concrete core with outer walls of 400 mm in the high prism carries the wind. A second, smaller core stands in the low prism\n";
	out << "- A bridge on each floor connects both prisms over the gap of 3 m. Its slab transfers the wind on the low prism into the main core\n";
	out << fmt("- Two basements of watertight concrete on a raft of %.1f m and %zu bored piles\n\n", RAFT / 1000, t.piles.size());
	out << "## 2 Loads\n\n| Load | Value |\n|---|---|\n";
	out << fmt("| Composite slab with steel deck | %.1f kN/m2 |\n| Steel beams | %.2f kN/m2 |\n| Raised floor, ceiling, services | %.1f kN/m2 |\n| Facade | %.2f kN/m2 of facade |\n| Glass crowns with their steel | %.1f kN/m2 |\n", SLAB_WEIGHT, STEEL, FINISHES, FACADE, CROWN_GLASS);
	out << fmt("| Offices, with light partitions | 3.0 + 0.8 kN/m2 |\n| Conference floor, halls, basement ceilings | 5.0 kN/m2 |\n| Winter garden: soil and paving, people | %.1f + 5.0 kN/m2 |\n| Plant floor | 7.5 kN/m2 |\n| Snow | %.2f kN/m2 |\n| Wind | zone 2, inland, q_p = 1.42 kN/m2 at 100 m, c_f = 1.35 |\n", WINTER_GARDEN, SNOW);
	out << "\nPartial factors: 1.35 for permanent loads, 1.5 for variable loads. Each beam line is calculated as a continuous beam, with the variable load on the spans that are unfavourable. The spans and the loaded widths come from the model.\n";
	out << "\n## 3 Checks\n";
	out << checkTables(result);
	out << fmt("\nHighest utilisation: %.2f\n\n", result.maxUtilisation);
	out << "## 4 Fire protection\n\n";
	out << "- Columns, beams, floors, cores and the walls of the stairs and vestibules: 120 minutes. Shafts: 90 minutes, with fire dampers. Walls to the hall: 30 minutes, with doors that close by themselves\n";
	out << "- Both safety stairs and the shaft of the fire fighting lift have fans that keep them free of smoke\n";
	out << "- Sprinklers on all floors, fed by two risers in different shafts, with a tank of 50 m3 and two pumps. No sprinklers in the stairs, vestibules, shafts, toilets and electrical rooms, which have no fire load or walls of 90 minutes, and none below the two glass crowns, which are open to the wind or too high for them\n";
	out << "- Hose reels on two wet risers, smoke detectors, voice alarm, emergency power for 8 hours and emergency lighting for 3 hours\n\n";
	out << "## 5 Not part of this design\n\n";
	out << "- Soil report, pile load tests, excavation pit and the lowering of the ground water next to the river\n- Wind tunnel test, vibration and comfort at the top, shortening of the columns, seismic design\n- Structural fire design: the steel has an intumescent coating or a casing, the columns are filled with reinforced concrete, R 120 has to be proved\n- Welds, plates of the connections in detail and at the slanted edges. The model shows the bolts, plates and stiffeners. Reinforcement ratios are properties of the concrete parts, the bars are not modelled\n- Heating and cooling loads, pressure losses and the hydraulic calculation of the sprinklers. The sizes of ducts and pipes are typical values\n- Not modelled: rainwater pipes below the roof drains, hot water, heating pipes on the office floors, cable trays in the vertical shafts, the cables of the solar cells, the pipes of the cafe and of the pantries, the ventilation of the basements, smoke extraction, lightning protection\n- The building permit: a tower at this place needs a development plan, and the distances to the neighbours have to be fixed in it\n";
	result.report = out.str();
	return result;
}

DesignResult runDesign(GlassTower& t)
{
	return Design(t).run();
}
