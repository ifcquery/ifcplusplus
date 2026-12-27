#include "Design.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <sstream>
#include <stdexcept>

#include <ifcpp/authoring/Sections.h>

using ifcpp::SteelSection;
using ifcpp::steelSection;

namespace
{
	constexpr double PI = 3.14159265358979323846;
	constexpr double E_STEEL = 210000.0;	// N/mm2
	constexpr double G_STEEL = 81000.0;		// N/mm2
	constexpr double GAMMA_M0 = 1.0;
	constexpr double GAMMA_M1 = 1.1;
	constexpr double GAMMA_M2 = 1.25;
	constexpr double GRAVITY = 9.81e-3;		// kN/kg

	std::string fmt(const char* format, ...)
	{
		char buffer[1024];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		return buffer;
	}

	struct Steel { double fy, fu; };

	// EN 1993-1-1 table 3.1, thickness up to 40 mm
	Steel steel(const std::string& grade)
	{
		return grade.rfind("S355", 0) == 0 ? Steel{ 355, 490 } : Steel{ 235, 360 };
	}

	struct Bolt
	{
		int d = 0;			// nominal diameter
		double d0 = 0;		// hole diameter
		double As = 0;		// tensile stress area, mm2
		double fub = 0;		// N/mm2

		double tension() const { return 0.9 * fub * As / GAMMA_M2 / 1000; }								// kN, EN 1993-1-8 table 3.4
		double shear() const { return (fub > 900 ? 0.5 : 0.6) * fub * As / GAMMA_M2 / 1000; }			// kN, thread in the shear plane
		double bearing(double t, double fu, double e1, double p1, double e2) const						// kN
		{
			const double alpha_b = std::min({ e1 / (3 * d0), p1 / (3 * d0) - 0.25, fub / fu, 1.0 });
			const double k1 = std::min(2.8 * e2 / d0 - 1.7, 2.5);
			return k1 * alpha_b * fu * d * t / GAMMA_M2 / 1000;
		}
	};

	Bolt bolt(int d, double fub)
	{
		static const std::array<std::pair<int, double>, 8> areas = { { { 12, 84.3 }, { 16, 157 }, { 20, 245 }, { 22, 303 }, { 24, 353 }, { 27, 459 }, { 30, 561 }, { 36, 817 } } };
		for (const auto& [diameter, area] : areas)
		{
			if (diameter == d)
			{
				return Bolt{ d, d + (d <= 14 ? 1.0 : d <= 24 ? 2.0 : 3.0), area, fub };
			}
		}
		throw std::runtime_error("unknown bolt diameter");
	}

	// reduction factor for flexural buckling, EN 1993-1-1 6.3.1.2
	double chi(double lambda, double alpha)
	{
		if (lambda <= 0.2)
		{
			return 1.0;
		}
		const double phi = 0.5 * (1 + alpha * (lambda - 0.2) + lambda * lambda);
		return std::min(1.0, 1 / (phi + std::sqrt(phi * phi - lambda * lambda)));
	}

	// reduction factor for lateral torsional buckling of rolled sections, EN 1993-1-1 6.3.2.3
	double chiLT(double lambda, double alpha)
	{
		if (lambda <= 0.4)
		{
			return 1.0;
		}
		const double beta = 0.75;
		const double phi = 0.5 * (1 + alpha * (lambda - 0.4) + beta * lambda * lambda);
		return std::min({ 1.0, 1 / (lambda * lambda), 1 / (phi + std::sqrt(phi * phi - beta * lambda * lambda)) });
	}

	// imperfection factor of the buckling curve, EN 1993-1-1 table 6.2 (S235 to S420)
	double alphaFlexural(const SteelSection& s, bool strong_axis)
	{
		switch (s.kind)
		{
		case SteelSection::I_SHAPE:
			if (s.h / s.b > 1.2)
			{
				return strong_axis ? 0.21 : 0.34;	// curves a and b
			}
			return strong_axis ? 0.34 : 0.49;		// curves b and c
		case SteelSection::CHS:
		case SteelSection::RHS:
			return 0.21;							// hot finished hollow sections, curve a
		default:
			return 0.49;
		}
	}

	double alphaLateralTorsional(const SteelSection& s)
	{
		return s.h / s.b <= 2 ? 0.34 : 0.49;		// EN 1993-1-1 table 6.5, rolled I sections: curves b and c
	}

	// elastic critical moment of a doubly symmetric section with fork supports, kNm. L in mm
	double criticalMoment(const SteelSection& s, double L, double C1)
	{
		const double euler = PI * PI * E_STEEL * s.Iz / (L * L);
		return C1 * euler * std::sqrt(s.Iw / s.Iz + L * L * G_STEEL * s.It / (PI * PI * E_STEEL * s.Iz)) / 1e6;
	}

	// class of the cross section, EN 1993-1-1 table 5.2. The web is in bending, or in compression if "compression" is set
	int sectionClass(const SteelSection& s, double fy, bool compression)
	{
		const double eps = std::sqrt(235 / fy);
		if (s.kind == SteelSection::CHS)
		{
			const double ratio = s.h / s.tw / (eps * eps);
			return ratio <= 50 ? 1 : ratio <= 70 ? 2 : ratio <= 90 ? 3 : 4;
		}
		if (s.kind != SteelSection::I_SHAPE)
		{
			return 3;
		}
		const double flange = (s.b - s.tw - 2 * s.r) / 2 / s.tf / eps;
		const double web = (s.h - 2 * s.tf - 2 * s.r) / s.tw / eps;
		const int class_flange = flange <= 9 ? 1 : flange <= 10 ? 2 : flange <= 14 ? 3 : 4;
		const int class_web = compression ? (web <= 33 ? 1 : web <= 38 ? 2 : web <= 42 ? 3 : 4) : (web <= 72 ? 1 : web <= 83 ? 2 : web <= 124 ? 3 : 4);
		return std::max(class_flange, class_web);
	}

	// Rafter with a haunch below: section of the rafter plus a web and a flange of the same size. Elastic properties
	struct HaunchedSection { double A, I, z_top, z_bottom; };

	HaunchedSection haunchedSection(const SteelSection& s, double haunch_depth)
	{
		// parts: area and distance of the centroid from the top
		struct Part { double area, z, own; };
		const double hi = s.h - 2 * s.tf;
		std::vector<Part> parts = {
			{ s.b * s.tf, s.tf / 2, s.b * std::pow(s.tf, 3) / 12 },
			{ s.tw * hi, s.h / 2, s.tw * std::pow(hi, 3) / 12 },
			{ s.b * s.tf, s.h - s.tf / 2, s.b * std::pow(s.tf, 3) / 12 },
		};
		if (haunch_depth > s.tf)
		{
			const double web = haunch_depth - s.tf;
			parts.push_back({ s.tw * web, s.h + web / 2, s.tw * std::pow(web, 3) / 12 });
			parts.push_back({ s.b * s.tf, s.h + haunch_depth - s.tf / 2, s.b * std::pow(s.tf, 3) / 12 });
		}
		HaunchedSection result{};
		double moment = 0;
		for (const Part& part : parts)
		{
			result.A += part.area;
			moment += part.area * part.z;
		}
		result.z_top = moment / result.A;
		result.z_bottom = s.h + std::max(haunch_depth, 0.0) - result.z_top;
		for (const Part& part : parts)
		{
			result.I += part.own + part.area * std::pow(part.z - result.z_top, 2);
		}
		return result;
	}

	// Resistance of a bolt row with two bolts in tension, as an equivalent T-stub (EN 1993-1-8 table 6.2), kN
	// m: distance of the bolt from the web or flange, n: distance to the edge (not more than 1.25 m), leff: effective length, t: thickness of the plate or flange
	double tStubRow(double m, double n, double leff, double t, double fy, const Bolt& b, std::string* mode = nullptr)
	{
		const double Mpl = 0.25 * leff * t * t * fy / GAMMA_M0 / 1e6;	// kNm
		const double tension = 2 * b.tension();
		const double mode1 = 4 * Mpl / (m / 1000);
		const double mode2 = (2 * Mpl + n / 1000 * tension) / ((m + n) / 1000);
		const double result = std::min({ mode1, mode2, tension });
		if (mode)
		{
			*mode = result == mode1 ? "mode 1" : result == mode2 ? "mode 2" : "mode 3";
		}
		return result;
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Plane frame, direct stiffness method. Units: kN, m. Coordinates y (horizontal) and z (up), rotation counterclockwise
	struct Frame2D
	{
		struct Node { double y, z; bool pinned; };
		struct Element
		{
			int a, b;
			double EA, EI;
			int member;			// 0 = rafter, 1 + i = column of row i
			double station_a;	// rafter: y, column: z
			double station_b;
		};
		struct LoadCase
		{
			std::vector<std::array<double, 3> > nodal;		// Fy, Fz, M per node
			std::vector<std::array<double, 2> > element;	// load per m of the element in y and z direction
		};
		// internal forces at both ends of each element: N (tension positive), V, M (tension at the lower side of the rafter positive)
		struct Result
		{
			std::vector<std::array<double, 3> > u;
			std::vector<std::array<double, 6> > forces;
			std::vector<std::array<double, 2> > reactions;	// per node: Ry, Rz
		};

		std::vector<Node> nodes;
		std::vector<Element> elements;

		LoadCase emptyLoadCase() const
		{
			LoadCase lc;
			lc.nodal.assign(nodes.size(), { 0, 0, 0 });
			lc.element.assign(elements.size(), { 0, 0 });
			return lc;
		}

		Result solve(const LoadCase& lc) const
		{
			const size_t n = nodes.size() * 3;
			std::vector<double> K(n * n, 0.0), F(n, 0.0);
			std::vector<std::array<double, 6> > fixed(elements.size());

			for (size_t ie = 0; ie < elements.size(); ++ie)
			{
				const Element& e = elements[ie];
				const double dy = nodes[e.b].y - nodes[e.a].y, dz = nodes[e.b].z - nodes[e.a].z;
				const double L = std::hypot(dy, dz), c = dy / L, s = dz / L;
				double k[6][6];
				localStiffness(e, L, k);

				// T transforms global displacements to local ones
				double T[6][6] = {};
				T[0][0] = c; T[0][1] = s; T[1][0] = -s; T[1][1] = c; T[2][2] = 1;
				T[3][3] = c; T[3][4] = s; T[4][3] = -s; T[4][4] = c; T[5][5] = 1;
				double kT[6][6] = {}, kg[6][6] = {};
				for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) for (int m = 0; m < 6; ++m) kT[i][j] += k[i][m] * T[m][j];
				for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) for (int m = 0; m < 6; ++m) kg[i][j] += T[m][i] * kT[m][j];

				const int dof[6] = { e.a * 3, e.a * 3 + 1, e.a * 3 + 2, e.b * 3, e.b * 3 + 1, e.b * 3 + 2 };
				for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) K[dof[i] * n + dof[j]] += kg[i][j];

				// equivalent nodal loads of the distributed load
				const double wx = c * lc.element[ie][0] + s * lc.element[ie][1];
				const double wz = -s * lc.element[ie][0] + c * lc.element[ie][1];
				fixed[ie] = { wx * L / 2, wz * L / 2, wz * L * L / 12, wx * L / 2, wz * L / 2, -wz * L * L / 12 };
				for (int i = 0; i < 6; ++i) for (int m = 0; m < 6; ++m) F[dof[i]] += T[m][i] * fixed[ie][m];
			}
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				for (int j = 0; j < 3; ++j) F[i * 3 + j] += lc.nodal[i][j];
			}

			// supports
			const std::vector<double> K_free = K;
			const std::vector<double> F_free = F;
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				if (nodes[i].pinned)
				{
					for (int j = 0; j < 2; ++j)
					{
						const size_t d = i * 3 + j;
						for (size_t m = 0; m < n; ++m) { K[d * n + m] = 0; K[m * n + d] = 0; }
						K[d * n + d] = 1;
						F[d] = 0;
					}
				}
			}

			// Gaussian elimination with partial pivoting
			std::vector<double> u = F;
			for (size_t col = 0; col < n; ++col)
			{
				size_t pivot = col;
				for (size_t row = col + 1; row < n; ++row)
				{
					if (std::abs(K[row * n + col]) > std::abs(K[pivot * n + col])) pivot = row;
				}
				if (std::abs(K[pivot * n + col]) < 1e-9)
				{
					throw std::runtime_error("the frame is a mechanism");
				}
				if (pivot != col)
				{
					for (size_t m = 0; m < n; ++m) std::swap(K[col * n + m], K[pivot * n + m]);
					std::swap(u[col], u[pivot]);
				}
				for (size_t row = col + 1; row < n; ++row)
				{
					const double factor = K[row * n + col] / K[col * n + col];
					if (factor != 0)
					{
						for (size_t m = col; m < n; ++m) K[row * n + m] -= factor * K[col * n + m];
						u[row] -= factor * u[col];
					}
				}
			}
			for (size_t col = n; col-- > 0;)
			{
				for (size_t m = col + 1; m < n; ++m) u[col] -= K[col * n + m] * u[m];
				u[col] /= K[col * n + col];
			}

			Result result;
			result.u.resize(nodes.size());
			for (size_t i = 0; i < nodes.size(); ++i) result.u[i] = { u[i * 3], u[i * 3 + 1], u[i * 3 + 2] };
			result.reactions.assign(nodes.size(), { 0, 0 });
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				if (nodes[i].pinned)
				{
					for (int j = 0; j < 2; ++j)
					{
						const size_t d = i * 3 + j;
						double sum = -F_free[d];
						for (size_t m = 0; m < n; ++m) sum += K_free[d * n + m] * u[m];
						result.reactions[i][j] = sum;
					}
				}
			}

			result.forces.resize(elements.size());
			for (size_t ie = 0; ie < elements.size(); ++ie)
			{
				const Element& e = elements[ie];
				const double dy = nodes[e.b].y - nodes[e.a].y, dz = nodes[e.b].z - nodes[e.a].z;
				const double L = std::hypot(dy, dz), c = dy / L, s = dz / L;
				double k[6][6];
				localStiffness(e, L, k);
				const double ul[6] = {
					c * u[e.a * 3] + s * u[e.a * 3 + 1], -s * u[e.a * 3] + c * u[e.a * 3 + 1], u[e.a * 3 + 2],
					c * u[e.b * 3] + s * u[e.b * 3 + 1], -s * u[e.b * 3] + c * u[e.b * 3 + 1], u[e.b * 3 + 2] };
				double f[6];
				for (int i = 0; i < 6; ++i)
				{
					f[i] = -fixed[ie][i];
					for (int j = 0; j < 6; ++j) f[i] += k[i][j] * ul[j];
				}
				result.forces[ie] = { -f[0], f[1], -f[2], f[3], -f[4], f[5] };
			}
			return result;
		}

		static void localStiffness(const Element& e, double L, double k[6][6])
		{
			for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) k[i][j] = 0;
			const double a = e.EA / L, b = 12 * e.EI / (L * L * L), c = 6 * e.EI / (L * L), d = 4 * e.EI / L, f = 2 * e.EI / L;
			k[0][0] = a; k[0][3] = -a; k[3][0] = -a; k[3][3] = a;
			k[1][1] = b; k[1][2] = c; k[1][4] = -b; k[1][5] = c;
			k[2][1] = c; k[2][2] = d; k[2][4] = -c; k[2][5] = f;
			k[4][1] = -b; k[4][2] = -c; k[4][4] = b; k[4][5] = -c;
			k[5][1] = c; k[5][2] = f; k[5][4] = -c; k[5][5] = d;
		}
	};

	void scaleAdd(Frame2D::Result& target, const Frame2D::Result& source, double factor)
	{
		for (size_t i = 0; i < target.u.size(); ++i)
		{
			for (int j = 0; j < 3; ++j) target.u[i][j] += factor * source.u[i][j];
			for (int j = 0; j < 2; ++j) target.reactions[i][j] += factor * source.reactions[i][j];
		}
		for (size_t i = 0; i < target.forces.size(); ++i)
		{
			for (int j = 0; j < 6; ++j) target.forces[i][j] += factor * source.forces[i][j];
		}
	}

	enum LoadCaseId { LC_G, LC_GMIN, LC_S, LC_S_LEFT, LC_S_RIGHT, LC_W1_ROOF, LC_W1_WALL, LC_W2_ROOF, LC_W2_WALL, LC_H_UNIT, LC_COUNT };

	struct Combination
	{
		std::string name;
		std::array<double, LC_COUNT> factors{};
		Frame2D::Result result;
		double vertical = 0;	// sum of the vertical loads
		double alpha_cr = 0;
		double amplification = 1;
	};

	// internal forces at a station of a member
	struct Forces { double N = 0, V = 0, M = 0; };

	struct DesignContext
	{
		const HallParams& p;
		DesignResult result;
		std::ostringstream text;

		void check(const std::string& group, const std::string& name, const std::string& detail, double utilisation)
		{
			result.checks.push_back({ group, name, detail, utilisation });
			result.maxUtilisation = std::max(result.maxUtilisation, utilisation);
		}
	};

	// Utilisation of a member in bending and compression, EN 1993-1-1 6.3.3 with the interaction factors set to 1.0 (safe side)
	struct MemberCheck
	{
		double cross_section = 0, strong_axis = 0, weak_axis = 0;
		double chi_y = 1, chi_z = 1, chi_lt = 1, M_cr = 0, N_Rk = 0, M_Rk = 0;
		int section_class = 1;
		double governing() const { return std::max({ cross_section, strong_axis, weak_axis }); }
	};

	MemberCheck checkMember(const SteelSection& s, const Steel& st, double N_compression, double M, double L_y, double L_z, double L_lt, double C1)
	{
		MemberCheck c;
		const bool compression = N_compression > 0.1 * s.A * st.fy / 1000;
		c.section_class = sectionClass(s, st.fy, compression);
		const double W = c.section_class <= 2 ? s.Wply : s.Wely;
		c.N_Rk = s.A * st.fy / 1000;
		c.M_Rk = W * st.fy / 1e6;
		const double lambda_1 = PI * std::sqrt(E_STEEL / st.fy);
		c.chi_y = chi(L_y / s.iy() / lambda_1, alphaFlexural(s, true));
		c.chi_z = chi(L_z / s.iz() / lambda_1, alphaFlexural(s, false));
		if (s.kind == SteelSection::I_SHAPE && L_lt > 0)
		{
			c.M_cr = criticalMoment(s, L_lt, C1);
			c.chi_lt = chiLT(std::sqrt(c.M_Rk / c.M_cr), alphaLateralTorsional(s));
		}
		const double m = std::abs(M);
		c.cross_section = N_compression / (c.N_Rk / GAMMA_M0) + m / (c.M_Rk / GAMMA_M0);
		c.strong_axis = N_compression / (c.chi_y * c.N_Rk / GAMMA_M1) + m / (c.chi_lt * c.M_Rk / GAMMA_M1);
		c.weak_axis = N_compression / (c.chi_z * c.N_Rk / GAMMA_M1) + m / (c.chi_lt * c.M_Rk / GAMMA_M1);
		return c;
	}

	std::string memberDetail(const MemberCheck& c, double N, double M)
	{
		return fmt("N_Ed = %.0f kN, M_Ed = %.0f kNm, class %d, chi_y = %.2f, chi_z = %.2f, chi_LT = %.2f, N_Rk = %.0f kN, M_Rk = %.0f kNm",
			N, M, c.section_class, c.chi_y, c.chi_z, c.chi_lt, c.N_Rk, c.M_Rk);
	}
}

double DesignResult::utilisation(const std::string& name_begin) const
{
	double value = 0;
	for (const DesignCheck& c : checks)
	{
		if (c.name.rfind(name_begin, 0) == 0)
		{
			value = std::max(value, c.utilisation);
		}
	}
	return value;
}

DesignResult runStructuralDesign(const HallParams& p)
{
	DesignContext ctx{ p, {}, {} };
	std::ostringstream& out = ctx.text;
	std::map<std::string, double>& values = ctx.result.values;

	const SteelSection& rafter = steelSection(p.rafter);
	const SteelSection& outer_column = steelSection(p.outerColumn);
	const SteelSection& inner_column = steelSection(p.innerColumn);
	const SteelSection& purlin = steelSection(p.purlin);
	const Steel st = steel(p.steelGrade);
	const Steel st_plate = steel(p.plateGrade);
	const Steel st_secondary = steel(p.secondaryGrade);

	const double bay = p.baySpacing / 1000;			// m
	const double span = p.span / 1000;
	const double width = p.width() / 1000;
	const double length = p.length() / 1000;
	const double base = p.columnBaseLevel / 1000;
	const double eaves = p.eavesHeight / 1000;
	const double ridge = p.roofLevel(p.width() / 2) / 1000;
	const double h_outer = eaves - base;				// system length of the outer columns
	const double h_inner = p.roofLevel(p.span) / 1000 - base;
	const double purlin_spacing = p.purlinSpacing / 1000;
	const int rows = p.numRows();

	// ---- 1 loads ----------------------------------------------------------------------------------------------------
	const double g_purlins = purlin.mass * GRAVITY / purlin_spacing;
	const double g_roof_max = p.loadRoofCovering + p.loadServices + p.loadPhotovoltaics + g_purlins;
	const double g_roof_min = p.loadRoofCovering + g_purlins;
	const double snow = p.snowShape * p.snowGround;
	const double qp = p.windPressure;

	out << "# Industrial hall: structural design\n\n";
	out << "Preliminary design of the load bearing structure according to the Eurocodes with the German national annexes. ";
	out << "This report is written by the program that creates the IFC model, from the same dimensions. ";
	out << "It shows that the sections, connections and foundations of the model are reasonable. ";
	out << "It does not replace the structural analysis and the independent check that a building permit requires.\n\n";

	out << "## 1 Building and loads\n\n";
	out << fmt("- Hall %.1f m x %.1f m, %d frames at %.2f m, %d spans of %.1f m, columns with pinned bases, rafters rigidly connected to all columns\n", length, width, p.numFrames(), bay, p.numSpans, span);
	out << fmt("- Eaves %.2f m, ridge %.2f m (levels of the rafter axis above the floor), roof pitch %.0f %%\n", eaves, ridge, p.roofSlope * 100);
	out << fmt("- Steel %s (frames, bracing, gable posts), %s (purlins, trimmers), execution class EXC2 (EN 1090-2)\n", p.steelGrade.c_str(), p.secondaryGrade.c_str());
	out << "- Standards: EN 1990, EN 1991-1-1, EN 1991-1-3, EN 1991-1-4, EN 1992-1-1, EN 1993-1-1, EN 1993-1-8, EN 1997-1\n\n";
	out << "| Load | Characteristic value |\n|---|---|\n";
	out << fmt("| Roof covering (sheeting, vapour barrier, 180 mm mineral wool, membrane) | %.2f kN/m2 |\n", p.loadRoofCovering);
	out << fmt("| Purlins %s at %.1f m | %.2f kN/m2 |\n", p.purlin.c_str(), purlin_spacing, g_purlins);
	out << fmt("| Building services hung from the roof | %.2f kN/m2 |\n", p.loadServices);
	out << fmt("| Photovoltaic system | %.2f kN/m2 |\n", p.loadPhotovoltaics);
	out << fmt("| Wall cladding (sandwich panels) | %.2f kN/m2 |\n", p.loadWallCladding);
	out << fmt("| Snow on the roof s = mu1 * sk = %.1f * %.2f (snow load zone 2, up to 285 m above sea level, not in the North German Plain) | %.2f kN/m2 |\n", p.snowShape, p.snowGround, snow);
	out << fmt("| Peak velocity pressure qp (wind zone 2, inland, height 10 to 18 m) | %.2f kN/m2 |\n", qp);
	out << "| Imposed load on the roof, category H (0.4 kN/m2, not together with snow) | not governing |\n";
	out << "| Earthquake | none, the site is assumed outside of the earthquake zones |\n\n";
	out << "Wind across the hall, external pressure coefficients (EN 1991-1-4, 7.2): walls D +0.7, E -0.3; roof (pitch 5 degrees) G -1.2, H -0.6, I -0.6, J +0.2 / -0.6, ";
	out << "internal pressure +0.2 or -0.3. Two wind cases are used: 'uplift' (roof suction with internal pressure) and 'pressure' (largest horizontal load, internal suction).\n\n";

	// ---- 2 frame ----------------------------------------------------------------------------------------------------
	Frame2D frame;
	const double step = 0.5;
	const int rafter_nodes = static_cast<int>(std::lround(width / step)) + 1;
	const double EA_rafter = E_STEEL * rafter.A / 1000, EI_rafter = E_STEEL * rafter.Iy * 1e-9;
	for (int i = 0; i < rafter_nodes; ++i)
	{
		const double y = i * step;
		frame.nodes.push_back({ y, p.roofLevel(y * 1000) / 1000, false });
	}
	const double haunch_length = p.haunchLength / 1000;
	// half depth of the column of the nearest row, and depth of the haunch at a point of the rafter
	auto columnHalfDepth = [&](double y)
	{
		const int row = std::clamp(static_cast<int>(std::lround(y / span)), 0, rows - 1);
		return (row == 0 || row == rows - 1 ? outer_column.h : inner_column.h) / 2000;
	};
	auto nearestColumn = [&](double y) { return std::abs(y - std::round(y / span) * span); };
	auto haunchDepthAt = [&](double y)
	{
		const double from_face = nearestColumn(y) - columnHalfDepth(y);
		return from_face < haunch_length ? p.haunchDepth * (1 - std::max(from_face, 0.0) / haunch_length) : 0.0;
	};
	for (int i = 0; i + 1 < rafter_nodes; ++i)
	{
		const double y_mid = (i + 0.5) * step;
		double EA = EA_rafter, EI = EI_rafter;
		if (const double depth = haunchDepthAt(y_mid); depth > 0)
		{
			const HaunchedSection hs = haunchedSection(rafter, depth);
			EA = E_STEEL * hs.A / 1000;
			EI = E_STEEL * hs.I * 1e-9;
		}
		frame.elements.push_back({ i, i + 1, EA, EI, 0, i * step, (i + 1) * step });
	}
	std::vector<int> base_nodes, top_nodes;
	for (int row = 0; row < rows; ++row)
	{
		const bool outer = row == 0 || row == rows - 1;
		const SteelSection& s = outer ? outer_column : inner_column;
		const int top = static_cast<int>(std::lround(row * span / step));
		const double z_top = frame.nodes[top].z;
		const int pieces = 10;
		int previous = static_cast<int>(frame.nodes.size());
		base_nodes.push_back(previous);
		top_nodes.push_back(top);
		frame.nodes.push_back({ row * span, base, true });
		for (int i = 1; i <= pieces; ++i)
		{
			int node = top;
			const double z_a = base + (z_top - base) * (i - 1) / pieces, z_b = base + (z_top - base) * i / pieces;
			if (i < pieces)
			{
				node = static_cast<int>(frame.nodes.size());
				frame.nodes.push_back({ row * span, z_b, false });
			}
			frame.elements.push_back({ previous, node, E_STEEL * s.A / 1000, E_STEEL * s.Iy * 1e-9, 1 + row, z_a, z_b });
			previous = node;
		}
	}

	const double trib_roof = bay * p.purlinContinuity;	// width of the roof that loads one frame
	const double g_rafter = rafter.mass * GRAVITY * 1.10;	// with 10 % for plates, haunches and bolts
	std::array<Frame2D::LoadCase, LC_COUNT> load_cases;
	for (Frame2D::LoadCase& lc : load_cases)
	{
		lc = frame.emptyLoadCase();
	}
	const double edge_zone = std::min(length, 2 * ridge) / 10;	// e / 10, depth of the roof zones G and J
	for (size_t ie = 0; ie < frame.elements.size(); ++ie)
	{
		const Frame2D::Element& e = frame.elements[ie];
		const Frame2D::Node& a = frame.nodes[e.a];
		const Frame2D::Node& b = frame.nodes[e.b];
		const double L = std::hypot(b.y - a.y, b.z - a.z);
		if (e.member == 0)
		{
			const double y_mid = (a.y + b.y) / 2;
			const double cosine = (b.y - a.y) / L, sine = (b.z - a.z) / L;
			const bool windward = y_mid < width / 2;
			load_cases[LC_G].element[ie][1] = -(g_roof_max * trib_roof + g_rafter);
			load_cases[LC_GMIN].element[ie][1] = -(g_roof_min * trib_roof + g_rafter);
			load_cases[LC_S].element[ie][1] = -snow * trib_roof * cosine;
			load_cases[LC_S_LEFT].element[ie][1] = -snow * trib_roof * cosine * (windward ? 1.0 : 0.5);
			load_cases[LC_S_RIGHT].element[ie][1] = -snow * trib_roof * cosine * (windward ? 0.5 : 1.0);
			// net pressure on the roof, positive downwards. Wind from the left
			const double uplift = (windward ? (y_mid < edge_zone ? -1.2 : -0.6) : -0.6) - 0.2;
			const double pressure = (windward ? 0.0 : (y_mid - width / 2 < edge_zone ? 0.2 : -0.6)) + 0.3;
			// the outward normal of the roof is (-sine, cosine)
			load_cases[LC_W1_ROOF].element[ie] = { uplift * qp * trib_roof * sine, -uplift * qp * trib_roof * cosine };
			load_cases[LC_W2_ROOF].element[ie] = { pressure * qp * trib_roof * sine, -pressure * qp * trib_roof * cosine };
		}
		else
		{
			const SteelSection& s = (e.member == 1 || e.member == rows) ? outer_column : inner_column;
			load_cases[LC_G].element[ie][1] = -s.mass * GRAVITY * 1.05;
			load_cases[LC_GMIN].element[ie][1] = -s.mass * GRAVITY;
			if (e.member == 1)
			{
				load_cases[LC_W1_WALL].element[ie][0] = (0.7 - 0.2) * qp * bay;
				load_cases[LC_W2_WALL].element[ie][0] = (0.7 + 0.3) * qp * bay;
			}
			else if (e.member == rows)
			{
				load_cases[LC_W1_WALL].element[ie][0] = (0.3 + 0.2) * qp * bay;
				load_cases[LC_W2_WALL].element[ie][0] = (0.3 - 0.3) * qp * bay;
			}
		}
	}
	// wall cladding, eaves strut and gutter on the outer columns
	const double cladding = p.loadWallCladding * bay * (eaves + 0.8) + 2.0;
	for (int row : { 0, rows - 1 })
	{
		load_cases[LC_G].nodal[top_nodes[row]][1] -= cladding;
		load_cases[LC_GMIN].nodal[top_nodes[row]][1] -= cladding;
	}
	for (int row = 0; row < rows; ++row)
	{
		load_cases[LC_H_UNIT].nodal[top_nodes[row]][0] = 1.0 / rows;
	}

	std::array<Frame2D::Result, LC_COUNT> lc_results;
	for (int i = 0; i < LC_COUNT; ++i)
	{
		lc_results[i] = frame.solve(load_cases[i]);
	}
	const double sway_unit = lc_results[LC_H_UNIT].u[top_nodes[0]][0];	// m per kN
	const double sway_stiffness = 1 / sway_unit;

	// sway imperfection, EN 1993-1-1 5.3.2
	const double alpha_h = std::clamp(2 / std::sqrt(h_outer), 2.0 / 3, 1.0);
	const double alpha_m = std::sqrt(0.5 * (1 + 1.0 / rows));
	const double phi = alpha_h * alpha_m / 200;

	auto makeCombination = [&](const std::string& name, std::initializer_list<std::pair<LoadCaseId, double> > parts, bool ultimate)
	{
		Combination c;
		c.name = name;
		for (const auto& [id, factor] : parts)
		{
			c.factors[id] = factor;
			if (id == LC_W1_ROOF) c.factors[LC_W1_WALL] = factor;
			if (id == LC_W2_ROOF) c.factors[LC_W2_WALL] = factor;
		}
		c.result = lc_results[LC_G];
		scaleAdd(c.result, lc_results[LC_G], -1.0);
		for (int i = 0; i < LC_COUNT; ++i)
		{
			if (c.factors[i] != 0)
			{
				scaleAdd(c.result, lc_results[i], c.factors[i]);
			}
		}
		for (int node : base_nodes)
		{
			c.vertical += c.result.reactions[node][1];
		}
		if (ultimate)
		{
			// Second order effects: the horizontal loads and the equivalent forces of the sway imperfection are increased, EN 1993-1-1 5.2.2 (5)
			c.alpha_cr = c.vertical > 0 ? sway_stiffness * h_outer / c.vertical : 999;
			c.amplification = c.alpha_cr < 10 ? 1 / (1 - 1 / c.alpha_cr) : 1.0;
			scaleAdd(c.result, lc_results[LC_W1_WALL], (c.amplification - 1) * c.factors[LC_W1_WALL]);
			scaleAdd(c.result, lc_results[LC_W2_WALL], (c.amplification - 1) * c.factors[LC_W2_WALL]);
			scaleAdd(c.result, lc_results[LC_H_UNIT], c.amplification * phi * std::max(c.vertical, 0.0));
		}
		return c;
	};

	std::vector<Combination> uls;
	uls.push_back(makeCombination("1.35 G + 1.5 S", { { LC_G, 1.35 }, { LC_S, 1.5 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 S (half snow on the right side)", { { LC_G, 1.35 }, { LC_S_LEFT, 1.5 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 S (half snow on the left side)", { { LC_G, 1.35 }, { LC_S_RIGHT, 1.5 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 S + 0.9 W (pressure)", { { LC_G, 1.35 }, { LC_S, 1.5 }, { LC_W2_ROOF, 0.9 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 S (half right) + 0.9 W (pressure)", { { LC_G, 1.35 }, { LC_S_LEFT, 1.5 }, { LC_W2_ROOF, 0.9 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 S (half left) + 0.9 W (pressure)", { { LC_G, 1.35 }, { LC_S_RIGHT, 1.5 }, { LC_W2_ROOF, 0.9 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 W (pressure) + 0.75 S", { { LC_G, 1.35 }, { LC_W2_ROOF, 1.5 }, { LC_S, 0.75 } }, true));
	uls.push_back(makeCombination("1.35 G + 1.5 W (uplift)", { { LC_G, 1.35 }, { LC_W1_ROOF, 1.5 } }, true));
	uls.push_back(makeCombination("1.0 G,min + 1.5 W (uplift)", { { LC_GMIN, 1.0 }, { LC_W1_ROOF, 1.5 } }, true));
	uls.push_back(makeCombination("1.0 G,min + 1.5 W (pressure)", { { LC_GMIN, 1.0 }, { LC_W2_ROOF, 1.5 } }, true));

	const Combination sls_snow = makeCombination("S", { { LC_S, 1.0 } }, false);
	const Combination sls_total = makeCombination("G + S", { { LC_G, 1.0 }, { LC_S, 1.0 } }, false);
	const Combination sls_wind = makeCombination("W (pressure)", { { LC_W2_ROOF, 1.0 } }, false);
	const Combination sls_permanent = makeCombination("G", { { LC_G, 1.0 } }, false);

	out << "## 2 Frame\n\n";
	out << fmt("Plane frame with %d spans, rafter %s, outer columns %s, inner columns %s. The rafters are bolted to the flanges of all columns, with haunches %.0f mm deep and %.1f m long. ",
		p.numSpans, p.rafter.c_str(), p.outerColumn.c_str(), p.innerColumn.c_str(), p.haunchDepth, haunch_length);
	out << fmt("One frame carries %.2f m of the roof (frame distance %.2f m times %.2f: the purlins run over two bays with staggered joints, the first inner frame gets the mean of 1.25 and 0.875).\n\n", trib_roof, bay, p.purlinContinuity);
	out << fmt("- Sway imperfection phi = 1/200 * alpha_h * alpha_m = 1/%.0f\n", 1 / phi);
	out << fmt("- Sway stiffness of the frame %.0f kN/m\n", sway_stiffness);
	out << "- Second order effects: where alpha_cr < 10, the horizontal loads and the imperfection forces are multiplied by 1 / (1 - 1 / alpha_cr) (EN 1993-1-1, 5.2.2)\n\n";
	out << "| Combination | Vertical load | alpha_cr | Factor | Reactions outer column V / H | Reactions inner column V / H |\n|---|---|---|---|---|---|\n";
	double min_alpha_cr = 999;
	for (const Combination& c : uls)
	{
		min_alpha_cr = std::min(min_alpha_cr, c.alpha_cr);
		out << fmt("| %s | %.0f kN | %.1f | %.2f | %.0f / %.0f kN | %.0f / %.0f kN |\n", c.name.c_str(), c.vertical, c.alpha_cr, c.amplification,
			c.result.reactions[base_nodes[0]][1], c.result.reactions[base_nodes[0]][0], c.result.reactions[base_nodes[1]][1], c.result.reactions[base_nodes[1]][0]);
	}
	out << "\n";
	ctx.check("Frame", "Sway stability", fmt("smallest alpha_cr = %.1f, the method needs alpha_cr >= 3.0", min_alpha_cr), 3.0 / min_alpha_cr);
	values["frame.alpha_cr"] = min_alpha_cr;

	// internal forces of a member at a station, by linear interpolation in the element
	auto forcesAt = [&](const Combination& c, int member, double station)
	{
		for (size_t ie = 0; ie < frame.elements.size(); ++ie)
		{
			const Frame2D::Element& e = frame.elements[ie];
			if (e.member == member && station >= e.station_a - 1e-9 && station <= e.station_b + 1e-9)
			{
				const double t = (station - e.station_a) / (e.station_b - e.station_a);
				const auto& f = c.result.forces[ie];
				return Forces{ f[0] + t * (f[3] - f[0]), f[1] + t * (f[4] - f[1]), f[2] + t * (f[5] - f[2]) };
			}
		}
		throw std::runtime_error("station outside of the member");
	};

	// rafter: lateral restraints. Purlins hold the top flange, fly braces at the purlins near the columns hold the bottom flange
	const double fly_brace_zone = 2 * purlin_spacing;	// fly braces at the first two purlins on both sides of each column row

	struct Governing { double utilisation = 0; double y = 0; Forces f; MemberCheck c; std::string combination; double L_lt = 0; };
	auto rafterGoverning = [&](double y_from, double y_to)
	{
		Governing g;
		for (const Combination& c : uls)
		{
			for (double y = y_from; y <= y_to + 1e-9; y += step)
			{
				// both halves of the frame, the wind only blows from the left
				for (double station : { y, width - y })
				{
					if (haunchDepthAt(station) > 0)
					{
						continue;	// checked with the section of the haunch
					}
					const Forces f = forcesAt(c, 0, station);
					const bool bottom_in_compression = f.M < 0;
					const bool braced = nearestColumn(station) <= fly_brace_zone + 1e-9;
					const double L_lt = (bottom_in_compression && !braced) ? (span - 2 * fly_brace_zone) * 1000 : p.purlinSpacing;
					const double L_z = braced ? p.purlinSpacing : 2 * p.purlinSpacing;
					const MemberCheck mc = checkMember(rafter, st, std::max(-f.N, 0.0), f.M, p.span, L_z, L_lt, 1.0);
					if (mc.governing() > g.utilisation)
					{
						g = { mc.governing(), station, f, mc, c.name, L_lt };
					}
				}
			}
		}
		return g;
	};

	out << "### Rafter " << p.rafter << "\n\n";
	out << fmt("The purlins hold the top flange every %.1f m. Fly braces at the first two purlins on both sides of each column row hold the bottom flange, ", purlin_spacing);
	out << fmt("so the bottom flange is free over %.1f m in the middle of the spans. ", span - 2 * fly_brace_zone);
	out << "Interaction of bending and compression with the factors k = 1.0 (safe side).\n\n";
	{
		const Governing g = rafterGoverning(0, width / 2);
		ctx.check("Frame", "Rafter " + p.rafter, fmt("%s at y = %.1f m: %s, L_LT = %.1f m", g.combination.c_str(), g.y, memberDetail(g.c, -g.f.N, g.f.M).c_str(), g.L_lt / 1000), g.utilisation);
		values["rafter.N_Ed"] = -g.f.N;
		values["rafter.M_Ed"] = g.f.M;

		// largest moments for the report
		double sagging = 0, hogging_inner = 0, hogging_knee = 0, shear = 0;
		for (const Combination& c : uls)
		{
			for (double y = 0; y <= width + 1e-9; y += step)
			{
				const Forces f = forcesAt(c, 0, y);
				sagging = std::max(sagging, f.M);
				shear = std::max(shear, std::abs(f.V));
				if (nearestColumn(y) < 1e-6)
				{
					double& hogging = (y < 1e-6 || y > width - 1e-6) ? hogging_knee : hogging_inner;
					hogging = std::min(hogging, f.M);
				}
			}
		}
		out << fmt("- Largest moments: +%.0f kNm in the span, %.0f kNm at the inner columns, %.0f kNm at the outer columns (system points)\n", sagging, hogging_inner, hogging_knee);
		const double V_pl = rafter.Avz * st.fy / std::sqrt(3.0) / GAMMA_M0 / 1000;
		out << fmt("- Largest shear force %.0f kN, V_pl,Rd = %.0f kN. It is below 0.5 V_pl,Rd, so it does not reduce the bending resistance\n", shear, V_pl);
		ctx.check("Frame", "Rafter shear", fmt("V_Ed = %.0f kN, V_pl,Rd = %.0f kN", shear, V_pl), shear / V_pl);
		values["rafter.M_span"] = sagging;
		values["rafter.M_inner_column"] = hogging_inner;
		values["rafter.M_knee"] = hogging_knee;
		values["rafter.V_Ed"] = shear;

		// haunches at the faces of the columns: elastic stresses in the section of rafter and haunch
		const HaunchedSection hs = haunchedSection(rafter, p.haunchDepth);
		for (bool outer : { true, false })
		{
			double worst = 0, worst_M = 0, worst_N = 0, worst_V = 0;
			for (const Combination& c : uls)
			{
				for (int row = 0; row < rows; ++row)
				{
					if ((row == 0 || row == rows - 1) != outer)
					{
						continue;
					}
					for (double side : { -1.0, 1.0 })
					{
						const double station = row * span + side * columnHalfDepth(row * span);
						if (station < 0 || station > width)
						{
							continue;
						}
						const Forces f = forcesAt(c, 0, station);
						const double sigma = std::abs(f.N) * 1000 / hs.A + std::abs(f.M) * 1e6 / hs.I * std::max(hs.z_top, hs.z_bottom);
						worst_V = std::max(worst_V, std::abs(f.V));
						if (sigma > worst)
						{
							worst = sigma; worst_M = f.M; worst_N = f.N;
						}
					}
				}
			}
			ctx.check("Frame", std::string("Rafter with haunch at the ") + (outer ? "outer" : "inner") + " column", fmt("M_Ed = %.0f kNm, N_Ed = %.0f kN, depth %.0f mm, elastic stress %.0f N/mm2, fy = %.0f N/mm2", worst_M, worst_N, rafter.h + p.haunchDepth, worst, st.fy), worst / (st.fy / GAMMA_M0));
			values[outer ? "knee.M_Ed" : "valley.M_Ed"] = std::abs(worst_M);
			values[outer ? "knee.V_Ed" : "valley.V_Ed"] = worst_V;
		}
	}

	// columns
	struct ColumnResult { Governing g; double N_max = 0, V_max = 0, M_top = 0; };
	auto columnGoverning = [&](bool outer)
	{
		ColumnResult r;
		const SteelSection& s = outer ? outer_column : inner_column;
		const double h = outer ? h_outer : h_inner;
		const double z_top = base + h;
		// the bending moment grows linearly from the pinned base to the rafter, C1 = 1.77
		const double z_check = z_top - (outer ? (rafter.h / 2 + p.haunchDepth) / 1000 : rafter.h / 2000);
		for (const Combination& c : uls)
		{
			for (int row = 0; row < rows; ++row)
			{
				if ((row == 0 || row == rows - 1) != outer)
				{
					continue;
				}
				const Forces f = forcesAt(c, 1 + row, z_check);
				const Forces f_base = forcesAt(c, 1 + row, base);
				r.N_max = std::max(r.N_max, -f_base.N);
				r.V_max = std::max(r.V_max, std::abs(f_base.V));
				r.M_top = std::max(r.M_top, std::abs(forcesAt(c, 1 + row, z_top).M));
				const double L_lt = (z_check - base) * 1000;
				const MemberCheck mc = checkMember(s, st, std::max(-f_base.N, 0.0), f.M, h * 1000, h * 1000, L_lt, 1.77);
				if (mc.governing() > r.g.utilisation)
				{
					r.g = { mc.governing(), z_check, { f_base.N, f.V, f.M }, mc, c.name, L_lt };
				}
			}
		}
		return r;
	};
	const ColumnResult outer_result = columnGoverning(true);
	const ColumnResult inner_result = columnGoverning(false);
	out << "\n### Columns\n\n";
	out << "Buckling lengths: system length in the plane of the frame (the sway effects are part of the internal forces), system length out of the plane (held by the base and by the strut at the head). ";
	out << "Lateral torsional buckling with the free length from the base to the underside of the rafter or haunch, C1 = 1.77 for the triangular moment diagram.\n\n";
	ctx.check("Frame", "Outer column " + p.outerColumn, fmt("%s: %s", outer_result.g.combination.c_str(), memberDetail(outer_result.g.c, -outer_result.g.f.N, outer_result.g.f.M).c_str()), outer_result.g.utilisation);
	ctx.check("Frame", "Inner column " + p.innerColumn, fmt("%s: %s", inner_result.g.combination.c_str(), memberDetail(inner_result.g.c, -inner_result.g.f.N, inner_result.g.f.M).c_str()), inner_result.g.utilisation);
	values["outer_column.N_Ed"] = outer_result.N_max;
	values["outer_column.M_Ed"] = std::abs(outer_result.g.f.M);
	values["inner_column.N_Ed"] = inner_result.N_max;
	values["inner_column.M_Ed"] = inner_result.M_top;

	// deflections
	{
		double sag_snow = 0, sag_total = 0, sag_permanent = 0;
		for (int i = 0; i < rafter_nodes; ++i)
		{
			sag_snow = std::max(sag_snow, -sls_snow.result.u[i][1]);
			sag_total = std::max(sag_total, -sls_total.result.u[i][1]);
			sag_permanent = std::max(sag_permanent, -sls_permanent.result.u[i][1]);
		}
		const double sway = std::abs(sls_wind.result.u[top_nodes[0]][0]);
		out << "\n### Deflections (characteristic combinations)\n\n";
		out << fmt("- Rafter under snow: %.0f mm = span / %.0f\n", sag_snow * 1000, span / sag_snow);
		out << fmt("- Rafter under permanent loads and snow: %.0f mm = span / %.0f. The rafters are cambered by the deflection under permanent loads (%.0f mm)\n", sag_total * 1000, span / sag_total, sag_permanent * 1000);
		out << fmt("- Sway of the eaves under wind: %.0f mm = height / %.0f\n\n", sway * 1000, eaves / sway);
		ctx.check("Frame", "Deflection of the rafter under snow", fmt("%.0f mm, limit span / 250 = %.0f mm", sag_snow * 1000, span * 1000 / 250), sag_snow / (span / 250));
		ctx.check("Frame", "Deflection of the rafter under permanent loads and snow", fmt("%.0f mm, limit span / 200 = %.0f mm", sag_total * 1000, span * 1000 / 200), sag_total / (span / 200));
		ctx.check("Frame", "Sway of the eaves under wind", fmt("%.0f mm, limit height / 150 = %.0f mm", sway * 1000, eaves * 1000 / 150), sway / (eaves / 150));
		values["rafter.camber"] = std::round(sag_permanent * 1000 / 5) * 5;
	}

	// ---- 3 purlins, gable posts ------------------------------------------------------------------------------------
	out << "## 3 Purlins and gable posts\n\n";
	double purlin_M_gravity = 0;
	{
		const double g = (p.loadRoofCovering + p.loadServices + p.loadPhotovoltaics) * purlin_spacing + purlin.mass * GRAVITY;
		const double g_min = p.loadRoofCovering * purlin_spacing + purlin.mass * GRAVITY;
		const double s = snow * purlin_spacing;
		const double q_d = 1.35 * g + 1.5 * s;
		// pieces over two bays with staggered joints: moment at the middle support 0.125 q L2. The single pieces at the gables have the same moment in the span
		purlin_M_gravity = 0.125 * q_d * bay * bay;
		const double M_Rd = purlin.Wply * st_secondary.fy / GAMMA_M0 / 1e6;
		ctx.check("Roof", "Purlin " + p.purlin + ", bending under snow", fmt("q_d = %.2f kN/m, M_Ed = 0.125 q L2 = %.1f kNm, M_c,Rd = %.1f kNm, the sheeting holds the top flange", q_d, purlin_M_gravity, M_Rd), purlin_M_gravity / M_Rd);

		// uplift in the edge zone G of the roof: the bottom flange is in compression in the span and is not held
		const double uplift = 1.5 * (1.2 + 0.2) * qp * purlin_spacing - 1.0 * g_min;
		const double M_uplift = 0.125 * uplift * bay * bay;	// single piece at the gable
		const double M_Rk = purlin.Wply * st_secondary.fy / 1e6;
		const double M_cr = criticalMoment(purlin, p.baySpacing, 1.13);
		const double chi_lt = chiLT(std::sqrt(M_Rk / M_cr), alphaLateralTorsional(purlin));
		ctx.check("Roof", "Purlin " + p.purlin + ", wind uplift at the roof edge", fmt("q_d = %.2f kN/m upwards, M_Ed = %.1f kNm, M_cr = %.1f kNm, chi_LT = %.2f, M_b,Rd = %.1f kNm", uplift, M_uplift, M_cr, chi_lt, chi_lt * M_Rk / GAMMA_M1), M_uplift / (chi_lt * M_Rk / GAMMA_M1));

		const double q_k = g + s;
		const double deflection = 5.0 / 384 * q_k * std::pow(p.baySpacing, 4) / (E_STEEL * purlin.Iy);	// single piece at the gable
		ctx.check("Roof", "Purlin " + p.purlin + ", deflection", fmt("%.1f mm under G + S, limit span / 200 = %.0f mm", deflection, p.baySpacing / 200), deflection / (p.baySpacing / 200));
		// fixing on the rafter: two bolts through the flanges, in tension when the wind lifts the roof. Reaction at the middle support of a piece over two bays
		const Bolt fixing = bolt(p.purlinBolt, 800);
		const double R_uplift = 1.25 * uplift * bay;
		ctx.check("Roof", fmt("Purlin fixing, two bolts M%d 8.8", p.purlinBolt), fmt("uplift at the rafter %.1f kN, F_t,Rd = 2 x %.1f kN", R_uplift, fixing.tension()), R_uplift / (2 * fixing.tension()));
		out << fmt("Purlins %s, %s, distance %.1f m, span %.1f m. The pieces run over two bays and lie on the rafters, two bolts M%d 8.8 through the flanges hold them at each rafter. The joints are staggered from line to line, so every second line has a single piece of one bay at each gable.\n\n", p.purlin.c_str(), p.secondaryGrade.c_str(), purlin_spacing, bay, p.purlinBolt);
		values["purlin.M_Ed"] = purlin_M_gravity;
	}
	double gable_post_reaction = 0, gable_post_N = 0;
	{
		const SteelSection& post = steelSection(p.gablePost);
		const double spacing = p.gablePostSpacing / 1000;
		const double L = ridge - base - rafter.h / 2000;	// longest post, at the ridge
		const double w = (0.7 + 0.3) * qp * spacing;	// pressure on the gable with internal suction, the same value results from suction (zone B -0.8) with internal pressure
		const double M_Ed = 1.5 * w * L * L / 8;
		// the posts carry the rafter of the gable frame: roof of half a bay with the verge. Wind is the leading action, snow accompanies: 1.35 G + 1.5 W + 0.75 S
		const double strip = bay / 2 + 0.3;
		const double g_roof = (p.loadRoofCovering + p.loadServices + p.loadPhotovoltaics) * strip + rafter.mass * GRAVITY + purlin.mass * GRAVITY * strip / purlin_spacing;
		const double N_g = 1.1 * g_roof * spacing + post.mass * GRAVITY * L / 2;
		const double N_s = 1.1 * snow * strip * spacing;
		const double N_Ed = 1.35 * N_g + 0.75 * N_s;
		gable_post_N = 1.35 * (N_g + post.mass * GRAVITY * L / 2) + 1.5 * N_s;
		// suction: the inner flange is in compression and is not held over the whole length
		const MemberCheck mc = checkMember(post, st, N_Ed, M_Ed, L * 1000, L * 1000, L * 1000, 1.13);
		ctx.check("Gable", "Gable post " + p.gablePost, fmt("L = %.2f m, w_k = %.2f kN/m, %s, M_cr = %.0f kNm", L, w, memberDetail(mc, N_Ed, M_Ed).c_str(), mc.M_cr), mc.governing());
		const double deflection = 5 * w * std::pow(L * 1000, 4) / (384 * E_STEEL * post.Iy);
		ctx.check("Gable", "Gable post " + p.gablePost + ", deflection", fmt("%.0f mm = L / %.0f under wind, limit L / 200", deflection, L * 1000 / deflection), deflection / (L * 1000 / 200));
		gable_post_reaction = w * L / 2;
		// head of the post: the cap plate is bolted to the bottom flange of the rafter. The wind girder lies in the axis of the rafter, so the stiffened
		// cross section of the rafter carries the force over half the depth of the rafter, and the four bolts carry the moment as a pair of forces
		const Bolt head = bolt(p.bracingBolt, 1000);
		const double H_head = 1.5 * gable_post_reaction;
		const double e_head = (rafter.h / 2 + p.gablePostCapPlate) / 1000;
		const double M_head = H_head * e_head;
		const double F_t = M_head / (p.kneeGauge / 1000) / 2;
		const double F_v = H_head / 4;
		ctx.check("Gable", fmt("Gable post, head: four bolts M%d 10.9", p.bracingBolt), fmt("H_Ed = %.0f kN, lever arm to the wind girder %.0f mm, M_Ed = %.1f kNm, bolt: F_t,Ed = %.0f kN, F_v,Ed = %.0f kN, F_t,Rd = %.0f kN, F_v,Rd = %.0f kN",
			H_head, e_head * 1000, M_head, F_t, F_v, head.tension(), head.shear()), F_v / head.shear() + F_t / (1.4 * head.tension()));
		// stiffeners 15 mm on both sides of the web at the bottom flange, bending about the axis of the rafter
		const double W_stiffener = 15 * rafter.b * rafter.b / 6;
		ctx.check("Gable", "Gable post, head: stiffeners of the rafter in bending", fmt("M_Ed = %.1f kNm, M_Rd = %.1f kNm", M_head, W_stiffener * st_plate.fy / GAMMA_M0 / 1e6), M_head / (W_stiffener * st_plate.fy / GAMMA_M0 / 1e6));
		out << fmt("Gable posts %s at up to %.1f m, pinned at the foundation. They stand below the nodes of the wind girder and are bolted to the rafter of the gable frame with a cap plate, so they carry the gable frame and its part of the roof. Stiffeners in the rafter bring the wind force from the head of the post up into the wind girder.\n\n", p.gablePost.c_str(), spacing);
		values["gable_post.M_Ed"] = M_Ed;
	}

	// ---- 4 bracing ---------------------------------------------------------------------------------------------------
	out << "## 4 Bracing\n\n";
	double strut_force_inner = 0, strut_force_outer = 0, brace_uplift_inner = 0, brace_uplift_outer = 0, brace_shear_inner = 0, brace_shear_outer = 0;
	{
		const Bolt b = bolt(p.bracingBolt, 1000);
		// wind on the gable. One half of the load of the gable goes into the roof, the other half into the foundations of the posts
		const double gable_height = (eaves + ridge) / 2 + 0.5;
		const double w_pressure = (0.7 + 0.3) * qp * gable_height / 2;		// kN/m along the gable: windward gable with internal suction
		const double w_total = (0.7 + 0.3) * qp * gable_height / 2;			// windward and leeward gable together
		// friction on the roof and the long walls, EN 1991-1-4 7.5: surfaces further away from the windward gable than min(2 b, 4 h)
		const double friction_length = std::max(length - std::min(2 * width, 4 * ridge), 0.0);
		const double friction = 0.02 * qp * friction_length * (width + 2 * eaves);
		const double w_friction = friction / width;
		// stabilising forces of the rafters held by one wind girder, EN 1993-1-1 5.3.3
		const int girders = static_cast<int>(p.roofBracingBays.size());
		const double rafters_per_girder = static_cast<double>(p.numFrames()) / girders;
		const double flange_force = std::abs(values["rafter.M_inner_column"]) / ((rafter.h - rafter.tf) / 1000);
		const double e0 = std::sqrt(0.5 * (1 + 1 / rafters_per_girder)) * width / 500;
		const double w_stability = rafters_per_girder * flange_force * 8 * e0 / (width * width);
		const double w_d = 1.5 * (w_pressure + w_friction / girders) + w_stability;

		// wind girder: truss in the plane of the roof, continuous over the rows of columns. Shear 0.6 w L, reactions 0.4 w L and 1.1 w L
		const double V_max = 0.6 * w_d * span;
		const double panel = p.gablePostSpacing / 1000;
		const double diagonal_length = std::hypot(bay, panel);
		const double N_diagonal = V_max * diagonal_length / bay;
		const SteelSection& angle = steelSection(p.roofBracing);
		const double e1 = 40, p1 = 80, e2 = angle.h - 50;	// bolt line 50 mm from the heel
		const double A_net = angle.A - b.d0 * angle.tw;
		const double beta = p.bracingBoltCount >= 3 ? std::clamp(0.5 + 0.2 * (p1 / b.d0 - 2.5) / 2.5, 0.5, 0.7) : std::clamp(0.4 + 0.3 * (p1 / b.d0 - 2.5) / 2.5, 0.4, 0.7);
		auto angleResistance = [&](const SteelSection& a, double net)
		{
			const double yielding = a.A * st.fy / GAMMA_M0 / 1000;
			const double rupture = beta * net * st.fu / GAMMA_M2 / 1000;
			const double bolts_shear = p.bracingBoltCount * b.shear();
			const double bolts_bearing = p.bracingBoltCount * b.bearing(a.tw, st.fu, e1, p1, a.h - 50);
			return std::min({ yielding, rupture, bolts_shear, bolts_bearing });
		};
		const double N_Rd = angleResistance(angle, A_net);
		out << fmt("Wind on the gables: %.2f kN/m at the level of the roof (half of the gable), friction on roof and walls %.0f kN, stabilising forces of the rafters %.2f kN/m. ", w_pressure, friction, w_stability);
		out << fmt("Design load of a wind girder %.2f kN/m.\n\n", w_d);
		out << fmt("- Wind girders in %d bays, in the plane of the rafter axes, panels up to %.1f m x %.1f m, crossed diagonals %s, only the diagonal in tension is counted, %d bolts M%d 10.9 at each end. Tubes %s between the rafters are the posts of the girders\n", girders, bay, panel, p.roofBracing.c_str(), p.bracingBoltCount, p.bracingBolt, p.roofBracingStrut.c_str());
		ctx.check("Bracing", "Wind girder diagonal " + p.roofBracing, fmt("N_Ed = %.0f kN, N_Rd = %.0f kN (smallest of yielding, net section with beta = %.2f, bolts in shear %.0f kN each, bearing)", N_diagonal, N_Rd, beta, b.shear()), N_diagonal / N_Rd);
		(void)e2;

		// tubes between the rafters as posts of the wind girder
		{
			const SteelSection& tube = steelSection(p.roofBracingStrut);
			const double lambda_1 = PI * std::sqrt(E_STEEL / st.fy);
			const double slenderness = p.baySpacing / tube.iy() / lambda_1;
			const double reduction = chi(slenderness, alphaFlexural(tube, true));
			const double N_b = reduction * tube.A * st.fy / GAMMA_M1 / 1000;
			ctx.check("Bracing", "Post of the wind girder " + p.roofBracingStrut, fmt("N_Ed = %.0f kN, buckling length %.1f m, relative slenderness %.2f, chi = %.2f, N_b,Rd = %.0f kN", V_max, bay, slenderness, reduction, N_b), V_max / N_b);
		}

		// struts along the hall carry the reactions of the wind girder at the gable to the braced bays
		const double R_outer = 0.4 * w_d * span, R_inner = 1.1 * w_d * span;
		strut_force_outer = R_outer;
		strut_force_inner = R_inner;
		auto strutCheck = [&](const std::string& name, const SteelSection& s, double N)
		{
			const double lambda_1 = PI * std::sqrt(E_STEEL / st.fy);
			const double slenderness = p.baySpacing / std::min(s.iy(), s.iz()) / lambda_1;
			const double reduction = chi(slenderness, alphaFlexural(s, false));
			const double N_b = reduction * s.A * st.fy / GAMMA_M1 / 1000;
			ctx.check("Bracing", name + " " + s.name, fmt("N_Ed = %.0f kN, buckling length %.1f m, relative slenderness %.2f, chi = %.2f, N_b,Rd = %.0f kN", N, bay, slenderness, reduction, N_b), N / N_b);
		};
		strutCheck("Eaves strut", steelSection(p.eavesStrut), R_outer);
		strutCheck("Strut between the inner columns", steelSection(p.innerStrut), R_inner);

		// vertical bracing: all horizontal forces along the hall, shared by the braced bays of a row
		const double w_all = 1.5 * (w_total + w_friction) + w_stability;
		const int braced = static_cast<int>(p.wallBracingBays.size());
		const SteelSection& wall_angle = steelSection(p.wallBracing);
		const double wall_net = wall_angle.A - b.d0 * wall_angle.tw;
		const double wall_N_Rd = angleResistance(wall_angle, wall_net);
		for (bool outer : { true, false })
		{
			const double h = outer ? h_outer : h_inner;
			const double N_columns = (outer ? outer_result.N_max : inner_result.N_max) * p.numFrames();
			const double H = (outer ? 0.4 : 1.1) * w_all * span + N_columns / 200 * std::sqrt(0.5 * (1 + 1.0 / p.numFrames()));
			const double H_bay = H / braced;
			const double tier = h / 2;
			const double N = H_bay * std::hypot(bay, tier) / bay;
			const double uplift = H_bay * h / bay;
			(outer ? brace_uplift_outer : brace_uplift_inner) = uplift;
			(outer ? brace_shear_outer : brace_shear_inner) = H_bay;
			ctx.check("Bracing", std::string("Vertical bracing, row of the ") + (outer ? "outer" : "inner") + " columns, diagonal " + p.wallBracing,
				fmt("H = %.0f kN per row, %d braced bays, two tiers of %.2f m, N_Ed = %.0f kN, N_Rd = %.0f kN", H, braced, tier, N, wall_N_Rd), N / wall_N_Rd);
			if (!outer)
			{
				strutCheck("Strut at half height of the braced bays", steelSection(p.wallBracingStrut), H_bay);
				// column of the braced bay: frame forces and the vertical component of the bracing, with snow as accompanying action
				const double N_total = inner_result.N_max + uplift;
				const MemberCheck mc = checkMember(inner_column, st, N_total, 0, h * 1000, tier * 1000, 0, 1.0);
				ctx.check("Bracing", "Inner column " + p.innerColumn + " of a braced bay", fmt("N_Ed = %.0f + %.0f = %.0f kN, buckling out of the plane of the frame over %.2f m, chi_z = %.2f", inner_result.N_max, uplift, N_total, tier, mc.chi_z), mc.weak_axis);
			}
		}
		out << fmt("- Vertical bracing in %d bays of each row of columns, two tiers of crossed diagonals %s with a strut %s at half height\n", braced, p.wallBracing.c_str(), p.wallBracingStrut.c_str());
		out << "- The braced bays stand near the middle of the hall, so the structure can expand to both ends when the temperature changes. Struts along the eaves and between the heads of the inner columns carry the forces from the gables to the braced bays\n\n";
		values["bracing.roof_diagonal_N_Ed"] = N_diagonal;
		values["bracing.strut_inner_N_Ed"] = R_inner;
	}

	// ---- 5 connections -----------------------------------------------------------------------------------------------
	out << "## 5 Connections\n\n";
	{
		// Rafter to column: the same connection at the outer columns and on both sides of the inner columns
		const Bolt b = bolt(p.kneeBolt, 1000);
		const double depth = rafter.h + p.haunchDepth;		// at the end plate
		const double z_compression = depth - rafter.tf / 2;	// centre of the haunch flange, measured from the top of the rafter
		const double weld_flange = 10, weld_web = 6;
		// row in the extension of the end plate
		const double m_x = p.kneeRowAboveFlange - 0.8 * weld_flange * std::sqrt(2.0);
		const double e_x = 45;
		const double e_plate = (p.kneePlateWidth - p.kneeGauge) / 2;
		const double leff_x = std::min({ p.kneePlateWidth / 2, 4 * m_x + 1.25 * e_x, e_plate + 2 * m_x + 0.625 * e_x, p.kneeGauge / 2 + 2 * m_x + 0.625 * e_x });
		std::string mode;
		const double row_extension = tStubRow(m_x, std::min(e_x, 1.25 * m_x), leff_x, p.kneePlateThickness, st_plate.fy, b, &mode);
		// rows below the flange of the rafter: end plate
		const double m_plate = (p.kneeGauge - rafter.tw) / 2 - 0.8 * weld_web * std::sqrt(2.0);
		const double leff_plate = std::min(2 * PI * m_plate, 4 * m_plate + 1.25 * e_plate);
		const double row_plate = tStubRow(m_plate, std::min(e_plate, 1.25 * m_plate), leff_plate, p.kneePlateThickness, st_plate.fy, b);
		std::vector<double> arms = { z_compression + p.kneeRowAboveFlange };
		for (double row : p.kneeRowsBelowFlange)
		{
			arms.push_back(z_compression - rafter.tf - row);
		}
		out << fmt("### Rafter to column\n\nEnd plate %.0f x %.0f mm with %zu bolt rows M%d 10.9 HV (preloaded) in tension and %zu rows at the haunch flange. Stiffeners in the column at the level of the flanges of rafter and haunch. ",
			p.kneePlateWidth, p.kneePlateThickness, arms.size(), p.kneeBolt, p.kneeRowsAboveHaunchFlange.size());
		out << "The forces of the bolt rows are taken proportional to their lever arm, which is on the safe side.\n\n";
		out << fmt("- Lever arms of the tension rows to the centre of the haunch flange: %.0f / %.0f / %.0f mm\n", arms[0], arms[1], arms.size() > 2 ? arms[2] : 0.0);
		for (bool outer : { true, false })
		{
			const SteelSection& column = outer ? outer_column : inner_column;
			const std::string name = outer ? "Rafter to outer column" : "Rafter to inner column";
			const double M_Ed = values[outer ? "knee.M_Ed" : "valley.M_Ed"];
			const double V_Ed = values[outer ? "knee.V_Ed" : "valley.V_Ed"];
			// flange of the column
			const double m_column = (p.kneeGauge - column.tw) / 2 - 0.8 * column.r;
			const double e_column = (column.b - p.kneeGauge) / 2;
			const double leff_column = std::min(2 * PI * m_column, 4 * m_column + 1.25 * e_column);
			const double row_column = tStubRow(m_column, std::min({ e_column, e_plate, 1.25 * m_column }), leff_column, column.tf, st.fy, b);
			const double row_resistance = std::min({ row_extension, row_plate, row_column });
			double sum_squares = 0;
			for (double arm : arms)
			{
				sum_squares += arm * arm;
			}
			const double M_Rd = row_resistance * sum_squares / arms[0] / 1000;
			out << fmt("- %s %s: resistance of a bolt row (two bolts, F_t,Rd = %.0f kN each): extension of the end plate %.0f kN (%s), end plate below the flange %.0f kN, flange of the column %.0f kN\n",
				name.c_str(), column.name.c_str(), b.tension(), row_extension, mode.c_str(), row_plate, row_column);
			ctx.check("Connections", name + ", moment", fmt("M_Ed = %.0f kNm at the face of the column, M_j,Rd = %.0f kNm", M_Ed, M_Rd), M_Ed / M_Rd);
			const double F_compression = rafter.b * rafter.tf * st.fy / GAMMA_M0 / 1000;
			ctx.check("Connections", name + ", haunch flange in compression", fmt("F_c,Ed = %.0f kN, F_c,fb,Rd = %.0f kN", M_Ed / (z_compression / 1000), F_compression), M_Ed / (z_compression / 1000) / F_compression);
			// web panel of the column: at the inner columns only the difference of the moments on both sides
			const double M_panel = outer ? M_Ed : inner_result.M_top;
			const double V_wp_Ed = M_panel / (z_compression / 1000);
			const double V_wp_Rd = 0.9 * st.fy * column.Avz / std::sqrt(3.0) / GAMMA_M0 / 1000;
			ctx.check("Connections", name + ", web panel of the column in shear", fmt("moment into the column %.0f kNm, V_wp,Ed = %.0f kN, V_wp,Rd = %.0f kN", M_panel, V_wp_Ed, V_wp_Rd), V_wp_Ed / V_wp_Rd);
			const double V_Rd = 2.0 * p.kneeRowsAboveHaunchFlange.size() * b.shear();
			ctx.check("Connections", name + ", shear", fmt("V_Ed = %.0f kN, %zu bolts at the haunch flange, V_Rd = %.0f kN", V_Ed, 2 * p.kneeRowsAboveHaunchFlange.size(), V_Rd), V_Ed / V_Rd);
			values[outer ? "knee.M_Rd" : "valley.M_Rd"] = M_Rd;
		}
	}
	{
		// site splices of the rafters and apex joint
		const Bolt b = bolt(p.spliceBolt, 1000);
		const double m_plate = (p.spliceGauge - rafter.tw) / 2 - 0.8 * 6 * std::sqrt(2.0);
		const double e_plate = (p.splicePlateWidth - p.spliceGauge) / 2;
		const double leff = std::min(2 * PI * m_plate, 4 * m_plate + 1.25 * e_plate);
		const double row = tStubRow(m_plate, std::min(e_plate, 1.25 * m_plate), leff, p.splicePlateThickness, st_plate.fy, b);
		const double edge = p.spliceRowDistance;
		// row in the extension of the end plate below the bottom flange
		const double m_x = edge - 0.8 * 8 * std::sqrt(2.0);
		const double row_outside = tStubRow(m_x, std::min(45.0, 1.25 * m_x), p.splicePlateWidth / 2, p.splicePlateThickness, st_plate.fy, b);

		// splice: hogging is carried by one row below the top flange, sagging by one row above and one row below the bottom flange
		const double arm_inside = rafter.h - 1.5 * rafter.tf - edge, arm_outside = rafter.h - rafter.tf / 2 + edge;
		const double M_Rd_hogging = row * arm_inside / 1000;
		const double M_Rd_sagging = (row * arm_inside + row_outside * arm_outside) / 1000;
		double M_hogging = 0, M_sagging = 0, V = 0;
		for (const Combination& c : uls)
		{
			for (double station : { span - p.spliceDistance / 1000, width - span + p.spliceDistance / 1000 })
			{
				const Forces f = forcesAt(c, 0, station);
				M_hogging = std::min(M_hogging, f.M);
				M_sagging = std::max(M_sagging, f.M);
				V = std::max(V, std::abs(f.V));
			}
		}
		out << fmt("\n### Site splices of the rafters\n\nThe rafters of the outer spans are delivered in two pieces, the longer one is %.1f m long. The splice is %.1f m beside the inner column, near the point of zero moment. ", span - p.spliceDistance / 1000, p.spliceDistance / 1000);
		out << fmt("End plates %.0f mm, flush with the top flange and extended below the bottom flange, bolts M%d 10.9 HV.\n\n", p.splicePlateThickness, p.spliceBolt);
		ctx.check("Connections", "Rafter splice, sagging moment", fmt("M_Ed = %.0f kNm, M_j,Rd = %.0f kNm (bolt rows %.0f kN and %.0f kN)", M_sagging, M_Rd_sagging, row, row_outside), M_sagging / M_Rd_sagging);
		ctx.check("Connections", "Rafter splice, hogging moment", fmt("M_Ed = %.0f kNm, M_j,Rd = %.0f kNm", M_hogging, M_Rd_hogging), -M_hogging / M_Rd_hogging);
		ctx.check("Connections", "Rafter splice, shear", fmt("V_Ed = %.0f kN, two bolts in the middle of the web, V_Rd = %.0f kN", V, 2 * b.shear()), V / (2 * b.shear()));
		values["splice.M_Ed"] = std::max(M_sagging, -M_hogging);

		// apex: the haunch below gives the two bottom rows their lever arm
		const double depth = rafter.h + p.apexHaunchDepth;
		const double arm_1 = depth - rafter.tf - edge - rafter.tf / 2, arm_2 = arm_1 - 90;
		const double M_Rd_apex = row * (arm_1 * arm_1 + arm_2 * arm_2) / arm_1 / 1000;
		double M_apex = 0, M_apex_hogging = 0;
		for (const Combination& c : uls)
		{
			const Forces f = forcesAt(c, 0, width / 2);
			M_apex = std::max(M_apex, f.M);
			M_apex_hogging = std::min(M_apex_hogging, f.M);
		}
		out << fmt("\n### Apex joint\n\nEnd plates %.0f mm at the ridge with a haunch of %.0f mm below the rafter, two bolt rows M%d 10.9 HV at the bottom and one row below the top flange.\n\n", p.splicePlateThickness, p.apexHaunchDepth, p.spliceBolt);
		ctx.check("Connections", "Apex joint, sagging moment", fmt("M_Ed = %.0f kNm, M_j,Rd = %.0f kNm", M_apex, M_Rd_apex), M_apex / M_Rd_apex);
		ctx.check("Connections", "Apex joint, hogging moment", fmt("M_Ed = %.0f kNm, M_j,Rd = %.0f kNm", M_apex_hogging, M_Rd_hogging), -M_apex_hogging / M_Rd_hogging);
		values["apex.M_Ed"] = M_apex;
	}

	// ---- 6 column bases and foundations ---------------------------------------------------------------------------
	out << "\n## 6 Column bases and foundations\n\n";
	{
		const Bolt anchor = bolt(p.anchorBolt, st.fu);
		const double fcd = 0.85 * 30 / 1.5;		// C30/37
		const double fjd = 2.0 / 3 * 1.5 * fcd;	// bearing strength of the grouted joint, EN 1993-1-8 6.2.5
		out << fmt("Base plates %.0f mm on %.0f mm grout, four anchor bolts M%d of %s with anchor plates, embedded %.0f mm. A shear key %s below the base plate, in a grouted pocket of the foundation, carries the horizontal force. ",
			p.basePlateThickness, p.groutThickness, p.anchorBolt, p.steelGrade.c_str(), p.anchorEmbedment, p.shearKey.c_str());
		out << fmt("Bearing resistance of the ground %.0f kN/m2 (design value) and friction angle %.0f degrees are assumptions, a geotechnical report has to confirm them.\n\n", p.soilResistance, p.soilFriction);

		struct BaseCase { std::string name; const SteelSection* column; double length, width; bool outer, braced; };
		const std::vector<BaseCase> bases = {
			{ "outer column", &outer_column, p.outerFootingLength / 1000, p.outerFootingWidth / 1000, true, false },
			{ "inner column", &inner_column, p.innerFootingLength / 1000, p.innerFootingWidth / 1000, false, false },
			{ "inner column of a braced bay", &inner_column, p.bracedFootingLength / 1000, p.bracedFootingWidth / 1000, false, true },
		};
		const SteelSection& key = steelSection(p.shearKey);
		for (const BaseCase& bc : bases)
		{
			const double thickness = p.footingThickness / 1000;
			const double footing_weight = bc.length * bc.width * thickness * 25;
			// soil and floor slab above the foundation
			const double cover_weight = bc.length * bc.width * (-p.footingTop / 1000 - 0.22) * 19 + bc.length * bc.width * 0.22 * 25;
			const double permanent = footing_weight + cover_weight;
			double V_max = 0, H_max = 0, V_min = 1e9, worst_pressure = 0, worst_sliding = 0;
			std::string pressure_detail, sliding_detail;
			for (const Combination& c : uls)
			{
				for (int row = 0; row < rows; ++row)
				{
					if ((row == 0 || row == rows - 1) != bc.outer)
					{
						continue;
					}
					const double V = c.result.reactions[base_nodes[row]][1];
					const double H = std::abs(c.result.reactions[base_nodes[row]][0]);
					V_max = std::max(V_max, V);
					H_max = std::max(H_max, H);
					V_min = std::min(V_min, V);
					// bearing pressure on the effective area, the horizontal force acts at the top of the foundation
					const bool lifting = c.factors[LC_GMIN] != 0;
					const double V_total = V + (lifting ? 1.0 : 1.35) * permanent;
					const double eccentricity = H * thickness / V_total;
					const double pressure = V_total / ((bc.length - 2 * eccentricity) * bc.width);
					if (pressure > worst_pressure)
					{
						worst_pressure = pressure;
						pressure_detail = fmt("%s: V = %.0f kN, H = %.0f kN, with foundation %.0f kN, e = %.2f m, pressure %.0f kN/m2", c.name.c_str(), V, H, V_total, eccentricity, pressure);
					}
					// sliding: friction in the base with the characteristic permanent loads, partial factor 1.1
					const double resistance = (V + 1.0 * permanent) * std::tan(p.soilFriction * PI / 180) / 1.1;
					if (H / resistance > worst_sliding)
					{
						worst_sliding = H / resistance;
						sliding_detail = fmt("%s: H = %.0f kN, R_t,d = %.0f kN", c.name.c_str(), H, resistance);
					}
				}
			}
			const std::string footing = fmt("Foundation %.1f x %.1f x %.1f m, %s", bc.length, bc.width, thickness, bc.name.c_str());
			ctx.check("Foundations", footing + ", bearing pressure", pressure_detail, worst_pressure / p.soilResistance);
			ctx.check("Foundations", footing + ", sliding", sliding_detail, worst_sliding);

			// uplift in a braced bay: the bracing lifts the column, the permanent loads hold it down. The outer columns of the braced bays stand on the wall of the loading docks or on the same foundation as the others
			const double brace_uplift = bc.outer ? brace_uplift_outer : bc.braced ? brace_uplift_inner : 0.0;
			const double permanent_column = lc_results[LC_GMIN].reactions[base_nodes[bc.outer ? 0 : 1]][1];
			const double tension = 1.0 * brace_uplift - 0.9 * permanent_column;
			if (brace_uplift > 0) ctx.check("Foundations", footing + ", uplift", fmt("uplift from the bracing %.0f kN, 0.9 x permanent load of the column %.0f kN, 0.9 x foundation %.0f kN", brace_uplift, permanent_column, permanent),
				brace_uplift / (0.9 * (permanent_column + permanent)));
			const double anchors = 4 * 0.9 * st.fu * anchor.As / GAMMA_M2 / 1000;
			// pull-out: bearing of the anchor plates 100 x 100 mm, EN 1992-4: N_Rk,p = 6 A_h f_ck
			const double pull_out = 4 * 6 * (100.0 * 100 - PI * std::pow(anchor.d + 3, 2) / 4) * 30 / 1.5 / 1000;
			const double anchor_tension = std::max(tension, std::max(-V_min, 0.0));
			ctx.check("Column bases", "Anchor bolts, " + bc.name, fmt("tension %.0f kN, four anchors M%d: steel %.0f kN, anchor plates in the concrete %.0f kN", anchor_tension, p.anchorBolt, anchors, pull_out), anchor_tension / std::min(anchors, pull_out));

			// base plate: compression on the area around the section that the plate can spread
			const double c_spread = std::min(p.basePlateThickness * std::sqrt(st_plate.fy / (3 * fjd * GAMMA_M0)), p.basePlateProjection);
			const double area = 2 * (bc.column->b + 2 * c_spread) * (bc.column->tf + 2 * c_spread) + (bc.column->h - 2 * bc.column->tf - 2 * c_spread) * (bc.column->tw + 2 * c_spread);
			const double brace_compression = brace_uplift;
			ctx.check("Column bases", "Base plate, " + bc.name, fmt("N_Ed = %.0f kN, effective area %.0f cm2, f_jd = %.1f N/mm2, N_Rd = %.0f kN", V_max + brace_compression, area / 100, fjd, area * fjd / 1000), (V_max + brace_compression) / (area * fjd / 1000));

			// shear key: bearing on the grout below the top of the foundation, and bending of the key
			// The web of the key lies in the plane of the frame at the outer columns and along the hall at the inner columns, where the bracing governs.
			// The force of the frame and the force of the bracing act at a right angle to each other, their utilisations are added
			const double H_brace = bc.outer ? brace_shear_outer : bc.braced ? brace_shear_inner : 0.0;
			const double bearing_depth = p.shearKeyLength - p.groutThickness;
			const double key_arm = (p.groutThickness + bearing_depth / 2) / 1000;
			const double bearing = std::min(key.b, key.h) * bearing_depth * fcd / 1000;
			const double bending_strong = key.Wply * st.fy / GAMMA_M0 / 1e6 / key_arm;
			const double bending_weak = key.Wplz * st.fy / GAMMA_M0 / 1e6 / key_arm;
			const double R_frame = std::min(bearing, bc.outer ? bending_strong : bending_weak);
			const double R_brace = std::min(bearing, bc.outer ? bending_weak : bending_strong);
			ctx.check("Column bases", "Shear key, " + bc.name, fmt("frame: H_Ed = %.0f kN, H_Rd = %.0f kN; bracing: H_Ed = %.0f kN, H_Rd = %.0f kN (bearing on the concrete %.0f kN, bending of the key %.0f / %.0f kN)",
				H_max, R_frame, H_brace, R_brace, bearing, bending_strong, bending_weak), H_max / R_frame + H_brace / R_brace);

			// reinforcement of the foundation: cantilever from the face of the column, bars at the bottom in both directions
			const double cantilever = (bc.length - bc.column->h / 1000) / 2;
			const double d = thickness - 0.06;
			const double M = worst_pressure * cantilever * cantilever / 2;	// kNm/m
			const double As_required = M * 1e6 / (0.9 * d * 1000 * 435);	// mm2/m
			const double As_minimum = 0.26 * 2.9 / 500 * 1000 * d * 1000;	// EN 1992-1-1 9.2.1.1, fctm = 2.9 N/mm2
			const double As_provided = PI * 16 * 16 / 4 / 0.15;			// 16 mm bars at 150 mm
			ctx.check("Foundations", footing + ", bending reinforcement", fmt("m_Ed = %.0f kNm/m, required %.0f mm2/m, minimum %.0f mm2/m, provided 16 mm at 150 mm = %.0f mm2/m", M, As_required, As_minimum, As_provided), std::max(As_required, As_minimum) / As_provided);

			if (!bc.braced)
			{
				values[(bc.outer ? "outer" : "inner") + std::string("_base.V_Ed")] = V_max;
				values[(bc.outer ? "outer" : "inner") + std::string("_base.H_Ed")] = H_max;
			}
		}
		// foundation of the gable posts
		{
			const double size = p.gableFootingSize / 1000, thickness = p.gableFootingThickness / 1000;
			const double H = 1.5 * gable_post_reaction;
			const double weight = size * size * thickness * 25 + size * size * 0.4 * 20;
			const double post_weight = steelSection(p.gablePost).mass * GRAVITY * (ridge - base) + p.loadWallCladding * 6 * eaves / 2;
			const double V_total = 1.35 * (weight + post_weight) + gable_post_N;
			const double eccentricity = H * thickness / V_total;
			const double pressure = V_total / ((size - 2 * eccentricity) * size);
			ctx.check("Foundations", fmt("Foundation %.1f x %.1f x %.1f m, gable post, bearing pressure", size, size, thickness), fmt("V = %.0f kN, H = %.0f kN, e = %.2f m, pressure %.0f kN/m2", V_total, H, eccentricity, pressure), pressure / p.soilResistance);
			// the horizontal force of the post goes into the floor slab, which bears against the foundation
			ctx.check("Foundations", "Gable post, horizontal force into the floor slab", fmt("H_Ed = %.0f kN, the floor slab is cast against the foundation and carries the force as a diaphragm; friction below a slab panel 6 x 6 m: %.0f kN", H, 6 * 6 * 0.22 * 25 * 0.5), H / (6 * 6 * 0.22 * 25 * 0.5 + (weight + post_weight) * std::tan(p.soilFriction * PI / 180) / 1.1));
		}
	}

	// ---- 7 loading dock ----------------------------------------------------------------------------------------------
	out << "\n## 7 Loading dock\n\n";
	{
		const double phi = p.soilFriction * PI / 180, Ka = std::pow(std::tan(PI / 4 - phi / 2), 2), gamma_soil = 19, q = p.floorLoad;
		const double stem = p.dockWallThickness / 1000, toe = p.dockBaseToe / 1000, heel = p.dockBaseHeel / 1000, tb = p.dockBaseThickness / 1000;
		const double B = toe + stem + heel, h_wall = -p.dockFootingTop / 1000, h = h_wall + tb, slab = p.floorSlabThickness / 1000;
		out << fmt("The floor of the hall lies %.2f m above the yard. Along the docks a wall of %.0f mm holds the fill below the floor. It is a cantilever retaining wall: ", -p.dockLevel / 1000, p.dockWallThickness);
		out << fmt("its base of %.2f m x %.2f m lies %.2f m below the floor, with a heel of %.2f m below the fill. ", B, tb, h_wall, heel);
		out << fmt("Active earth pressure with K_a = %.2f, fill with %.0f kN/m3, and %.0f kN/m2 on the floor (fork lift trucks of class FL4). ", Ka, gamma_soil, q);
		out << "The ground in front of the wall, below the yard, is not counted as a support. The precast wall above the floor stands on the dock wall.\n\n";
		out << "The columns of this row stand on pedestals on deep foundations at the level of the base of the wall. These foundations also take the earth pressure on their own width.\n";

		// characteristic loads per metre of wall
		const double E_soil = 0.5 * Ka * gamma_soil * h * h, E_q = Ka * q * h;
		const double G_wall = stem * h_wall * 25 + 5.6 * p.dockWallTop / 1000;	// the wall and the precast wall on top of it: 220 mm of concrete and the insulation
		const double G_base = B * tb * 25, G_fill = heel * ((h_wall - slab) * gamma_soil + slab * 25);
		const double V = G_wall + G_base + G_fill;
		// moments about the middle of the base, positive towards the yard
		const double M_G = G_wall * (B / 2 - toe - stem / 2) - G_fill * (B / 2 - heel / 2);
		const double H_d = 1.35 * E_soil + 1.5 * E_q, M_E_d = 1.35 * E_soil * h / 3 + 1.5 * E_q * h / 2;
		const double R_d = V * std::tan(phi) / 1.1;
		ctx.check("Loading dock", fmt("Dock wall with base %.2f x %.2f m, sliding", B, tb), fmt("earth pressure %.1f kN/m from the fill and %.1f kN/m from the load on the floor, H_Ed = %.1f kN/m, V_k = %.1f kN/m, R_t,d = %.1f kN/m", E_soil, E_q, H_d, V, R_d), H_d / R_d);
		const double e_g = (M_G + E_soil * h / 3) / V, e_k = (M_G + E_soil * h / 3 + E_q * h / 2) / V;
		ctx.check("Loading dock", "Dock wall, position of the resultant", fmt("e = %.2f m under permanent loads, limit b / 6 = %.2f m; e = %.2f m with the load on the floor, limit b / 3 = %.2f m", e_g, B / 6, e_k, B / 3), std::max(e_g / (B / 6), e_k / (B / 3)));
		const double V_d = 1.35 * V, e_d = (1.35 * M_G + M_E_d) / V_d, wall_pressure = V_d / (B - 2 * e_d);
		ctx.check("Loading dock", "Dock wall, bearing pressure", fmt("V_Ed = %.0f kN/m, e = %.2f m, pressure %.0f kN/m2", V_d, e_d, wall_pressure), wall_pressure / p.soilResistance);
		{
			const double M = 1.35 * 0.5 * Ka * gamma_soil * std::pow(h_wall, 3) / 3 + 1.5 * Ka * q * h_wall * h_wall / 2;
			const double d = stem - 0.055;
			const double As_required = M * 1e6 / (0.9 * d * 1000 * 435), As_minimum = 0.26 * 2.9 / 500 * 1000 * d * 1000, As_provided = PI * 12 * 12 / 4 / 0.15;
			ctx.check("Loading dock", "Dock wall, vertical reinforcement at the side of the fill", fmt("m_Ed = %.1f kNm/m at the base, required %.0f mm2/m, minimum %.0f mm2/m, provided 12 mm at 150 mm = %.0f mm2/m", M, As_required, As_minimum, As_provided),
				std::max(As_required, As_minimum) / As_provided);
		}

		// deep foundation of a column. y is measured from the column axis into the hall
		const double fl = p.dockFootingLength / 1000, fw = p.dockFootingWidth / 1000, ft = p.footingThickness / 1000, depth = h_wall + ft;
		const double wall_face = -(outer_column.h / 2 + p.wallGap) / 1000, centre = p.dockFootingOffset / 1000;
		const double pedestal_length = (outer_column.h / 2 + 190) / 1000 - wall_face, pedestal_height = (p.footingTop - p.dockFootingTop) / 1000;
		const double heel_f = centre + fl / 2 - wall_face;
		const double G_footing = fl * fw * ft * 25, G_pedestal = p.pedestalWidth / 1000 * pedestal_length * pedestal_height * 25;
		const double G_wall_f = fw * G_wall, G_fill_f = heel_f * fw * ((h_wall - slab) * gamma_soil + slab * 25);
		const double permanent = G_footing + G_pedestal + G_wall_f + G_fill_f;
		// moment of the permanent loads about the middle of the foundation, positive towards the yard
		const double M_permanent = G_wall_f * (centre - (wall_face - stem / 2)) + G_pedestal * (centre - (wall_face + pedestal_length / 2)) + G_fill_f * (centre - (wall_face + heel_f / 2));
		const double Ef_soil = 0.5 * Ka * gamma_soil * depth * depth * fw, Ef_q = Ka * q * depth * fw;
		const double arm = depth + p.columnBaseLevel / 1000;	// of the horizontal force of the column above the base of the foundation
		double worst_pressure = 0, worst_sliding = 0, worst_e = 0;
		std::string pressure_detail, sliding_detail, e_detail;
		for (const Combination& c : uls)
		{
			const double V_column = c.result.reactions[base_nodes[0]][1];
			// horizontal reaction of the foundation on the frame, positive into the hall: then the frame pushes the foundation towards the yard, as the earth does
			const double H_column = c.result.reactions[base_nodes[0]][0];
			const bool lifting = c.factors[LC_GMIN] != 0;
			for (int variant = 0; variant < 2; ++variant)	// with the largest and with the smallest earth pressure
			{
				const double factor_G = variant == 0 && !lifting ? 1.35 : 1.0;
				const double E_s = (variant == 0 ? 1.35 : 1.0) * Ef_soil, E_Q = variant == 0 ? 1.5 * Ef_q : 0.0;
				const double H = H_column + E_s + E_Q;
				const double V_total = V_column + factor_G * permanent;
				const double M = H_column * arm + E_s * depth / 3 + E_Q * depth / 2 + factor_G * M_permanent + V_column * centre;
				const double e = std::abs(M) / V_total;
				const double pressure = fl - 2 * e > 0.1 ? V_total / ((fl - 2 * e) * fw) : 1e6;
				const double sliding = std::abs(H) / ((V_column + permanent) * std::tan(phi) / 1.1);
				const std::string detail = fmt("%s: column V = %.0f kN, H = %.0f kN, earth pressure %.0f kN, with foundation V = %.0f kN, e = %.2f m", c.name.c_str(), V_column, H_column, E_s + E_Q, V_total, e);
				if (pressure > worst_pressure)
				{
					worst_pressure = pressure;
					pressure_detail = detail + fmt(", pressure %.0f kN/m2", pressure);
				}
				if (sliding > worst_sliding)
				{
					worst_sliding = sliding;
					sliding_detail = fmt("%s: H = %.0f kN, R_t,d = %.0f kN", c.name.c_str(), std::abs(H), (V_column + permanent) * std::tan(phi) / 1.1);
				}
				if (e > worst_e)
				{
					worst_e = e;
					e_detail = detail + fmt(", limit a / 3 = %.2f m", fl / 3);
				}
			}
		}
		const std::string footing = fmt("Foundation %.1f x %.1f x %.1f m, column at the docks", fl, fw, ft);
		ctx.check("Loading dock", footing + ", bearing pressure", pressure_detail, worst_pressure / p.soilResistance);
		ctx.check("Loading dock", footing + ", sliding", sliding_detail, worst_sliding);
		ctx.check("Loading dock", footing + ", position of the resultant", e_detail, worst_e / (fl / 3));
	}

	// ---- 8 roof drainage ---------------------------------------------------------------------------------------------
	out << "\n## 8 Roof drainage\n\n";
	{
		// capacity of a downpipe that is filled to a third: EN 12056-3, formula of Wyly and Eaton, roughness 0.25 mm
		auto downpipe = [](double diameter) { return 2.5e-4 * std::pow(0.25, -0.167) * std::pow(diameter, 2.667) * std::pow(0.33, 1.667); };
		const double half = width / 2 + (outer_column.h / 2 + p.wallPanelThickness + p.roofOverhang) / 1000;	// plan length of one side of the roof
		const double Q_pipe = p.rainfall * 2 * bay * half / 10000;
		const double gutter = 0.9 * 2.78e-5 * std::pow(p.gutterWidth * p.gutterDepth, 1.25);
		out << fmt("Rain of %.0f l/(s ha). Each side of the roof drains into a gutter %.0f x %.0f mm outside of the wall, with a downpipe DN%.0f at every second frame. ", p.rainfall, p.gutterWidth, p.gutterDepth, p.downpipe);
		out << "A gutter that is full overflows to the outside, so the roof needs no emergency drainage. ";
		out << "The roof of the offices has two outlets through the parapet with downpipes DN100, and two emergency overflows 300 x 100 mm.\n";
		ctx.check("Roof drainage", fmt("Downpipe DN%.0f", p.downpipe), fmt("%.1f l/s from two bays, capacity %.1f l/s when filled to a third (EN 12056-3)", Q_pipe, downpipe(p.downpipe)), Q_pipe / downpipe(p.downpipe));
		ctx.check("Roof drainage", fmt("Gutter %.0f x %.0f mm", p.gutterWidth, p.gutterDepth), fmt("%.1f l/s from one bay to each side of an outlet, capacity 0.9 Q_N = %.1f l/s, taken as for a half round gutter of the same area (EN 12056-3)", Q_pipe / 2, gutter), Q_pipe / 2 / gutter);
		const double Q_office = p.rainfall * p.officeLength * p.officeDepth / 1e6 / 10000;
		ctx.check("Roof drainage", "Offices: two outlets with downpipes DN100", fmt("%.1f l/s each, capacity %.1f l/s", Q_office / 2, downpipe(100)), Q_office / 2 / downpipe(100));
	}

	// ---- 9 offices ---------------------------------------------------------------------------------------------------
	out << "\n## 9 Offices\n\n";
	{
		const double fck = 30, fcd = 0.85 * fck / 1.5, fyd = 435;
		const double h = p.officeSlab / 1000, w = p.officeWall / 1000, storey = p.officeStoreyHeight / 1000, corridor = (p.officeCorridor + p.officeWall) / 1000;
		const double strip = (p.officeDepth - p.officeInsulation - 4 * p.officeWall - p.officeHallStrip - p.officeCorridor) / 1000;	// clear depth of the rooms at the facade
		const double l = strip + w;		// largest span of the slabs: from the corridor wall to the facade wall
		const double g = h * 25 + p.officeFinishLoad, q = p.officeFloorLoad, e_d = 1.35 * g + 1.5 * q;
		// roof: snow drifts against the gable of the hall, which is higher. The German annex limits the shape coefficient to 2.4
		const double mu_drift = 2.4, g_roof = h * 25 + 0.6, e_roof = 1.35 * g_roof + 1.5 * mu_drift * p.snowGround;
		out << fmt("Two storeys of reinforced concrete %s, %.1f m x %.1f m, beside the gable of axis 1 and separated from the hall by a joint. ", p.concreteOffice.c_str(), p.officeLength / 1000, p.officeDepth / 1000);
		out << fmt("Walls of %.0f mm along the facades and on both sides of the corridor carry slabs of %.0f mm, which span across the building: %.2f m, %.2f m and %.2f m. ", p.officeWall, p.officeSlab, (p.officeHallStrip + p.officeWall) / 1000, corridor, l);
		out << "The walls in both directions and the slabs brace the building. ";
		out << fmt("It stands on a raft of %.0f mm with frost aprons below its free edges.\n\n", p.officeRaft);
		out << fmt("Floors: g_k = %.1f kN/m2 (slab and %.1f kN/m2 of finishes), q_k = %.1f kN/m2 (offices and corridors 3.0, light partitions 0.8), e_d = %.1f kN/m2. ", g, p.officeFinishLoad, q, e_d);
		out << fmt("Roof: g_k = %.1f kN/m2, snow with the drift against the gable of the hall s = %.1f x %.2f = %.2f kN/m2, e_d = %.1f kN/m2: less than on the floor, the roof slab gets the same reinforcement.\n", g_roof, mu_drift, p.snowGround, mu_drift * p.snowGround, e_roof);

		const double d = h - 0.026;		// cover 20 mm, bars of 12 mm
		const double M = e_d * l * l / 8;	// as a single span, on the safe side
		const double mu = M / (d * d * fcd * 1000), omega = 1 - std::sqrt(1 - 2 * mu);
		const double As = omega * d * fcd / fyd * 1e6, As_provided = PI * 12 * 12 / 4 / 0.125;
		ctx.check("Offices", fmt("Slab %.0f mm, bending", p.officeSlab), fmt("span %.2f m, m_Ed = %.1f kNm/m, d = %.0f mm, required %.0f mm2/m, provided 12 mm at 125 mm = %.0f mm2/m", l, M, d * 1000, As, As_provided), As / As_provided);
		// deflection by the ratio of span to depth, EN 1992-1-1 7.4.2 with the limits of the German annex. End span of a continuous slab: K = 1.3
		const double rho = As / (d * 1e6), rho0 = std::sqrt(fck) / 1000, K = 1.3;
		double limit = K * (11 + 1.5 * std::sqrt(fck) * rho0 / rho + (rho < rho0 ? 3.2 * std::sqrt(fck) * std::pow(rho0 / rho - 1, 1.5) : 0.0));
		limit = std::min(limit, std::min(K * 35, K * K * 150 / l));
		ctx.check("Offices", fmt("Slab %.0f mm, deflection", p.officeSlab), fmt("l / d = %.1f, limit %.1f for a reinforcement ratio of %.2f %%", l / d, limit, rho * 100), l / d / limit);
		const double V = 0.6 * e_d * l;
		const double v_Rd = 0.15 / 1.5 * std::min(2.0, 1 + std::sqrt(0.2 / d)) * std::cbrt(100 * std::min(0.02, As_provided / (d * 1e6)) * fck) * d * 1000;
		ctx.check("Offices", fmt("Slab %.0f mm, shear without shear reinforcement", p.officeSlab), fmt("v_Ed = %.1f kN/m at the corridor wall, v_Rd,c = %.1f kN/m", V, v_Rd), V / v_Rd);

		// the wall of the corridor at the side of the facade, at its foot: lightly reinforced wall, EN 1992-1-1 12.6.5.2
		const double clear = storey - h, wall_weight = 1.35 * w * 25 * 2 * storey;
		const double N = 1.25 * (l + corridor) / 2 * (e_d + e_roof) + wall_weight;
		const double e_tot = std::max(w / 30, 0.02) + clear / 400;
		const double Phi = std::min(1.14 * (1 - 2 * e_tot / w) - 0.02 * clear / w, 1 - 2 * e_tot / w);
		const double N_Rd = w * 1000 * Phi * 0.7 * fck / 1.5;
		ctx.check("Offices", fmt("Corridor wall %.0f mm", p.officeWall), fmt("n_Ed = %.0f kN/m, clear height %.2f m, e_tot = %.0f mm, Phi = %.2f, n_Rd = %.0f kN/m", N, clear, e_tot * 1000, Phi, N_Rd), N / N_Rd);

		// raft: the two corridor walls load a strip. The load spreads through the raft at 45 degrees
		const double raft = p.officeRaft / 1000;
		const double N_other = 1.25 * ((p.officeHallStrip + p.officeWall) / 1000 + corridor) / 2 * (e_d + e_roof) + wall_weight;
		const double b = corridor + w + 2 * raft;
		const double pressure = (N + N_other) / b + 1.35 * (raft * 25 + p.officeFinishLoad) + 1.5 * q;
		ctx.check("Offices", fmt("Raft %.0f mm, bearing pressure below the corridor walls", p.officeRaft), fmt("%.0f kN/m + %.0f kN/m on a strip of %.2f m, with raft and ground floor %.0f kN/m2", N, N_other, b, pressure), pressure / p.soilResistance);
	}

	// ---- summary -----------------------------------------------------------------------------------------------------
	out << "\n## 10 Checks\n\n";
	std::string group;
	for (const DesignCheck& c : ctx.result.checks)
	{
		if (c.group != group)
		{
			group = c.group;
			out << "\n### " << group << "\n\n| Check | Design values | Utilisation |\n|---|---|---|\n";
		}
		out << "| " << c.name << " | " << c.detail << " | " << fmt("%.2f", c.utilisation) << (c.utilisation > 1.0 ? " **not fulfilled**" : "") << " |\n";
	}
	out << fmt("\nHighest utilisation: %.2f\n\n", ctx.result.maxUtilisation);
	out << "## 11 Not part of this design\n\n";
	out << "- Fire design. The hall is assumed to have sprinklers and smoke vents, so that unprotected steel is allowed by the German guideline for industrial buildings\n";
	out << "- Roof sheeting, sandwich panels and their fixings: by the manufacturers' tables and approvals\n";
	out << "- Floor slab on the ground: by the loads of the storage racks and trucks of the user\n";
	out << "- Fatigue, earthquake, accidental actions, and the stages of erection\n";
	out << "- Precast walls and stairs: by the precast supplier\n";
	out << "- Reinforcement: the model shows the bottom reinforcement of the pad foundations only. The reinforcement drawings of all concrete parts follow from the detailed design\n";
	out << "- Offices: the raft as a slab on elastic ground, the bracing, and the building physics\n";
	out << "- Building services, sprinklers, and the drainage below the ground\n";

	ctx.result.report = out.str();
	(void)strut_force_inner;
	(void)strut_force_outer;
	return ctx.result;
}
