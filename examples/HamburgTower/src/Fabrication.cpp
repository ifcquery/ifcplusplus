// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Fabrication.h"

namespace
{
	constexpr double ROOT = 2;		// gap of the butt welds
	const double V = std::tan(PI / 6);		// half of the opening of a V weld

	std::string number(double value)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%g", std::round(value * 10) / 10);
		return text;
	}
}

Workpiece::Workpiece(Tower& tower, const std::string& name, const std::string& mark_prefix, bool stainless) : t(tower)
{
	assembly.name = name;
	assembly.markPrefix = mark_prefix;
	assembly.properties = { { "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" }, { "Fabrication", "SurfaceTreatment", stainless ? "Pickled, the welds of the handrail are ground" : "Hot-dip galvanised after welding (EN ISO 1461), clear coat" } };
}

void Workpiece::weld(const std::string& design, int first, int second, const Frame& frame, const std::vector<Mesh>& beads, double length)
{
	std::vector<Body> bodies;
	for (const Mesh& bead : beads) { bodies.push_back(t.a.mesh(bead)); }
	weld(design, first, second, frame, bodies, length);
}

void Workpiece::weld(const std::string& design, int first, int second, const Frame& frame, const std::vector<Body>& beads, double length)
{
	const WeldDesign& w = t.design.weld(design);
	const bool fillet = w.type == WeldDesign::FILLET || w.type == WeldDesign::SINGLE;
	const std::string name = (fillet ? "a" : w.type == WeldDesign::BUTT ? "V" : "HV") + number(w.throat) + " x " + number(std::round(length));
	const std::string type = w.type == WeldDesign::FILLET ? "Double fillet weld" : w.type == WeldDesign::SINGLE ? "Fillet weld" : w.type == WeldDesign::BUTT ? "Butt weld" : "Single bevel butt weld";
	PartDef* part = t.a.part(t.weld, name, type + ": " + w.joint, w.stainless ? "Weld metal 19 12 3 L" : "Weld metal G 42 4 M21 3Si1", "weld", beads);
	if (part->count == 0)
	{
		part->length = length;
		const char *set = "Pset_FastenerWeld", *workshop = "Fabrication";
		part->with({ set, "Type1", fillet ? "Fillet weld" : w.type == WeldDesign::BUTT ? "Single-V butt weld" : "Single-bevel butt weld" });
		if (w.type == WeldDesign::FILLET) { part->with({ set, "Type2", "Fillet weld" }); }
		part->with({ set, "Process", Property::INTEGER, w.stainless ? 141.0 : 135.0 })->with({ set, "ProcessName", w.stainless ? "TIG welding with solid filler rod" : "MAG, metal active gas welding with solid wire electrode" });
		part->with({ set, "NominalThroatThickness", Property::LENGTH, w.throat })->with({ set, "WeldElementLength", Property::LENGTH, std::round(length) })->with({ set, "NumberOfWeldElements", Property::COUNT, static_cast<double>(beads.size()) });
		if (fillet) { part->with({ set, "WeldLegLength", Property::LENGTH, std::round(w.leg() * 10) / 10 }); }
		else { part->with({ set, "DeepPenetrationThroatThickness", Property::LENGTH, w.throat }); }
		part->with({ set, "Intermittent", false });
		part->with({ workshop, "Joint", w.joint })->with({ workshop, "Weld", w.text() })->with({ workshop, "Filler", w.stainless ? "W 19 12 3 L Si (EN ISO 14343-A)" : "G 42 4 M21 3Si1 (EN ISO 14341-A)" });
		part->with({ workshop, "QualityLevel", "B (EN ISO 5817)" })->with({ workshop, "ExecutionClass", "EXC3" })->with({ workshop, "Standard", "EN 1090-2" })->with({ workshop, "DesignUtilisation", Property::RATIO, std::round(w.utilisation * 100) / 100 });
	}
	assembly.join(assembly.add(part, frame), first, second, w.joint);
}

// ---- round tubes --------------------------------------------------------------------------------------------------
Body tubeBody(Author& a, double outer, double inner, double z0, double z1, const TubeEnds& ends)
{
	const double wall = outer - inner;
	// from the inner to the outer side, as distances from the end
	auto end = [&](TubeEnd type)
	{
		switch (type)
		{
		case TubeEnd::BUTT: return Polygon{ { inner, ROOT / 2 }, { outer, ROOT / 2 + wall * V } };
		case TubeEnd::ON_PLATE: return Polygon{ { inner, ROOT }, { outer, ROOT + wall } };
		case TubeEnd::PLUG: return Polygon{ { inner, ends.plug }, { inner + CHAMFER * ends.plug, 0 }, { outer, 0 } };
		default: return Polygon{ { inner, 0 }, { outer, 0 } };
		}
	};
	Polygon p;
	for (const Pt& q : end(ends.start)) { p.push_back({ q.x, z0 + q.y }); }
	const Polygon last = end(ends.end);
	for (size_t i = last.size(); i-- > 0;) { p.push_back({ last[i].x, z1 - last[i].y }); }
	return a.revolve(p, {});
}

PartDef* preparedTube(Author& a, Kind kind, const std::string& description, const std::string& section, double length, const TubeEnds& ends, const std::string& style)
{
	const SteelSection& s = steelSection(section);
	PartDef* part = a.part(kind, section, description, "S355", style, { tubeBody(a, s.h / 2, s.h / 2 - s.tw, 0, length, ends) });
	part->length = length;
	return part;
}

Body buttRing(Author& a, double outer, double inner)
{
	const double open = ROOT / 2 + (outer - inner) * V;
	return a.revolve({ { inner, -ROOT / 2 }, { outer, -open }, { outer, open }, { inner, ROOT / 2 } }, {});
}

Body plateRing(Author& a, double outer, double inner, double cap) { return a.revolve({ { inner, 0 }, { outer + cap, 0 }, { outer, ROOT + outer - inner }, { inner, ROOT } }, {}); }

Body plugRing(Author& a, double plug_radius, double inner, double depth) { return a.revolve({ { plug_radius, -depth }, { inner, -depth }, { inner + CHAMFER * depth, 0 }, { plug_radius, 0 } }, {}); }

Body filletRing(Author& a, double radius, double leg, bool outside) { return a.revolve({ { radius, 0 }, { radius + (outside ? leg : -leg), 0 }, { radius, leg } }, {}); }

// ---- beads --------------------------------------------------------------------------------------------------------
std::vector<Mesh> plateOnTube(double radius, double y0, double y1, double z0, double z1, double leg)
{
	std::vector<Mesh> beads;
	for (int side : { -1, 1 })
	{
		const double y = side < 0 ? y0 : y1, w = std::asin(y / radius) + side * leg / radius;
		std::vector<BeadSection> sections;
		for (double z : { z0, z1 }) { sections.push_back({ Vec3{ std::sqrt(radius * radius - y * y), y, z }, Vec3{ std::sqrt(radius * radius - y * y) + leg, y, z }, Vec3{ radius * std::cos(w), radius * std::sin(w), z } }); }
		beads.push_back(sweepBead(sections));
	}
	return beads;
}

PartDef* jointPlate(Author& a)
{
	std::vector<Vec3> holes;
	for (const Pt& p : JOINT_BOLTS) { holes.push_back({ p.x, p.y, 22 }); }
	return a.plate(Kind::FLANGE_PLATE, "End plate of the fixed beam", rect(-80, -90, 80, 80), 20, "S355", "steel plate", holes);
}

PartDef* Fin::plate(Author& a) const
{
	std::vector<Vec3> holes;
	for (int i = 0; i < columns; ++i) { for (int side : { -1, 1 }) { holes.push_back({ beam + 35 + 70 * i, side * row / 2, 18 }); } }
	return a.plate(Kind::CLEAT, "Fin plate", rect(from, -height / 2, end(), height / 2), 10, "S355", "steel plate", holes);
}

std::vector<Mesh> Fin::onPlane(double leg) const { return edgeBeads(Frame{ { from, 0, half_web + 5 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, -height / 2, height / 2, 10, leg); }

std::vector<Mesh> Fin::onTube(double radius, double leg) const
{
	std::vector<Mesh> beads = plateOnTube(radius, -half_web - 10, -half_web, -height / 2, height / 2, leg);
	for (Mesh& bead : beads) { bead.place(Frame{ {}, { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }); }
	return beads;
}

void Fin::bolts(Tower& t, const Frame& f, In where) const
{
	std::vector<Pt> positions;
	for (int i = 0; i < columns; ++i) { for (int side : { -1, 1 }) { positions.push_back({ beam + 35 + 70 * i, side * row / 2 }); } }
	t.bolts(16, "8.8", 10 + 2 * half_web, Frame{ f.point({ 0, 0, half_web + 10 }), f.x, -f.y, -f.z }, positions, where);
}

Mesh lineBead(const Vec3& from, const Vec3& to, const Vec3& on_first, const Vec3& on_second)
{
	return sweepBead({ BeadSection{ from, from + on_first, from + on_second }, BeadSection{ to, to + on_first, to + on_second } });
}

Mesh contourBead(const std::string& section, const Frame& plate, double leg, const Vec3& up)
{
	return bead(plate, SectionContour(steelSection(section), 1, 1 / std::sqrt(1 - up.x * up.x), 3).around(), leg, leg, up);
}

std::vector<Mesh> contourBeads(const std::string& section, const Frame& plate, double leg)
{
	const SteelSection& s = steelSection(section);
	const SectionContour contour(s, 1, 1, 3);
	std::vector<Mesh> beads;
	for (int side : { -1, 1 })
	{
		beads.push_back(bead(plate, contour.between(side), leg, leg));
		BeadPath outside;
		outside.points = { { side * s.b / 2, side * s.h / 2 }, { -side * s.b / 2, side * s.h / 2 } };
		beads.push_back(bead(plate, outside, leg, leg));
	}
	return beads;
}

namespace
{
	// outline of an I section with more points on its flanges, counter clockwise
	Polygon fineOutline(const std::string& section)
	{
		const std::vector<Pt> points = SectionContour(steelSection(section), 1, 1, 3).around().points;
		Polygon fine;
		for (size_t i = 0; i < points.size(); ++i)
		{
			const Pt &p = points[i], &q = points[(i + 1) % points.size()];
			const int parts = static_cast<int>(std::ceil(std::abs(q.x - p.x) / 14));
			fine.push_back(p);
			for (int k = 1; k < parts; ++k) { fine.push_back(mix(p, q, k / static_cast<double>(parts))); }
		}
		return fine;
	}
}

Mesh sectionOnTube(const std::string& section, double radius, double end)
{
	const Polygon outline = fineOutline(section);
	std::vector<Vec3> first, last;
	for (const Pt& p : outline)
	{
		first.push_back({ std::sqrt(radius * radius - p.x * p.x), p.x, p.y });
		last.push_back({ end, p.x, p.y });
	}
	Mesh mesh = sweep({ first, last }, outline, outline);
	mesh.exact = true;
	return mesh;
}

Mesh contourOnTube(const std::string& section, double radius, double leg)
{
	const Polygon outline = fineOutline(section);
	const size_t n = outline.size();
	std::vector<BeadSection> sections;
	for (size_t i = 0; i < n; ++i)
	{
		const Pt &before = outline[(i + n - 1) % n], &p = outline[i], &after = outline[(i + 1) % n];
		auto right = [](const Pt& a, const Pt& b) { const double l = std::hypot(b.x - a.x, b.y - a.y); return Pt{ (b.y - a.y) / l, -(b.x - a.x) / l }; };
		const Pt a = right(before, p), b = right(p, after);
		const double f = leg / (1 + a.x * b.x + a.y * b.y), y = p.x + (a.x + b.x) * f, z = p.y + (a.y + b.y) * f, x = std::sqrt(radius * radius - p.x * p.x);
		sections.push_back({ Vec3{ x, p.x, p.y }, Vec3{ std::sqrt(radius * radius - y * y), y, z }, Vec3{ x + leg, p.x, p.y } });
	}
	return sweepBead(sections, true);
}

double contourLength(const std::string& section) { return SectionContour(steelSection(section)).around().length(); }

std::vector<Mesh> plateBeads(const Vec3& p, const Vec3& q, const Vec3& plate_normal, double thickness, const Vec3& plane_normal, double leg)
{
	const Vec3 x = normalized(q - p);
	Vec3 up = normalized(cross(plate_normal, x));
	if (dot(up, plane_normal) < 0) { up = -up; }
	const Frame plane = { p, x, cross(plane_normal, x), plane_normal };
	return edgeBeads(plane, 0, length(q - p), thickness, leg, 0, plane.inverse().direction(up));
}

Mesh prismBead(BeadPath path, const Frame& member, const Frame& plate, double leg)
{
	const Frame inverse = plate.inverse();
	const Vec3 axis = inverse.direction(member.z);
	for (Pt& p : path.points)
	{
		const Vec3 at = inverse.point(member.point({ p.x, p.y, 0 })), end = at - axis * (at.z / axis.z);
		p = { end.x, end.y };
	}
	if (axis.z < 0) { std::reverse(path.points.begin(), path.points.end()); }
	return bead(plate, path, leg, leg, axis.z > 0 ? axis : -axis);
}

Mesh prismBead(const Polygon& outline, const Frame& member, const Frame& plate, double leg)
{
	BeadPath path;
	path.points = outline;
	path.loop = true;
	if (signedArea(outline) < 0) { std::reverse(path.points.begin(), path.points.end()); }
	return prismBead(path, member, plate, leg);
}

BeadPath hollowPath(double h, double b, double r)
{
	BeadPath path;
	path.loop = true;
	for (int corner = 0; corner < 4; ++corner)
	{
		const double sx = corner == 0 || corner == 3 ? 1 : -1, sy = corner < 2 ? 1 : -1;
		for (int i = 0; i <= 3; ++i)
		{
			const double w = (corner + i / 3.0) * PI / 2;
			path.points.push_back({ sx * (b / 2 - r) + r * std::cos(w), sy * (h / 2 - r) + r * std::sin(w) });
		}
	}
	return path;
}

// ---- tubes that are bolted to gusset plates ------------------------------------------------------------------------
std::pair<Pt, Pt> plateEnd(double angle, double at)
{
	const double c = std::cos(angle), s = std::sin(angle), half_width = 45;
	return { { at * c + half_width * s, at * s - half_width * c }, { at * c - half_width * s, at * s + half_width * c } };
}

void slottedTube(Tower& t, const TubeType& type, const Vec3& from, const Vec3& to, const Vec3& normal, const Slot& slot_from, const Slot& slot_to, In where)
{
	Author& a = t.a;
	const SteelSection& tube = steelSection(type.section);
	const double outer = tube.h / 2, inner = outer - tube.tw, gap = GUSSET_THICKNESS / 2 + 1, l = length(to - from) - slot_from.start - slot_to.start, open = 1 + tube.tw * std::tan(PI / 6);
	// solid end pieces: round bars with a slot, welded to the tube with a V weld
	auto half = [&](int side)
	{
		Polygon p;
		const double w = std::acos(gap / outer);
		for (int i = 0; i <= 12; ++i) { p.push_back({ side * outer * std::cos(w * (i / 6.0 - 1)), side * outer * std::sin(w * (i / 6.0 - 1)) }); }
		return a.polygon(p);
	};
	PartDef* end = a.part(Kind::MEMBER, "RD" + std::to_string(static_cast<int>(tube.h)), "Slotted end piece", "S355", "steel light", { a.extrude(half(-1), Frame(), Slot::DEPTH), a.extrude(half(1), Frame(), Slot::DEPTH),
		a.revolve({ { 0, Slot::DEPTH }, { outer, Slot::DEPTH }, { outer, END_PIECE - open }, { inner, END_PIECE - 1 }, { 0, END_PIECE - 1 } }, {}) });
	end->length = END_PIECE;
	Workpiece piece(t, type.name, type.mark);
	const int middle = piece.add(preparedTube(a, type.kind, type.name, type.section, l - 2 * END_PIECE, { TubeEnd::BUTT, TubeEnd::BUTT }), frameAt(0, 0, END_PIECE));
	const int first = piece.add(end), second = piece.add(end, Frame{ { 0, 0, l }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } });
	piece.weld(type.design, middle, first, frameAt(0, 0, END_PIECE), std::vector<Body>{ buttRing(a, outer, inner) }, 2 * PI * outer);
	piece.weld(type.design, middle, second, frameAt(0, 0, l - END_PIECE), std::vector<Body>{ buttRing(a, outer, inner) }, 2 * PI * outer);
	const Frame f = frameZX(from, to - from, normal).at(0, 0, slot_from.start);
	piece.place(f, where);
	// the bolts pass through both halves of the end piece and the plate
	t.bolts(type.bolt, type.grade, tube.h, { f.point({ -outer, 0, 0 }), f.z, cross(f.x, f.z), f.x }, { { 60, 0 }, { 140, 0 }, { l - 60, 0 }, { l - 140, 0 } }, where);
}

void strutHead(Tower& t, const Vec3& to, const Vec3& out, double slope, const Slot& slot, const Vec3& along, const Vec3& up, In where)
{
	Author& a = t.a;
	const auto [low, high] = plateEnd(slope + PI, slot.plate());
	const Vec3 side = cross(out, { 0, 0, 1 });
	const Frame gusset = { to, out, { 0, 0, 1 }, side }, head = Frame{ to + Vec3{ 0, 0, 54.5 }, along, cross(up, along), up }.at(0, 0, -15), inverse = head.inverse();
	// the gusset plate is cut to the slope of the head plate
	const Cut cut = { gusset.inverse().point(head.o) + Vec3{ 0, 0, GUSSET_THICKNESS / 2 }, gusset.inverse().direction(head.z) };
	PartDef* fin = cutPlate(a, Kind::GUSSET, "Head of the strut", { high, { 47, 0 }, { 47, 50 }, { -47, 50 }, low }, GUSSET_THICKNESS, "steel plate", { slot.hole(slope + PI, 0), slot.hole(slope + PI, 1) }, { cut });
	std::vector<Vec3> holes;
	const std::vector<Pt> bolts = { { -65, -17 }, { 65, -17 }, { 65, 25 }, { -65, 25 } };
	for (const Pt& p : bolts) { holes.push_back({ p.x, p.y, 18 }); }
	Workpiece piece(t, "Head of the strut", "SH");
	const int plate = piece.add(a.plate(Kind::CLEAT, "Head plate of the strut", rect(-90, -47, 90, 47), 15, "S355", "steel plate", holes)), number = piece.add(fin, inverse * gusset.at(0, 0, -GUSSET_THICKNESS / 2));
	const Vec3 foot = inverse.point(to), axis = inverse.direction({ 0, 0, 1 }), middle = foot - axis * (foot.z / axis.z), across = cross(inverse.direction(side), { 0, 0, 1 }), trace = across * (47 / across.y);
	piece.weld("strut head", number, plate, Frame(), plateBeads(middle - trace, middle + trace, inverse.direction(side), GUSSET_THICKNESS, { 0, 0, -1 }, piece.leg("strut head")), 188);
	piece.place(head, where);
	t.bolts(16, "10.9", 15 + 16, head, bolts, where);
}

// ---- mitre --------------------------------------------------------------------------------------------------------
Mesh sweepHollow(const std::vector<std::vector<Vec3> >& outer, const std::vector<std::vector<Vec3> >& inner)
{
	Mesh mesh;
	const int n = static_cast<int>(outer.front().size()), rows = static_cast<int>(outer.size()), half = n * rows;
	for (const auto* rings : { &outer, &inner }) { for (const std::vector<Vec3>& ring : *rings) { mesh.points.insert(mesh.points.end(), ring.begin(), ring.end()); } }
	auto quad = [&](int a, int b, int c, int d) { mesh.triangles.push_back({ a, b, c }); mesh.triangles.push_back({ a, c, d }); };
	for (int k = 0; k < n; ++k)
	{
		const int next = (k + 1) % n, end = (rows - 1) * n;
		for (int i = 0; i + 1 < rows; ++i)
		{
			quad(i * n + k, (i + 1) * n + k, (i + 1) * n + next, i * n + next);
			quad(half + i * n + k, half + i * n + next, half + (i + 1) * n + next, half + (i + 1) * n + k);
		}
		quad(k, next, half + next, half + k);
		quad(end + k, half + end + k, half + end + next, end + next);
	}
	double volume = 0;
	for (const std::array<int, 3>& t : mesh.triangles) { volume += dot(mesh.points[t[0]] - mesh.points[0], cross(mesh.points[t[1]] - mesh.points[0], mesh.points[t[2]] - mesh.points[0])); }
	if (volume < 0) { for (std::array<int, 3>& t : mesh.triangles) { std::swap(t[1], t[2]); } }
	mesh.exact = true;
	return mesh;
}

namespace
{
	// both ends of a piece, cut back for the welds
	std::pair<std::vector<Vec3>, std::vector<Vec3> > cutBack(const std::vector<Vec3>& from, const std::vector<Vec3>& to, const std::vector<double>& setback, bool start, bool end)
	{
		std::pair<std::vector<Vec3>, std::vector<Vec3> > ends = { from, to };
		for (size_t p = 0; p < from.size(); ++p)
		{
			const Vec3 d = normalized(to[p] - from[p]);
			if (start) { ends.first[p] = from[p] + d * setback[p]; }
			if (end) { ends.second[p] = to[p] - d * setback[p]; }
		}
		return ends;
	}
}

MitredSection mitred(const Polygon& section, const std::vector<double>& setback, const std::vector<std::vector<Vec3> >& rings, bool loop)
{
	MitredSection result;
	const size_t n = rings.size(), pieces = loop ? n : n - 1;
	std::vector<std::pair<std::vector<Vec3>, std::vector<Vec3> > > ends;
	auto body = [&](const std::vector<Vec3>& a, const std::vector<Vec3>& b)
	{
		Mesh mesh = sweep({ a, b }, section, section);
		mesh.exact = true;
		return mesh;
	};
	for (size_t i = 0; i < pieces; ++i)
	{
		const std::vector<Vec3> &from = rings[i], &to = rings[(i + 1) % n];
		ends.push_back(cutBack(from, to, setback, loop || i > 0, loop || i + 2 < n));
		result.pieces.push_back(body(ends[i].first, ends[i].second));
		result.lengths.push_back(length(to[0] - from[0]));
	}
	for (size_t i = 1; i < pieces + (loop ? 1 : 0); ++i) { result.welds.push_back(body(ends[i - 1].second, ends[i % pieces].first)); }
	return result;
}

MitredSection mitredTube(double wall, const std::vector<std::vector<Vec3> >& outer, const std::vector<std::vector<Vec3> >& inner)
{
	MitredSection result;
	const std::vector<double> outside(outer.front().size(), ROOT / 2 + wall * V), inside(outer.front().size(), ROOT / 2);
	std::pair<std::vector<Vec3>, std::vector<Vec3> > before_outer, before_inner;
	for (size_t i = 0; i + 1 < outer.size(); ++i)
	{
		const auto o = cutBack(outer[i], outer[i + 1], outside, i > 0, i + 2 < outer.size()), in = cutBack(inner[i], inner[i + 1], inside, i > 0, i + 2 < outer.size());
		result.pieces.push_back(sweepHollow({ o.first, o.second }, { in.first, in.second }));
		result.lengths.push_back(length(outer[i + 1][0] - outer[i][0]));
		if (i > 0) { result.welds.push_back(sweepHollow({ before_outer.second, o.first }, { before_inner.second, in.first })); }
		before_outer = o;
		before_inner = in;
	}
	return result;
}

PartDef* cutPlate(Author& a, Kind kind, const std::string& description, Polygon outline, double thickness, const std::string& style, const std::vector<Vec3>& holes, const std::vector<Cut>& cuts)
{
	std::vector<Cut> skew;
	for (const Cut& cut : cuts)
	{
		if (std::abs(cut.normal.z) > 1e-6)
		{
			skew.push_back(cut);
			continue;
		}
		// a square edge: the outline ends at the plane
		Polygon rest;
		auto outside = [&](const Pt& p) { return (p.x - cut.point.x) * cut.normal.x + (p.y - cut.point.y) * cut.normal.y; };
		for (size_t i = 0; i < outline.size(); ++i)
		{
			const Pt &p = outline[i], &q = outline[(i + 1) % outline.size()];
			const double dp = outside(p), dq = outside(q);
			if (dp <= 0) { rest.push_back(p); }
			if (dp * dq < 0) { rest.push_back(mix(p, q, dp / (dp - dq))); }
		}
		outline = rest;
	}
	const auto [x0, x1] = std::minmax_element(outline.begin(), outline.end(), [](const Pt& p, const Pt& q) { return p.x < q.x; });
	const auto [y0, y1] = std::minmax_element(outline.begin(), outline.end(), [](const Pt& p, const Pt& q) { return p.y < q.y; });
	const double dx = x1->x - x0->x, dy = y1->y - y0->y;
	Body body = a.extrude(a.polygon(outline, {}, holes), Frame(), thickness);
	body.cuts = skew;
	PartDef* part = a.part(kind, "PL" + number(thickness) + "x" + number(std::round(std::min(dx, dy))) + "x" + number(std::round(std::max(dx, dy))), description, "S355", style, { body });
	part->length = std::max(dx, dy);
	part->width = thickness;
	return part;
}

PartDef* cutMember(Author& a, Kind kind, const std::string& description, const std::string& section, double length, const Vec3& start_normal, const Vec3& end_normal)
{
	auto extra = [&](const Vec3& n) { return steelSection(section).b * std::hypot(n.x, n.y) / std::abs(n.z) + 1; };
	const double before = extra(start_normal), after = extra(end_normal);
	Body body = a.extrude(a.section(section), frameAt(0, 0, -before), length + before + after);
	body.cuts = { { { 0, 0, 0 }, start_normal }, { { 0, 0, length }, end_normal } };
	PartDef* part = a.part(kind, section, description, "S355", "steel light", { body });
	part->length = std::round(length * 10) / 10;
	return part;
}
