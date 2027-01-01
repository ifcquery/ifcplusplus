// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Fabrication.h"
#include "RoofSteel.h"

// Ribs and beams are welded in the workshop: two flanges, a web, end plates and the plates for the purlins. The joint behind the nose keeps the pieces below 3 m of height, so that they can be
// transported on a lorry. All joints of the site are bolted. The columns have studs on their heads, so that nothing stands out below the ribs into the boards of the ceiling

namespace
{
	const Vec3 UP = { 0, 0, 1 };
	constexpr double KNEE = 1850;				// depth of the joint behind the nose
	constexpr double EDGE_JOINTS = 5000;		// largest distance
	constexpr double FOOT_LINE = LIP + 7.5;		// inner face of the end plates of the ribs, behind the skin and the insulation
	constexpr double FOOT_PLATE = 15, FOOT_STUD = 45, FOOT_LOW = -140, FOOT_HIGH = -60;
	constexpr double BASE = 20;					// foot plate of a column
	constexpr double HEAD = 15, HEAD_GAP = 1.5, HEAD_FLAT = 90;		// cap plate of a column. The flange above it is flat up to this distance from the axis
	const std::vector<Pt> HEAD_STUDS = { { -55, -45 }, { 55, -45 }, { 55, 45 }, { -55, 45 } };

	const Frame WEB_FRAME = { { 0, 5, 0 }, { 1, 0, 0 }, UP, { 0, -1, 0 } };			// web 10 mm of the ribs and beams

	Frame flipped(const Frame& f) { return { f.o, -f.x, f.y, -f.z }; }

	double purlinLayer(const std::string& section) { return steelSection(section).h > 120 ? 0.58 : steelSection(section).b > 80 ? 0.545 : 0.54; }

	// ---- axes ------------------------------------------------------------------------------------------------------
	void finish(RoofLine& line)
	{
		for (int k = 0; k < static_cast<int>(line.kinks.size()); ++k)
		{
			auto middle = [&](int i) { const auto [outer, inner] = line.sides(std::clamp(i, 0, static_cast<int>(line.kinks.size()) - 1), 0); return mix(outer, inner, RoofLine::MIDDLE); };
			const auto [outer, inner] = line.sides(k, 0);
			line.stretch.push_back(length(inner - outer) / length(cross(inner - outer, normalized(middle(k + 1) - middle(k - 1)))));
		}
	}

	// places where the flanges are bent: about every 0.6 m, in the joints, and not at the head of a column
	std::vector<double> bends(double from, double to, const std::vector<double>& joints, const std::vector<double>& columns)
	{
		std::vector<double> result = joints;
		const int parts = static_cast<int>(std::ceil((to - from) / 600));
		for (int i = 0; i <= parts; ++i)
		{
			const double s = mix(from, to, i / static_cast<double>(parts));
			auto near = [s](const std::vector<double>& places, double distance) { return std::any_of(places.begin(), places.end(), [&](double place) { return std::abs(place - s) < distance; }); };
			if (i == 0 || i == parts || (!near(joints, 200) && !near(columns, HEAD_FLAT + 20))) { result.push_back(s); }
		}
		std::sort(result.begin(), result.end());
		return result;
	}

	RoofSteel create()
	{
		RoofSteel r;
		RoofLine edge;
		edge.type = RoofLine::EDGE;
		edge.width = 96;
		edge.flange = 10;
		edge.web = 8;
		edge.top = 0.4;
		const std::vector<Pt> path = divided(offsetLine(deeper(shellOutline(), TIP + 340, NOSE + 150), 110), 96), moved = offsetLine(path, 1);
		edge.kinks = { 0 };
		for (size_t i = 1; i < path.size(); ++i) { edge.kinks.push_back(edge.kinks.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y)); }
		edge.end = edge.kinks.back();
		edge.sides = [path, moved](int k, double aside)
		{
			const Pt p = mix(path[k], moved[k], aside);
			return std::make_pair(Vec3{ p.x, p.y, shellLevel(p, 0) }, Vec3{ p.x, p.y, shellLevel(p, 1) });
		};
		finish(edge);

		// distance from p in the direction d to the edge beam, and the place there
		auto meet = [&](const Pt& p, const Pt& d)
		{
			std::pair<double, double> nearest = { 1e30, 0 };
			for (size_t i = 0; i + 1 < path.size(); ++i)
			{
				const Pt e = { path[i + 1].x - path[i].x, path[i + 1].y - path[i].y }, v = { path[i].x - p.x, path[i].y - p.y };
				const double det = d.x * e.y - d.y * e.x, l = (v.x * e.y - v.y * e.x) / det, part = (v.x * d.y - v.y * d.x) / det;
				if (part >= 0 && part <= 1 && l > 0 && l < nearest.first) { nearest = { l, mix(edge.kinks[i], edge.kinks[i + 1], part) }; }
			}
			return nearest;
		};

		// ribs, each second one is carried by a column
		const std::vector<double> column_depths = { 13054, 12348, 10912, 8130, 3800 };
		for (int i = 0; i < RIBS; ++i)
		{
			const double azimuth = FIRST_RIB + i * RIB_STEP;
			const Pt start = shellPoint(azimuth, 0), further = shellPoint(azimuth, 1), d = { further.x - start.x, further.y - start.y };
			const auto [l, at_edge] = meet(shellPoint(azimuth, NOSE), d);
			RoofLine rib;
			rib.frame = { { start.x, start.y, 0 }, { d.x, d.y, 0 }, { -d.y, d.x, 0 }, UP };
			rib.end = NOSE + l;
			if (rib.end > KNEE + 1500) { rib.joints.push_back(KNEE); }
			if (rib.end > KNEE + 8000) { rib.joints.push_back(rib.end > 11000 ? 8500 : 6500); }
			std::vector<double> columns;
			if (i % 2 == 0)
			{
				columns.push_back(column_depths[i / 2]);
				r.columns.push_back({ shellPoint(azimuth, columns[0]), i, columns[0] });
			}
			const std::vector<std::pair<Pt, Pt> >& nose = shellNose();
			for (size_t k = 0; k + 1 < nose.size(); ++k) { rib.kinks.push_back(NOSE * k / (nose.size() - 1)); }
			for (double s : bends(NOSE, rib.end, rib.joints, columns)) { rib.kinks.push_back(s); }
			rib.sides = [kinks = rib.kinks, &nose](int k, double aside)
			{
				const bool curved = k < static_cast<int>(nose.size());
				const Pt outer = curved ? nose[k].first : Pt{ kinks[k], shellLevel(kinks[k], 0) }, inner = curved ? nose[k].second : Pt{ kinks[k], shellLevel(kinks[k], 1) };
				return std::make_pair(Vec3{ outer.x, aside, outer.y }, Vec3{ inner.x, aside, inner.y });
			};
			finish(rib);
			r.lines.push_back(rib);
			r.ends.push_back({ i, rib.end, at_edge });
		}
		// straight beams over two columns each in the northern part
		for (const auto& [west, east] : std::vector<std::pair<Pt, Pt> >{ { { -27090, 5600 }, { -17490, 2110 } }, { { -22920, 9920 }, { -16590, 4620 } }, { { -17700, 11890 }, { -15480, 8020 } } })
		{
			const double span = std::hypot(east.x - west.x, east.y - west.y);
			const Pt d = { (east.x - west.x) / span, (east.y - west.y) / span };
			const auto first = meet(west, { -d.x, -d.y }), last = meet(east, d);
			RoofLine beam;
			beam.type = RoofLine::BEAM;
			beam.frame = { { west.x, west.y, 0 }, { d.x, d.y, 0 }, { -d.y, d.x, 0 }, UP };
			beam.begin = -first.first;
			beam.end = span + last.first;
			if (beam.end - beam.begin > 8000) { beam.joints.push_back(mix(beam.begin, beam.end, 0.405)); }
			beam.kinks = bends(beam.begin, beam.end, beam.joints, { 0, span });
			beam.sides = [kinks = beam.kinks, frame = beam.frame](int k, double aside)
			{
				const Vec3 p = frame.point({ kinks[k], aside, 0 });
				return std::make_pair(Vec3{ kinks[k], aside, shellLevel(Pt{ p.x, p.y }, 0) }, Vec3{ kinks[k], aside, shellLevel(Pt{ p.x, p.y }, 1) });
			};
			finish(beam);
			const int number = static_cast<int>(r.lines.size());
			r.columns.push_back({ west, number, 0 });
			r.columns.push_back({ east, number, span });
			r.ends.push_back({ number, beam.begin, first.second });
			r.ends.push_back({ number, beam.end, last.second });
			r.lines.push_back(beam);
		}
		// the edge beam is divided in the middle of a straight part that is not close to a rib
		for (double last = 0; edge.end - last > EDGE_JOINTS;)
		{
			double best = 0;
			for (size_t i = 0; i + 1 < edge.kinks.size(); ++i)
			{
				const double s = (edge.kinks[i] + edge.kinks[i + 1]) / 2;
				if (s < last + EDGE_JOINTS && edge.end - s > 1500 && std::none_of(r.ends.begin(), r.ends.end(), [&](const RoofSteel::End& end) { return std::abs(end.edge - s) < 350; })) { best = s; }
			}
			edge.joints.push_back(best);
			last = best;
		}
		r.lines.push_back(edge);

		// purlins between the ribs, and between the beams
		const char *small = "RHS100x60x4", *large = "RHS140x80x5";
		for (int i = 0; i + 1 < RIBS; ++i)
		{
			const Vec3 up_middle = normalized(r.lines[i].frame.x + r.lines[i + 1].frame.x);
			auto add = [&](double s)
			{
				const Vec3 along = r.lines[i].at(s + 10, RoofLine::MIDDLE) - r.lines[i].at(s - 10, RoofLine::MIDDLE);
				r.purlins.push_back({ i, i + 1, s, s, normalized(UP * along.x - up_middle * along.z), small });
			};
			for (int k : { 4, 8, 13 }) { add(NOSE * k / 13); }
			for (double depth = NOSE + 2000; depth < std::min(r.lines[i].end, r.lines[i + 1].end) - 500; depth += 2000) { add(depth); }
		}
		const int lines[] = { 0, RIBS, RIBS + 1, RIBS + 2 };
		for (int i = 0; i < 3; ++i)
		{
			auto place = [&](int line, int n)
			{
				const RoofLine& l = r.lines[line];
				const double begin = line == 0 ? NOSE : l.begin, first = begin + std::max(450.0, 0.06 * (l.end - begin)), last = l.end - 600;
				return mix(first, last, n / 4.0);
			};
			// the first one is the longest, the roof is strongly curved there
			for (int n = 0; n < 5; ++n) { r.purlins.push_back({ lines[i], lines[i + 1], place(lines[i], n), place(lines[i + 1], n), UP, i + n == 0 ? "RHS90x90x8" : large }); }
		}
		// the end of the edge beam in the north west is hung to the first rib
		r.purlins.push_back({ 0, RIBS + 3, 1650, edge.end - 80, UP, small });
		return r;
	}

	// ---- parts -----------------------------------------------------------------------------------------------------
	// Plate that stands on the web of a line
	struct WebFin
	{
		double s;
		Frame frame;							// x leads away from the web, y upwards, the origin is on the axis of the web. In the coordinates of the line
		double z0, z1, half_height, length;
		std::vector<Pt> holes;
		double diameter;
		std::string description, design;
	};

	// End of a piece. The place depends on the distance from the axis, if it is cut parallel to the edge beam
	struct Stop
	{
		double s = 0, slope = 0;
		double at(double aside) const { return s + slope * aside; }
	};

	Vec3 edgeNormal(const RoofLine& line, const RoofSteel::End& end)		// of the edge beam, from it into the rib, in the coordinates of the rib
	{
		const RoofLine& edge = roofSteel().edge();
		Vec3 d = edge.world(end.edge + 120) - edge.world(end.edge - 120);
		d = line.frame.inverse().direction(normalized(Vec3{ d.x, d.y, 0 }));
		const Vec3 n = { -d.y, d.x, 0 };
		return n.x * (end.at == line.end ? -1 : 1) > 0 ? n : -n;
	}
	Stop cutAtEdge(const RoofLine& line, const RoofSteel::End& end)
	{
		const Vec3 n = edgeNormal(line, end);
		return { end.at + RIB_END / n.x, -n.y / n.x };
	}
	// Direction of the axis, from s to the side
	Vec3 axis(const RoofLine& line, double s, int side) { return normalized(line.at(s + side * 40, RoofLine::MIDDLE) - line.at(s, RoofLine::MIDDLE)); }

	// Lower face of a beam at the head of a column, z upwards
	Frame headFrame(const RoofLine& line, double s)
	{
		const Vec3 p = line.at(s - HEAD_FLAT, line.low), q = line.at(s + HEAD_FLAT, line.low), x = normalized(q - p), z = normalized(cross(x, line.at(s, line.low, line.width / 2) - line.at(s, line.low, -line.width / 2)));
		return { (p + q) * 0.5, x, cross(z, x), z };
	}

	class RoofBuilder
	{
	public:
		explicit RoofBuilder(Tower& tower) : t(tower), a(tower.a), r(roofSteel()) {}
		void build();

	private:
		struct Joint
		{
			std::vector<Pt> bolts;
			Polygon outline;
			std::vector<Vec3> holes;
		};
		void findFins();
		WebFin purlinFin(const RoofLine& line, double s, const Vec3& direction, const Vec3& up, const std::string& section) const;
		static double purlinGap(const RoofLine& line, double s, const Vec3& direction, const std::string& section);
		void purlin(const RoofSteel::Purlin& p);
		void line(int number);
		Joint joint(const RoofLine& line, double s) const;
		Polygon contour(const RoofLine& line, double s, const Frame& f) const;
		Mesh strip(const RoofLine& line, const Stop& from, const Stop& to, double x0, double x1, double layer0, double in0, double layer1, double in1) const;
		std::vector<double> stations(const RoofLine& line, double from, double to) const;
		PartDef* flange(const RoofLine& line, bool top, const Stop& from, const Stop& to) const;
		PartDef* webPlate(const RoofLine& line, const Stop& from, const Stop& to, const std::vector<Vec3>& holes) const;
		void addFin(Workpiece& piece, const RoofLine& line, int web, const WebFin& fin) const;
		void foot(Workpiece& piece, const RoofLine& line, int number, int web, double s) const;
		PartDef* stud(double steel) const;
		void column(const RoofSteel::Column& c);
		void posts();

		Tower& t;
		Author& a;
		const RoofSteel& r;
		std::vector<std::vector<WebFin> > fins;		// for each line
		std::vector<std::vector<Vec3> > holes;		// in its web
	};

	std::vector<double> RoofBuilder::stations(const RoofLine& line, double from, double to) const
	{
		std::vector<double> result = { from };
		for (double s : line.kinks) { if (s > from + 1 && s < to - 1) { result.push_back(s); } }
		result.push_back(to);
		return result;
	}

	// Rectangular section between two levels of the shell
	Mesh RoofBuilder::strip(const RoofLine& line, const Stop& from, const Stop& to, double x0, double x1, double layer0, double in0, double layer1, double in1) const
	{
		std::vector<double> places = stations(line, std::max(from.at(x0), from.at(x1)), std::min(to.at(x0), to.at(x1)));
		std::vector<std::vector<Vec3> > rings;
		for (size_t i = 0; i < places.size(); ++i)
		{
			auto at = [&](double x, double layer, double in) { return line.at(i == 0 ? from.at(x) : i + 1 == places.size() ? to.at(x) : places[i], layer, x, in); };
			rings.push_back({ at(x0, layer0, in0), at(x1, layer0, in0), at(x1, layer1, in1), at(x0, layer1, in1) });
		}
		Mesh mesh = sweep(rings, rect(0, 0, 1, 1), rect(0, 0, 1, 1));
		mesh.exact = true;
		return mesh;
	}

	PartDef* RoofBuilder::flange(const RoofLine& line, bool top, const Stop& from, const Stop& to) const
	{
		const double half = line.width / 2, layer = top ? line.top : line.low, in0 = top ? 0 : -line.flange, in1 = in0 + line.flange;
		std::vector<Body> bodies;
		Stop begin = from;
		if (!top)
		{
			for (const RoofSteel::Column& c : r.columns)
			{
				if (&r.lines[c.line] != &line || c.at < from.s || c.at > to.s) { continue; }
				std::vector<Vec3> round;
				for (const Pt& p : HEAD_STUDS) { round.push_back({ p.x, p.y, 18 }); }
				bodies.push_back(a.mesh(strip(line, begin, { c.at - HEAD_FLAT }, -half, half, layer, in0, layer, in1)));
				bodies.push_back(a.extrude(a.polygon(rect(-HEAD_FLAT, -half, HEAD_FLAT, half), {}, round), headFrame(line, c.at), line.flange));
				begin = { c.at + HEAD_FLAT };
			}
		}
		bodies.push_back(a.mesh(strip(line, begin, to, -half, half, layer, in0, layer, in1)));
		double l = 0;
		const std::vector<double> places = stations(line, from.s, to.s);
		for (size_t i = 1; i < places.size(); ++i) { l += length(line.at(places[i], layer) - line.at(places[i - 1], layer)); }
		char name[64];
		std::snprintf(name, sizeof(name), "PL%.0fx%.0fx%.0f", line.flange, line.width, l);
		PartDef* part = a.part(Kind::FLANGE_PLATE, name, top ? "Upper flange" : "Lower flange", "S355", "steel light", bodies);
		part->length = std::round(l);
		part->width = line.flange;
		return part;
	}

	PartDef* RoofBuilder::webPlate(const RoofLine& line, const Stop& from, const Stop& to, const std::vector<Vec3>& round) const
	{
		const double half = line.web / 2;
		if (line.type == RoofLine::EDGE)
		{
			PartDef* part = a.part(Kind::WEB_PLATE, "PL8x" + std::to_string(static_cast<int>(line.height(from.s) - 2 * line.flange)) + "x" + std::to_string(static_cast<int>(to.s - from.s)), "Web", "S355", "steel light", { a.mesh(strip(line, from, to, -half, half, line.top, line.flange, line.low, -line.flange)) });
			part->length = std::round(to.s - from.s);
			part->width = line.web;
			return part;
		}
		const Frame inverse = WEB_FRAME.inverse();
		Polygon outline;
		const std::vector<double> places = stations(line, from.s - std::abs(from.slope) * (half + 1), to.s + std::abs(to.slope) * (half + 1));
		for (double s : places) { const Vec3 p = line.at(s, line.low, 0, -line.flange); outline.push_back({ p.x, p.z }); }
		for (size_t i = places.size(); i-- > 0;) { const Vec3 p = line.at(places[i], line.top, 0, line.flange); outline.push_back({ p.x, p.z }); }
		if (signedArea(outline) < 0) { std::reverse(outline.begin(), outline.end()); }
		std::vector<Cut> cuts;
		if (from.slope != 0) { cuts.push_back({ inverse.point({ from.s, 0, 0 }), inverse.direction(normalized(Vec3{ -1, from.slope, 0 })) }); }
		if (to.slope != 0) { cuts.push_back({ inverse.point({ to.s, 0, 0 }), inverse.direction(normalized(Vec3{ 1, -to.slope, 0 })) }); }
		return cutPlate(a, Kind::WEB_PLATE, "Web", outline, line.web, "steel light", round, cuts);
	}

	// Outline of the section at s, seen in the plane of a plate
	Polygon RoofBuilder::contour(const RoofLine& line, double s, const Frame& f) const
	{
		const double b = line.width / 2, w = line.web / 2, tf = line.flange;
		const Frame inverse = f.inverse();
		Polygon p;
		for (const auto& [x, level] : std::vector<std::pair<double, int> >{ { -b, 3 }, { b, 3 }, { b, 2 }, { w, 2 }, { w, 1 }, { b, 1 }, { b, 0 }, { -b, 0 }, { -b, 1 }, { -w, 1 }, { -w, 2 }, { -b, 2 } })
		{
			const Vec3 q = inverse.point(line.at(s, level < 2 ? line.top : line.low, x, level == 1 ? tf : level == 2 ? -tf : 0));
			p.push_back({ q.x, q.y });
		}
		if (signedArea(p) < 0) { std::reverse(p.begin(), p.end()); }
		return p;
	}

	RoofBuilder::Joint RoofBuilder::joint(const RoofLine& line, double s) const
	{
		Joint j;
		const bool edge = line.type == RoofLine::EDGE;
		const RoofJoint type = roofJoint(line, s);
		const double x = type.x, level = line.section(s).o.z, half = line.width / 2 + (edge ? 7 : 8);
		for (int side : { -1, 1 })
		{
			const double high = line.at(s, line.top, side * x, line.flange).z, low = line.at(s, line.low, side * x, -line.flange).z, middle = (high + low) / 2 - level, first = (high - low) / 2 - RoofJoint::ROW;
			for (int row = 0; row < type.rows; ++row)
			{
				j.bolts.push_back({ side * x, middle + first * (1 - 2.0 * row / (type.rows - 1)) });
				j.holes.push_back({ j.bolts.back().x, j.bolts.back().y, type.bolt + (type.bolt > 22 ? 3.0 : 2.0) });
			}
		}
		j.outline = { { -half, line.at(s, line.low, -half).z - level - 11 }, { half, line.at(s, line.low, half).z - level - 11 }, { half, line.at(s, line.top, half).z - level + 11 }, { -half, line.at(s, line.top, -half).z - level + 11 } };
		return j;
	}

	double RoofBuilder::purlinGap(const RoofLine& line, double s, const Vec3& direction, const std::string& section)
	{
		const double c = std::abs(dot(line.section(s).z, direction));
		return 9 + ((steelSection(section).b / 2 + 2) * c + 6) / std::sqrt(1 - c * c);
	}

	WebFin RoofBuilder::purlinFin(const RoofLine& line, double s, const Vec3& direction, const Vec3& up, const std::string& section) const
	{
		const SteelSection& steel = steelSection(section);
		WebFin fin;
		fin.s = s;
		const Vec3 y = normalized(up - direction * dot(up, direction));
		fin.frame = { line.at(s, purlinLayer(section)), direction, y, cross(direction, y) };
		fin.z0 = steel.b / 2;
		fin.z1 = fin.z0 + 8;
		fin.half_height = purlinPlate(steel.h);
		const double gap = purlinGap(line, s, direction, section);
		fin.length = gap + 65;
		for (int side : { -1, 1 }) { fin.holes.push_back({ gap + 35, side * purlinBolt(steel.h) }); }
		fin.diameter = 14;
		fin.description = "Plate for a purlin";
		fin.design = "purlin fin";
		return fin;
	}

	void RoofBuilder::findFins()
	{
		fins.resize(r.lines.size());
		holes.resize(r.lines.size());
		for (const RoofSteel::Purlin& p : r.purlins)
		{
			const Vec3 d = normalized(r.lines[p.to].world(p.at_to, purlinLayer(p.section)) - r.lines[p.from].world(p.at_from, purlinLayer(p.section)));
			for (int side : { 1, -1 })
			{
				const int number = side > 0 ? p.from : p.to;
				const RoofLine& line = r.lines[number];
				const Frame inverse = line.frame.inverse();
				fins[number].push_back(purlinFin(line, side > 0 ? p.at_from : p.at_to, inverse.direction(d * side), inverse.direction(p.up), p.section));
			}
		}
		// ribs and beams at the edge beam. The plate lies beside their web
		for (const RoofSteel::End& end : r.ends)
		{
			const RoofLine &line = r.lines[end.line], &edge = r.edge();
			const int inside = end.at == line.end ? -1 : 1;
			const Vec3 p = line.at(end.at, RoofLine::MIDDLE), x = normalized(line.at(end.at + inside * 300, RoofLine::MIDDLE) - p);
			const Vec3 y = normalized(UP - x * x.z);
			WebFin fin;
			fin.s = end.edge;
			fin.frame = line.frame * Frame{ p, x, y, cross(x, y) };
			fin.z0 = line.web / 2;
			fin.z1 = fin.z0 + 12;
			fin.half_height = 80;
			const double start = ribToEdge(end);
			fin.length = start + FIN_BOLT + 60 + 35;
			for (double at : { FIN_BOLT, FIN_BOLT + 60 })
			{
				for (double y : { -50.0, 0.0, 50.0 })
				{
					fin.holes.push_back({ start + at, y });
					const Vec3 q = line.frame.inverse().point(fin.frame.point({ start + at, y, 0 }));
					holes[end.line].push_back({ q.x, q.z, 18 });
				}
			}
			fin.diameter = 18;
			fin.description = "Plate for a rib";
			fin.design = "roof edge fin";
			fins.back().push_back(fin);
			t.bolts(16, "8.8", 12 + line.web, Frame{ fin.frame.point({ 0, 0, fin.z1 }), fin.frame.x, -fin.frame.y, -fin.frame.z }, fin.holes, t.ground);		// the holes are symmetrical
		}
	}

	void RoofBuilder::addFin(Workpiece& piece, const RoofLine& line, int web, const WebFin& fin) const
	{
		const Vec3 left = line.section(fin.s).x, n = left * (dot(left, fin.frame.x) > 0 ? 1.0 : -1.0);		// of the web, towards the plate
		const Frame inverse = fin.frame.inverse();
		const Vec3 normal = inverse.direction(n);
		double start = 1e30;
		for (double z : { fin.z0, fin.z1 }) { for (double y : { -fin.half_height, fin.half_height }) { start = std::min(start, (line.web / 2 - z * normal.z - y * normal.y) / normal.x); } }
		std::vector<Vec3> round;
		for (const Pt& p : fin.holes) { round.push_back({ p.x, p.y, fin.diameter }); }
		const Frame plate = frameAt(0, 0, fin.z0);
		const Cut cut = { plate.inverse().point(normal * (line.web / 2)), -normal };
		const int number = piece.add(cutPlate(a, Kind::CLEAT, fin.description, rect(start - 0.5, -fin.half_height, fin.length, fin.half_height), fin.z1 - fin.z0, "steel plate", round, { cut }), fin.frame * plate);
		// all around its end
		const Vec3 along = line.section(fin.s).z;
		const Frame face = { fin.frame.o + n * (line.web / 2), along, cross(n, along), n };
		const Frame member = { fin.frame.o, fin.frame.y, fin.frame.z, fin.frame.x };
		piece.weld(fin.design, number, web, Frame(), std::vector<Mesh>{ prismBead(rect(-fin.half_height, fin.z0, fin.half_height, fin.z1), member, face, piece.leg(fin.design)) }, 4 * fin.half_height + 2 * (fin.z1 - fin.z0));
	}

	void RoofBuilder::purlin(const RoofSteel::Purlin& p)
	{
		const RoofLine &first = r.lines[p.from], &second = r.lines[p.to];
		const Vec3 from = first.world(p.at_from, purlinLayer(p.section)), to = second.world(p.at_to, purlinLayer(p.section)), d = normalized(to - from);
		const double start = purlinGap(first, p.at_from, first.frame.inverse().direction(d), p.section), end = purlinGap(second, p.at_to, second.frame.inverse().direction(d), p.section);
		const Frame f = frameZY(from + d * start, d, p.up);
		const double l = length(to - from) - start - end;
		a.place(a.member(Kind::PURLIN, "Purlin of the shell", p.section, l, "S355", "steel light"), f, t.ground);
		const SteelSection& steel = steelSection(p.section);
		// the plates lie on different sides of the purlin: x of the frame points to the one at its end
		for (int side : { 1, -1 })
		{
			const Vec3 out = cross(side > 0 ? d : -d, f.y), at = side > 0 ? from + d * (start + 35) : to - d * (end + 35);
			t.bolts(12, "8.8", steel.b + 8, Frame{ at + out * (steel.b / 2 + 8), cross(f.y, -out), f.y, -out }, { { 0, -purlinBolt(steel.h) }, { 0, purlinBolt(steel.h) } }, t.ground);
		}
	}

	PartDef* RoofBuilder::stud(double steel) const
	{
		const double end = steel + 3 + 14.8;
		PartDef* part = a.part(Kind::BOLT, "M16x" + std::to_string(static_cast<int>(std::round(end + 5))) + " stud", "Threaded stud with nut. It is welded to the plate with drawn arc (EN ISO 14555)", "8.8", "bolt",
			{ a.extrude(a.circle(16), Frame(), end + 5), a.extrude(a.ring(30, 17), frameAt(0, 0, steel), 3), a.extrude(a.polygon(regularPolygon(24 / std::sqrt(3.0), 6), {}, { { 0, 0, 16 } }), frameAt(0, 0, steel + 3), 14.8) });
		part->diameter = 16;
		part->length = std::round(end + 5);
		part->clash = Clash::IN_STEEL;
		return part;
	}

	// The end plate at the foot of a rib. On the floor it has a shoe, on the wall of glass it is bolted to the edge of the opening
	void RoofBuilder::foot(Workpiece& piece, const RoofLine& line, int number, int web, double s) const
	{
		const Frame f = { { FOOT_LINE - FOOT_PLATE, 0, 0 }, { 0, -1, 0 }, UP, { -1, 0, 0 } };		// z leads into the rib
		std::vector<Vec3> round;
		if (onPosts(number)) { for (double z : { FOOT_LOW, FOOT_HIGH }) { for (int side : { -1, 1 }) { round.push_back({ side * FOOT_STUD, z, 18 }); } } }
		const int plate = piece.add(a.plate(Kind::BASE_PLATE, "End plate at the foot of the rib", rect(-83, -191, 83, -5), FOOT_PLATE, "S355", "steel plate", round), f.at(0, 0, -FOOT_PLATE));
		const double leg = piece.leg("rib foot");
		const Polygon outline = contour(line, s, f);
		BeadPath path;
		path.points = outline;
		path.loop = true;
		piece.weld("rib foot", web, plate, Frame(), std::vector<Mesh>{ bead(f, path, leg, leg, f.inverse().direction(axis(line, s, 1))) }, path.length());
		if (onPosts(number)) { return; }
		constexpr double SHOE = 15, GUSSET = 10, HALF = 80, END = 1180;
		const double low = SLAB_TOP + SHOE, high = -25;
		auto cast = [](PartDef* part) { part->clash = Clash::IN_CONCRETE; return part; };		// the screed surrounds it
		const int shoe = piece.add(cast(a.plate(Kind::BASE_PLATE, "Foot of the rib", rect(FOOT_LINE, -HALF, END, HALF), SHOE, "S355", "steel plate", { { END - 35, -58, 18 }, { END - 35, 58, 18 } })), frameAt(0, 0, SLAB_TOP));
		const double thin = piece.leg("rib shoe");
		for (int side : { -1, 1 })
		{
			const double y = side * 25;
			const int gusset = piece.add(cast(a.plate(Kind::GUSSET, "Gusset plate of the foot", { { FOOT_LINE, low }, { END - 5, low }, { END - 5, low + 15 }, { FOOT_LINE + 90, high }, { FOOT_LINE, high } }, GUSSET, "S355", "steel plate")), Frame{ { 0, y + GUSSET / 2, 0 }, { 1, 0, 0 }, UP, { 0, -1, 0 } });
			auto beads = [&](std::vector<Mesh> meshes, int other, double l) { piece.weld("rib shoe", gusset, other, Frame(), meshes, l); cast(piece.assembly.parts.back().part); };
			beads(plateBeads({ FOOT_LINE + thin, y, low }, { END - 5, y, low }, { 0, 1, 0 }, GUSSET, UP, thin), shoe, 2 * (END - 5 - FOOT_LINE));
			beads(plateBeads({ FOOT_LINE, y, low + thin }, { FOOT_LINE, y, high }, { 0, 1, 0 }, GUSSET, { 1, 0, 0 }, thin), plate, 2 * (high - low));
		}
		piece.weld("rib shoe", shoe, plate, Frame(), std::vector<Mesh>{ lineBead({ FOOT_LINE, -HALF, SLAB_TOP }, { FOOT_LINE, HALF, SLAB_TOP }, { thin, 0, 0 }, { 0, 0, -thin }) }, 2 * HALF);
		PartDef* anchor = a.anchor(16, "8.8", 130, 0, SHOE);
		for (int side : { -1, 1 }) { a.place(anchor, line.frame.at(END - 35, side * 58, SLAB_TOP), t.ground); }
	}

	void RoofBuilder::line(int number)
	{
		const RoofLine& line = r.lines[number];
		const bool edge = line.type == RoofLine::EDGE, rib = line.type == RoofLine::RIB;
		const std::string flange_weld = edge ? "edge flange" : "roof flange";
		// the ends of the pieces
		std::vector<double> joints = line.joints;
		Stop first = { line.begin }, last = { line.end };
		if (rib)
		{
			const std::vector<std::pair<Pt, Pt> >& nose = shellNose();
			first.s = line.kinks[1] * (LIP - FOOT_LINE + FOOT_PLATE) / (mix(nose[0].first, nose[0].second, RoofLine::MIDDLE).x - mix(nose[1].first, nose[1].second, RoofLine::MIDDLE).x);
		}
		for (const RoofSteel::End& end : r.ends)
		{
			if (end.line == number) { (end.at == line.end ? last : first) = cutAtEdge(line, end); }
		}
		for (size_t i = 0; i <= joints.size(); ++i)
		{
			const bool plate_before = i > 0, plate_after = i < joints.size();
			const Stop from = plate_before ? Stop{ joints[i - 1] + roofJoint(line, joints[i - 1]).plate } : first, to = plate_after ? Stop{ joints[i] - roofJoint(line, joints[i]).plate } : last;
			Workpiece piece(t, edge ? "Edge beam" : rib ? "Rib of the shell" : "Roof beam", edge ? "EB" : rib ? "RI" : "RB");
			std::vector<Vec3> round;
			for (const Vec3& hole : holes[number]) { if (hole.x > from.s && hole.x < to.s) { round.push_back(hole); } }
			const int web = piece.add(webPlate(line, from, to, round), edge ? Frame() : WEB_FRAME);
			// both flanges with two beads each
			const double leg = piece.leg(flange_weld), half = line.web / 2;
			for (bool top : { true, false })
			{
				const int flange_plate = piece.add(flange(line, top, from, to));
				const double layer = top ? line.top : line.low, sign = top ? 1 : -1;
				std::vector<Mesh> beads;
				double l = 0;
				for (int side : { -1, 1 })
				{
					const double x = side * half, begin = from.at(x) + (from.slope == 0 && (i > 0 || rib) ? (rib && i == 0 ? 4 : 10) : 2), end = to.at(x) - (plate_after ? 10 : 2);
					std::vector<BeadSection> sections;
					Vec3 before;
					for (double s : stations(line, begin, end))
					{
						const Vec3 root = line.at(s, layer, x, sign * line.flange);
						if (!sections.empty()) { l += length(root - before); }
						before = root;
						sections.push_back({ root, line.at(s, layer, x + side * leg, sign * line.flange), line.at(s, layer, x, sign * (line.flange + leg)) });
					}
					beads.push_back(sweepBead(sections));
				}
				piece.weld(flange_weld, flange_plate, web, Frame(), beads, l);
			}
			// end plates
			for (int side : { 1, -1 })
			{
				if (!(side > 0 ? plate_before : plate_after)) { continue; }
				const double s = side > 0 ? from.s : to.s;
				const double middle = side > 0 ? joints[i - 1] : joints[i], plate_thickness = roofJoint(line, middle).plate;
				const Joint j = joint(line, middle);
				Frame f = line.section(middle).at(0, 0, side * plate_thickness);
				Polygon outline = j.outline;
				std::vector<Vec3> bolt_holes = j.holes;
				if (side < 0)
				{
					f = flipped(f);
					for (Pt& p : outline) { p.x = -p.x; }
					std::reverse(outline.begin(), outline.end());
					for (Vec3& hole : bolt_holes) { hole.x = -hole.x; }
				}
				const int plate = piece.add(a.plate(Kind::FLANGE_PLATE, "End plate", outline, plate_thickness, "S355", "steel plate", bolt_holes), f.at(0, 0, -plate_thickness));
				BeadPath path;
				path.points = contour(line, s, f);
				path.loop = true;
				const std::string plate_weld = edge ? "edge end plate" : rib && middle == KNEE ? "roof knee plate" : "roof end plate";
				const double thick = piece.leg(plate_weld);
				piece.weld(plate_weld, web, plate, Frame(), std::vector<Mesh>{ bead(f, path, thick, thick, f.inverse().direction(axis(line, s, side))) }, path.length());
			}
			if (rib && i == 0) { foot(piece, line, number, web, from.s); }
			for (const WebFin& fin : fins[number]) { if (fin.s > from.s && fin.s < to.s) { addFin(piece, line, web, fin); } }
			piece.place(line.frame, t.ground);
		}
		for (double s : joints)
		{
			const RoofJoint type = roofJoint(line, s);
			t.bolts(type.bolt, type.grade, 2 * type.plate, (line.frame * line.section(s)).at(0, 0, -type.plate), joint(line, s).bolts, t.ground);
		}
	}

	// A column passes through the floor, which holds it, and stands on the footing. So it is fixed without large bolts
	void RoofBuilder::column(const RoofSteel::Column& c)
	{
		const RoofLine& line = r.lines[c.line];
		// the short side of the foot plate points to the edge of the floor, where the foundation wall is near
		Pt edge = { 1e30, 0 };
		for (const Pt& p : divided(shellOutline(), 400)) { if (std::hypot(p.x - c.p.x, p.y - c.p.y) < std::hypot(edge.x - c.p.x, edge.y - c.p.y)) { edge = p; } }
		const Frame f = frameZX({ c.p.x, c.p.y, FOOTING }, UP, line.type == RoofLine::BEAM ? normalized(Vec3{ edge.x - c.p.x, edge.y - c.p.y, 0 }) : line.frame.x), head = f.inverse() * line.frame * headFrame(line, c.at), cap = head.at(0, 0, -HEAD - HEAD_GAP);
		const std::vector<Pt> bolts = { { -80, -135 }, { 80, -135 }, { 80, 135 }, { -80, 135 } };
		std::vector<Vec3> round;
		for (const Pt& p : bolts) { round.push_back({ p.x, p.y, 18 }); }
		Workpiece piece(t, "Column of the restaurant", "RC");
		Body tube = a.extrude(a.ring(200, 180), frameAt(0, 0, BASE), cap.o.z + 60 - BASE);
		tube.cuts = { { tube.position.inverse().point(cap.o), cap.z } };
		PartDef* steel = a.part(Kind::COLUMN, "CHS200x10", "Column of the restaurant", "S355", "white", { tube });
		steel->length = std::round(cap.o.z - BASE);
		const int number = piece.add(steel), base = piece.add(a.plate(Kind::BASE_PLATE, "Foot of the column", rect(-115, -170, 115, 170), BASE, "S355", "steel plate", round)), plate = piece.add(a.plate(Kind::CLEAT, "Head of the column", regularPolygon(110, 32), HEAD, "S355", "white"), cap);
		piece.weld("roof column foot", number, base, frameAt(0, 0, BASE), std::vector<Body>{ filletRing(a, 100, piece.leg("roof column foot")) }, 2 * PI * 100);
		piece.weld("roof column head", number, plate, Frame(), std::vector<Mesh>{ prismBead(circlePath(100).points, Frame(), Frame{ cap.o, cap.x, -cap.y, -cap.z }, piece.leg("roof column head")) }, 2 * PI * 100);
		for (const Pt& p : HEAD_STUDS) { piece.add(stud(HEAD_GAP + line.flange), head.at(p.x, p.y, -HEAD_GAP)); }
		piece.place(f, t.ground);
		PartDef* anchor = a.anchor(16, "8.8", 200, 0, BASE);
		for (const Pt& p : bolts) { a.place(anchor, f.at(p.x, p.y, 0), t.basement); }
		a.place(a.part(Kind::GROUT, "Grout around the column", "Fills the hole in the floor", "C30/37", "concrete slab", { a.extrude(a.ring(COLUMN_SLEEVE, 200), Frame(), SLAB_TOP - SLAB_LOW) }), f.at(0, 0, SLAB_LOW - FOOTING), t.ground);
	}

	// The posts behind the glass of the basement carry a folded plate, to which the ribs are bolted. It is also the edge of the openings for the stairs
	void RoofBuilder::posts()
	{
		constexpr double AXIS = FACADE + 72, END = 12, HOLE = 62, FOLD = 10, LEG = 950;
		const double height = POST_TOP - BASEMENT;
		Workpiece post(t, "Post below the shell", "PO");
		const int tube = post.add(a.member(Kind::COLUMN, "Post below the shell", "SHS80x5", height - 2 * END, "S355", "steel light"), frameAt(0, 0, END));
		BeadPath path;		// not on the side of the glass
		path.points = { { 40, -33 }, { 40, 33 }, { 38, 38 }, { 33, 40 }, { -33, 40 }, { -38, 38 }, { -40, 33 }, { -40, -33 } };
		for (bool top : { false, true })
		{
			const double y = top ? -10 : 0;
			const int plate = post.add(a.plate(Kind::BASE_PLATE, top ? "Head of the post" : "Foot of the post", rect(-82, -42, 82, 46), END, "S355", "steel plate", { { -HOLE, y, 14 }, { HOLE, y, 14 } }), frameAt(0, 0, top ? height - END : 0));
			post.weld("facade post", tube, plate, Frame(), std::vector<Mesh>{ prismBead(path, Frame(), top ? Frame{ { 0, 0, height - END }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } } : frameAt(0, 0, END), post.leg("facade post")) }, path.length());
		}
		PartDef* anchor = a.anchor(12, "8.8", 100, 0, END);
		auto polar = [](double azimuth, double depth, double z) { const Pt p = shellPoint(azimuth, depth); return frameZX({ p.x, p.y, z }, UP, { -std::sin(azimuth * PI / 180), std::cos(azimuth * PI / 180), 0 }); };		// y points inwards
		for (int i = 0; i <= POSTS; ++i)
		{
			const Frame f = polar(postAzimuth(i), AXIS, BASEMENT);
			post.place(f, t.basement);
			for (int side : { -1, 1 })
			{
				a.place(anchor, f.at(side * HOLE, 0, 0), t.basement);
				if (i + side >= 0 && i + side <= POSTS) { t.bolts(12, "8.8", FOLD + END, Frame{ f.point({ 0, 0, height + FOLD }), f.x, -f.y, -f.z }, { { side * HOLE, 10 } }, t.basement); }
			}
		}
		constexpr int SPANS = 3;
		for (int i = 0; i < POSTS; i += SPANS)
		{
			const double from = postAzimuth(i), to = postAzimuth(i + SPANS), joint = 1 / (SHELL_RADIUS - LIP) * 180 / PI;
			const Frame f = polar(from, 0, 0), inverse = f.inverse();
			std::vector<std::vector<Vec3> > rings;
			const Polygon fold = { { LEG, POST_TOP }, { FOOT_LINE + FOLD, POST_TOP }, { FOOT_LINE + FOLD, -15 }, { FOOT_LINE, -15 }, { FOOT_LINE, POST_TOP + FOLD }, { LEG, POST_TOP + FOLD } };
			for (int k = 0; k <= 4 * SPANS; ++k)
			{
				const double azimuth = std::clamp(mix(from, to, k / (4.0 * SPANS)), from + joint, to - joint);
				std::vector<Vec3> ring;
				for (const Pt& p : fold) { const Pt q = shellPoint(azimuth, p.x); ring.push_back(inverse.point({ q.x, q.y, p.y })); }
				rings.push_back(ring);
			}
			Mesh mesh = sweep(rings, fold, fold);
			mesh.exact = true;
			PartDef* plate = a.part(Kind::MEMBER, "L311x78x10", "Folded plate at the edge of the floor", "S355", "steel light", { a.mesh(mesh) });
			plate->length = std::round((to - from) * PI / 180 * (SHELL_RADIUS - LIP));
			Workpiece piece(t, "Edge of the opening", "EO");
			piece.add(plate);
			for (int rib = 0; onPosts(rib); ++rib)
			{
				const double azimuth = FIRST_RIB + rib * RIB_STEP;
				if (azimuth < from || azimuth > to) { continue; }
				const RoofLine& line = r.lines[rib];
				for (double z : { FOOT_LOW, FOOT_HIGH }) { for (int side : { -1, 1 }) { piece.add(stud(FOOT_PLATE), inverse * line.frame * Frame{ { FOOT_LINE, side * FOOT_STUD, z }, { 0, -1, 0 }, UP, { -1, 0, 0 } }); } }
			}
			piece.place(f, t.basement);
		}
	}

	void RoofBuilder::build()
	{
		findFins();
		for (size_t i = 0; i < r.lines.size(); ++i) { line(static_cast<int>(i)); }
		for (const RoofSteel::Purlin& p : r.purlins) { purlin(p); }
		for (const RoofSteel::Column& c : r.columns) { column(c); }
		posts();
	}
}

Vec3 RoofLine::at(double s, double layer, double aside, double inwards) const
{
	const int i = std::clamp(static_cast<int>(std::upper_bound(kinks.begin(), kinks.end(), s) - kinks.begin()) - 1, 0, static_cast<int>(kinks.size()) - 2);
	const double part = (s - kinks[i]) / (kinks[i + 1] - kinks[i]);
	const auto [outer0, inner0] = sides(i, aside);
	const auto [outer1, inner1] = sides(i + 1, aside);
	const Vec3 outer = mix(outer0, outer1, part), inner = mix(inner0, inner1, part);
	return mix(outer, inner, layer) + normalized(inner - outer) * (inwards * mix(stretch[i], stretch[i + 1], part));
}

double RoofLine::height(double s) const
{
	const Vec3 d = normalized(at(s + 5, MIDDLE) - at(s - 5, MIDDLE));
	return length(cross(at(s, low) - at(s, top), d));
}

Frame RoofLine::section(double s) const
{
	const Vec3 p = at(s, MIDDLE);
	Vec3 along = { 1, 0, 0 };
	if (type == EDGE) { along = at(s + 1, MIDDLE) - at(s - 1, MIDDLE); along = normalized(Vec3{ along.x, along.y, 0 }); }
	return { p, cross(UP, along), UP, along };
}

const RoofSteel& roofSteel()
{
	static const RoofSteel r = create();
	return r;
}

double ribToEdge(const RoofSteel::End& end)
{
	const RoofLine& line = roofSteel().lines[end.line];
	return length(line.at(cutAtEdge(line, end).s, RoofLine::MIDDLE) - line.at(end.at, RoofLine::MIDDLE));
}

RoofJoint roofJoint(const RoofLine& line, double s)
{
	if (line.type == RoofLine::EDGE) { return { 16, "8.8", 2, 28, 15 }; }
	if (line.type == RoofLine::RIB && s == KNEE) { return { 20, "10.9", 2, 45, 15 }; }		// the moment is small there
	return { 27, "10.9", 3, 45, 25 };
}

void buildRoofSteel(Tower& t) { RoofBuilder(t).build(); }
