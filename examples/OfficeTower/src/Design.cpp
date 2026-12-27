#include "Design.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

#include "Tower.h"

// Units in this file: kN, m, and N/mm2 for stresses

namespace
{
	const double E_STEEL = 2.1e8, FY = 355, FYD_REBAR = 435;				// kN/m2, N/mm2
	const double G_FACTOR = 1.35, Q_FACTOR = 1.5;
	const double SLAB_WEIGHT = 3.2;			// composite slab: 0.12 m of concrete on average and the steel deck
	const double FINISHES = 1.2;			// raised floor 0.5, ceiling and services 0.7
	const double FACADE = 1.25;				// kN/m2 of facade with fins
	const double REBAR = 20.1e-4;			// m2 per m: 16 mm at 100 mm, over the columns and girders where the beams carry negative moments
	const double SLAB_FCD = 0.85 * 30 / 1.5, SLAB_CONCRETE = (SLAB - DECK) / 1000;

	struct Load { double g, q; };		// characteristic, kN/m2

	double bolt(double d, bool shear)		// 10.9: resistance of one bolt, thread in the shear plane
	{
		const double area = d == 24 ? 353 : d == 27 ? 459 : d == 30 ? 561 : d == 36 ? 817 : 0;
		return (shear ? 0.5 : 0.9) * 1000 * area / 1.25 / 1000;
	}
	double chi(double lambda, double alpha)
	{
		if (lambda <= 0.2) { return 1; }
		const double phi = 0.5 * (1 + alpha * (lambda - 0.2) + lambda * lambda);
		return std::min(1.0, 1 / (phi + std::sqrt(phi * phi - lambda * lambda)));
	}

	// Steel I section below a slab. z is measured from the top of the slab downwards, in m
	struct Section
	{
		double h, b, tw, tf;
		explicit Section(const PlateGirder& s) : h(s.h / 1000), b(s.b / 1000), tw(s.tw / 1000), tf(s.tf / 1000) {}
		double area() const { return 2 * b * tf + (h - 2 * tf) * tw; }
		double steelI() const { return (b * h * h * h - (b - tw) * std::pow(h - 2 * tf, 3)) / 12; }
		// force and moment (about the top of the slab) of the steel between two depths below its top, stress 1
		static void slice(double a, double b, double width, double from, double to, double& F, double& M)
		{
			const double z0 = std::max(a, from), z1 = std::min(b, to);
			if (z1 > z0) { F += width * (z1 - z0); M += width * (z1 - z0) * (SLAB / 1000 + (z0 + z1) / 2); }
		}
		void part(double from, double to, double& F, double& M) const
		{
			slice(0, tf, b, from, to, F, M);
			slice(tf, h - tf, tw, from, to, F, M);
			slice(h - tf, h, b, from, to, F, M);
		}
		// plastic moment with a force N in the slab at the depth 'at': compression in the concrete (N > 0, sagging) or tension in the rebars (N < 0, hogging). kNm
		double plastic(double N, double at) const
		{
			const double fy = FY * 1000, limit = area() * fy;
			N = std::max(-limit, std::min(limit, N));
			double lo = 0, hi = h;
			for (int i = 0; i < 60; ++i)
			{
				const double mid = (lo + hi) / 2;
				double F0 = 0, F1 = 0, M = 0;
				part(0, mid, F0, M);
				part(mid, h, F1, M);
				// upper part in compression for sagging, in tension for hogging
				(std::abs(N) + (F0 - F1) * fy > 0 ? hi : lo) = mid;
			}
			double F = 0, M0 = 0, M1 = 0;
			part(0, lo, F, M0);
			part(lo, h, F, M1);
			return std::abs((M1 - M0) * fy - std::abs(N) * at);
		}
		double sagging(double width) const { return plastic(std::min(SLAB_FCD * 1000 * width * SLAB_CONCRETE, 0.8 * area() * FY * 1000), SLAB_CONCRETE / 2); }
		double hogging(double width) const { return plastic(-REBAR * width * FYD_REBAR * 1000, 0.045); }
		double sectionI(double slab_area, double at) const	// elastic, with an area of the slab that is already divided by the modular ratio
		{
			const double A = area(), zs = SLAB / 1000 + h / 2, z = (A * zs + slab_area * at) / (A + slab_area);
			return steelI() + A * (zs - z) * (zs - z) + slab_area * (at - z) * (at - z);
		}
		double saggingI(double width) const { return sectionI(width * SLAB_CONCRETE / 13, SLAB_CONCRETE / 2); }
		double hoggingI(double width) const { return sectionI(REBAR * width, 0.045); }
		double shear() const { return (h - 2 * tf) * tw * FY * 1000 / std::sqrt(3.0); }
	};

	// Continuous beam on rigid supports, elements with cubic shape functions
	struct BeamModel
	{
		std::vector<double> x;			// nodes
		std::vector<double> EI;			// of the elements
		std::vector<int> supports;
		int clamped = -1;				// node that cannot turn
		// loads: uniform on each element and one force for each node. Result: moments at both ends of the elements, reactions, deflections
		struct Result { std::vector<double> m0, m1, v0, v1, w; std::vector<double> reaction; };
		Result solve(const std::vector<double>& uniform, const std::vector<double>& force) const
		{
			const int n = static_cast<int>(x.size()), dof = 2 * n, band = 4;
			std::vector<std::array<double, 4> > K(dof, std::array<double, 4>{});		// upper band
			std::vector<double> f(dof, 0);
			auto element = [&](int e, double k[4][4]) { const double l = x[e + 1] - x[e], c = EI[e] / (l * l * l); const double v[4][4] = { { 12, 6 * l, -12, 6 * l }, { 6 * l, 4 * l * l, -6 * l, 2 * l * l }, { -12, -6 * l, 12, -6 * l }, { 6 * l, 2 * l * l, -6 * l, 4 * l * l } }; for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) { k[i][j] = c * v[i][j]; } } };
			for (int e = 0; e + 1 < n; ++e)
			{
				double k[4][4];
				element(e, k);
				const double l = x[e + 1] - x[e], q = uniform[e], load[4] = { q * l / 2, q * l * l / 12, q * l / 2, -q * l * l / 12 };
				for (int i = 0; i < 4; ++i)
				{
					f[2 * e + i] += load[i];
					for (int j = i; j < 4; ++j) { K[2 * e + i][j - i] += k[i][j]; }
				}
			}
			for (int i = 0; i < n; ++i) { f[2 * i] += force[i]; }
			for (int s : supports) { K[2 * s][0] += 1e15; }
			if (clamped >= 0) { K[2 * clamped + 1][0] += 1e15; }
			for (int i = 0; i < dof; ++i)		// Gauss elimination within the band
			{
				for (int j = 1; j < band && i + j < dof; ++j)
				{
					const double r = K[i][j] / K[i][0];
					for (int k = j; k < band; ++k) { K[i + j][k - j] -= r * K[i][k]; }
					f[i + j] -= r * f[i];
				}
			}
			for (int i = dof - 1; i >= 0; --i)
			{
				for (int j = 1; j < band && i + j < dof; ++j) { f[i] -= K[i][j] * f[i + j]; }
				f[i] /= K[i][0];
			}
			Result r;
			for (int e = 0; e + 1 < n; ++e)
			{
				double k[4][4], end[4];
				element(e, k);
				const double l = x[e + 1] - x[e], q = uniform[e], load[4] = { q * l / 2, q * l * l / 12, q * l / 2, -q * l * l / 12 };
				for (int i = 0; i < 4; ++i) { end[i] = -load[i]; for (int j = 0; j < 4; ++j) { end[i] += k[i][j] * f[2 * e + j]; } }
				// positive moment: tension below. The deflection w is positive downwards
				r.m0.push_back(end[1]); r.m1.push_back(-end[3]); r.v0.push_back(end[0]); r.v1.push_back(-end[2]);
			}
			for (int i = 0; i < n; ++i) { r.w.push_back(f[2 * i]); }
			for (int s : supports) { r.reaction.push_back(1e15 * f[2 * s]); }
			return r;
		}
	};

	// Splice of a beam at the ring of a column. The rebars pass the column in the slab. The lower flange is in double shear, the upper one in single shear
	double columnSplice(const PlateGirder& s, double rebars, std::string& detail)
	{
		const int rows = s.b >= 300 ? 2 : 1, number = 4 * rows;
		// bearing in flange and ring of 25 mm: distance to the edge 50 mm, between the bolts 80 mm, EN 1993-1-8 table 3.4
		auto bearing = [](double alpha) { return 2.5 * alpha * 470 * 27 * 25 / 1.25 / 1000; };
		const double lower = 2 * rows * (std::min(2 * bolt(27, true), bearing(50 / 90.0)) + std::min(2 * bolt(27, true), bearing(80 / 90.0 - 0.25)));
		const double bottom = std::min(lower, s.b * s.tf * FY / 1000);
		const double plate = s.b / 2 - s.tw / 2 - 18, upper = std::min(number * bolt(27, true), 2 * std::min((plate - rows * 30) * 20 * 0.9 * 470 / 1.25, plate * 20 * FY) / 1000);
		const double slab = std::min(rebars, bottom), top = std::min(bottom - slab, upper), h = s.h / 1000, tf = s.tf / 1000;
		detail = fmt("%d bolts M27 10.9 in each flange, lower flange %.0f kN, rebars %.0f kN, upper flange %.0f kN", number, slab + top, slab, top);
		return slab * (h + 0.105 - tf / 2) + top * (h - tf);
	}

	struct Worst
	{
		double utilisation = 0;
		std::string detail;
		void add(double u, const std::string& d) { if (u > utilisation) { utilisation = u; detail = d; } }
	};
	struct Action { double g = 0, q = 0; double design() const { return G_FACTOR * g + Q_FACTOR * q; } };

	class Design
	{
	public:
		explicit Design(Tower& tower) : t(tower), a(tower.a) {}
		DesignResult run();

	private:
		void frame();
		void beamLine(int level, const std::vector<const FrameBeam*>& chain, std::map<std::pair<int, int>, Action>& girder_loads);
		void truss();
		void columns();
		void slabs();
		void stability();
		void foundation();
		void facade();
		void regulations();
		Load load(int level, double x, double y) const;
		double slabEdge(int level, bool along_x, double line, double at, double side) const;
		void check(const std::string& group, const std::string& name, const std::string& detail, double u) { result.checks.push_back({ group, name, detail, u }); result.maxUtilisation = std::max(result.maxUtilisation, u); }
		void check(const std::string& group, const std::string& name, const Worst& w) { check(group, name, w.detail, w.utilisation); }

		Tower& t;
		Author& a;
		DesignResult result;
		std::map<std::string, std::map<std::string, Worst> > beams;	// section, check
		std::vector<std::array<Action, NUM_LEVELS> > column_loads;		// load that each floor brings into the column
		std::array<Action, NUM_LEVELS> core_loads{};
		std::array<double, NUM_LEVELS> area{};							// m2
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

// distance from the line to the edge of the slab, towards the side -1 or +1 of the line
double Design::slabEdge(int level, bool along_x, double line, double at, double side) const
{
	for (const auto& [from, to] : clipLine(t.slab[level], !along_x, at)) { if (line > from - 1 && line < to + 1) { return side < 0 ? line - from : to - line; } }
	return 0;
}

void Design::beamLine(int level, const std::vector<const FrameBeam*>& chain, std::map<std::pair<int, int>, Action>& girder_loads)
{
	const bool along_x = chain.front()->along_x;
	const double line = chain.front()->line;
	const PlateGirder& plate = *chain.front()->section;
	auto middle = [&](size_t i) { return (chain[i]->to + chain[i + 1]->from) / 2; };		// support between two spans
	const size_t spans = chain.size();
	std::vector<double> ends = { chain.front()->from };
	for (size_t i = 0; i + 1 < spans; ++i) { ends.push_back(middle(i)); }
	ends.push_back(chain.back()->to);
	const bool first_tip = chain.front()->start == BeamEnd::TIP, last_tip = chain.back()->end == BeamEnd::TIP;

	// nodes: ends, point loads, and points between them
	std::vector<double> marks = ends;
	std::vector<std::pair<double, Action> > points;
	if (along_x)
	{
		for (const auto& [key, action] : girder_loads)
		{
			if (key.second == static_cast<int>(std::lround(line)) && key.first > ends.front() && key.first < ends.back()) { points.emplace_back(key.first, action); marks.push_back(key.first); }
		}
	}
	std::sort(marks.begin(), marks.end());
	BeamModel model;
	std::vector<size_t> span_of;		// of each element
	for (size_t i = 0; i + 1 < marks.size(); ++i)
	{
		if (marks[i + 1] - marks[i] < 1) { continue; }
		const int n = std::max(1, static_cast<int>(std::ceil((marks[i + 1] - marks[i]) / 750)));
		for (int k = 0; k < n; ++k)
		{
			const double x = marks[i] + (marks[i + 1] - marks[i]) * k / n;
			model.x.push_back(x / 1000);
			size_t s = 0;
			while (s + 1 < spans && x + 1 > ends[s + 1]) { ++s; }
			span_of.push_back(s);
		}
	}
	model.x.push_back(marks.back() / 1000);
	const size_t n = model.x.size();
	auto nodeAt = [&](double x) { size_t best = 0; for (size_t i = 0; i < n; ++i) { if (std::abs(model.x[i] - x / 1000) < std::abs(model.x[best] - x / 1000)) { best = i; } } return static_cast<int>(best); };
	std::vector<double> support_at;
	for (size_t i = 0; i < ends.size(); ++i)
	{
		if ((i == 0 && first_tip) || (i + 1 == ends.size() && last_tip)) { continue; }
		model.supports.push_back(nodeAt(ends[i]));
		support_at.push_back(ends[i]);
	}
	const bool from_core = model.supports.size() == 1;		// a cantilever from the wall of the core, the rebars are anchored in the wall
	if (from_core)
	{
		if (chain.front()->start != BeamEnd::WALL && chain.back()->end != BeamEnd::WALL) { throw std::runtime_error("beam with one support"); }
		model.clamped = model.supports.front();
	}
	auto cantilever = [&](size_t s) { return (s == 0 && first_tip) || (s + 1 == spans && last_tip); };
	auto width = [&](size_t s) { const double l = (ends[s + 1] - ends[s]) / 1000; return std::min(3.0, cantilever(s) ? l / 2 : l / 4); };		// of the slab that works together with the beam

	// loads on the elements
	std::vector<double> g(n - 1), q(n - 1), none(n - 1, 0), zero(n, 0);
	std::vector<double> G(n, 0), Q(n, 0);
	const double facade_line = FACADE * storeyHeight(std::min<int>(level, L12)) / 1000;
	const double neighbour = 3000;
	for (size_t e = 0; e + 1 < n; ++e)
	{
		const Section s(*chain[span_of[e]]->section);
		const double at = (model.x[e] + model.x[e + 1]) * 500, l = (ends[span_of[e] + 1] - ends[span_of[e]]) / 1000, from = at - ends[span_of[e]], to = ends[span_of[e] + 1] - at;
		const bool cracked = cantilever(span_of[e]) || (span_of[e] > 0 && from < 150 * l) || (span_of[e] + 1 < spans && to < 150 * l);
		model.EI.push_back(E_STEEL * (cracked ? s.hoggingI(width(span_of[e])) : s.saggingI(width(span_of[e]))));
		if (along_x) { g[e] = 0.4; continue; }		// the slab spans from secondary beam to secondary beam
		double strip = 0;
		for (double side : { -1.0, 1.0 })
		{
			const double edge = slabEdge(level, along_x, line, at, side);
			const double next = side < 0 && line == -1500 && level >= L6 && level <= L8 ? 2400 : side > 0 && line == -3900 ? 2400 : neighbour;
			strip += std::min(edge, next / 2) / 1000;
			if (edge < next - 1) { strip += std::max(0.0, edge - next / 2) / 1000; g[e] += facade_line; }		// the outermost beam carries the facade
		}
		const Load p = load(level, line, at);
		g[e] += p.g * strip;
		q[e] = p.q * strip;
	}
	for (const auto& [x, action] : points) { G[nodeAt(x)] += action.g; Q[nodeAt(x)] += action.q; }
	if (!along_x)
	{
		if (first_tip) { G[0] += facade_line * 3; }
		if (last_tip) { G[n - 1] += facade_line * 3; }
		if (level == L2 && line == 19500 && first_tip) { G[nodeAt(10650)] += 8.5; Q[nodeAt(10650)] += 28; }		// half of the upper flight of the main stair
	}

	// permanent load, and the variable load on every span for itself
	const BeamModel::Result permanent = model.solve(g, G);
	std::vector<BeamModel::Result> variable;
	for (size_t s = 0; s < spans; ++s)
	{
		std::vector<double> qs(n - 1, 0), Qs(n, 0);
		for (size_t e = 0; e + 1 < n; ++e) { if (span_of[e] == s) { qs[e] = q[e]; } }
		for (const auto& [x, action] : points) { if (x > ends[s] && x < ends[s + 1]) { Qs[nodeAt(x)] += action.q; } }
		variable.push_back(model.solve(qs, Qs));
	}
	auto envelope = [&](double permanent_value, auto value, double sign)
	{
		double v = permanent_value * (sign * permanent_value > 0 ? G_FACTOR : 1.0);
		for (const BeamModel::Result& r : variable) { const double x = value(r); if (sign * x > 0) { v += Q_FACTOR * x; } }
		return sign * v;
	};
	const double soft = 0.3;	// share of the finishes and the facade in the permanent load: the beams have a camber for the rest
	for (size_t e = 0; e + 1 < n; ++e)
	{
		const size_t s = span_of[e];
		const PlateGirder& profile = *chain[s]->section;
		const Section section(profile);
		std::map<std::string, Worst>& worst = beams[profile.name];
		const std::string where = fmt("floor %s, line %s = %.1f m", level == ROOF ? "roof" : ("L" + std::to_string(level)).c_str(), along_x ? "y" : "x", line / 1000) + fmt(", %s %.2f m", cantilever(s) ? "cantilever" : "span", (ends[s + 1] - ends[s]) / 1000);
		const double B = width(s);
		for (int end = 0; end < 2; ++end)
		{
			const double at = model.x[e + end] * 1000;
			// at the supports: at the face of the column or the end plate of the girder
			const bool support = std::any_of(support_at.begin(), support_at.end(), [&](double x) { return std::abs(x - at) < 1; });
			const double positive = envelope(end ? permanent.m1[e] : permanent.m0[e], [&](const BeamModel::Result& r) { return end ? r.m1[e] : r.m0[e]; }, 1);
			const double negative = envelope(end ? permanent.m1[e] : permanent.m0[e], [&](const BeamModel::Result& r) { return end ? r.m1[e] : r.m0[e]; }, -1);
			const double shear = std::max(envelope(end ? permanent.v1[e] : permanent.v0[e], [&](const BeamModel::Result& r) { return end ? r.v1[e] : r.v0[e]; }, 1), envelope(end ? permanent.v1[e] : permanent.v0[e], [&](const BeamModel::Result& r) { return end ? r.v1[e] : r.v0[e]; }, -1));
			const double M_pos = section.sagging(B), M_neg = section.hogging(B);
			worst["1 Bending in the span"].add(positive / M_pos, where + fmt(": M_Ed = %.0f kNm, M_pl,Rd = %.0f kNm (composite, b_eff = %.2f m, 80 %% shear connection at most)", positive, M_pos, B));
			// the lower flange is in compression: strut between the supports, on the safe side without the help of the web
			const double free_length = cantilever(s) ? ends[s + 1] - ends[s] : 0.25 * (ends[s + 1] - ends[s]);
			const double radius = profile.b / std::sqrt(12 * (1 + (profile.h - 2 * profile.tf) * profile.tw / 6 / (profile.b * profile.tf))), lambda = 0.5 * free_length / (radius * 93.9 * std::sqrt(235 / FY));
			const double factor = std::min(1.0, 1.1 * chi(lambda, 0.49));
			worst["2 Bending at the supports"].add(negative / (M_neg * factor), where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (steel and rebars, factor %.2f for the lower flange)", negative, M_neg * factor, factor));
			worst["3 Shear"].add(shear / section.shear(), where + fmt(": V_Ed = %.0f kN, V_pl,Rd = %.0f kN", shear, section.shear()));
			if (support && negative > 1)
			{
				const bool column = std::any_of(chain.begin(), chain.end(), [&](const FrameBeam* b) { return (b->start == BeamEnd::COLUMN && std::abs(b->from - at) < 400) || (b->end == BeamEnd::COLUMN && std::abs(b->to - at) < 400); });
				const double rebars = REBAR * B * FYD_REBAR * 1000;
				if (column)
				{
					std::string detail;
					const double M = columnSplice(profile, rebars, detail);
					worst["5 Moment connection at the column"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (%s)", negative, M, detail.c_str()));
				}
				else if (from_core)
				{
					const double tension = std::min(rebars, profile.b * profile.tf * FY / 1000), M = tension * (section.h + 0.105 - section.tf / 2);
					worst["5 Cantilever at the core"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (rebars anchored in the wall: %.0f kN)", negative, M, tension));
				}
				else
				{
					// bolted through the stiffener plates of the girder: the two upper rows are in tension
					const double tension = 4 * bolt(24, false) * 0.9, M = tension * (section.h - 0.1075 - 0.02) + rebars * (section.h + 0.105);
					worst["5 End plates at the girder"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (4 bolts M24 10.9 in tension: %.0f kN, rebars %.0f kN)", negative, M, tension, rebars));
				}
			}
			// openings for the ducts: the web beside them, and the bending of the tees above and below
			const bool duct_line = along_x ? std::any_of(DUCT_LINES.begin(), DUCT_LINES.end(), [&](double x) { return std::abs(x - at) < 400; }) : line < 25000 && line < 36000 && std::any_of(WING_DUCT_LINES.begin(), WING_DUCT_LINES.end(), [&](double y) { return std::abs(y - at) < 400; });
			if (duct_line && !support)
			{
				const double D = (along_x ? WEB_OPENING : WEB_OPENING_SECONDARY) / 1000, V_o = (section.h - 2 * section.tf - D) * section.tw * FY * 1000 / std::sqrt(3.0);
				const double tee_h = (section.h - D) / 2 - section.tf, tee = section.b * section.tf * section.tf / 4 + section.tw * tee_h * (tee_h + section.tf) / 2, vierendeel = shear * 0.45 * D / (4 * tee * FY * 1000);
				worst["4 Web openings"].add(std::max(shear / V_o, vierendeel), where + fmt(": V_Ed = %.0f kN, web V_Rd = %.0f kN, bending of the tees %.0f %%", shear, V_o, vierendeel * 100));
			}
		}
		// deflection after the slab has hardened
		const double l = (ends[s + 1] - ends[s]) / 1000;
		double live = 0;
		for (const BeamModel::Result& r : variable) { live += std::max(0.0, r.w[e + 1]); }
		if (cantilever(s))
		{
			worst["6 Deflection of the cantilevers"].add(live / (l / 200), where + fmt(": w = %.1f mm under the variable load, limit l / 200 = %.1f mm", live * 1000, l * 5));
		}
		else
		{
			const double w = live + soft * std::max(0.0, permanent.w[e + 1]);
			worst["6 Deflection of the spans"].add(w / (l / 300), where + fmt(": w = %.1f mm from the variable load and the finishes, limit l / 300 = %.1f mm", w * 1000, l * 1000 / 300));
		}
	}

	// reactions go into the girders, the columns and the cores
	for (size_t i = 0; i < support_at.size(); ++i)
	{
		Action r = { permanent.reaction[i], 0 };
		for (const BeamModel::Result& v : variable) { r.q += v.reaction[i]; }
		const double x = along_x ? support_at[i] : line, y = along_x ? line : support_at[i];
		size_t c = 0;
		for (; c < t.columns.size(); ++c) { if (t.columns[c].from <= level && level <= t.columns[c].to && std::hypot(t.columns[c].x - x, t.columns[c].y - y) < 420) { break; } }
		const bool wall = (support_at[i] == ends.front() && chain.front()->start == BeamEnd::WALL) || (support_at[i] == ends.back() && chain.back()->end == BeamEnd::WALL);
		if (wall) { core_loads[level].g += r.g; core_loads[level].q += r.q; const double V = r.design(); beams[plate.name]["7 End plates at the core"].add(V / (8 * bolt(30, true)), fmt("V_Ed = %.0f kN, 8 bolts M30 10.9: %.0f kN", V, 8 * bolt(30, true))); }
		else if (c < t.columns.size()) { column_loads[c][level].g += r.g; column_loads[c][level].q += r.q; }
		else { Action& sum = girder_loads[{ static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)) }]; sum.g += r.g; sum.q += r.q; }
	}
}

void Design::frame()
{
	column_loads.assign(t.columns.size(), {});
	for (int level = L2; level <= ROOF; ++level)
	{
		area[level] = std::abs(signedArea(t.slab[level])) / 1e6;
		std::map<std::pair<int, int>, Action> girder_loads;
		for (bool along_x : { false, true })		// first the beams that load the girders
		{
			std::vector<const FrameBeam*> all;
			for (const FrameBeam& b : t.beams) { if (b.level == level && b.along_x == along_x) { all.push_back(&b); } }
			std::sort(all.begin(), all.end(), [](const FrameBeam* p, const FrameBeam* q) { return p->line != q->line ? p->line < q->line : p->from < q->from; });
			for (size_t i = 0; i < all.size();)
			{
				std::vector<const FrameBeam*> chain = { all[i++] };
				while (i < all.size() && all[i]->line == chain.back()->line && all[i]->from - chain.back()->to < 800 && chain.back()->end != BeamEnd::WALL && chain.back()->end != BeamEnd::TIP) { chain.push_back(all[i++]); }
				beamLine(level, chain, girder_loads);
			}
		}
	}
	for (const auto& [section, checks] : beams) { for (const auto& [name, worst] : checks) { check("Beams", section + ": " + name.substr(2), worst); } }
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

void Design::facade()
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
	facade();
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
	std::string group;
	for (const DesignCheck& c : result.checks)
	{
		if (c.group != group)
		{
			group = c.group;
			out << "\n### " << group << "\n\n| Check | Values | Utilisation |\n|---|---|---|\n";
		}
		out << "| " << c.name << " | " << c.detail << " | " << fmt("%.2f", c.utilisation) << (c.utilisation > 1.0 ? " **not fulfilled**" : "") << " |\n";
	}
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
