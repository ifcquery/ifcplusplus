#pragma once

#include <algorithm>
#include <array>
#include <sstream>

#include "Building.h"

// Preliminary design of a steel frame with composite floors after the Eurocodes with the German national annexes. It reads the spans of the beams
// from the model that was generated, so it checks what is really in the file. The rest of the design is written for each building.
//
// Units: kN, m, and N/mm2 for stresses

struct DesignCheck
{
	std::string group, name, detail;
	double utilisation = 0;		// demand / capacity
};

struct DesignResult
{
	std::vector<DesignCheck> checks;
	std::string report;			// Markdown
	double maxUtilisation = 0;
};
// All checks as tables
std::string checkTables(const DesignResult& result);

constexpr double E_STEEL = 2.1e8, FY = 355, FYD_REBAR = 435;		// kN/m2, N/mm2
constexpr double G_FACTOR = 1.35, Q_FACTOR = 1.5;
constexpr double SLAB_WEIGHT = 3.2;			// composite slab: 0.12 m of concrete on average and the steel deck
constexpr double FINISHES = 1.2;			// raised floor 0.5, ceiling and services 0.7
constexpr double REBAR = 20.1e-4;			// m2 per m: 16 mm at 100 mm, over the columns and girders where the beams carry negative moments
constexpr double SLAB_FCD = 0.85 * 30 / 1.5, SLAB_CONCRETE = (SLAB - DECK) / 1000;

struct Load { double g, q; };		// characteristic, kN/m2
struct Action { double g = 0, q = 0; double design() const { return G_FACTOR * g + Q_FACTOR * q; } };
struct Worst
{
	double utilisation = 0;
	std::string detail;
	void add(double u, const std::string& d) { if (u > utilisation) { utilisation = u; detail = d; } }
};

double bolt(double d, bool shear);		// 10.9: resistance of one bolt, thread in the shear plane
double chi(double lambda, double alpha);	// buckling factor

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

class FrameDesign
{
public:
	// first: the lowest floor that is carried by the frame
	FrameDesign(Building& building, bool girders_along_x, int first) : t(building), a(building.a), girders_along_x(girders_along_x), first(first), core_loads(building.floors.size()), area(building.floors.size()) {}
	virtual ~FrameDesign() = default;

protected:
	virtual Load load(int level, double x, double y) const = 0;
	virtual double facade(int level, double x, double y) const = 0;		// weight of the facade that the edge of this floor carries, kN/m
	virtual double spacing(int /*level*/, double /*line*/, double /*side*/) const { return 3000; }		// distance of the next secondary beam on the side -1 or +1
	virtual double tipLoad(int level, const FrameBeam& beam, bool end) const { const double at = end ? beam.to : beam.from; return 3 * (beam.along_x ? facade(level, at, beam.line) : facade(level, beam.line, at)); }		// kN from the facade at the end of a secondary beam
	virtual std::vector<std::pair<double, Action> > pointLoads(int /*level*/, bool /*along_x*/, double /*line*/, bool /*first_tip*/) const { return {}; }
	virtual double moreRebars(int /*level*/) const { return 0; }					// cm2: additional bars in the slab over the supports, besides REBAR
	virtual double coreTie(int /*level*/, double /*line*/) const { return 0; }		// kN: tie bars of a cantilever through the wall of the core
	virtual double webOpening(bool along_x, double line, double at) const = 0;		// diameter of an opening in the web near this point, 0: none

	// all beams: checks, and the loads that go into the columns and cores
	void frame();
	double slabEdge(int level, bool along_x, double line, double at, double side) const;
	void check(const std::string& group, const std::string& name, const std::string& detail, double u) { result.checks.push_back({ group, name, detail, u }); result.maxUtilisation = std::max(result.maxUtilisation, u); }
	void check(const std::string& group, const std::string& name, const Worst& w) { check(group, name, w.detail, w.utilisation); }

	Building& t;
	Author& a;
	const bool girders_along_x;
	const int first;
	DesignResult result;
	bool tips_of_girders = false;		// tipLoad() is also asked for the ends of the girders
	std::map<std::string, std::map<std::string, Worst> > beams;	// section, check
	std::vector<std::vector<Action> > column_loads;		// load that each floor brings into the column
	std::vector<Action> core_loads;
	std::vector<double> area;							// m2
	struct EdgeReaction { int level; double x, y; Action action; };
	std::map<std::pair<size_t, int>, double> column_moments;		// column and floor: design moment from cantilevers on both sides that are not equal
	std::vector<EdgeReaction> edge_reactions;			// of beams with only one girder: the edge beams carry both ends

private:
	void beamLine(int level, const std::vector<const FrameBeam*>& chain, std::map<std::pair<int, int>, Action>& girder_loads);
};
