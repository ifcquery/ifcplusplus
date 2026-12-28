#include "FrameDesign.h"

#include <stdexcept>

double bolt(double d, bool shear)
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

namespace
{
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
}

std::string checkTables(const DesignResult& result)
{
	std::ostringstream out;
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
	return out.str();
}

// distance from the line to the edge of the slab, towards the side -1 or +1 of the line
double FrameDesign::slabEdge(int level, bool along_x, double line, double at, double side) const
{
	for (const auto& [from, to] : t.floorLine(level, !along_x, at)) { if (line > from - 1 && line < to + 1) { return side < 0 ? line - from : to - line; } }
	return 0;
}

void FrameDesign::beamLine(int level, const std::vector<const FrameBeam*>& chain, std::map<std::pair<int, int>, Action>& girder_loads)
{
	const bool along_x = chain.front()->along_x;
	const bool girder = along_x == girders_along_x;
	const double line = chain.front()->line;
	const PlateGirder& plate = *chain.front()->section;
	auto middle = [&](size_t i) { return (chain[i]->to + chain[i + 1]->from) / 2; };		// support between two spans
	const size_t spans = chain.size();
	std::vector<double> ends = { chain.front()->from };
	for (size_t i = 0; i + 1 < spans; ++i) { ends.push_back(middle(i)); }
	ends.push_back(chain.back()->to);
	const bool walls = chain.front()->start == BeamEnd::WALL || chain.back()->end == BeamEnd::WALL;
	const bool on_column = spans == 2 && chain.front()->end == BeamEnd::COLUMN;
	const bool on_edges = spans == 2 && !walls && !on_column && chain.front()->start == BeamEnd::TIP && chain.back()->end == BeamEnd::TIP;		// both ends rest on the edge beams
	const bool first_tip = !on_edges && chain.front()->start == BeamEnd::TIP, last_tip = !on_edges && chain.back()->end == BeamEnd::TIP;

	// nodes: ends, point loads, and points between them
	std::vector<double> marks = ends;
	std::vector<std::pair<double, Action> > points;
	if (girder)
	{
		for (const auto& [key, action] : girder_loads)
		{
			const int across = along_x ? key.second : key.first, along = along_x ? key.first : key.second;
			if (across == static_cast<int>(std::lround(line)) && along > ends.front() && along < ends.back()) { points.emplace_back(along, action); marks.push_back(along); }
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
	const bool from_core = model.supports.size() == 1 && walls;		// a cantilever from the wall of the core, the rebars are anchored in the wall
	if (model.supports.size() == 1)
	{
		if (!walls && !on_column) { throw std::runtime_error("beam with one support"); }
		model.clamped = model.supports.front();
	}
	auto cantilever = [&](size_t s) { return (s == 0 && first_tip) || (s + 1 == spans && last_tip); };
	auto width = [&](size_t s) { const double l = (ends[s + 1] - ends[s]) / 1000; return std::min(3.0, cantilever(s) ? l / 2 : l / 4); };		// of the slab that works together with the beam

	// loads on the elements
	std::vector<double> g(n - 1), q(n - 1), none(n - 1, 0), zero(n, 0);
	std::vector<double> G(n, 0), Q(n, 0);
	for (size_t e = 0; e + 1 < n; ++e)
	{
		const Section s(*chain[span_of[e]]->section);
		const double at = (model.x[e] + model.x[e + 1]) * 500, l = (ends[span_of[e] + 1] - ends[span_of[e]]) / 1000, from = at - ends[span_of[e]], to = ends[span_of[e] + 1] - at;
		const bool cracked = cantilever(span_of[e]) || (span_of[e] > 0 && from < 150 * l) || (span_of[e] + 1 < spans && to < 150 * l);
		model.EI.push_back(E_STEEL * (cracked ? s.hoggingI(width(span_of[e])) : s.saggingI(width(span_of[e]))));
		if (girder) { g[e] = 0.4; continue; }		// the slab spans from secondary beam to secondary beam
		double strip = 0;
		for (double side : { -1.0, 1.0 })
		{
			const double edge = slabEdge(level, along_x, line, at, side);
			const double next = spacing(level, line, side);
			strip += std::min(edge, next / 2) / 1000;
			if (edge < next - 1) { strip += std::max(0.0, edge - next / 2) / 1000; g[e] += along_x ? facade(level, at, line) : facade(level, line, at); }		// the outermost beam carries the facade
		}
		const Load p = along_x ? load(level, at, line) : load(level, line, at);
		g[e] += p.g * strip;
		q[e] = p.q * strip;
	}
	for (const auto& [x, action] : points) { G[nodeAt(x)] += action.g; Q[nodeAt(x)] += action.q; }
	if (!girder || tips_of_girders)
	{
		if (first_tip) { G[0] += tipLoad(level, *chain.front(), false); }
		if (last_tip) { G[n - 1] += tipLoad(level, *chain.back(), true); }
	}
	for (const auto& [at, action] : pointLoads(level, along_x, line, first_tip)) { G[nodeAt(at)] += action.g; Q[nodeAt(at)] += action.q; }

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
		const std::string where = fmt("floor %s, line %s = %.1f m", t.levelName(level).c_str(), along_x ? "y" : "x", line / 1000) + fmt(", %s %.2f m", cantilever(s) ? "cantilever" : "span", (ends[s + 1] - ends[s]) / 1000);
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
				const double rebars = REBAR * B * FYD_REBAR * 1000 + moreRebars(level) * FYD_REBAR / 10;
				if (column)
				{
					std::string detail;
					const double M = columnSplice(profile, rebars, detail);
					worst["5 Moment connection at the column"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (%s)", negative, M, detail.c_str()));
				}
				else if (from_core)
				{
					const double tension = std::min(rebars, profile.b * profile.tf * FY / 1000), tie = coreTie(level, line), M = tension * (section.h + 0.105 - section.tf / 2) + tie * (section.h - 0.2 - section.tf / 2);
					worst["5 Cantilever at the core"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (rebars anchored in the wall: %.0f kN)", negative, M, tension) + (tie > 0 ? fmt(" and tie bars: %.0f kN", tie) : ""));
				}
				else
				{
					// bolted through the stiffener plates of the girder: the two upper rows are in tension
					const double tension = 4 * bolt(24, false) * 0.9, M = tension * (section.h - 0.1075 - 0.02) + rebars * (section.h + 0.105);
					worst["5 End plates at the girder"].add(negative / M, where + fmt(": M_Ed = %.0f kNm, M_Rd = %.0f kNm (4 bolts M24 10.9 in tension: %.0f kN, rebars %.0f kN)", negative, M, tension, rebars));
				}
			}
			// openings for the ducts: the web beside them, and the bending of the tees above and below
			const double opening = webOpening(along_x, line, at);
			if (opening > 0 && !support)
			{
				const double D = opening / 1000, V_o = (section.h - 2 * section.tf - D) * section.tw * FY * 1000 / std::sqrt(3.0);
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

	if (on_column && model.supports.size() == 1)
	{
		// the column takes the difference of both cantilevers: variable load on one of them, or on none
		const size_t n0 = model.supports.front();
		double difference = 0;
		for (double side : { -1.0, 1.0 })
		{
			auto unbalanced = [&](const BeamModel::Result& r) { return r.m1[n0 - 1] - r.m0[n0]; };
			double M = G_FACTOR * unbalanced(permanent);
			for (const BeamModel::Result& r : variable) { const double m = Q_FACTOR * unbalanced(r); if (m * side > 0) { M += m; } }
			difference = std::max(difference, std::abs(M));
		}
		for (size_t c = 0; c < t.columns.size(); ++c) { if (t.columns[c].from <= level && level <= t.columns[c].to && std::hypot(t.columns[c].x - (along_x ? support_at[0] : line), t.columns[c].y - (along_x ? line : support_at[0])) < 420) { column_moments[{ c, level }] = difference; } }
	}
	// reactions go into the girders, the columns and the cores
	for (size_t i = 0; i < support_at.size(); ++i)
	{
		Action r = { permanent.reaction[i], 0 };
		for (const BeamModel::Result& v : variable) { r.q += v.reaction[i]; }
		const double x = along_x ? support_at[i] : line, y = along_x ? line : support_at[i];
		if (on_edges && (support_at[i] == ends.front() || support_at[i] == ends.back())) { edge_reactions.push_back({ level, x, y, r }); continue; }
		size_t c = 0;
		for (; c < t.columns.size(); ++c) { if (t.columns[c].from <= level && level <= t.columns[c].to && std::hypot(t.columns[c].x - x, t.columns[c].y - y) < 420) { break; } }
		const bool wall = (support_at[i] == ends.front() && chain.front()->start == BeamEnd::WALL) || (support_at[i] == ends.back() && chain.back()->end == BeamEnd::WALL);
		if (wall) { core_loads[level].g += r.g; core_loads[level].q += r.q; const double V = r.design(); beams[plate.name]["7 End plates at the core"].add(V / (8 * bolt(30, true)), fmt("V_Ed = %.0f kN, 8 bolts M30 10.9: %.0f kN", V, 8 * bolt(30, true))); }
		else if (c < t.columns.size()) { column_loads[c][level].g += r.g; column_loads[c][level].q += r.q; }
		else { Action& sum = girder_loads[{ static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)) }]; sum.g += r.g; sum.q += r.q; }
	}
}

void FrameDesign::frame()
{
	column_loads.assign(t.columns.size(), std::vector<Action>(t.floors.size()));
	for (int level = first; level <= t.top(); ++level)
	{
		area[level] = t.floorArea(level) / 1e6;
		std::map<std::pair<int, int>, Action> girder_loads;
		for (bool along_x : { !girders_along_x, girders_along_x })		// first the beams that load the girders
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
