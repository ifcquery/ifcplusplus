// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include <array>
#include <string>
#include <vector>
#include "ifcpp/authoring/Geometry.h"
#include "ifcpp/authoring/Sections.h"

// Analysis of a frame in space with the direct stiffness method, linear elastic. Coordinates in mm, forces in kN, moments in kNm

struct BarSection
{
	std::string name;
	double A = 0, Iy = 0, Iz = 0, It = 0;	// m2, m4. Iy: bending in the direction of the web
	double weight = 0;						// kN/m

	BarSection() = default;
	explicit BarSection(const std::string& steel_section);		// see ifcpp::steelSection()
	BarSection(const std::string& name, double A_mm2, double Iy_mm4, double Iz_mm4, double It_mm4);
};

class Frame3D
{
public:
	struct Forces
	{
		double N = 0, Vy = 0, Vz = 0, Mt = 0, My = 0, Mz = 0;		// tension positive. Vz and My: in the direction of the web
		Forces& add(const Forces& o, double f);
	};
	struct Bar
	{
		std::string group;
		int number = 0;					// in its group
		int a = 0, b = 0;
		const BarSection* section = nullptr;
		bool hinge_a = false, hinge_b = false;
		double length = 0;				// m
		ifcpp::Vec3 x, y, z;			// local axes, z is the direction of the web
	};

	int node(const ifcpp::Vec3& p);										// the existing node at this place, or a new one
	void support(int node, bool x, bool y, bool z, bool rotations = false);
	int bar(const std::string& group, int number, int a, int b, const BarSection& section, const ifcpp::Vec3& web, bool hinge_a = false, bool hinge_b = false);
	int loadCase(const std::string& name);
	void load(int load_case, int bar, const ifcpp::Vec3& kN_per_m);
	void force(int load_case, int node, const ifcpp::Vec3& kN, const ifcpp::Vec3& kNm = {});
	void solve();

	const std::vector<Bar>& bars() const { return all_bars; }
	size_t nodes() const { return points.size(); }
	const ifcpp::Vec3& point(int node) const { return points[node]; }
	size_t loadCases() const { return cases.size(); }
	const std::string& loadCaseName(size_t i) const { return cases[i].name; }
	Forces forces(int bar, int end, const std::vector<double>& factors) const;		// one factor for each load case
	ifcpp::Vec3 reaction(int node, const std::vector<double>& factors) const;
	ifcpp::Vec3 displacement(int node, const std::vector<double>& factors) const;	// mm
	ifcpp::Vec3 sumOfLoads(int load_case) const;

private:
	using Matrix = std::array<std::array<double, 12>, 12>;
	struct LoadCase
	{
		std::string name;
		std::vector<std::pair<int, ifcpp::Vec3> > bar_loads;
		std::vector<std::array<double, 7> > node_loads;		// node, forces, moments
		std::vector<std::array<Forces, 2> > result;
		std::vector<double> displacements;
	};
	Matrix stiffness(const Bar& bar) const;		// in the local axes, without hinges
	static std::vector<int> released(const Bar& bar);
	std::array<double, 12> fixedEnds(const Bar& bar, const ifcpp::Vec3& load) const;

	std::vector<ifcpp::Vec3> points;
	std::vector<std::array<bool, 6> > fixed;
	std::vector<Bar> all_bars;
	std::vector<LoadCase> cases;
};
