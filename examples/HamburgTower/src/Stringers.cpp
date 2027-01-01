// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Stringers.h"

#include <stdexcept>

namespace
{
	const Vec3 UP = { 0, 0, 1 };
	double webRadius(bool inner, double angle) { return inner ? INNER_WEB : outerEdge(angle) - STRINGER_WIDTH; }		// face towards the treads

	// horizontal normal of the web in the facet of this angle, it points away from the axis of the tower
	Vec3 facetNormal(bool inner, double angle)
	{
		const double corner = std::floor(angle / FACET + 1e-9) * FACET;
		return normalized(cross(UP, onCircle(corner + FACET, webRadius(inner, corner + FACET)) - onCircle(corner, webRadius(inner, corner))));
	}
	// horizontal direction of a bracket: between the normals of the two facets
	Vec3 bracketDirection(double angle) { return normalized(facetNormal(false, angle - 1) + facetNormal(false, angle + 1)); }
	// end of a bracket at the rim, in the coordinates of the bracket: x points outwards from the tips of the stringer
	constexpr double RIM_PLATE = 8, RIM_PAD = 5, RIM_BOLT = 30;
	struct RimTip
	{
		Pt u;				// direction of the bracket
		double length;		// to the axis of the rim
		double pad;			// between the plate and the rim
		Vec3 bend;			// the rim has a corner here: it deviates in this direction from a straight line, in the coordinates of the plate
		Frame frame;		// of the plate below the rim: x along the rim, z towards its axis
	};
	RimTip rimTip(double angle)
	{
		const Frame inverse = frameZX(onCircle(angle, outerEdge(angle), stringerLevel(angle)), UP, bracketDirection(angle)).inverse();
		auto rim = [&](double at) { const double corner = std::floor(at / FACET + 1e-9) * FACET; return inverse.point(onFacet(at, rimRadius, mix(rimLevel(corner), rimLevel(corner + FACET), (at - corner) / FACET))); };
		// where the plane of the bracket meets the rim
		double at = angle;
		if (std::abs(rim(angle).y) > 0.01)
		{
			const double sign = rim(angle - FACET).y > 0 ? 1 : -1;
			at = angle - FACET;
			for (double step = FACET; step > 1e-7; step /= 2) { at += rim(at + step).y * sign > 0 ? step : 0; }
		}
		const Vec3 axis = rim(at), before = normalized(axis - rim(at - 0.4)), after = normalized(rim(at + 0.4) - axis), along = normalized(before + after);
		RimTip tip;
		tip.pad = std::round((RIM_PAD + 48 * length(after - along)) * 2) / 2;
		tip.length = std::hypot(axis.x - 10, axis.z);
		tip.u = { (axis.x - 10) / tip.length, axis.z / tip.length };
		const Vec3 u = { tip.u.x, 0, tip.u.y }, n = normalized(u - along * dot(u, along));
		tip.bend = { 0, dot(after - along, cross(n, along)), dot(after - along, n) };
		tip.frame = { axis - u * ((30 + tip.pad + RIM_PLATE) / dot(n, u)), along, cross(n, along), n };
		return tip;
	}

	double facetSlope(bool inner, double angle)
	{
		const double corner = std::floor(angle / FACET + 1e-9) * FACET;
		const double run = length(onCircle(corner + FACET, inner ? INNER_WEB : outerEdge(corner + FACET)) - onCircle(corner, inner ? INNER_WEB : outerEdge(corner)));
		return (stringerLevel(corner + FACET) - stringerLevel(corner)) / run;
	}
}

const std::vector<double>& stringerJoints(bool outer)
{
	auto joints = [](std::vector<double> first, double last)
	{
		for (double angle = 90 + 1.5 * FACET; angle < last - 2 * FACET; angle += 4 * FACET) { first.push_back(angle); }
		return first;
	};
	static const std::vector<double> outside = joints({ 39.375, 61.875, 84.375 }, PLATFORM_END), inside = joints({ 61.875 }, TURN);
	return outer ? outside : inside;
}

StringerSegment::StringerSegment(Tower& tower, Type type, double from, double to, const Frame& local) : Workpiece(tower, type == INNER ? "Inner stringer" : type == OUTER ? "Outer stringer" : "Edge of the platform", type == INNER ? "IS" : type == OUTER ? "OS" : "EC"),
	inverse(local.inverse()), inner(type == INNER), start(from), end(to), angles(facetAngles(from, to))
{
	const Polygon section = channel(!inner);
	std::vector<double> setback;
	for (const Pt& p : section) { setback.push_back(p.y > -1 || p.y < 1 - STRINGER_HEIGHT ? 1 + 16 * std::tan(PI / 6) : 1); }		// the welds are open at the outer faces
	std::vector<std::vector<Vec3> > rings;
	for (double angle : angles)
	{
		std::vector<Vec3> ring;
		for (const Pt& p : section) { ring.push_back(onFacet(angle, [&](double at) { return radius(at) + p.x; }, stringerLevel(angle) + p.y)); }
		rings.push_back(ring);
	}
	auto corner = [&](double angle) { return frameZX(onFacet(angle, [&](double at) { return radius(at); }, stringerLevel(angle)), UP, outwards(angle)); };
	const MitredSection pieces = mitred(section, setback, rings);
	for (size_t i = 0; i < pieces.pieces.size(); ++i)
	{
		const Frame own = corner(angles[i]);
		Mesh mesh = pieces.pieces[i];
		mesh.place(own.inverse());
		PartDef* part = t.a.part(type == EDGE ? Kind::EDGE_BEAM : Kind::STRINGER, "U300", type == INNER ? "Inner stringer" : type == OUTER ? "Outer stringer" : "Edge channel of the platform", "S355", "steel light", { t.a.mesh(mesh) });
		part->length = std::round(pieces.lengths[i]);
		channels.push_back(put(part, own));
		if (i > 0) { join("stringer", channels[i - 1], channels[i], own, { pieces.welds[i - 1] }, STRINGER_HEIGHT + 2 * STRINGER_WIDTH); }
	}
}

int StringerSegment::channelAt(double angle) const
{
	size_t i = 0;
	while (i + 2 < angles.size() && angles[i + 1] <= angle + 1e-6) { ++i; }
	return channels[i];
}

void StringerSegment::join(const std::string& design, int a, int b, const Frame& own, std::vector<Mesh> beads, double length)
{
	for (Mesh& bead : beads)
	{
		bead.place(own.inverse());
		bead.exact = true;
	}
	weld(design, a, b, inverse * own, beads, length);
}

void StringerSegment::rimBracket(double angle)
{
	Author& a = t.a;
	const double edge = outerEdge(angle), level = stringerLevel(angle);
	if (rimLevel(angle) - level < 150) { return; }		// the first steps, where the rim comes out of the ground
	const Frame f = frameZX(onCircle(angle, edge, level), UP, bracketDirection(angle));
	const int channel = channelAt(angle);
	auto along = [&](const Polygon& section, double half_width) { const double w = half_width / edge * 180 / PI; return sweepFacets(section, angle - w, angle + w, outerEdge, stringerLevel); };
	// point at the distance s along the facets
	auto at = [&](double s, double out, double up) { const double w = angle + s / edge * 180 / PI; return onFacet(w, [&](double c) { return outerEdge(c) + out; }, stringerLevel(w) + up); };
	auto own = [&](Mesh mesh) { mesh.place(f.inverse()); return a.mesh(mesh); };

	// stiffener between the flanges
	const double thickness = 12, leg = this->leg("stiffener"), inside = 16 - STRINGER_HEIGHT;
	PartDef* stiffener = a.part(Kind::WEB_PLATE, "PL12x88x268", "Stiffener of the stringer", "S355", "steel plate", { own(along({ { -70, inside }, { -2, inside }, { -2, -16 }, { -70, -16 }, { -90, -36 }, { -90, inside + 20 } }, thickness / 2)) });
	stiffener->width = thickness;
	const int behind = put(stiffener, f);
	std::vector<Mesh> beads;
	for (int side : { -1, 1 })
	{
		const double s = side * thickness / 2, s1 = side * (thickness / 2 + leg);
		beads.push_back(sweepBead({ BeadSection{ at(s, -90, inside + 21), at(s1, -90, inside + 21), at(s, leg - 90, inside + 21) }, BeadSection{ at(s, -90, -37), at(s1, -90, -37), at(s, leg - 90, -37) } }));
		for (int up : { 1, -1 })
		{
			const double z = up > 0 ? inside : -16;
			beads.push_back(sweepBead({ BeadSection{ at(s, -69, z), at(s1, -69, z), at(s, -69, z + up * leg) }, BeadSection{ at(s, -12, z), at(s1, -12, z), at(s, -12, z + up * leg) } }));
		}
	}
	join("stiffener", behind, channel, f, beads, 2 * (210 + 2 * 57));

	// end plate on the tips of the flanges, it is bent as the stringer
	const double plate = 10, end_leg = this->leg("rim bracket end"), low = 10 - STRINGER_HEIGHT;
	PartDef* end_plate = a.part(Kind::FLANGE_PLATE, "PL10x100x280", "End plate of the bracket", "S355", "steel light", { own(along(rect(0, low, plate, -10), 50)) });
	end_plate->width = plate;
	const int number = put(end_plate, f);
	join("rim bracket end", number, channel, f, { along({ { 0, -10 }, { end_leg, -10 }, { 0, end_leg - 10 } }, 50), along({ { 0, low }, { 0, low - end_leg }, { end_leg, low } }, 50) }, 200);

	// plate that rises to the rim. At its end there is a plate at a right angle to the rim
	const RimTip r = rimTip(angle);
	const double web = 15;
	auto line = [&](double way, double below) { return Pt{ plate + r.u.x * way + r.u.y * below, r.u.y * way - r.u.x * below }; };
	const Frame web_frame = { { 0, web / 2, 0 }, { 1, 0, 0 }, UP, { 0, -1, 0 } }, to_web = web_frame.inverse();
	const int bracket = put(cutPlate(a, Kind::WEB_PLATE, "Bracket of the rim", { { plate, low + 5 }, line(r.length + 30, 25), line(r.length + 30, -25), { plate, -20 } }, web, "steel light", {}, { { to_web.point(r.frame.o), to_web.direction(r.frame.z) } }), f * web_frame);
	const int head = put(a.plate(Kind::CLEAT, "Plate below the rim", rect(-48, -28, 48, 28), RIM_PLATE, "S355", "steel plate", { { -RIM_BOLT, 0, 11 }, { RIM_BOLT, 0, 11 } }), f * r.frame);
	weld("rim bracket", bracket, number, inverse * f, plateBeads({ plate, 0, low + 5 }, { plate, 0, -20 }, { 0, 1, 0 }, web, { 1, 0, 0 }, this->leg("rim bracket")), 2 * 265);
	const Vec3 trace = normalized(cross({ 0, 1, 0 }, r.frame.z)) * 24;
	weld("rim bracket tip", bracket, head, inverse * f, plateBeads(r.frame.o - trace, r.frame.o + trace, { 0, 1, 0 }, web, -r.frame.z, this->leg("rim bracket tip")), 2 * 48);
}

void rimBolts(Tower& t, double angle, In where)
{
	if (rimLevel(angle) - stringerLevel(angle) < 150) { return; }
	const RimTip tip = rimTip(angle);
	const Frame f = frameZX(onCircle(angle, outerEdge(angle), stringerLevel(angle)), UP, bracketDirection(angle)) * tip.frame;
	t.bolts(10, "A4-70", RIM_PLATE + tip.pad + 4, f, { { -RIM_BOLT, 0 }, { RIM_BOLT, 0 } }, where);
	// saddle of EPDM between the plate and the round tube
	Polygon section = { { -14, 0 }, { 14, 0 } };
	for (int y = 14; y >= -14; y -= 4) { section.push_back({ static_cast<double>(y), tip.pad + 30 - std::sqrt(900.0 - y * y) - 0.5 - 2.5 * length(tip.bend) }); }
	const double half = 24;
	std::vector<std::vector<Vec3> > rings;
	for (double x : { -half, 0.0, half })
	{
		std::vector<Vec3> ring;
		for (const Pt& p : section) { ring.push_back(Vec3{ x, p.x, RIM_PLATE + p.y } + (p.y > 0 ? tip.bend * std::abs(x) : Vec3())); }
		rings.push_back(ring);
	}
	t.a.place(t.a.part(Kind::GROUT, "Saddle", "Between the bracket and the rim", "EPDM", "anthracite", { t.a.mesh(sweep(rings, section, section)) }), f, where);
}

// ---- cross beams ---------------------------------------------------------------------------------------------------
double crossBeamAngle(int corner)
{
	// clear of the rear edges of the treads, which reach 25 mm below the next ones. The last one of a flight is below the landing
	static const double shift[8] = { -1.05, -1.05, -1.05, -1.05, 0.85, 1.05, 1.05, 1.4 };
	return corner * FACET + (corner == 4 ? -0.85 : shift[corner % 8]);
}

void StringerSegment::addCrossBeam(double angle, const Vec3& from, const Vec3& start_normal, int& number, Frame& beam)
{
	const Vec3 e = outwards(angle), normal = facetNormal(false, angle);
	const double to = facetRadius(angle, [](double at) { return webRadius(false, at); }), l = to - std::hypot(from.x, from.y);
	beam = frameZY(from, e, UP);
	number = put(cutMember(t.a, Kind::BEAM, "Cross beam of the stair", "HEB100", l, beam.inverse().direction(start_normal), beam.inverse().direction(normal)), beam);
	const Frame plane = { beam.point({ 0, 0, l }), cross(UP, -normal), UP, -normal };
	weld("cross beam", number, channelAt(angle), inverse * plane, std::vector<Mesh>{ contourBead("HEB100", Frame(), leg("cross beam"), plane.inverse().direction(-e)) }, contourLength("HEB100"));
}

void StringerSegment::crossBeam(double angle, double from)
{
	int number;
	Frame beam;
	addCrossBeam(angle, onCircle(angle, from, stringerLevel(angle) + crossBeamAxis(angle)), -outwards(angle), number, beam);
}

void StringerSegment::crossBeam(double angle, const Frame& end_plate)
{
	int number;
	Frame beam;
	const Frame face = end_plate.at(0, 0, 10);
	const Vec3 e = outwards(angle), from = end_plate.o + e * (10 / dot(e, end_plate.z));
	addCrossBeam(angle, from, -end_plate.z, number, beam);
	std::vector<Vec3> holes;
	for (const Pt& p : CROSS_BEAM_END) { holes.push_back({ p.x, p.y, 14 }); }
	const int plate = put(t.a.plate(Kind::FLANGE_PLATE, "End plate of the cross beam", rect(-58, -58, 58, 58), 10, "S355", "steel plate", holes), end_plate);
	const Frame weld_frame = { from, face.x, face.y, face.z };
	weld("cross beam end", number, plate, inverse * weld_frame, std::vector<Mesh>{ contourBead("HEB100", Frame(), leg("cross beam end"), face.inverse().direction(e)) }, contourLength("HEB100"));
}

namespace
{
	constexpr double FIN_AT = 3, FIN_THICKNESS = 8;		// beside the web of the cross beam
	Frame finFrame(double angle)
	{
		const Vec3 e = outwards(angle);
		return { onCircle(angle, facetRadius(angle, [](double at) { return webRadius(true, at); }), stringerLevel(angle) + crossBeamAxis(angle)), e, UP, cross(e, UP) };
	}
}

void StringerSegment::crossBeamFin(double angle)
{
	const Frame f = finFrame(angle);
	const Vec3 normal = f.inverse().direction(facetNormal(true, angle));
	PartDef* fin = cutPlate(t.a, Kind::CLEAT, "Fin plate of the cross beam", { { -8, -38 }, { 6, -38 }, { 13, -27 }, { 135, -27 }, { 135, 27 }, { 13, 27 }, { 6, 38 }, { -8, 38 } }, FIN_THICKNESS, "steel plate", { { 50, 0, 18 }, { 100, 0, 18 } }, { { { 0, 0, -FIN_AT }, -normal } });
	const int number = put(fin, f.at(0, 0, FIN_AT));
	const double aside = FIN_AT + FIN_THICKNESS / 2;
	const Vec3 middle = { -aside * normal.z / normal.x, 0, aside };
	weld("cross beam fin", number, channelAt(angle), inverse * f, plateBeads(middle - Vec3{ 0, 38, 0 }, middle + Vec3{ 0, 38, 0 }, { 0, 0, 1 }, FIN_THICKNESS, normal, leg("cross beam fin")), 4 * 38);
}

void crossBeamBolts(Tower& t, double angle, In where)
{
	const Frame f = finFrame(angle);
	t.bolts(16, "8.8", FIN_THICKNESS + 2 * FIN_AT, Frame{ f.point({ 0, 0, FIN_AT + FIN_THICKNESS }), f.x, -f.y, -f.z }, { { 50, 0 }, { 100, 0 } }, where);
}

void StringerSegment::platformBeam(const std::string& section, const Vec3& from, const Vec3& d, double begin, double end, const std::string& design, bool joint)
{
	const SteelSection& steel = steelSection(section);
	const Frame plate = frameZY(from + d * begin, d, UP), beam = joint ? plate.at(0, 0, 20) : plate, to_beam = beam.inverse();
	const Vec3 at = from + d * end;
	const double angle = TURN + walkedAngle(at), corner = std::round(angle / FACET) * FACET, l = to_beam.point(at).z;
	// the end is cut to the facet, or to both facets where it meets a corner
	const bool at_corner = std::abs(angle - corner) * PI / 180 * std::hypot(at.x, at.y) < 5;
	std::vector<Vec3> normals = { facetNormal(false, at_corner ? corner - 1 : angle) };
	if (at_corner) { normals.push_back(facetNormal(false, corner + 1)); }
	Body body = t.a.extrude(t.a.section(section), Frame(), l + steel.b);
	const SectionContour contour(steel, 1, 1, 3);
	std::vector<Mesh> beads;
	for (size_t i = 0; i < normals.size(); ++i)
	{
		const Vec3 n = to_beam.direction(normals[i]);
		body.cuts.push_back({ { 0, 0, l }, n });
		BeadPath path = contour.around();
		if (at_corner)
		{
			// the half of the outline on the side of this facet
			const int side = (dot(beam.x, forwards(angle)) > 0) == (i == 1) ? 1 : -1;
			path = contour.side(side);
			path.points.insert(path.points.begin(), { 0, -side * steel.h / 2 });
			path.points.push_back({ 0, side * steel.h / 2 });
		}
		beads.push_back(prismBead(path, Frame(), Frame{ { 0, 0, l }, cross({ 0, 1, 0 }, -n), { 0, 1, 0 }, -n }, leg(design)));
	}
	PartDef* part = t.a.part(Kind::BEAM, section, "Beam of the platform", "S355", "steel light", { body });
	part->length = std::round(l);
	const int number = put(part, beam);
	weld(design, number, channelAt(angle - (at_corner ? 0.01 : 0)), inverse * beam, beads, contourLength(section));
	if (joint) { weld("fixed beam joint", number, put(jointPlate(t.a), plate), inverse * beam, contourBeads(section, Frame(), leg("fixed beam joint")), contourLength(section)); }
}

// ---- joints --------------------------------------------------------------------------------------------------------
Frame flangeFrame(bool outer, double angle, double inside, bool top)
{
	const double corner = std::floor(angle / FACET + 1e-9) * FACET, below = top ? 0 : -STRINGER_HEIGHT;
	auto at = [&](double w, double from_tips) { return onFacet(w, [&](double c) { return outer ? outerEdge(c) - from_tips : INNER_WEB - STRINGER_WIDTH + from_tips; }, stringerLevel(w) + below); };
	Frame f;
	f.o = at(angle, inside);
	f.x = normalized(at(corner + FACET, inside) - at(corner, inside));
	f.z = normalized(cross(f.x, at(angle, STRINGER_WIDTH) - at(angle, 0)));
	if ((f.z.z > 0) != top) { f.z = -f.z; }
	f.y = cross(f.z, f.x);
	return f;
}

void spliceStringer(Tower& t, bool outer, double angle, In where, const std::vector<Pt>& more_holes)
{
	Author& a = t.a;
	// plate on the web, on the side of the flanges. It follows the slope, its ends are vertical. x leads up the stair at the inner stringer and down at the outer one, z points away from the web
	const Vec3 normal = facetNormal(!outer, angle);
	const double thickness = 10, half = SPLICE_LENGTH / 2, height = SPLICE_HEIGHT / 2;
	const Vec3 middle = onFacet(angle, [&](double at) { return outer ? outerEdge(at) + 10 - STRINGER_WIDTH : INNER_WEB - 10; }, stringerLevel(angle) - STRINGER_HEIGHT / 2);
	const Frame web = outer ? Frame{ middle, cross(UP, normal), UP, normal } : Frame{ middle, cross(normal, UP), UP, -normal };
	const double slope = (outer ? -1 : 1) * facetSlope(!outer, angle);
	std::vector<Vec3> holes;
	std::vector<Pt> bolts;
	for (const Pt& p : SPLICE_BOLTS)
	{
		holes.push_back({ p.x, p.y + slope * p.x, 22 });
		bolts.push_back({ p.x, p.y + slope * p.x });
	}
	for (const Pt& p : more_holes) { holes.push_back({ outer ? -p.x : p.x, p.y, 14 }); }
	a.place(a.plate(Kind::SPLICE_PLATE, "Joint of the stringers", { { -half, -height - slope * half }, { half, -height + slope * half }, { half, height + slope * half }, { -half, height - slope * half } }, thickness, "S355", "steel plate", holes), web, where);
	t.bolts(20, "8.8", 10 + thickness, web.at(0, 0, -10), bolts, where);
	if (!outer) { return; }
	// plates on both flanges, the nuts are inside of the channel
	std::vector<Vec3> flange_holes;
	std::vector<Pt> row;
	for (double x : { 45.0, 110.0, 175.0, 240.0 }) { for (int side : { -1, 1 }) { flange_holes.push_back({ side * x, 0, 22 }); row.push_back({ side * x, 0 }); } }
	PartDef* plate = a.plate(Kind::SPLICE_PLATE, "Joint of the flanges", rect(-270, -45, 270, 45), 15, "S355", "steel plate", flange_holes);
	for (bool top : { true, false })
	{
		const Frame f = flangeFrame(true, angle, 50, top);
		a.place(plate, f, where);
		t.bolts(20, "8.8", 15 + 16 * std::abs(f.z.z), Frame{ f.point({ 0, 0, 15 }), f.x, -f.y, -f.z }, row, where);		// the thickness of the flange is measured vertically
	}
}
