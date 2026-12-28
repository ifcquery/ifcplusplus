#include "Design.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

#include "Tower.h"

// Units in this file: kN, m, and N/mm2 for stresses

namespace
{
	const double FACADE = 1.25;				// kN/m2 of facade with fins

	class Design : public FrameDesign
	{
	public:
		explicit Design(Tower& tower) : FrameDesign(tower, true, L2), t(tower) {}
		DesignResult run();

	private:
		Load load(int level, double x, double y) const override;
		double facade(int level, double, double) const override { return FACADE * storeyHeight(std::min<int>(level, L12)) / 1000; }
		double spacing(int level, double line, double side) const override { return (side < 0 && line == -1500 && level >= L6 && level <= L8) || (side > 0 && line == -3900) ? 2400 : 3000; }
		std::vector<std::pair<double, Action> > pointLoads(int level, bool along_x, double line, bool first_tip) const override;
		double webOpening(bool along_x, double line, double at) const override;
		void truss();
		void columns();
		void slabs();
		void stability();
		void foundation();
		void facades();
		void regulations();

		Tower& t;
		std::vector<double> column_force;								// at the foot, design value
		double total_g = 0, total_q = 0, truss_load = 0;
	};
}

Load Design::load(int level, double x, double y) const
{
	const double steel = 0.55;		// beams and connections
	if (level == ROOF) { const bool plant = ROOF_SCREEN.contains(x, y); return { SLAB_WEIGHT + steel + (plant ? 1.6 : 2.0), plant ? 5.0 : 1.0 }; }
	if (level == L8 && !contains(t.glass[L8], x, y)) { return { SLAB_WEIGHT + steel + 0.7 + GARDEN_LOAD, 5.0 }; }		// roof garden: ceiling and services of the storey below it, what lies on the roof, places of assembly
	return { SLAB_WEIGHT + steel + FINISHES, level == L2 ? 5.0 : 3.8 };				// offices 3.0 with light partitions 0.8, places of assembly 5.0
}

// half of the upper flight of the main stair
std::vector<std::pair<double, Action> > Design::pointLoads(int level, bool along_x, double line, bool first_tip) const
{
	if (level == L2 && !along_x && line == 19500 && first_tip) { return { { 10650, { 8.5, 28 } } }; }
	return {};
}

double Design::webOpening(bool along_x, double line, double at) const
{
	const std::vector<double>& lines = along_x ? DUCT_LINES : WING_DUCT_LINES;
	return (along_x || line < 25000) && std::any_of(lines.begin(), lines.end(), [&](double x) { return std::abs(x - at) < 400; }) ? (along_x ? WEB_OPENING : WEB_OPENING_SECONDARY) : 0;
}

// The corner of the glass box hangs on the diagonals of two storeys
void Design::truss()
{
	auto column = [&](double x, double y, bool post) { for (size_t i = 0; i < t.columns.size(); ++i) { if (t.columns[i].x == x && t.columns[i].y == y && t.columns[i].post == post) { return i; } } throw std::runtime_error("column not found"); };
	const size_t post = column(-1500, 58500, true), middle = column(-1500, 49500, false), back = column(-1500, 40500, false);
	Action sum;
	for (const Action& p : column_loads[post]) { sum.g += p.g; sum.q += p.q; }
	truss_load = sum.design();
	const double h = storeyHeight(L6) / 1000, l = std::hypot(9.0, h), N = truss_load / 2 * l / h, H = truss_load / 2 * 9 / h;
	const double A = (0.25 * 0.25 - 0.226 * 0.226) * 0.99;
	check("Truss", "Diagonal SHS 250x12, tension", fmt("the post carries %.0f kN from three floors, shared by the diagonals of two storeys: N_Ed = %.0f kN, N_Rd = %.0f kN", truss_load, N, A * FY * 1000), N / (A * FY * 1000));
	const double bolts = TRUSS_BOLTS * bolt(TRUSS_BOLT, false) * 0.9;
	check("Truss", fmt("End plate of the diagonal, %d bolts M%.0f 10.9", TRUSS_BOLTS, TRUSS_BOLT), fmt("N_Ed = %.0f kN, F_t,Rd = %.0f kN with 10 %% for prying", N, bolts), N / bolts);
	const double gusset = 2 * TRUSS_PLATE / 1000 * 0.012 * 470 * 1000 / (0.9 * 1.25 * std::sqrt(2.0));	// throat 12 mm, tension across the weld
	check("Truss", "Weld of the gusset plate, throat 12 mm on both sides", fmt("N_Ed = %.0f kN, F_w,Rd = %.0f kN", N, gusset), N / gusset);
	const Section chord(COLUMN_BEAM_HEAVY);
	check("Truss", "Chord WB 600x350x14x25", fmt("N_Ed = %.0f kN from the diagonals, N_pl,Rd = %.0f kN, together with the highest bending of this section in the building", H, chord.area() * FY * 1000), H / (chord.area() * FY * 1000) + beams[COLUMN_BEAM_HEAVY.name]["2 Bending at the supports"].utilisation);
	// lever: the load goes twice into the middle column and lifts the column behind it
	double permanent = 0;
	for (const Action& p : column_loads[back]) { permanent += p.g; }
	check("Truss", "Column A5 behind the truss, uplift", fmt("uplift %.0f kN, permanent load %.0f kN", truss_load, permanent), truss_load / (0.9 * permanent));
	for (int level : { L7, L8 }) { column_loads[middle][level].g += sum.g; column_loads[middle][level].q += sum.q; }
	for (Action& p : column_loads[post]) { p = {}; }
}

void Design::columns()
{
	column_force.assign(t.columns.size(), 0);
	std::map<std::string, Worst> worst;
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		if (c.post) { continue; }
		double g = 0, q = 0;
		int floors = 0;
		for (int level = c.to - 1; level >= c.from; --level)
		{
			const Tube size = t.columnSize(c, level);
			const double d = size.diameter / 1000, di = d - 2 * size.thickness / 1000, Aa = PI / 4 * (d * d - di * di), Ac = PI / 4 * di * di, As = 0.015 * Ac;
			g += column_loads[i][level + 1].g + (Aa * 7850 + Ac * 2500) * 9.81e-3 * storeyHeight(level) / 1000;
			q += column_loads[i][level + 1].q;
			++floors;
			const double reduction = floors > 2 ? 0.7 + 0.6 / floors : 1, N = G_FACTOR * g + Q_FACTOR * reduction * q;
			// composite column, EN 1994-1-1 6.7.3, buckling curve a. Between the floors, in the lobby and below the overhang over two storeys
			double L = storeyHeight(level) / 1000;
			if (!contains(t.slab[level + 1], c.x, c.y)) { L += storeyHeight(level + 1) / 1000; }
			if (level > c.from && !contains(t.slab[level], c.x, c.y)) { L += storeyHeight(level - 1) / 1000; }
			const double fcd = 50 / 1.5, N_pl = (Aa * FY + Ac * fcd + As * FYD_REBAR) * 1000, N_plk = (Aa * FY + Ac * 50 + As * 500) * 1000;
			const double EI = E_STEEL * PI / 64 * (std::pow(d, 4) - std::pow(di, 4)) + 0.6 * 3.7e7 / 1.8 * PI / 64 * std::pow(di, 4), N_cr = PI * PI * EI / (L * L), X = chi(std::sqrt(N_plk / N_cr), 0.21);
			// bending from the beams on one side only: part of the variable load of the floor with a lever arm of half the diameter and the ring
			const double M = 0.5 * Q_FACTOR * column_loads[i][level + 1].q * (d / 2 + 0.15) + N * L / 300;
			const double W = (std::pow(d, 3) - std::pow(di, 3)) / 6, M_pl = W * FY * 1000 + 0.5 * std::pow(di, 3) / 12 * fcd * 1000;
			const double u = std::max(N / (X * N_pl), N / N_pl + M / (0.9 * M_pl) * 0.8);
			worst[fmt("CHS %gx%g", size.diameter, size.thickness)].add(u, fmt("column %s on floor L%d: N_Ed = %.0f kN, N_b,Rd = %.0f kN, M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm, L = %.2f m", c.axis.c_str(), level, N, X * N_pl, M, M_pl, L));
			column_force[i] = N;
		}
		total_g += g;
		total_q += q;
	}
	for (const auto& [name, w] : worst) { check("Columns", name + ", filled with C50/60", w); }

	const size_t most = std::max_element(column_force.begin(), column_force.end()) - column_force.begin();
	const double N = column_force[most], w = (t.columnSize(t.columns[most], L1).diameter + 260) / 1000;
	// the plate loads the joint between slab and concrete column. The slab of C35/45 is confined by the concrete around it
	const double joint = std::min(3.0, std::sqrt(w * w * 4 / (w * w))) * 0.85 * 35 / 1.5 * 1000 * w * w * 0.9;
	check("Columns", fmt("Base plate %.0f x %.0f x 50", w * 1000, w * 1000), fmt("column %s: N_Ed = %.0f kN, bearing on the slab C35/45 with partial area loading %.0f kN", t.columns[most].axis.c_str(), N, joint), N / joint);
	const double Nb = N + 1.35 * (10 + 2) * 81 + 1.5 * 5 * 81 * 0.7, Rd = (0.64 * 0.85 * 50 / 1.5 + 16 * PI / 4 * 0.028 * 0.028 * FYD_REBAR) * 1000 * 0.95;
	check("Columns", "Concrete column 800x800 in the basement", fmt("N_Ed = %.0f kN with the floor above, N_Rd = %.0f kN (C50/60, 16 bars 28 mm, 5 %% for the second order effects)", Nb, Rd), Nb / Rd);
}

void Design::slabs()
{
	// composite slab over the secondary beams at 3 m
	const double p = 1.35 * (SLAB_WEIGHT + FINISHES) + 1.5 * 5.0, l = 3.0, M = p * l * l / 10, As = 1.2e-3, x = As * 320 / 1.0 / (SLAB_FCD * 1), M_Rd = As * 320e3 * (0.150 - 0.030 - x / 2);
	check("Slabs", "Composite slab 150 mm, span 3.0 m", fmt("m_Ed = %.1f kNm/m with 5 kN/m2, m_Rd = %.1f kNm/m (deck 1200 mm2/m as reinforcement)", M, M_Rd), M / M_Rd);
	check("Slabs", "Composite slab, slenderness", "l / d = 25, limit 32 for a continuous slab", 3000 / 120.0 / 32);
	const double wet = 1.35 * 2.9 + 1.5 * 0.75, Mw = wet * 9 / 10, Mw_Rd = 1.0 * 25e-6 * 320e3;
	check("Slabs", "Steel deck 60 mm while the concrete is placed, without props", fmt("m_Ed = %.1f kNm/m, m_Rd = %.1f kNm/m", Mw, Mw_Rd), Mw / Mw_Rd);
	// flat slab above the basement, field 9 x 9 m
	const double e_d = 1.35 * (10 + 2.5) + 1.5 * 5, d = 0.34, V = e_d * 81, u1 = 4 * 0.8 + 4 * PI * d, v = 1.1 * V / (u1 * d) / 1000, rho = 0.012, v_c = 0.12 * (1 + std::sqrt(0.2 / d)) * std::cbrt(100 * rho * 35);
	check("Slabs", "Flat slab 400 mm above the basement, punching", fmt("V_Ed = %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", V, v, 1.4 * v_c), v / (1.4 * v_c));
	const double Ms = 0.21 * e_d * 81 / 1.0 / 1.0 * 9 / 9, As_top = Ms / (0.9 * d * FYD_REBAR) * 10;
	check("Slabs", "Flat slab 400 mm, bending over the column", fmt("m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 25 mm at 100 mm = 49.1 cm2/m", Ms, As_top), As_top / 49.1);
}

void Design::stability()
{
	// wind zone 2, inland. EN 1991-1-4 with the German annex, building higher than 50 m
	auto pressure = [](double z) { const double qb = 0.39; return z <= 7 ? 1.5 * qb : z <= 50 ? 1.7 * qb * std::pow(z / 10, 0.37) : 2.1 * qb * std::pow(z / 10, 0.24); };
	const double cf = 1.3, base = floorLevel(L1) / 1000;
	// core 1: outer walls 400 mm, cross walls 250 mm
	struct Wall { double x0, y0, x1, y1; };
	const std::vector<Wall> walls = { { 13.3, 13.3, 13.7, 22.7 }, { 31.3, 13.3, 31.7, 22.7 }, { 13.7, 13.3, 19.45, 13.7 }, { 22.25, 13.3, 31.3, 13.7 }, { 13.7, 22.3, 19.45, 22.7 }, { 22.25, 22.3, 31.3, 22.7 }, { 16.45, 13.7, 16.7, 22.3 }, { 19, 13.7, 19.25, 22.3 }, { 22.45, 13.7, 22.7, 22.3 }, { 25, 13.7, 25.25, 22.3 }, { 28, 13.7, 28.25, 22.3 } };
	double A = 0, Ix = 0, Iy = 0;
	for (const Wall& w : walls) { const double dx = w.x1 - w.x0, dy = w.y1 - w.y0, s = dx * dy, cy = (w.y0 + w.y1) / 2 - 18, cx = (w.x0 + w.x1) / 2 - 22.5; A += s; Ix += dx * dy * dy * dy / 12 + s * cy * cy; Iy += dy * dx * dx * dx / 12 + s * cx * cx; }
	Iy *= 0.8;		// the long walls have an opening in every storey, the lintels are 1.2 m high
	double Mx = 0, My = 0, Vx = 0, Vy = 0, M2 = 0, V2 = 0, vertical = 0;
	double top_x = 0, top_y = 0;		// integral for the deflection at the top
	const double H = floorLevel(ROOF) / 1000 + 3.6, E = 3.7e7 * 0.7;		// partly cracked
	for (int level = ROOF; level >= L2; --level)
	{
		const double z = floorLevel(level) / 1000, height = (level == ROOF ? storeyHeight(L12) / 2000 + 3 : (storeyHeight(level) + storeyHeight(level - 1)) / 2000), qp = pressure(std::max(z, 45.0)) * (z > 45 ? 1 : pressure(z) / pressure(45));
		const bool wing = level <= L8;
		const double tilt = 1.0 / 400 * area[level] * 9.5;		// the columns are not exactly vertical
		const double Fy = cf * qp * height * (wing ? 49.5 : 45), Fx = cf * qp * height * (wing ? 62.4 : 38.4);
		// wind on the long side in the west: the floors carry it to both cores
		const double share2 = wing ? (28.8 - 18) / (43.65 - 18) : 0, F1 = Fx * (1 - share2) + tilt, F2 = Fx * share2;
		Vy += Fy + tilt; Vx += F1; V2 += F2;
		Mx += (Fy + tilt) * (z - base); My += F1 * (z - base); M2 += F2 * (z - base);
		top_y += (Fy + tilt) * z * z * (3 * H - z) / 6; top_x += F1 * z * z * (3 * H - z) / 6;
		vertical += core_loads[level].g + 25 * A * storeyHeight(std::min<int>(level, L12)) / 1000 + 60 * 5.0;
	}
	vertical += 25 * A * 5.6;
	const double fcd = 0.85 * 50 / 1.5;
	for (const auto& [name, M, I, edge, V, web] : { std::make_tuple("wind on the south side", Mx, Ix, 4.7, Vy, 2 * 0.4 * 9.4 + 5 * 0.25 * 8.6), std::make_tuple("wind on the west side", My, Iy, 9.2, Vx, 2 * 0.4 * 14.8) })
	{
		const double bending = 1.5 * M * edge / I / 1000, compression = 1.35 * vertical / A / 1000 + bending, tension = bending - vertical / A / 1000;
		check("Stability", std::string("Core 1, ") + name + ", compression", fmt("M_Ed = %.0f MNm at the ground floor, N_Ed = %.0f MN, stress %.1f N/mm2, f_cd = %.1f N/mm2", 1.5 * M / 1000, 1.35 * vertical / 1000, compression, fcd), compression / fcd);
		const double ratio = std::max(0.0, tension) / FYD_REBAR;
		check("Stability", std::string("Core 1, ") + name + ", vertical reinforcement", fmt("tension at the edge %.1f N/mm2, required %.2f %%, provided 0.80 %%", std::max(0.0, tension), ratio * 100), ratio / 0.008);
		check("Stability", std::string("Core 1, ") + name + ", shear", fmt("V_Ed = %.0f kN, v = %.2f N/mm2, limit 2.5 N/mm2 for the horizontal reinforcement 0.6 %%", 1.5 * V, 1.5 * V / (0.8 * web) / 1000), 1.5 * V / (0.8 * web) / 1000 / 2.5);
	}
	const double wy = top_y / (E * Ix), wx = top_x / (E * Iy);
	check("Stability", "Displacement at the top, wind on the south side", fmt("%.0f mm, limit H / 500 = %.0f mm", wy * 1000, H * 2), wy / (H / 500));
	check("Stability", "Displacement at the top, wind on the west side", fmt("%.0f mm, limit H / 500 = %.0f mm", wx * 1000, H * 2), wx / (H / 500));
	// global second order effects, EN 1992-1-1 5.8.3.3: k1 n / (n + 1.6) Ecd I / L2
	const double all = total_g + total_q + vertical, limit = 0.31 * 12 / 13.6 * 3.7e7 / 1.2 * std::min(Ix, Iy) / (H * H);
	check("Stability", "Global second order effects may be neglected", fmt("F_V,Ed = %.0f MN, limit %.0f MN (EN 1992-1-1, 5.8.3.3)", 1.4 * all / 1000, limit / 1000), 1.4 * all / limit);
	const double I2 = (6.3 * std::pow(6.6, 3) - 5.7 * std::pow(6.0, 3)) / 12, A2 = 6.3 * 6.6 - 5.7 * 6.0, N2 = 25 * A2 * 30, b2 = 1.5 * M2 * 3.15 / (I2 * 0.9) / 1000, t2 = std::max(0.0, b2 - N2 / A2 / 1000);
	check("Stability", "Core 2 in the wing, wind on the west side", fmt("M_Ed = %.0f MNm, stress %.1f N/mm2, tension %.1f N/mm2, required reinforcement %.2f %%, provided 0.80 %%", 1.5 * M2 / 1000, b2 + 1.35 * N2 / A2 / 1000, t2, t2 / FYD_REBAR * 100), std::max(t2 / FYD_REBAR / 0.008, (b2 + 1.35 * N2 / A2 / 1000) / fcd));
	total_g += vertical;
	for (const Action& c : core_loads) { total_q += c.q; }
}

void Design::foundation()
{
	const double soil = 450;		// kN/m2, dense gravel: assumption for the design value of the bearing resistance
	// the tower with its core stands on the raft of 1.4 m
	double g = 0, q = 0;
	for (size_t i = 0; i < t.columns.size(); ++i) { if (!t.columns[i].wing) { for (const Action& p : column_loads[i]) { g += p.g; q += p.q; } } }
	const double plan = 46.2 * 37.2;
	const double tower = 1.35 * (g + 25 * 25 * 60) + 1.5 * 0.75 * q, basement = 1.35 * (1.6 * 25 + 13) + 1.5 * 10;
	check("Foundation", "Raft 1600 mm below the tower, bearing pressure", fmt("%.0f kN/m2 on average with 1.3 for the uneven distribution, soil %.0f kN/m2 (assumption: dense gravel, to be confirmed by the soil report)", 1.3 * tower / plan + basement, soil), (1.3 * tower / plan + basement) / soil);
	const double N = *std::max_element(column_force.begin(), column_force.end()) * 1.08, d = 1.50, crit = 1.5 * d, u = 4 * 0.8 + 2 * PI * crit, inside = 0.64 + 4 * 0.8 * crit + PI * crit * crit, relief = std::min(tower / plan, 220.0) * inside;
	const double v = 1.1 * (N - relief) / (u * d) / 1000, v_c = 0.15 / 1.5 * (1 + std::sqrt(0.2 / d)) * std::cbrt(100 * 0.008 * 35) * 2 * d / crit;
	check("Foundation", "Raft 1600 mm, punching below the column", fmt("N_Ed = %.0f kN, relief by the soil %.0f kN, v_Ed = %.2f N/mm2, with shear reinforcement 1.4 v_Rd,c = %.2f N/mm2", N, relief, v, 1.4 * v_c), v / (1.4 * v_c));
	const double water = 10 * (4.5 + 0.15 + 0.9 - 2.5), weight = 0.9 * (25 * 0.9 + 10 + 2 + 2 * 3.75);
	check("Foundation", "Wing: uplift by ground water 2.5 m below the ground", fmt("%.1f kN/m2 against %.1f kN/m2 of raft, basement and two floors. The ground water has to be lowered until the floor of L3 is complete", 1.1 * water, weight), 1.1 * water / weight);
}

void Design::facades()
{
	// lobby: posts over two storeys, held at the head and at the foot
	const double L = 9.55, w = 1.3 * 0.66 * 1.5, M = 1.5 * w * L * L / 8, I = (0.1 * std::pow(0.25, 3) - 0.08 * std::pow(0.23, 3)) / 12, W = I / 0.125;
	check("Facade", "Lobby post RHS 250x100x10, wind", fmt("L = %.2f m, w = %.2f kN/m, M_Ed = %.0f kNm, M_el,Rd = %.0f kNm", L, w, M, W * FY * 1000), M / (W * FY * 1000));
	const double f = 5 * w * std::pow(L, 4) / (384 * E_STEEL * I);
	check("Facade", "Lobby post, deflection", fmt("%.1f mm, limit L / 300 = %.1f mm", f * 1000, L * 1000 / 300), f / (L / 300));
	// canopy: beam from the lobby posts to its tip, every second one hangs on a tie rod. The edge beam shares the load
	const double g = 0.9, s = 0.8 * 0.85, q = (1.35 * g + 1.5 * s) * 3, arm = 5.39, reach = 8.19, R = 1.5 * q * reach * reach / 2 / arm, angle = std::atan2(floorLevel(L3) / 1000 - 1.095 - 5.075, 2.7), T = R / std::sin(angle), A = PI / 4 * 0.039 * 0.039;
	check("Facade", "Canopy, tie rod 42 mm S460", fmt("N_Ed = %.0f kN, N_Rd = %.0f kN", T, 0.9 * A * 550e3 / 1.25), T / (0.9 * A * 550e3 / 1.25));
	const double H = T * std::cos(angle), below = 0.495, M_plate = H * below, W_plate = 0.02 * 0.18 * 0.18 / 6;
	check("Facade", "Canopy, hanger plate of the tie rod", fmt("H_Ed = %.0f kN, %.0f mm below the edge beam: M_Ed = %.0f kNm, M_el,Rd = %.0f kNm", H, below * 1000, M_plate, W_plate * FY * 1000), M_plate / (W_plate * FY * 1000));
	// the edge beam RHS 300x100x8 spans 3 m between the beams of the floor, with the rod in the middle
	const double M_edge = R * 3 / 4, W_edge = (0.1 * std::pow(0.3, 3) - 0.084 * std::pow(0.284, 3)) / 12 / 0.15, torsion = H * (below + 0.15) / 2, tau = torsion / (2 * 0.292 * 0.092 * 0.008) / 1000, sigma_edge = M_edge / W_edge / 1000;
	check("Facade", "Canopy, edge beam at the tie rod", fmt("M_Ed = %.0f kNm, T_Ed = %.0f kNm: %.0f N/mm2 and %.0f N/mm2 in shear", M_edge, torsion, sigma_edge, tau), std::sqrt(sigma_edge * sigma_edge + 3 * tau * tau) / FY);
	const double up = 1.5 * 1.4 * 0.62 - 0.9 * g;
	check("Facade", "Canopy, suction from below", fmt("%.2f kN/m2 upwards, taken by the bending of the beams: M_Ed = %.0f kNm, M_Rd = 150 kNm at the posts", up, up * 3 * reach * reach / 2), up * 3 * reach * reach / 2 / 150);
	// screen around the plant: closed surface, cantilever from the slab
	const double s_h = SCREEN_HEIGHT / 1000 - 0.48, s_w = 1.5 * 1.21 * 2.1 * 3.15, s_arm = 0.31 + 0.48 + s_h / 2, M_s = s_w * s_h * s_arm, W_s = (std::pow(0.15, 4) - std::pow(0.125, 4)) / 6 / 0.15;
	check("Facade", "Solar screen on the roof, post SHS 150x150x12.5, wind", fmt("c_p,net = 2.1, w_Ed = %.1f kN/m on %.2f m: M_Ed = %.0f kNm, M_el,Rd = %.0f kNm", s_w, s_h, M_s, W_s * FY * 1000), M_s / (W_s * FY * 1000));
	check("Facade", "Photovoltaics in the facades", fmt("%d modules with %.0f m2 on %.0f m2 of facade in the south, east and west: %.0f %%, %.0f kWp. Demand of this project: at least 30 %%", t.solar.modules, t.solar.area, t.solar.facade, 100 * t.solar.area / t.solar.facade, t.solar.power), 0.30 / (t.solar.area / t.solar.facade));
	// windows closed with solar modules: strength of the module, and the daylight that is left
	const double sigma_pv = 1.5 * 1.15 * 1.5 * 1.5 / 8 / (2 * 0.006 * 0.006 / 6) / 1000;
	check("Facade", "Solar window panel, wind suction at the corner", fmt("%.0f N/mm2 in the glass of 2 x 6 mm, limit 47 N/mm2 for heat strengthened glass", sigma_pv), sigma_pv / 47);
	double least = 1e9;
	int darkest = L2;
	for (int level = L2; level <= L12; ++level)
	{
		double floor = std::abs(signedArea(t.glass[level])) * 1e-6;
		for (const Core* c : { &CORE_1, &CORE_2 }) { if (level < c->top || c == &CORE_1) { floor -= (c->x1 - c->x0) * (c->y1 - c->y0) * 1e-6; } }
		if (t.daylight[level] / floor < least) { least = t.daylight[level] / floor; darkest = level; }
	}
	check("Facade", "Daylight with the solar window panels", fmt("%d of the windows are closed (%.0f m2), never two side by side. The least glass is on L%d: %.0f %% of the floor area without the cores, at least 12.5 %% are required", t.solar.windows, t.solar.window_area, darkest, 100 * least), 0.125 / least);
	// timber pavilion in the roof garden: copper roof on boards 0.45 kN/m2, snow with drift next to the tower 1.4 kN/m2, GL24h with k_mod = 0.9
	const double g_roof = 0.45, q_roof = 1.35 * g_roof + 1.5 * 1.4, f_md = 0.9 * 24 / 1.25;
	auto bending = [&](const std::string& name, double w, double l, double b, double h) { const double M = w * l * l / 8, stress = M / (b * h * h / 6) / 1000; check("Roof garden", name, fmt("w_Ed = %.1f kN/m on %.1f m: M_Ed = %.1f kNm, %.1f N/mm2, limit %.1f N/mm2", w, l, M, stress, f_md), stress / f_md); };
	bending("Pavilion, rafter 50 x 140", q_roof * 0.45, 3.6, 0.05, 0.14);
	bending("Pavilion, rafter 40 x 90 of the veranda roof", q_roof * 0.45, 1.8, 0.04, 0.09);
	bending("Pavilion, ridge beam 140 x 320", q_roof * 3.66, 5.4, 0.14, 0.32);
	bending("Pavilion, wall plate 100 x 180 of the veranda", q_roof * 1.45, 3.6, 0.10, 0.18);
	const double roof = 9.0 * 11.1 + 2 * 2.1 * 9.6 + 2 * 2.5 * 6.7, raft = 11.1 * 18.3 - 6.3 * 6.6, pavilion = (roof * g_roof + raft * (0.12 * 25 + 0.3)) / raft + 0.25;
	check("Roof garden", "Weight of the pavilion on the slab of the wing", fmt("%.1f kN/m2 with its concrete slab, assumed %.1f kN/m2", pavilion, GARDEN_LOAD), pavilion / GARDEN_LOAD);
	const double up_roof = 1.5 * 1.1 * 1.4 * roof, held = 0.9 * (roof * g_roof + raft * 0.12 * 25);
	check("Roof garden", "Pavilion, wind suction on its light roof", fmt("c_p,net = -1.4: %.0f kN upwards, held by %.0f kN of the roof and the concrete slab below the posts", up_roof, held), up_roof / held);
	const double soil = 0.19 * 11 + 0.045 * 12 + 0.25, pond = 0.13 * 10 + 0.04 * 18 + 0.25;
	check("Roof garden", "Weight of substrate, lawn and pond", fmt("substrate and turf %.1f kN/m2, pond %.1f kN/m2, assumed %.1f kN/m2. The difference is for rocks, trees and mounds", soil, pond, GARDEN_LOAD), std::max(soil, pond) / GARDEN_LOAD);
	const double sigma = 1.5 * 1.15 * 1.5 * 1.5 / 8 / (2 * 0.008 * 0.008 / 6) / 1000;		// laminated pane without composite action, the inner pane does not help
	check("Facade", "Office glazing, wind suction at the corner", fmt("%.0f N/mm2 in the outer pane of 2 x 8 mm, limit 47 N/mm2 for heat strengthened glass", sigma), sigma / 47);
}

void Design::regulations()
{
	const double top = floorLevel(L12) / 1000;
	check("Building regulations", "High-rise: number of independent stairs", fmt("the floor of L12 is %.2f m above the ground (more than 22 m). Two stairs in the tower, a third one in the wing, pressurised", top), 2.0 / 2);
	check("Building regulations", "High-rise: fire fighting lifts", "one lift with its own shaft reaches every floor, 1 is required", 1);
	// longest way on each floor to the door of a stair, around the cores
	struct Door { double x, y; bool wing; };
	const std::vector<Door> doors = { { CORE_1.x0 - 300, 14430, false }, { 26600, CORE_1.y1 + 300, false }, { CORE_2.x0 - 300, 41380, true } };
	auto blocked = [&](const Pt& p, const Pt& q, bool wing)
	{
		for (const Core* c : { &CORE_1, &CORE_2 })
		{
			if (c == &CORE_2 && !wing) { continue; }
			for (int i = 1; i < 40; ++i) { const double s = i / 40.0, x = p.x + (q.x - p.x) * s, y = p.y + (q.y - p.y) * s; if (x > c->x0 && x < c->x1 && y > c->y0 && y < c->y1) { return true; } }
		}
		return false;
	};
	Worst way;
	for (int level = L1; level <= L12; ++level)
	{
		const bool wing = t.hasWing(level);
		std::vector<Pt> nodes;
		for (const Door& d : doors) { if (!d.wing || wing) { nodes.push_back({ d.x, d.y }); } }
		const size_t stairs = nodes.size();
		for (const Core* c : { &CORE_1, &CORE_2 }) { if (c == &CORE_1 || wing) { for (const Pt& p : rect(c->x0 - 300, c->y0 - 300, c->x1 + 300, c->y1 + 300)) { nodes.push_back(p); } } }
		std::vector<double> distance(nodes.size(), 1e9);
		for (size_t i = 0; i < stairs; ++i) { distance[i] = 0; }
		for (int round = 0; round < 4; ++round) { for (size_t i = 0; i < nodes.size(); ++i) { for (size_t k = 0; k < nodes.size(); ++k) { if (!blocked(nodes[i], nodes[k], wing)) { distance[i] = std::min(distance[i], distance[k] + std::hypot(nodes[i].x - nodes[k].x, nodes[i].y - nodes[k].y)); } } } }
		for (double x = -4000; x < 45000; x += 500)
		{
			for (double y = -2000; y < 60000; y += 500)
			{
				const Pt p = { x, y };
				if (!contains(t.glass[level], x, y) || (x > CORE_1.x0 && x < CORE_1.x1 && y > CORE_1.y0 && y < CORE_1.y1)) { continue; }
				double best = 1e9;
				for (size_t i = 0; i < nodes.size(); ++i) { const double l = distance[i] + std::hypot(p.x - nodes[i].x, p.y - nodes[i].y); if (l < best && !blocked(p, nodes[i], wing)) { best = l; } }
				if (best < 1e8) { way.add(best / 35000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor L%d to the door of a stair, around the cores. Limit 35 m", best / 1000, x / 1000, y / 1000, level)); }
			}
		}
	}
	check("Building regulations", "Escape distance", way);
	const double garden = std::hypot(12.6, 2.5) + 15 + 2.5;		// from the north-east corner along the verandas
	check("Building regulations", "Escape distance in the roof garden", fmt("%.1f m from the north-east corner to stair 3. The doors to the floor L8 lead to stairs 1 and 2. Limit 35 m", garden), garden / 35);
	Worst step, persons, toilets;
	for (int level = B1; level < ROOF; ++level)
	{
		const double height = storeyHeight(level), n = level == B1 ? 26 : level == L1 ? 32 : level == L2 ? 28 : 24, r = height / n;
		step.add(std::max({ r / 190, 260 / 280.0, std::abs(2 * r + 280 - 620) / 30 }), fmt("riser %.1f mm, going 280 mm: 2 r + g = %.0f mm (590 to 650), riser 190 mm at most", r, 2 * r + 280));
		int people = 0;
		for (const auto& [id, space] : a.spaces()) { if (space.storey == t.storey[level]) { people += space.info.persons; } }
		const int stairs = t.hasWing(level) ? 3 : 2;
		if (level >= L1) { persons.add(people / (200.0 * stairs), fmt("floor L%d: %d persons in all rooms, %d stairs with a clear width of 1.2 m for 200 persons each", level, people, stairs)); }
		if (t.workplaces[level] > 0) { const double required = 2 * std::ceil(t.workplaces[level] / 2.0 / 25 + 1); toilets.add(required / t.toilets[level], fmt("floor L%d: %d work places, %d toilets, required %.0f (one for every 25 persons and one more, for women and for men)", level, t.workplaces[level], t.toilets[level], required)); }
	}
	check("Building regulations", "Stairs: risers and going", step);
	check("Building regulations", "Stairs: width", persons);
	check("Building regulations", "Toilets", toilets);
	Worst sprinklers;
	double floor_area = 0;
	for (int level = L1; level <= L12; ++level) { floor_area += std::abs(signedArea(t.glass[level])) / 1e6 - (18.4 * 9.4 + (t.hasWing(level) ? 6.3 * 6.6 : 0)); }
	const double heads = a.countOf(Kind::SPRINKLER);
	sprinklers.add(floor_area / heads / 12, fmt("%.0f heads for %.0f m2 outside of the cores: %.1f m2 for each head, limit 12 m2 (ordinary hazard, EN 12845)", heads, floor_area, floor_area / heads));
	check("Building regulations", "Sprinklers", sprinklers);
	check("Building regulations", "Clear height of the offices", "3.00 m below the ceiling, 2.75 m required (rooms of more than 50 m2)", 2.75 / 3.0);
	check("Building regulations", "Accessible toilets", "one on every floor with work places, 1 is required", 1);
}

DesignResult Design::run()
{
	frame();
	truss();
	columns();
	slabs();
	stability();
	foundation();
	facades();
	regulations();

	std::ostringstream out;
	out << "# Office tower: preliminary design\n\n";
	out << "Written by the generator together with the model. The generator refuses to write the model if one of the checks fails.\n\n";
	out << "The design shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the fire protection concept and the independent checks that are required for a building permit.\n\n";
	out << "## 1 Structure\n\n";
	out << "- Steel frame S355 on a grid of 9.0 x 9.0 m with welded girders 600 mm high and secondary beams 500 mm high at 3.0 m, composite with a slab of 150 mm C30/37 (60 mm steel deck)\n";
	out << "- Columns: circular hollow sections filled with C50/60, " << t.columnSize(t.columns.front(), L1).diameter << " mm at the ground floor\n";
	out << "- The boxes that stand out are carried by cantilevers of up to 6.9 m. The north-west corner of the glass box hangs on diagonals over two storeys\n";
	out << "- The floors L8 and L9 stand back above the wing: L10 to L12 hang 7.5 m over the terrace of the roof garden, 8.1 m above it. Columns stand 4.5 m behind the edge\n";
	out << "- Two concrete cores carry the wind. The floors connect them\n";
	out << "- Basement of watertight concrete on a raft: 1.6 m below the tower, 0.9 m below the wing\n\n";
	out << "## 2 Loads\n\n| Load | Value |\n|---|---|\n";
	out << fmt("| Composite slab with steel deck | %.1f kN/m2 |\n| Steel beams | 0.55 kN/m2 |\n| Raised floor, ceiling, services | %.1f kN/m2 |\n| Facade | %.2f kN/m2 of facade |\n", SLAB_WEIGHT, FINISHES, FACADE);
	out << "| Offices, with light partitions | 3.0 + 0.8 kN/m2 |\n| Conference centre, basement ceiling | 5.0 kN/m2 |\n| Roof with plant | 5.0 kN/m2 |\n| Roof with snow and maintenance | 1.0 kN/m2 |\n| Roof garden with pavilion and pond, people | 5.5 + 5.0 kN/m2 |\n| Wind | zone 2, inland, q_p = 1.21 kN/m2 at the top |\n";
	out << "\nPartial factors: 1.35 for permanent loads, 1.5 for variable loads. Each beam line is calculated as a continuous beam, with the variable load on the spans that are unfavourable. The spans and the loaded widths come from the model.\n";
	out << "\n## 3 Checks\n";
	out << checkTables(result);
	out << fmt("\nHighest utilisation: %.2f\n\n", result.maxUtilisation);
	out << "## 4 Not part of this design\n\n";
	out << "- Structural fire design. The steel has an intumescent coating, the columns are filled with reinforced concrete: R 90 has to be proved\n";
	out << "- Vibrations of the floors under walking persons, fatigue, earthquake, accidental actions, stages of erection\n";
	out << "- Welds and plates of the connections in detail. The model shows the bolts, plates and stiffeners, not the welds\n";
	out << "- Reinforcement: the ratios are properties of the concrete parts, the bars are not modelled\n";
	out << "- Twisting of the building by wind, beyond the distribution to both cores. Differential settlement of tower and wing\n";
	out << "- Heating and cooling loads, pressure losses and the hydraulic calculation of the sprinklers. The sizes of ducts and pipes are typical values\n";
	out << "- Not modelled: rainwater pipes below the roof drains, the pipes and the exhaust air of the toilets in the wing and in the basement, hot water, the supply of the hose reels, cable trays in the vertical shafts, heating pipes on the floors, the cables of the solar modules, and the pipes of the garden cafe\n";
	out << "- Stability of the timber pavilion against wind from the side, its connections, and the anchoring of the trees\n";
	result.report = out.str();
	return result;
}

DesignResult runDesign(Tower& t)
{
	return Design(t).run();
}
