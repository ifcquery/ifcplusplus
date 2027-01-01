#include "Design.h"

#include <algorithm>

#include "OrganPipes.h"

// Preliminary design after the Eurocodes. Each floor is calculated as a grid of strips of 500 mm on the columns and cores of the model, so it checks what is really
// in the file. Units: kN, m, and N/mm2 for stresses

namespace
{
	const double CELL = 0.5, FACADE = 0.9, FIRE_WALL = 21, BALUSTRADE = 1.5;		// kN/m2 of facade, kN/m
	const double E_CONCRETE = 3.5e7, LONG_TERM = 4;		// factor on the elastic deflection for cracks and creep
	const double SOIL = 7.5, PAVEMENT = 1.6, SNOW = 0.68;

	// Slab on points and walls: beams in both directions, with a small torsional stiffness. The free ends of the matrix are eliminated within its band
	struct Grid
	{
		struct Node { int i, k; double x, y; int support; };		// support: -1 none, otherwise column, or 1000 for walls
		std::vector<Node> nodes;
		std::map<std::pair<int, int>, int> at;
		double thickness;
		int band = 0;
		std::vector<std::vector<double> > K;

		static const std::array<std::array<double, 4>, 4>& bending()
		{
			static const double l = CELL;
			static const std::array<std::array<double, 4>, 4> k = { { { 12, 6 * l, -12, 6 * l }, { 6 * l, 4 * l * l, -6 * l, 2 * l * l }, { -12, -6 * l, 12, -6 * l }, { 6 * l, 2 * l * l, -6 * l, 4 * l * l } } };
			return k;
		}
		double stiffness() const { return E_CONCRETE * CELL * std::pow(thickness, 3) / 12 / std::pow(CELL, 3); }
		int neighbour(const Node& n, bool y, int step) const { const auto f = at.find({ n.i + (y ? 0 : step), n.k + (y ? step : 0) }); return f == at.end() ? -1 : f->second; }

		void build()
		{
			for (size_t n = 0; n < nodes.size(); ++n) { at[{ nodes[n].i, nodes[n].k }] = static_cast<int>(n); }
			for (size_t n = 0; n < nodes.size(); ++n) { band = std::max(band, 3 * (neighbour(nodes[n], false, 1) - static_cast<int>(n)) + 3); }
			band = std::max(band, 6);
			K.assign(3 * nodes.size(), std::vector<double>(band, 0));
			auto add = [&](int r, int c, double v) { if (c >= r) { K[r][c - r] += v; } };
			for (size_t n = 0; n < nodes.size(); ++n)
			{
				for (bool y : { false, true })
				{
					const int m = neighbour(nodes[n], y, 1), a = 3 * static_cast<int>(n), b = 3 * m, turn = y ? 2 : 1, twist = y ? 1 : 2;
					if (m < 0) { continue; }
					const int dof[4] = { a, a + turn, b, b + turn };
					for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) { add(dof[i], dof[j], stiffness() * bending()[i][j]); } }
					const double t = 0.3 * stiffness() * CELL * CELL;
					add(a + twist, a + twist, t); add(b + twist, b + twist, t); add(a + twist, b + twist, -t);
				}
				if (nodes[n].support >= 0) { for (int i = 0; i < (nodes[n].support == 1000 ? 3 : 1); ++i) { K[3 * n + i][0] += 1e12; } }
				for (int i = 1; i < 3; ++i) { K[3 * n + i][0] += 1e-3; }
			}
			const int dof = static_cast<int>(K.size());
			for (int i = 0; i < dof; ++i)
			{
				for (int j = 1; j < band && i + j < dof; ++j)
				{
					if (K[i][j] == 0) { continue; }
					const double r = K[i][j] / K[i][0];
					for (int k = j; k < band; ++k) { K[i + j][k - j] -= r * K[i][k]; }
				}
			}
		}
		std::vector<double> solve(const std::vector<double>& load) const
		{
			const int dof = static_cast<int>(K.size());
			std::vector<double> f(dof, 0);
			for (size_t n = 0; n < nodes.size(); ++n) { f[3 * n] = load[n]; }
			for (int i = 0; i < dof; ++i) { for (int j = 1; j < band && i + j < dof; ++j) { f[i + j] -= K[i][j] / K[i][0] * f[i]; } }
			for (int i = dof - 1; i >= 0; --i) { for (int j = 1; j < band && i + j < dof; ++j) { f[i] -= K[i][j] * f[i + j]; } f[i] /= K[i][0]; }
			return f;
		}
		// moment per m in the middle of the strip from n to its neighbour, positive: tension below
		double moment(const std::vector<double>& f, int n, bool y) const
		{
			const int m = neighbour(nodes[n], y, 1), turn = y ? 2 : 1;
			return m < 0 ? 0 : -stiffness() * CELL * CELL * (f[3 * m + turn] - f[3 * n + turn]) / CELL;
		}
	};

	class Design
	{
	public:
		explicit Design(OrganPipes& pipes) : t(pipes), column_loads(pipes.columns.size(), std::vector<Action>(NUM_LEVELS)), column_moments(pipes.columns.size(), std::vector<double>(NUM_LEVELS, 0)), core_loads(NUM_LEVELS) {}
		DesignResult run();

	private:
		void check(const std::string& group, const std::string& name, const std::string& detail, double u) { result.checks.push_back({ group, name, detail, u }); result.maxUtilisation = std::max(result.maxUtilisation, u); }
		void check(const std::string& group, const std::string& name, const Worst& w) { check(group, name, w.detail, w.utilisation); }
		Load load(int level, double x, double y) const;
		void floors();
		void columns();
		void stability();
		void foundation();
		void regulations();

		OrganPipes& t;
		DesignResult result;
		std::vector<std::vector<Action> > column_loads;
		std::vector<std::vector<double> > column_moments;
		std::vector<Action> core_loads;
		std::vector<double> column_force;
		double column_g = 0, column_q = 0, core_g = 0, core_q = 0, core_walls = 0;
	};
}

Load Design::load(int level, double x, double y) const
{
	const double g = 25 * plateBelow(level) / 1000;
	if (level == L1) { return { g + 2.5, 5.0 }; }
	if (level == ROOF) { return { g + 1.6, 1.0 }; }		// gravel, maintenance or snow
	if (!contains(t.glass[level], x, y))
	{
		const bool bed = std::any_of(std::begin(PIPES), std::end(PIPES), [&](const Pipe& p) { return p.roof() == level && std::hypot(p.x - x, p.y - y) < 2600; });
		return { g + (bed ? SOIL : PAVEMENT), 4.0 };
	}
	return { g + FINISHES, level == PLANT ? 7.5 : level == LOUNGE ? 5.0 : 3.8 };		// offices 3.0 with light partitions 0.8
}

void Design::floors()
{
	std::map<int, std::map<std::string, Worst> > worst;		// 0: flat slab 280, 1: slab above the basement
	for (int level = L1; level <= ROOF; ++level)
	{
		const bool ground = level == L1;
		const Polygon outline = ground ? BASEMENT : offsetPolygon(t.slab[level], { SLAB_EDGE });
		const std::vector<Rect> cores = coresAt(std::max<int>(L1, level - 1));		// the walls below the slab
		const Rect box = bounds(outline);
		Grid grid;
		grid.thickness = plateBelow(level) / 1000;
		const double d = grid.thickness - 0.045;
		auto edge = [&](double x, double y) { return behind(outline, x, y); };
		for (int i = 0; box.x0 + 500 * i < box.x1; ++i)
		{
			for (int k = 0; box.y0 + 500 * k < box.y1; ++k)
			{
				const double x = box.x0 + 500 * i, y = box.y0 + 500 * k;
				if (!contains(outline, x, y)) { continue; }
				const bool wall = std::any_of(cores.begin(), cores.end(), [&](const Rect& r) { return x > r.x0 - 100 && x < r.x1 + 100 && y > r.y0 - 100 && y < r.y1 + 100; }) || (ground && edge(x, y) < BASEMENT_WALL);
				grid.nodes.push_back({ i, k, x, y, wall ? 1000 : -1 });
			}
		}
		auto nearest = [&](double x, double y) { size_t best = 0; for (size_t n = 0; n < grid.nodes.size(); ++n) { if (std::hypot(grid.nodes[n].x - x, grid.nodes[n].y - y) < std::hypot(grid.nodes[best].x - x, grid.nodes[best].y - y)) { best = n; } } return best; };
		std::vector<int> node_of(t.columns.size(), -1);
		for (size_t c = 0; c < t.columns.size(); ++c)
		{
			const Column& column = t.columns[c];
			if (column.to < level || (column.from >= level && !ground) || column.from > level || (ground && !contains(outline, column.x, column.y))) { continue; }
			const size_t n = nearest(column.x, column.y);
			if (grid.nodes[n].support >= 0) { continue; }
			grid.nodes[n].support = static_cast<int>(c);
			node_of[c] = static_cast<int>(n);
		}
		grid.build();
		std::vector<double> g(grid.nodes.size()), q(grid.nodes.size());
		for (size_t n = 0; n < grid.nodes.size(); ++n) { const Load l = load(level, grid.nodes[n].x, grid.nodes[n].y); g[n] = l.g * CELL * CELL; q[n] = l.q * CELL * CELL; }
		if (!ground)
		{
			auto along = [&](const Pt& a, const Pt& b, double weight) { const double l = std::hypot(b.x - a.x, b.y - a.y); const int parts = std::max(1, static_cast<int>(l / 400)); for (int i = 0; i < parts; ++i) { const double s = (i + 0.5) / parts; g[nearest(a.x + s * (b.x - a.x), a.y + s * (b.y - a.y))] += weight * l / parts / 1000; } };
			const Polygon& p = t.glass[level];
			for (size_t i = 0; i < p.size(); ++i) { const Pt& b = p[(i + 1) % p.size()]; along(p[i], b, atNeighbour(p[i], b) ? FIRE_WALL : FACADE * storeyHeight(level) / 1000); }
			for (const Terrace& r : terraces()) { if (r.level == level) { for (size_t i = 0; i < r.free_edges; ++i) { along(r.outline[i], r.outline[i + 1], atNeighbour(r.outline[i], r.outline[i + 1]) ? 5 : BALUSTRADE); } } }
		}
		const std::vector<double> fg = grid.solve(g), fq = grid.solve(q);
		std::vector<double> f(fg.size());
		for (size_t i = 0; i < f.size(); ++i) { f[i] = G_FACTOR * fg[i] + 1.1 * Q_FACTOR * fq[i]; }		// 1.1: variable loads on single bays
		auto& w = worst[ground];
		const std::string where = "floor " + t.levelName(level);
		auto place = [&](double x, double y) { return fmt("%s, x = %.1f m, y = %.1f m", where.c_str(), x / 1000, y / 1000); };
		const double top = ground ? 49.1e-4 : 31.4e-4, bottom = ground ? 20.1e-4 : 15.4e-4, fcd = 0.85 * (ground ? 35 : 40) / 1.5;
		auto resistance = [&](double As) { const double x = As * FYD_REBAR / fcd; return As * FYD_REBAR * 1000 * (d - x / 2); };
		for (size_t n = 0; n < grid.nodes.size(); ++n)
		{
			const Grid::Node& node = grid.nodes[n];
			for (bool y : { false, true })
			{
				const int m = grid.neighbour(node, y, 1);
				if (m < 0 || (node.support == 1000 && grid.nodes[m].support == 1000)) { continue; }
				// mean value of three strips
				double M = 0;
				int number = 0;
				for (int s : { -1, 0, 1 }) { const int side = s == 0 ? static_cast<int>(n) : grid.neighbour(node, !y, s); if (side >= 0 && grid.neighbour(grid.nodes[side], y, 1) >= 0) { M += grid.moment(f, side, y); ++number; } }
				M /= number;
				if (M > 0) { w["Bending in the bays"].add(M / resistance(bottom), place(node.x, node.y) + fmt(": m_Ed = %.0f kNm/m, m_Rd = %.0f kNm/m with %.1f cm2/m below", M, resistance(bottom), bottom * 1e4)); }
				else { w["Bending at the supports"].add(-M / resistance(top), place(node.x, node.y) + fmt(": m_Ed = %.0f kNm/m, m_Rd = %.0f kNm/m with %.1f cm2/m above", -M, resistance(top), top * 1e4)); }
			}
			// EN 1992-1-1, 7.4.1: span / 250. The span is the shortest distance of two supports on opposite sides, or twice the length of a cantilever
			std::vector<Pt> supports;
			for (size_t c = 0; c < t.columns.size(); ++c) { if (node_of[c] >= 0) { supports.push_back({ t.columns[c].x, t.columns[c].y }); } }
			for (const Rect& r : cores) { supports.push_back({ std::clamp(node.x, r.x0, r.x1), std::clamp(node.y, r.y0, r.y1) }); }
			if (ground) { for (size_t e = 0; e < BASEMENT.size(); ++e) { const Pt &p = BASEMENT[e], &q = BASEMENT[(e + 1) % BASEMENT.size()]; const double dx = q.x - p.x, dy = q.y - p.y, u = std::clamp(((node.x - p.x) * dx + (node.y - p.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0); supports.push_back({ p.x + u * dx, p.y + u * dy }); } }
			double cantilever = 1e9, span = 1e9;
			for (size_t c = 0; c < supports.size(); ++c)
			{
				const double ax = supports[c].x - node.x, ay = supports[c].y - node.y, l = std::hypot(ax, ay);
				cantilever = std::min(cantilever, l);
				for (size_t e = 0; e < c; ++e)
				{
					const double bx = supports[e].x - node.x, by = supports[e].y - node.y, k = std::hypot(bx, by);
					if (ax * bx + ay * by < -0.866 * l * k) { span = std::min(span, std::hypot(ax - bx, ay - by)); }		// 150 degrees
				}
			}
			if (cantilever < 500) { continue; }
			const bool free = span > 1e8;
			const double sag = LONG_TERM * (fg[3 * n] + 0.3 * fq[3 * n]) * 1000, limit = (free ? 2 * cantilever : span) / 250;
			w[free ? "Deflection of the edges" : "Deflection in the bays"].add(sag / limit, place(node.x, node.y) + fmt(": %.1f mm with cracks and creep, %s %.2f m, limit %.1f mm", sag, free ? "cantilever" : "span", (free ? cantilever : span) / 1000, limit));
		}
		double all_g = 0, all_q = 0;
		for (size_t n = 0; n < g.size(); ++n) { all_g += g[n]; all_q += q[n]; }
		for (size_t c = 0; c < t.columns.size(); ++c)
		{
			const int n = node_of[c];
			if (n < 0) { continue; }
			// the force in the support
			auto force = [&](const std::vector<double>& u) { return 1e12 * u[3 * n]; };
			const Action r = { force(fg), force(fq) };
			column_loads[c][level] = r;
			all_g -= r.g;
			all_q -= r.q;
			double unequal = 0;
			for (bool y : { false, true }) { const int before = grid.neighbour(grid.nodes[n], y, -1); unequal = std::max(unequal, std::abs(grid.moment(f, n, y) - (before < 0 ? 0 : grid.moment(f, before, y)))); }
			column_moments[c][level] = unequal * CELL;
			const Column& column = t.columns[c];
			const double D = (ground ? 700 : t.columnSize(column, level - 1).diameter + 80) / 1000, V = r.g * G_FACTOR + r.q * 1.1 * Q_FACTOR;
			const int parts = 72;
			int inside = 0;
			for (int i = 0; i < parts; ++i) { const double angle = 2 * PI * i / parts, radius = 1000 * (D / 2 + 2 * d); const double x = column.x + radius * std::cos(angle), y = column.y + radius * std::sin(angle); if (contains(outline, x, y)) { ++inside; } }
			const double u1 = 2 * PI * (D / 2 + 2 * d) * inside / parts, beta = inside < parts ? 1.4 : 1.15, v = beta * V / (u1 * d) / 1000, v_c = 0.12 * std::min(2.0, 1 + std::sqrt(0.2 / d)) * std::cbrt(100 * std::min(0.02, top / d) * (ground ? 35 : 40));
			w["Punching"].add(v / (1.4 * v_c), fmt("%s, column %s: V_Ed = %.0f kN, v_Ed = %.2f N/mm2 on u_1 = %.2f m, 1.4 v_Rd,c = %.2f N/mm2 with shear reinforcement", where.c_str(), column.axis.c_str(), V, v, u1, 1.4 * v_c));
		}
		core_loads[level] = { all_g, all_q };
	}
	for (const auto& [ground, checks] : worst) { for (const auto& [name, w] : checks) { check("Slabs", std::string(ground ? "Slab 400 mm above the basement: " : "Flat slab 280 mm: ") + name, w); } }
}

void Design::columns()
{
	column_force.assign(t.columns.size(), 0);
	std::map<std::string, Worst> worst;
	Worst concrete;
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		double g = 0, q = 0;
		int floors = 0;
		for (int level = c.to - 1; level >= c.from; --level)
		{
			const Tube size = t.columnSize(c, level);
			const double d = size.diameter / 1000, di = d - 2 * size.thickness / 1000, Aa = PI / 4 * (d * d - di * di), Ac = PI / 4 * di * di, As = 0.03 * Ac, L = storeyHeight(level) / 1000;
			g += column_loads[i][level + 1].g + (Aa * 7850 + Ac * 2500) * 9.81e-3 * L;
			q += column_loads[i][level + 1].q;
			++floors;
			const double reduction = floors > 2 ? 0.7 + 0.6 / floors : 1, N = G_FACTOR * g + Q_FACTOR * reduction * q;
			// composite column, EN 1994-1-1 6.7.3, buckling curve a
			const double fcd = 50 / 1.5, N_pl = (Aa * FY + Ac * fcd + As * FYD_REBAR) * 1000, N_plk = (Aa * FY + Ac * 50 + As * 500) * 1000;
			const double EI = E_STEEL * PI / 64 * (std::pow(d, 4) - std::pow(di, 4)) + 0.6 * 3.7e7 / 1.8 * PI / 64 * std::pow(di, 4), N_cr = PI * PI * EI / (L * L), X = chi(std::sqrt(N_plk / N_cr), 0.21);
			// bending from the slab: shared by the columns above and below it
			const double M = N * L / 300 + (floors == 1 ? 1.0 : 0.5) * std::max(column_moments[i][level + 1], level == L1 ? 0.0 : column_moments[i][level]);
			const double W = (std::pow(d, 3) - std::pow(di, 3)) / 6, M_pl = W * FY * 1000 + 0.5 * std::pow(di, 3) / 12 * fcd * 1000;
			const double u = std::max(N / (X * N_pl), N / N_pl + M / (0.9 * M_pl) * 0.8);
			worst[fmt("CHS %gx%g", size.diameter, size.thickness)].add(u, fmt("column %s on floor %s: N_Ed = %.0f kN, N_b,Rd = %.0f kN, M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm, L = %.2f m", c.axis.c_str(), t.levelName(level).c_str(), N, X * N_pl, M, M_pl, L));
			column_force[i] = N;
		}
		column_g += g;
		column_q += q;
		if (column_loads[i][L1].g == 0) { continue; }
		column_force[i] += column_loads[i][L1].design() + 1.35 * 25 * PI / 4 * 0.49 * 5;
		const double b = 0.7, Rd = (PI / 4 * b * b * 0.85 * 50 / 1.5 + 16 * PI / 4 * 0.028 * 0.028 * FYD_REBAR) * 1000 * 0.95;
		concrete.add(column_force[i] / Rd, fmt("column %s: N_Ed = %.0f kN, N_Rd = %.0f kN (C50/60, 16 bars 28 mm, 5 %% for the second order effects)", c.axis.c_str(), column_force[i], Rd));
	}
	for (const auto& [name, w] : worst) { check("Columns", name + ", filled with C50/60", w); }
	check("Columns", "Concrete column 700 mm in the basement", concrete);
	// on the wall of the basement the force spreads over the thickness and the length of the base plate
	Worst wall;
	for (size_t i = 0; i < t.columns.size(); ++i) { const Column& c = t.columns[i]; if (c.from == L1 && contains(BASEMENT, c.x, c.y) && column_loads[i][L1].g == 0) { const double R = 0.85 * 50 / 1.5 * 1000 * BASEMENT_WALL / 1000 * 1.0; wall.add(column_force[i] / R, fmt("column %s: N_Ed = %.0f kN, N_Rd = %.0f kN on a length of 1.0 m", c.axis.c_str(), column_force[i], R)); } }
	if (wall.utilisation > 0) { check("Columns", fmt("Basement wall %.0f mm below a column", BASEMENT_WALL), wall); }
}

void Design::stability()
{
	// wind zone 2, inland, EN 1991-1-4 with the German annex. The slabs connect the three cores, so they bend together and share the moment by their stiffness
	auto pressure = [](double z) { const double qb = 0.39; return z <= 7 ? 1.5 * qb : z <= 50 ? 1.7 * qb * std::pow(z / 10, 0.37) : 2.1 * qb * std::pow(z / 10, 0.24); };
	const double cf = 1.3;		// a group of cylinders with grooves between them, like a body with edges
	struct Walls
	{
		const char* name;
		int top;
		std::vector<Rect> walls;		// m
		double A = 0, x = 0, y = 0, I[2] = { 0, 0 }, web[2] = { 0, 0 }, edge[2] = { 0, 0 };		// 0: wind along x, 1: wind along y
		Walls(const char* core, int last, const std::vector<Rect>& parts) : name(core), top(last), walls(parts)
		{
			for (const Rect& w : walls) { const double part = (w.x1 - w.x0) * (w.y1 - w.y0); A += part; x += part * (w.x0 + w.x1) / 2; y += part * (w.y0 + w.y1) / 2; }
			x /= A; y /= A;
			for (const Rect& w : walls)
			{
				const double dx = w.x1 - w.x0, dy = w.y1 - w.y0, cx = (w.x0 + w.x1) / 2 - x, cy = (w.y0 + w.y1) / 2 - y;
				I[0] += dy * dx * dx * dx / 12 + dx * dy * cx * cx;
				I[1] += dx * dy * dy * dy / 12 + dx * dy * cy * cy;
				web[dx > dy ? 0 : 1] += dx * dy;
				edge[0] = std::max({ edge[0], w.x1 - x, x - w.x0 });
				edge[1] = std::max({ edge[1], w.y1 - y, y - w.y0 });
			}
			for (double& i : I) { i *= 0.8; }		// doors in every storey
			for (double& i : web) { i *= 0.75; }
		}
	};
	const std::vector<Walls> cores = {
		Walls("Main core", CORES[0].top, { { 27.075, 13.6, 27.475, 20.4 }, { 38.525, 13.6, 38.925, 20.4 }, { 27.475, 20.0, 38.525, 20.4 }, { 27.475, 13.6, 30.075, 14.0 }, { 35.925, 13.6, 38.525, 14.0 }, { 30.225, 14, 30.475, 20 }, { 35.525, 14, 35.775, 20 }, { 30.475, 14.55, 35.525, 14.8 },
			{ 30.075, 11.85, 30.475, 14 }, { 35.525, 11.85, 35.925, 14 }, { 30.475, 11.85, 35.525, 12.25 } }),
		Walls("Northern core", CORES[1].top, { { 18.365, -0.9, 18.765, 5.3 }, { 26.235, -0.9, 26.635, 5.3 }, { 18.765, -0.9, 26.235, -0.5 }, { 18.765, 4.9, 26.235, 5.3 }, { 18.765, 2.25, 26.235, 2.5 } }),
		Walls("Southern core", CORES[2].top, { { 18.365, 28.7, 18.765, 34.9 }, { 26.235, 28.7, 26.635, 34.9 }, { 18.765, 34.5, 26.235, 34.9 }, { 18.765, 28.7, 26.235, 29.1 }, { 18.765, 31.5, 26.235, 31.75 } }) };
	const double H = floorLevel(ROOF) / 1000, E = 3.8e7 * 0.7;		// partly cracked
	double least[2] = { 0, 0 };		// stiffness of all cores, mean value over the height
	for (int level = L1; level <= PLANT; ++level) { for (int d : { 0, 1 }) { for (const Walls& c : cores) { if (level <= c.top) { least[d] += c.I[d] * storeyHeight(level) / 1000 / H; } } } }
	std::vector<double> weight(cores.size(), 0);
	for (size_t i = 0; i < cores.size(); ++i) { weight[i] = 25 * cores[i].A * floorLevel(cores[i].top + 1) / 1000; core_walls += weight[i]; }
	for (int level = L2; level <= ROOF; ++level)
	{
		// floor loads by the area of the cores in this storey, and 50 kN of stairs
		double total = 0;
		for (const Walls& c : cores) { if (level - 1 <= c.top) { total += c.A; } }
		for (size_t i = 0; i < cores.size(); ++i) { if (level - 1 <= cores[i].top) { weight[i] += core_loads[level].g * cores[i].A / total + 50; } }
		core_g += core_loads[level].g;
		core_q += core_loads[level].q;
	}
	const double all = 1.35 * (column_g + core_g + core_walls) + 1.5 * 0.725 * (column_q + core_q), fcd = 0.85 * 50 / 1.5, rebar = 0.02;
	const char* names[2] = { "wind along x", "wind along y" };
	for (int d : { 0, 1 })
	{
		// EN 1992-1-1, 5.8.3.3 and annex H: buckling load of the cores, and the factor on the horizontal loads
		const double buckling = 3.1 * 24 / 25.6 * 3.8e7 / 1.2 * least[d] / (H * H), factor = 1 / (1 - all / buckling);
		check("Stability", std::string("Buckling of all cores, ") + names[d], fmt("F_V,Ed = %.0f MN, F_V,B = %.0f MN: more than 10 %%, so the horizontal loads get a factor of %.2f. Limit 30 %%", all / 1000, buckling / 1000, factor), all / buckling / 0.3);
		std::vector<double> force(NUM_LEVELS, 0), shear(NUM_LEVELS, 0), moment(NUM_LEVELS, 0);
		double T = 0;
		for (int level = ROOF; level >= L2; --level)
		{
			const double z = floorLevel(level) / 1000, high = storeyHeight(level - 1) / 2000 + (level == ROOF ? (HIGHEST - floorLevel(ROOF)) / 1000 : storeyHeight(level) / 2000);
			const Rect m = bounds(t.glass[level]);
			const double b = (d ? m.x1 - m.x0 : m.y1 - m.y0) / 1000, F = cf * pressure(z + high / 2) * high * b, tilt = std::abs(signedArea(t.slab[level])) / 1e6 * 11 / 400;
			force[level] = factor * (F + tilt);
			// middle of the stiffness of the cores in this storey
			double sum = 0, at = 0;
			for (const Walls& c : cores) { if (level - 1 <= c.top) { sum += c.I[d]; at += c.I[d] * (d ? c.x : c.y); } }
			T += factor * F * (std::abs((d ? m.x0 + m.x1 : m.y0 + m.y1) / 2000 - at / sum) + 0.1 * b);
		}
		// shear and moment at the lower end of each storey, then the displacement from the curvature
		for (int level = PLANT; level >= L1; --level) { shear[level] = shear[level + 1] + force[level + 1]; moment[level] = moment[level + 1] + shear[level] * storeyHeight(level) / 1000; }
		double turn = 0, top = 0;
		for (int level = L1; level <= PLANT; ++level)
		{
			double sum = 0;
			for (const Walls& c : cores) { if (level <= c.top) { sum += c.I[d]; } }
			const double h = storeyHeight(level) / 1000, bend = (moment[level] + moment[level + 1]) / 2 / (E * sum) * h;
			top += (turn + bend / 2) * h;
			turn += bend;
		}
		// each core at the ground floor, and the main core where the others end
		for (size_t i = 0; i < cores.size(); ++i)
		{
			const Walls& c = cores[i];
			Worst compression, vertical, web;
			for (int level = L1; level <= c.top; ++level)
			{
				double sum = 0;
				for (const Walls& o : cores) { if (level <= o.top) { sum += o.I[d]; } }
				const double part = c.I[d] / sum, M = 1.5 * moment[level] * part, V = 1.5 * shear[level] * part, N = weight[i] * (floorLevel(c.top + 1) - floorLevel(level)) / floorLevel(c.top + 1);
				const double bending = M * c.edge[d] / c.I[d] / 1000, stress = 1.35 * N / c.A / 1000 + bending, tension = std::max(0.0, bending - N / c.A / 1000);
				const std::string floor = "floor " + t.levelName(level);
				compression.add(stress / fcd, fmt("%s: M_Ed = %.0f MNm, N_Ed = %.0f MN, stress %.1f N/mm2, f_cd = %.1f N/mm2", floor.c_str(), M / 1000, 1.35 * N / 1000, stress, fcd));
				vertical.add(tension / FYD_REBAR / rebar, fmt("%s: tension at the edge %.1f N/mm2, required %.2f %%, provided %.2f %%", floor.c_str(), tension, tension / FYD_REBAR * 100, rebar * 100));
				// torsion: a pair of forces along x in the two side cores, 29.6 m apart
				const double pair = i > 0 && d == 0 ? 1.5 * T / 29.6 : 0, v = (V + pair) / c.web[d] / 1000;
				web.add(v / 3.6, fmt("%s: V_Ed = %.0f kN, %.2f N/mm2, limit 3.6 N/mm2 for the horizontal reinforcement 0.9 %%", floor.c_str(), V + pair, v));
			}
			const std::string name = std::string(c.name) + ", " + names[d];
			check("Stability", name + ", compression", compression);
			check("Stability", name + ", vertical reinforcement", vertical);
			check("Stability", name + ", shear" + (i > 0 && d == 0 ? " and torsion" : ""), web);
		}
		check("Stability", std::string("Displacement at the top, ") + names[d], fmt("%.0f mm, limit H / 500 = %.0f mm", top * 1000, H * 2), top / (H / 500));
	}
}

void Design::foundation()
{
	const double l = (slabTop(L1) - GROUND_PLATE - RAFT_TOP) / 1000;		// height of the basement
	const double A = std::abs(signedArea(offsetPolygon(BASEMENT, { -300 }))) / 1e6, bottom = (RAFT_TOP - RAFT) / 1000, water = 10 * (GROUND_WATER / 1000 - bottom);
	// bored piles in dense sand and gravel: assumption for the characteristic values, to be confirmed by the soil report and by load tests
	auto pile = [](double diameter, double length) { const double d = diameter / 1000; return (PI * d * length / 1000 * 90 + PI / 4 * d * d * 3500) / 1.4; };
	const double R = pile(PILE, PILE_LENGTH), soil = 200;
	double inner = 0, wall_length = 0, permanent = 0;
	Worst outer;
	for (size_t i = 0; i < t.columns.size(); ++i)
	{
		const Column& c = t.columns[i];
		for (int level = L2; level <= c.to && contains(BASEMENT, c.x, c.y); ++level) { permanent += column_loads[i][level].g; }
		if (contains(BASEMENT, c.x, c.y)) { inner += column_force[i]; continue; }
		const double N = column_force[i] + 1.35 * 50, Rd = pile(OUTER_PILE, OUTER_PILE_LENGTH);
		outer.add(N / Rd, fmt("column %s: N_Ed = %.0f kN, R_d = %.0f kN", c.axis.c_str(), N, Rd));
	}
	for (size_t i = 0; i < BASEMENT.size(); ++i) { const Pt &p = BASEMENT[i], &q = BASEMENT[(i + 1) % BASEMENT.size()]; wall_length += std::hypot(q.x - p.x, q.y - p.y) / 1000; }
	const double walls = 25 * 0.5 * l * wall_length + 25 * 12 * 2 * l * 1.4, g = core_g + core_walls + walls + (25 * RAFT / 1000 + 2.5) * A + core_loads[L1].g, q = 0.725 * core_q + core_loads[L1].q + 0.7 * 5 * A;
	const double all = inner + 1.35 * g + 1.5 * q - 0.9 * water * A, Rd = t.piles.size() * R + soil * A;
	check("Foundation", fmt("Piled raft, %zu bored piles %.0f mm, %.0f m long", t.piles.size(), PILE, PILE_LENGTH / 1000), fmt("E_d = %.0f MN with the uplift of the water, R_d = %.0f MN: %.1f MN for each pile and %.0f kN/m2 below the raft (assumption: dense sand and gravel, to be confirmed by the soil report)", all / 1000, Rd / 1000, R / 1000, soil), all / Rd);
	check("Foundation", fmt("Bored pile %.0f mm below a column of the outer pipes, %.0f m long", OUTER_PILE, OUTER_PILE_LENGTH / 1000), outer);
	const double weight = 0.9 * (permanent + g) / A, needed = 1.1 * water;
	check("Foundation", "Uplift by ground water, finished building", fmt("%.0f kN/m2 against %.0f kN/m2. The ground water has to be lowered until enough floors are complete", needed, weight), needed / weight);
	double most = 0;
	for (size_t i = 0; i < t.columns.size(); ++i) { if (contains(BASEMENT, t.columns[i].x, t.columns[i].y)) { most = std::max(most, column_force[i]); } }
	const double dr = RAFT / 1000 - 0.1, crit = 0.75 * dr, u = PI * (0.7 + 2 * crit), relief = 220 * PI / 4 * std::pow(0.7 + 2 * crit, 2), v = 1.1 * (most - relief) / (u * dr) / 1000, v_c = 0.15 / 1.5 * (1 + std::sqrt(0.2 / dr)) * std::cbrt(100 * 0.005 * 35) * 2 * dr / crit;
	check("Foundation", fmt("Raft %.0f mm, punching below the column", RAFT), fmt("N_Ed = %.0f kN, relief by the soil %.0f kN, v_Ed = %.2f N/mm2, v_Rd,c = %.2f N/mm2", most, relief, v, v_c), v / v_c);
	const double depth = -floorLevel(B1) / 1000, pw = 10 * (depth + GROUND_WATER / 1000) + 0.5 * (19 * 2.5 + 11 * (depth - 2.5)) + 5, M = 1.35 * pw * l * l / 10, As = M / (0.9 * 0.44 * FYD_REBAR) * 10;
	check("Foundation", fmt("Basement wall %.0f mm, water and earth pressure", BASEMENT_WALL), fmt("%.0f kN/m2 at the raft: m_Ed = %.0f kNm/m, required %.1f cm2/m, provided 16 mm at 125 mm = 16.1 cm2/m", pw, M, As), As / 16.1);
}

// Rules of the German guideline for high-rise buildings (MHHR), of the Saxon building code and of the rules for workplaces, as far as the model can show them
void Design::regulations()
{
	const std::string rules = "Building regulations";
	check(rules, "Safety stairs", fmt("the floor of L24 is %.2f m above the ground. Two independent safety stairs with vestibules in the main core and one in each arm, 2 are required above 60 m", floorLevel(L24) / 1000), 2.0 / 2);
	Worst exit, lift, unit, persons, toilets, daylight, step;
	std::map<int, const SpaceInfo*> info;
	std::map<int, int> storey;
	for (const auto& [id, space] : t.a.spaces()) { info[id] = &space.info; storey[id] = space.storey; }
	for (int level = B1; level <= PLANT; ++level)
	{
		const std::string floor = t.levelName(level);
		const Ways w = longestWays(t, level);
		if (!w.closed.empty()) { check(rules, "Rooms with a way out", fmt("%s on floor %s has no door to an exit", w.closed.front().c_str(), floor.c_str()), 9.99); }
		exit.add(w.exit / 35000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s, through the doors and around the walls. Limit 35 m", w.exit / 1000, w.exit_from.x / 1000, w.exit_from.y / 1000, floor.c_str()));
		lift.add(w.lift / 50000, fmt("%.1f m from x = %.1f m, y = %.1f m on floor %s to the lobby of the lift. Limit 50 m", w.lift / 1000, w.lift_from.x / 1000, w.lift_from.y / 1000, floor.c_str()));
		// the closed rooms belong to the open office beside them
		std::map<int, double> size;
		for (const RoomArea& r : t.rooms)
		{
			const std::string& use = info[r.space]->occupancy;
			if (r.level != level || level < L2 || level >= LOUNGE || (use != "Office" && use != "Meeting")) { continue; }
			double m2 = std::abs(signedArea(r.region.outline)) / 1e6;
			for (const Polygon& v : r.region.voids) { m2 -= std::abs(signedArea(v)) / 1e6; }
			const Rect b = bounds(r.region.outline);
			const std::string& name = info[r.space]->name;
			size[name == "Open office" ? 1 : (b.y0 + b.y1) / 2 < 17000 ? 0 : 2] += m2;
		}
		for (const auto& [part, m2] : size) { unit.add(m2 / 400, fmt("%.0f m2 on floor %s, %s. Units of up to 400 m2 need no corridor", m2, floor.c_str(), part == 1 ? "in the middle" : part == 0 ? "northern arm" : "southern arm")); }
		int people = 0;
		for (const auto& [id, i] : info) { if (storey[id] == t.storey[level]) { people += i->persons; } }
		if (level > L1) { persons.add(people / 400.0, fmt("floor %s: %d persons in all rooms. The two stairs of the main core alone have a clear width of 1.2 m for 200 persons each", floor.c_str(), people)); }
		if (t.workplaces[level] > 0) { const double half = std::ceil(t.workplaces[level] / 2.0); toilets.add(t.toilets[level] > 0 ? half / 50 : 9.99, fmt("floor %s: %d work places, 3 toilets for women, 1 and 2 urinals for men. That is enough for 50 women and 50 men (ASR A4.1)", floor.c_str(), t.workplaces[level])); }
		if (level >= L2 && level < PLANT)
		{
			double net = std::abs(signedArea(t.glass[level])) / 1e6;
			for (const Rect& r : coresAt(level)) { net -= (r.x1 - r.x0) * (r.y1 - r.y0) / 1e6; }
			daylight.add(0.125 * net / t.daylight[level], fmt("floor %s: %.0f m2 of glass for %.0f m2 outside of the cores: %.0f %%, 12.5 %% are required", floor.c_str(), t.daylight[level], net, 100 * t.daylight[level] / net));
		}
		if (level < PLANT)
		{
			const double n = level == B1 ? 28 : level == L1 ? 36 : 24, riser = storeyHeight(level) / n;
			step.add(std::max({ riser / 190, 260 / 280.0, std::abs(2 * riser + 280 - 620) / 30 }), fmt("floor %s: riser %.1f mm, going 280 mm: 2 r + g = %.0f mm (590 to 650), riser 190 mm at most", floor.c_str(), riser, 2 * riser + 280));
		}
	}
	check(rules, "Longest way to a vestibule of a safety stair or to the outside", exit);
	check(rules, "Longest way to the fire fighting lift", lift);
	check(rules, "Office units without a corridor", unit);
	check(rules, "Stairs: risers and going", step);
	check(rules, "Stairs: width", persons);
	check(rules, "Daylight", daylight);
	double least = 1e9;
	for (int level = L2; level < LOUNGE; ++level) { least = std::min(least, clearHeight(level)); }
	check(rules, "Clear height of the offices", fmt("%.2f m below the slab, 2.75 m are required. About 0.4 m are left for the services, which are not modelled", least / 1000), 2750 / least);
	check(rules, "Toilets", toilets);
}

DesignResult Design::run()
{
	floors();
	columns();
	stability();
	foundation();
	regulations();
	std::ostringstream out;
	out << "# Organ Pipes: preliminary design\n\n";
	out << "Written by the generator together with the model. The generator refuses to write the model if one of the checks fails.\n\n";
	out << "The design shows that the dimensions and the layout are reasonable. It does not replace the structural analysis, the fire protection concept and the independent checks that are required for a building permit.\n\n";
	out << "## 1 Structure\n\n";
	out << fmt("- Flat slabs of %.0f mm, C40/50, on %zu round columns: steel tubes of 406 to 508 mm filled with C50/60. The columns of a pipe end at its roof\n", PLATE, t.columns.size());
	out << "- Three concrete cores. The main core stands in the highest pipe, each arm has a smaller one. The slabs connect them, so they share the wind\n";
	out << fmt("- One basement below the inner pipes, watertight concrete on a raft of %.1f m and %zu bored piles. The outer pipes stand on %zu piles, one below each column\n", RAFT / 1000, t.piles.size(), t.outer_piles.size());
	out << fmt("- Fire walls of 200 mm at the two existing blocks, with a joint of %.0f mm\n", NEIGHBOUR_JOINT);
	out << fmt("- The facade is glass from the ground to the edge of the roof: panes on %.0f m2 of %.0f m2. Each pane is flat\n\n", t.glass_area, t.facade_area);
	out << "## 2 Loads\n\n| Load | Value |\n|---|---|\n";
	out << fmt("| Slab | %.1f kN/m2 |\n| Raised floor, ceiling, services | %.1f kN/m2 |\n| Facade | %.2f kN/m2 of facade |\n| Offices, with light partitions | 3.0 + 0.8 kN/m2 |\n| Sky lounge, ground floor | 5.0 kN/m2 |\n", 25 * PLATE / 1000, FINISHES, FACADE);
	out << fmt("| Gardens on the roofs: soil, people | %.1f + 4.0 kN/m2 |\n| Plant floor | 7.5 kN/m2 |\n| Snow | %.2f kN/m2 |\n| Wind | zone 2, inland, q_p = 1.42 kN/m2 at 100 m, c_f = 1.3 |\n", SOIL, SNOW);
	out << "\nPartial factors: 1.35 for permanent loads, 1.5 for variable loads. Each floor is a grid of strips of 500 mm on the columns and cores of the model. The variable loads have a factor of 1.1 more in the slabs, because they may stand on single bays only.\n";
	out << "\n## 3 Checks\n" << checkTables(result) << fmt("\nHighest utilisation: %.2f\n\n", result.maxUtilisation);
	out << "## 4 Not part of this design\n\n";
	out << "- Building services: heating, cooling, ventilation, water, electrical systems, sprinklers, smoke protection of the stairs. There are shafts and rooms for them, but nothing is modelled or calculated\n";
	out << "- Soil report, pile load tests, excavation pit and the lowering of the ground water next to the river, settlements between the raft and the outer piles, foundations of the existing blocks\n";
	out << "- Wind tunnel test. The gusts between the pipes, vibration and comfort at the top need one\n- Shortening of the columns, seismic design, structural fire design\n";
	out << "- Reinforcement ratios are properties of the concrete parts, the bars are not modelled\n- Accessible toilets: there is no room for them in the model yet\n";
	out << "- The building permit: a tower at this place needs a development plan, and the distances to the neighbours have to be fixed in it\n";
	result.report = out.str();
	return result;
}

DesignResult runDesign(OrganPipes& t)
{
	return Design(t).run();
}
