// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Frame3D.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

using namespace ifcpp;

namespace
{
	constexpr double E = 210e6, G = 81e6;	// kN/m2
}

BarSection::BarSection(const std::string& steel_section) : name(steel_section)
{
	const SteelSection& s = steelSection(steel_section);
	A = s.A / 1e6;
	Iy = s.Iy / 1e12;
	Iz = s.Iz / 1e12;
	It = s.It / 1e12;
	weight = s.mass * 9.81 / 1000;
}

BarSection::BarSection(const std::string& n, double A_mm2, double Iy_mm4, double Iz_mm4, double It_mm4) : name(n), A(A_mm2 / 1e6), Iy(Iy_mm4 / 1e12), Iz(Iz_mm4 / 1e12), It(It_mm4 / 1e12), weight(A_mm2 / 1e6 * 78.5) {}

Frame3D::Forces& Frame3D::Forces::add(const Forces& o, double f)
{
	N += o.N * f;
	Vy += o.Vy * f;
	Vz += o.Vz * f;
	Mt += o.Mt * f;
	My += o.My * f;
	Mz += o.Mz * f;
	return *this;
}

int Frame3D::node(const Vec3& p)
{
	for (size_t i = 0; i < points.size(); ++i)
	{
		if (length(points[i] - p) < 1)
		{
			return static_cast<int>(i);
		}
	}
	points.push_back(p);
	fixed.push_back({});
	return static_cast<int>(points.size()) - 1;
}

void Frame3D::support(int node, bool x, bool y, bool z, bool rotations)
{
	fixed[node] = { x, y, z, rotations, rotations, rotations };
}

int Frame3D::bar(const std::string& group, int number, int a, int b, const BarSection& section, const Vec3& web, bool hinge_a, bool hinge_b)
{
	Bar bar;
	bar.group = group;
	bar.number = number;
	bar.a = a;
	bar.b = b;
	bar.section = &section;
	bar.hinge_a = hinge_a;
	bar.hinge_b = hinge_b;
	const Vec3 d = points[b] - points[a];
	bar.length = length(d) / 1000;
	bar.x = normalized(d);
	bar.z = normalized(web - bar.x * dot(web, bar.x));
	bar.y = cross(bar.z, bar.x);
	all_bars.push_back(bar);
	return static_cast<int>(all_bars.size()) - 1;
}

int Frame3D::loadCase(const std::string& name)
{
	cases.push_back({ name });
	return static_cast<int>(cases.size()) - 1;
}

void Frame3D::load(int load_case, int bar, const Vec3& kN_per_m) { cases[load_case].bar_loads.emplace_back(bar, kN_per_m); }

void Frame3D::force(int load_case, int node, const Vec3& kN, const Vec3& kNm)
{
	cases[load_case].node_loads.push_back({ static_cast<double>(node), kN.x, kN.y, kN.z, kNm.x, kNm.y, kNm.z });
}

Frame3D::Matrix Frame3D::stiffness(const Bar& bar) const
{
	Matrix k = {};
	const BarSection& s = *bar.section;
	const double L = bar.length, a = E * s.A / L, t = G * s.It / L;
	auto pair = [&](int i, double value) { k[i][i] = k[i + 6][i + 6] = value; k[i][i + 6] = k[i + 6][i] = -value; };
	pair(0, a);
	pair(3, t);
	// displacement v and rotation r of both ends. The rotation about y has the other sign
	auto bending = [&](double I, int v, int r, double sign)
	{
		const double e = E * I / (L * L * L);
		const int d[4] = { v, r, v + 6, r + 6 };
		const double m[4][4] = { { 12, 6 * L * sign, -12, 6 * L * sign }, { 6 * L * sign, 4 * L * L, -6 * L * sign, 2 * L * L }, { -12, -6 * L * sign, 12, -6 * L * sign }, { 6 * L * sign, 2 * L * L, -6 * L * sign, 4 * L * L } };
		for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) k[d[i]][d[j]] += e * m[i][j];
	};
	bending(s.Iz, 1, 5, 1);
	bending(s.Iy, 2, 4, -1);
	return k;
}

std::vector<int> Frame3D::released(const Bar& bar)
{
	// a hinge carries no moments. The torsion is only released once, so that the bar can not turn around its axis
	std::vector<int> r;
	if (bar.hinge_a) { r.insert(r.end(), { 4, 5 }); }
	if (bar.hinge_b) { r.insert(r.end(), { 9, 10, 11 }); }
	return r;
}

std::array<double, 12> Frame3D::fixedEnds(const Bar& bar, const Vec3& load) const
{
	const double L = bar.length, qx = dot(load, bar.x) * L / 2, qy = dot(load, bar.y) * L / 2, qz = dot(load, bar.z) * L / 2;
	return { qx, qy, qz, 0, -qz * L / 6, qy * L / 6, qx, qy, qz, 0, qz * L / 6, -qy * L / 6 };
}

void Frame3D::solve()
{
	// the nodes are numbered from the bottom to the top, so that the matrix gets a narrow profile
	const int n = static_cast<int>(points.size()) * 6;
	std::vector<int> order(points.size()), place(points.size());
	std::iota(order.begin(), order.end(), 0);
	std::stable_sort(order.begin(), order.end(), [&](int i, int j) { return points[i].z < points[j].z; });
	for (size_t i = 0; i < order.size(); ++i) { place[order[i]] = static_cast<int>(i); }
	auto freedoms = [&](const Bar& bar)
	{
		std::array<int, 12> d;
		for (int i = 0; i < 6; ++i) { d[i] = place[bar.a] * 6 + i; d[i + 6] = place[bar.b] * 6 + i; }
		return d;
	};
	std::vector<int> first(n);
	std::iota(first.begin(), first.end(), 0);
	for (const Bar& bar : all_bars)
	{
		const int low = std::min(place[bar.a], place[bar.b]) * 6;
		for (int d : freedoms(bar)) { first[d] = std::min(first[d], low); }
	}
	std::vector<size_t> start(n + 1, 0);
	for (int i = 0; i < n; ++i) { start[i + 1] = start[i] + (i - first[i] + 1); }
	std::vector<double> K(start[n], 0.0);
	auto at = [&](int row, int column) -> double& { return K[start[row] + (column - first[row])]; };		// column <= row

	auto turn = [](const Bar& bar, const std::array<double, 12>& v, bool to_global)
	{
		std::array<double, 12> r = {};
		for (int block = 0; block < 12; block += 3)
		{
			const Vec3 p = { v[block], v[block + 1], v[block + 2] };
			const Vec3 q = to_global ? bar.x * p.x + bar.y * p.y + bar.z * p.z : Vec3{ dot(p, bar.x), dot(p, bar.y), dot(p, bar.z) };
			r[block] = q.x;
			r[block + 1] = q.y;
			r[block + 2] = q.z;
		}
		return r;
	};
	// stiffness without the released freedoms
	std::vector<Matrix> local(all_bars.size());
	auto condense = [](Matrix& k, int r, std::array<double, 12>* load)
	{
		const double pivot = k[r][r];
		if (pivot < 1e-9) { return; }
		std::array<double, 12> column;
		for (int i = 0; i < 12; ++i) { column[i] = k[i][r]; }
		if (load) { const double f = (*load)[r]; for (int i = 0; i < 12; ++i) { (*load)[i] -= column[i] / pivot * f; } }
		for (int i = 0; i < 12; ++i) for (int j = 0; j < 12; ++j) { k[i][j] -= column[i] * column[j] / pivot; }
	};
	for (size_t b = 0; b < all_bars.size(); ++b)
	{
		const Bar& bar = all_bars[b];
		Matrix k = stiffness(bar);
		for (int r : released(bar)) { condense(k, r, nullptr); }
		local[b] = k;
		const std::array<int, 12> d = freedoms(bar);
		// column by column: T' k T
		Matrix half;
		for (int j = 0; j < 12; ++j) { half[j] = turn(bar, k[j], true); }
		for (int j = 0; j < 12; ++j)
		{
			std::array<double, 12> column;
			for (int i = 0; i < 12; ++i) { column[i] = half[i][j]; }
			column = turn(bar, column, true);
			for (int i = 0; i < 12; ++i)
			{
				if (d[j] <= d[i]) { at(d[i], d[j]) += column[i]; }
			}
		}
	}
	for (size_t p = 0; p < points.size(); ++p)
	{
		for (int i = 0; i < 6; ++i)
		{
			const int d = place[p] * 6 + i;
			at(d, d) += fixed[p][i] ? 1e12 : i > 2 ? 1e-3 : 0;
		}
	}
	// L D L'
	for (int i = 0; i < n; ++i)
	{
		double* row = &K[start[i]] - first[i];
		for (int j = first[i]; j < i; ++j)
		{
			const double* other = &K[start[j]] - first[j];
			double sum = row[j];
			for (int m = std::max(first[i], first[j]); m < j; ++m) { sum -= row[m] * other[m]; }
			row[j] = sum;
		}
		double diagonal = row[i];
		for (int j = first[i]; j < i; ++j)
		{
			const double l = row[j] / at(j, j);
			diagonal -= l * row[j];
			row[j] = l;
		}
		if (diagonal < 1e-9) { throw std::runtime_error("The frame can move, node " + std::to_string(order[i / 6])); }
		row[i] = diagonal;
	}
	for (LoadCase& c : cases)
	{
		std::vector<double> u(n, 0.0);
		std::vector<std::array<double, 12> > ends(all_bars.size());
		for (auto& e : ends) { e.fill(0); }
		for (const auto& [b, load] : c.bar_loads)
		{
			const std::array<double, 12> f = fixedEnds(all_bars[b], load);
			for (int i = 0; i < 12; ++i) { ends[b][i] += f[i]; }
		}
		for (size_t b = 0; b < all_bars.size(); ++b)
		{
			Matrix k = stiffness(all_bars[b]);
			for (int r : released(all_bars[b])) { condense(k, r, &ends[b]); }
			const std::array<double, 12> f = turn(all_bars[b], ends[b], true);
			const std::array<int, 12> d = freedoms(all_bars[b]);
			for (int i = 0; i < 12; ++i) { u[d[i]] += f[i]; }
		}
		for (const std::array<double, 7>& f : c.node_loads)
		{
			for (int i = 0; i < 6; ++i) { u[place[static_cast<int>(f[0])] * 6 + i] += f[i + 1]; }
		}
		for (int i = 0; i < n; ++i) { for (int j = first[i]; j < i; ++j) { u[i] -= at(i, j) * u[j]; } }
		for (int i = 0; i < n; ++i) { u[i] /= at(i, i); }
		for (int i = n - 1; i >= 0; --i) { for (int j = first[i]; j < i; ++j) { u[j] -= at(i, j) * u[i]; } }

		c.result.resize(all_bars.size());
		for (size_t b = 0; b < all_bars.size(); ++b)
		{
			const std::array<int, 12> d = freedoms(all_bars[b]);
			std::array<double, 12> v;
			for (int i = 0; i < 12; ++i) { v[i] = u[d[i]]; }
			v = turn(all_bars[b], v, false);
			std::array<double, 12> f;
			for (int i = 0; i < 12; ++i)
			{
				f[i] = -ends[b][i];
				for (int j = 0; j < 12; ++j) { f[i] += local[b][i][j] * v[j]; }
			}
			c.result[b][0] = { -f[0], -f[1], -f[2], -f[3], -f[4], -f[5] };
			c.result[b][1] = { f[6], f[7], f[8], f[9], f[10], f[11] };
		}
		c.displacements.resize(points.size() * 6);
		for (size_t p = 0; p < points.size(); ++p)
		{
			for (int i = 0; i < 6; ++i) { c.displacements[p * 6 + i] = u[place[p] * 6 + i]; }
		}
	}
}

Frame3D::Forces Frame3D::forces(int bar, int end, const std::vector<double>& factors) const
{
	Forces f;
	for (size_t i = 0; i < cases.size(); ++i)
	{
		if (factors[i] != 0) { f.add(cases[i].result[bar][end], factors[i]); }
	}
	return f;
}

Vec3 Frame3D::reaction(int node, const std::vector<double>& factors) const
{
	double r[3] = {};
	for (size_t i = 0; i < cases.size(); ++i)
	{
		for (int j = 0; j < 3; ++j) { r[j] -= fixed[node][j] ? factors[i] * cases[i].displacements[node * 6 + j] * 1e12 : 0; }
	}
	return { r[0], r[1], r[2] };
}

Vec3 Frame3D::displacement(int node, const std::vector<double>& factors) const
{
	Vec3 u;
	for (size_t i = 0; i < cases.size(); ++i)
	{
		const double* d = &cases[i].displacements[node * 6];
		u = u + Vec3{ d[0], d[1], d[2] } * (factors[i] * 1000);
	}
	return u;
}

Vec3 Frame3D::sumOfLoads(int load_case) const
{
	Vec3 sum;
	for (const auto& [b, load] : cases[load_case].bar_loads) { sum = sum + load * all_bars[b].length; }
	for (const std::array<double, 7>& f : cases[load_case].node_loads) { sum = sum + Vec3{ f[1], f[2], f[3] }; }
	return sum;
}
