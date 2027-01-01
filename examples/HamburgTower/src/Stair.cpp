// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include <map>
#include <stdexcept>
#include "Stringers.h"

// Spiral stair with 16 flights and 16 landings: two channels U300 as stringers, treads of larch in frames of angles L100x50.
// The stringers come in segments of an eighth of a turn with all their cross beams and brackets, see Stringers.h. Each tread and each landing is one piece that is hung between them with threaded studs.
// The first flight is a wide open stair ("Freitreppe") that starts on the terrace. It is carried by additional stringers on the ground, and its treads are divided there.
// From the third flight on all quarters of the stair are equal, so they share their parts.

namespace
{
	const Vec3 UP = { 0, 0, 1 };
	constexpr double PLANK = 45, BATTEN = 50, ANGLE = 5, TREAD_THICKNESS = PLANK + BATTEN + ANGLE;
	constexpr double GROUND_SLAB = GROUND - 20;	// below the first flight
	constexpr double TIMBER = ANGLE + 3;		// from the back of the angle to the timber
	constexpr double GAP = 18;					// between the web of a stringer and the angles: there are the heads of the bolts in the joints of the stringers
	constexpr double BEHIND = 25;				// the rear edge of a tread reaches below the next one
	constexpr double STEP = (90 - 2 * LANDING) / (RISERS - 1);		// degrees
	constexpr double BOX_HEIGHT = 160, BOX_WIDTH = 80, BOX_WALL = 6, BOX_TOP = -STRINGER_HEIGHT;		// stringers of the open stair, below the level of the stringers
	const std::vector<double> GROUND_STRINGERS = { 5160, 7650, 10150, 12450 };
	const char* const POST = "SHS60x5";

	double innerWeb(double) { return INNER_WEB; }
	double outerWeb(double angle) { return stairEdge(angle) - STRINGER_WIDTH; }
	// back of the angles that carry the treads
	double innerLimit(double angle) { return facetRadius(angle, innerWeb) + GAP; }
	double outerLimit(double angle) { return facetRadius(angle, outerWeb) - GAP; }
	Pt flat(const Vec3& p) { return { p.x, p.y }; }
	// Point that is 'shift' further on the stair, at the limit there
	Vec3 along(double angle, double shift, const Radius& limit)
	{
		const double further = angle + std::atan2(shift, limit(angle)) * 180 / PI;
		return onCircle(further, limit(further));
	}
	bool isJoint(bool outer, double angle)
	{
		const std::vector<double>& joints = stringerJoints(outer);
		return std::any_of(joints.begin(), joints.end(), [&](double joint) { return std::abs(joint - angle) < 0.1; });
	}

	// The first flight is wider than usual. Below it there are more stringers, each of them ends with the last tread that is wide enough for it
	double groundStringerEnd(double radius)
	{
		if (radius < 6000) { return 90 + LANDING; }
		double end = LANDING;
		for (int i = 1; i < RISERS && radius < stairEdge(LANDING + i * STEP) - 600; ++i) { end = LANDING + i * STEP; }
		return end;
	}
	// Beside the landings the slope is a bit steeper in the first facet, see stringerLevel(). A plate that is as long as this must not lie across this corner
	double besideCorner(int corner, double degrees) { return corner * FACET + (corner % 8 == 2 ? degrees : corner % 8 == 6 ? -degrees : 0); }
	std::vector<double> groundStringers(double angle)
	{
		std::vector<double> radii;
		for (double r : GROUND_STRINGERS)
		{
			if (angle < groundStringerEnd(r) + 0.01) { radii.push_back(r); }
		}
		return radii;
	}

	// Outer side of the plate that carries the treads on the outermost of these stringers, at a cross beam. z points outwards
	double outermostGroundStringer(double angle) { return groundStringers(LANDING + std::ceil((angle - LANDING) / STEP) * STEP).back(); }
	Frame crossBeamEnd(double angle)
	{
		const double radius = outermostGroundStringer(angle), corner = std::floor(angle / FACET) * FACET;
		const Vec3 normal = normalized(cross(UP, onCircle(corner + FACET, radius) - onCircle(corner, radius))), e = outwards(angle);
		const Vec3 at = onCircle(angle, facetRadius(angle, [&](double) { return radius; }), stringerLevel(angle) + crossBeamAxis(angle));
		return { at + e * (5 / dot(e, normal)), cross(UP, normal), UP, normal };
	}

	// Threaded stud on the back of an angle. z leads through the web of the stringer
	struct Stud
	{
		Frame frame;
		double gap = 0, skew = 0;
		bool splice = false;	// it also passes through the plate of a joint
		int facet = 0;
		Pt hole;				// there
	};

	class Stair
	{
	public:
		explicit Stair(Tower& tower) : t(tower), a(tower.a) {}
		void build();

	private:
		// The parts are made for the quarters 0, 1 and 2 and placed in all quarters. At the end of the stair there are different ones
		static Frame quarter(int k) { return frameAt(0, 0, STOREY * k).turned(-90 * k); }
		Body extrude(const Polygon& outline, double z, double depth, int k, const std::string& style = "")
		{
			const Frame f = quarter(k).inverse();
			Polygon p;
			for (const Pt& q : outline) { p.push_back(flat(f.point({ q.x, q.y, 0 }))); }
			return a.extrude(a.polygon(p), frameAt(0, 0, z - STOREY * k), depth, style);
		}
		std::vector<Stud> studs(bool outer, const Vec3& p, const Vec3& q, double level, double around) const;
		void angle(Assembly& piece, bool outer, const Vec3& p, const Vec3& q, double level, double around, int k);
		std::vector<Assembly> tread(int k, int i);
		std::vector<Assembly> landing(int k);
		void stringers(const Element& stair);
		// post with a plate at its foot, up to the xy plane of 'top'. z of this plane points down
		int post(Workpiece& piece, const Frame& foot, const Frame& top, const std::vector<Vec3>& foot_holes);
		void supportStringer(const Element& stair, bool outer, double angle, double floor);
		void groundStringer(const Element& stair, double radius);
		void openStair(const Element& stair);

		Tower& t;
		Author& a;
		std::map<std::pair<bool, int>, std::vector<Pt> > holes;		// in the plates of the joints, for each facet
	};

	// ---- treads and landings -------------------------------------------------------------------------------------------
	std::vector<Stud> Stair::studs(bool outer, const Vec3& p, const Vec3& q, double level, double around) const
	{
		const double l = std::hypot(q.x - p.x, q.y - p.y);
		const Vec3 d = { (q.x - p.x) / l, (q.y - p.y) / l, 0 }, back = cross(UP, d);
		auto free = [&](double s, double height, bool through, Stud& stud)
		{
			const Vec3 at = Vec3{ p.x, p.y, level - TREAD_THICKNESS + height } + d * s;
			double walked = walkedAngle(at);
			walked += 360 * std::round((around - walked) / 360);
			const int corner = static_cast<int>(std::floor(walked / FACET + 1e-9));
			const Radius web = outer ? Radius(outerWeb) : Radius(innerWeb);
			const Vec3 from = onCircle(corner * FACET, web(corner * FACET)), to = onCircle((corner + 1) * FACET, web((corner + 1) * FACET)), e = normalized(to - from), out = cross(UP, e);
			const double facet = length(to - from), x = dot(at - from, e), z = at.z - stringerLevel((corner + x / facet) * FACET);
			if (z > -33 || z < -250) { return false; }		// at the flanges
			const int nearest = x < facet / 2 ? corner : corner + 1;
			// at the corners there are stiffeners, or the plates of the brackets at the columns
			if (std::min(x, facet - x) < (!outer && nearest % 4 == 0 ? 57 : 27)) { return false; }
			const Vec3 through_web = outer ? out : -out;
			stud.frame = frameZX(at, through_web, UP);
			stud.gap = dot(from - at, through_web);
			stud.skew = std::acos(std::min(1.0, std::abs(dot(back, through_web))));
			stud.facet = corner;
			if (!isJoint(outer, (corner + 0.5) * FACET)) { return true; }
			// the plate follows the slope
			const double slope = (stringerLevel((corner + 1) * FACET) - stringerLevel(corner * FACET)) / facet, y = z + STRINGER_HEIGHT / 2;
			const Pt hole = { x - facet / 2, y + slope * (x - facet / 2) };
			if (std::abs(hole.x) > SPLICE_LENGTH / 2 + 14 || std::abs(y) > SPLICE_HEIGHT / 2 + 14) { return true; }
			if (!through || std::abs(hole.x) > SPLICE_LENGTH / 2 - 16 || std::abs(y) > SPLICE_HEIGHT / 2 - 16) { return false; }
			stud.splice = true;
			stud.hole = hole;
			return std::none_of(SPLICE_BOLTS.begin(), SPLICE_BOLTS.end(), [&](const Pt& bolt) { return std::hypot(bolt.x - hole.x, bolt.y - y) < 34; });
		};
		// two of them, as far from each other as possible. If there is no space beside the plate of a joint, they pass through it
		std::vector<Stud> best;
		for (bool through : { false, true })
		{
			std::vector<Stud> found;
			for (double s = 24; s <= l - 24; s += 4)
			{
				for (double height = 20; height <= 84; height += 8)
				{
					Stud stud;
					if (free(s, height, through, stud)) { found.push_back(stud); break; }
				}
			}
			if (found.empty()) { continue; }
			best = { found.front() };
			if (length(found.back().frame.o - found.front().frame.o) > 90)
			{
				best.push_back(found.back());
				break;
			}
		}
		if (best.empty()) { throw std::runtime_error("There is no space for the studs of a tread"); }
		return best;
	}

	// Angle L100x50 below a tread or a landing, along the web of a stringer. The tread is on the right side of the way from p to q
	void Stair::angle(Assembly& piece, bool outer, const Vec3& p, const Vec3& q, double level, double around, int k)
	{
		const Vec3 d = normalized(Vec3{ q.x - p.x, q.y - p.y, 0 });
		const double l = std::hypot(q.x - p.x, q.y - p.y);
		const Frame inverse = quarter(k).inverse();
		PartDef* part = a.part(Kind::MEMBER, "L100x50x5", "Angle below a tread", "S355", "steel plate",
			{ a.extrude(a.polygon({ { 0, 0 }, { 50, 0 }, { 50, ANGLE }, { ANGLE, ANGLE }, { ANGLE, TREAD_THICKNESS }, { 0, TREAD_THICKNESS } }), Frame(), l - 12) });
		part->length = std::round(l - 12);
		piece.add(part, inverse * Frame{ { p.x, p.y, level - TREAD_THICKNESS }, cross(d, UP), UP, -d }.at(0, 0, 6 - l));
		for (const Stud& s : studs(outer, p, q, level, around))
		{
			const double steel = s.splice ? 20 : 10, gap = std::round(s.gap * 10) / 10 - 0.1, start = 6 * std::tan(s.skew), packer = 13 * std::tan(s.skew) + 0.1, end = gap + 0.1 + steel;
			std::vector<Body> bodies = { a.extrude(a.circle(12), frameAt(0, 0, start), end + 17 - start), a.extrude(a.ring(24, 13), frameAt(0, 0, end), 2.5), a.extrude(a.polygon(regularPolygon(18 / std::sqrt(3.0), 6), {}, { { 0, 0, 12 } }), frameAt(0, 0, end + 2.5), 10.8) };
			if (gap > packer + 1) { bodies.push_back(a.extrude(a.ring(26, 13), frameAt(0, 0, packer), gap - packer)); }
			PartDef* stud = a.part(Kind::BOLT, "M12x" + std::to_string(static_cast<int>(std::round(end + 17))) + " stud", "Threaded stud with packer and nut. It is welded to the angle with drawn arc (EN ISO 14555)", "8.8", "bolt", bodies);
			stud->diameter = 12;
			stud->length = std::round(end + 17);
			stud->clash = Clash::IN_STEEL;
			piece.add(stud, inverse * s.frame);
			if (s.splice) { holes[{ outer, s.facet }].push_back(s.hole); }
		}
	}

	std::vector<Assembly> Stair::tread(int k, int i)
	{
		const double from = 90 * k + LANDING + i * STEP, to = from + STEP, middle = from + STEP / 2, level = STOREY * k + (i + 1) * RISER;
		// beside the last tread there is the edge of the platform with its hull
		const bool shortened = k == QUARTERS - 1 && i == RISERS - 2;
		auto inner = [&](double angle) { return shortened ? facetRadius(angle + 360, [&](double at) { return hullRadius(at, level); }) + 25 : innerLimit(angle) + TIMBER; };
		auto outer = [&](double angle) { return outerLimit(angle) - TIMBER; };
		const Vec3 behind = forwards(to) * BEHIND;
		const std::vector<double> ground = k == 0 ? groundStringers(to) : std::vector<double>();

		// the treads of the first flight are divided above the stringers on the ground
		std::vector<Assembly> pieces;
		for (size_t part = 0; part <= ground.size(); ++part)
		{
			const bool first = part == 0, last = part == ground.size();
			Assembly piece = { k == 0 ? "Part of a tread" : "Tread", "TR" };
			std::vector<Body> bodies;
			const Pt inner0 = flat(onCircle(from, first ? inner(from) : ground[part - 1] + 2)), outer0 = flat(onCircle(from, last ? outer(from) : ground[part] - 2));
			const Pt inner1 = first ? flat(along(to, BEHIND, inner)) : flat(onCircle(to, ground[part - 1] + 2) + behind), outer1 = last ? flat(along(to, BEHIND, outer)) : flat(onCircle(to, ground[part] - 2) + behind);
			if (k > 1)
			{
				for (int half : { 0, 1 })
				{
					auto gap = [&](const Pt& p, const Pt& q) { return 0.5 + (half ? 3 : -3) / std::hypot(p.x - q.x, p.y - q.y); };
					bodies.push_back(extrude({ mix(inner0, inner1, half), mix(outer0, outer1, half), mix(outer0, outer1, gap(outer0, outer1)), mix(inner0, inner1, gap(inner0, inner1)) }, level - PLANK, PLANK, k));
				}
			}
			else
			{
				for (const Polygon& board : boards({ inner0, outer0, outer1, inner1 }, {}, 180 - middle, 140, 6)) { bodies.push_back(extrude(board, level - PLANK, PLANK, k)); }
			}
			// battens across the planks: at both ends and between them
			const double begin = first ? std::max(inner(from), inner(to)) + BATTEN / 2 + 5 : ground[part - 1] + BATTEN / 2 + 6;
			const double end = last ? std::min(outer(from), length(along(to, BEHIND, outer))) - BATTEN / 2 - 8 : ground[part] - BATTEN / 2 - 6;
			const int parts = static_cast<int>(std::ceil((end - begin) / 1000));
			const Profile* batten = a.rectangle(BATTEN, BATTEN);
			for (int j = 0; j <= parts; ++j)
			{
				const double radius = mix(begin, end, j / static_cast<double>(parts));
				const Vec3 p = onCircle(from, radius, level - PLANK - BATTEN / 2), q = onCircle(to, radius, p.z) + behind, d = normalized(q - p);
				bodies.push_back(a.extrude(batten, quarter(k).inverse() * frameZY(p + d * 12, d, UP), length(q - p) - 24, "batten"));
			}
			PartDef* wood = a.part(Kind::MEMBER, "Tread", "Larch planks on battens", "Larch", "larch", bodies);
			wood->length = std::round(end - begin + BATTEN);
			piece.add(wood, Frame());
			if (first && !shortened) { angle(piece, false, along(to, BEHIND, innerLimit), onCircle(from, innerLimit(from)), level, middle, k); }
			if (last) { angle(piece, true, onCircle(from, outerLimit(from)), along(to, BEHIND, outerLimit), level, middle, k); }
			pieces.push_back(piece);
		}
		return pieces;
	}

	std::vector<Assembly> Stair::landing(int k)
	{
		// the landing at the end of the flight. The first one is divided above the stringer on the ground
		const double centre = 90 * (k + 1), from = centre - LANDING, to = centre + LANDING, level = STOREY * (k + 1), c = std::cos(LANDING * PI / 180);
		std::vector<double> limits = { 0, 0 };
		if (k == 0) { limits.insert(limits.begin() + 1, GROUND_STRINGERS[0]); }
		std::vector<Assembly> pieces;
		for (size_t part = 0; part + 1 < limits.size(); ++part)
		{
			const bool first = part == 0, last = part + 2 == limits.size();
			Assembly piece = { k == 0 ? "Part of a landing" : "Landing", "LD" };
			auto inside = [&](double angle) { return first ? innerLimit(angle) + TIMBER : (limits[part] + 2) / (angle == centre ? 1 : c); };
			auto outside = [&](double angle) { return last ? outerLimit(angle) - TIMBER : (limits[part + 1] - 2) / (angle == centre ? 1 : c); };
			Polygon outline;
			for (double angle : { from, centre, to }) { outline.push_back(flat(onCircle(angle, outside(angle)))); }
			for (double angle : { to, centre, from }) { outline.push_back(flat(onCircle(angle, inside(angle)))); }
			std::vector<Body> bodies;
			for (const Polygon& board : boards(outline, {}, 180 - centre, 140, 6)) { bodies.push_back(extrude(board, level - PLANK, PLANK, k)); }
			const double begin = inside(from) * (first ? 1 : c) + BATTEN / 2 + 5, end = std::min(outside(from), outside(to)) * c - BATTEN / 2 - (last ? 10 : 5);
			const int number = static_cast<int>(std::ceil((end - begin) / 950)) + 1;
			for (int b = 0; b < number; ++b)
			{
				const double r = begin + (end - begin) * b / (number - 1), half = r * std::tan(LANDING * PI / 180) - 20;
				const Vec3 middle = onCircle(centre, r, level - PLANK - BATTEN / 2), d = forwards(centre);
				bodies.push_back(a.extrude(a.rectangle(BATTEN, BATTEN), quarter(k).inverse() * frameZY(middle - d * half, d, UP), 2 * half, "batten"));
			}
			PartDef* wood = a.part(Kind::LANDING, "Landing", "Larch planks on battens", "Larch", "larch", bodies);
			wood->width = PLANK + BATTEN;
			piece.add(wood, Frame());
			for (double side : { from, centre })
			{
				if (first) { angle(piece, false, onCircle(side + LANDING, innerLimit(side + LANDING)), onCircle(side, innerLimit(side)), level, side + LANDING / 2, k); }
				if (last) { angle(piece, true, onCircle(side, outerLimit(side)), onCircle(side + LANDING, outerLimit(side + LANDING)), level, side + LANDING / 2, k); }
			}
			pieces.push_back(piece);
		}
		return pieces;
	}

	// ---- stringers -----------------------------------------------------------------------------------------------------
	void Stair::stringers(const Element& stair)
	{
		constexpr double GAP_AT_FIN = 15;
		for (bool outer : { false, true })
		{
			std::vector<double> ends = { outer ? LANDING : 17.25 };
			for (double joint : stringerJoints(outer)) { if (joint < TURN + 2 * FACET) { ends.push_back(joint); } }
			if (!outer) { ends.push_back(TURN + LANDING); }
			std::map<int, StringerSegment> regular;
			for (size_t i = 0; i + 1 < ends.size(); ++i)
			{
				const double from = ends[i], to = ends[i + 1];
				const int k = static_cast<int>(from / 90), key = from > 180 && to < TURN ? static_cast<int>(std::round((from - 90 * k) * 100)) : -static_cast<int>(i) - 1;
				auto known = regular.find(key);
				if (known == regular.end())
				{
					StringerSegment piece(t, outer ? StringerSegment::OUTER : StringerSegment::INNER, from, to, quarter(k));
					for (int corner = 2; corner * FACET < to; ++corner)
					{
						if (!piece.contains(corner * FACET)) { continue; }
						const double beam = crossBeamAngle(corner);
						if (outer)
						{
							piece.rimBracket(corner * FACET);
							// in the first flight they reach to the plates on the outermost stringer on the ground
							if (corner < 7) { piece.crossBeam(beam, crossBeamEnd(beam)); }
							else { piece.crossBeam(beam, facetRadius(beam, innerWeb) + GAP_AT_FIN); }
						}
						else if (corner >= 7) { piece.crossBeamFin(beam); }
					}
					known = regular.emplace(key, piece).first;
				}
				known->second.place(quarter(k), stair);
				if (i > 0)
				{
					const int facet = static_cast<int>(from / FACET), model = facet / 8 > 2 ? 16 + facet % 8 : facet;
					const auto more = holes.find({ outer, model });
					spliceStringer(t, outer, from, stair, more == holes.end() ? std::vector<Pt>() : more->second);
				}
			}
		}
		const auto more = holes.find({ true, 17 });
		spliceStringer(t, true, TURN + 1.5 * FACET, stair, more == holes.end() ? std::vector<Pt>() : more->second);
		for (int corner = 7; corner * FACET < TURN + LANDING + 1; ++corner) { crossBeamBolts(t, crossBeamAngle(corner), stair); }
	}

	// ---- open stair ----------------------------------------------------------------------------------------------------
	int Stair::post(Workpiece& piece, const Frame& foot, const Frame& top, const std::vector<Vec3>& foot_holes)
	{
		constexpr double THICKNESS = 12;
		double x = 38, y = 38;
		for (const Vec3& hole : foot_holes)
		{
			x = std::max(x, std::abs(hole.x) + 25);
			y = std::max(y, std::abs(hole.y) + 25);
		}
		const Frame lower = foot.at(0, 0, THICKNESS);
		const Vec3 normal = foot.inverse().direction(-top.z);
		const double height = dot(top.o - foot.o, top.z) / dot(foot.z, top.z);
		const int plate = piece.add(a.plate(Kind::BASE_PLATE, "Foot of the post", rect(-x, -y, x, y), THICKNESS, "S355", "steel plate", foot_holes), foot);
		const int steel = piece.add(cutMember(a, Kind::COLUMN, "Post below the open stair", POST, height - THICKNESS, { 0, 0, -1 }, normal), lower);
		const Polygon outline = hollowPath(60, 60, 5).points;
		piece.weld("ground post", steel, plate, lower, std::vector<Mesh>{ prismBead(outline, Frame(), Frame(), piece.leg("ground post")) }, 240);
		return steel;
	}

	void Stair::supportStringer(const Element& stair, bool outer, double angle, double floor)
	{
		// short post with a plate below the flanges of a stringer
		constexpr double CAP = 10;
		constexpr double GAP = 1.5;		// the flange is not quite plane
		const Frame flange = flangeFrame(outer, angle, outer ? 50 : 32, false).at(0, 0, GAP);
		const Vec3 up_stair = normalized(Vec3{ flange.x.x, flange.x.y, 0 });
		const Frame foot = { { flange.o.x, flange.o.y, floor }, cross(up_stair, UP), up_stair, UP }, inverse = foot.inverse();
		const std::vector<Vec3> foot_holes = outer ? std::vector<Vec3>{ { -58, -58, 14 }, { 58, -58, 14 }, { 58, 58, 14 }, { -58, 58, 14 } } : std::vector<Vec3>{ { 0, -58, 14 }, { 0, 58, 14 } };
		Workpiece piece(t, "Post of a stringer", "OP");
		const Frame cap = inverse * flange, top = cap.at(0, 0, CAP);
		const int steel = post(piece, Frame(), top, foot_holes);
		const int plate = piece.add(a.plate(Kind::CLEAT, "Head of the post", rect(-84, -38, 84, 38), CAP, "S355", "steel plate", { { -62, 0, 14 }, { 62, 0, 14 } }), cap);
		piece.weld("ground post", steel, plate, Frame(), std::vector<Mesh>{ prismBead(hollowPath(60, 60, 5).points, Frame(), top, piece.leg("ground post")) }, 240);
		piece.place(foot, stair);
		t.bolts(12, "8.8", CAP + GAP + 16 * std::abs(flange.z.z), Frame{ flange.point({ 0, 0, CAP }), flange.x, -flange.y, -flange.z }, { { -62, 0 }, { 62, 0 } }, stair);
		if (!outer)
		{
			// tapped holes in the levelling ring
			PartDef* screw = a.part(Kind::BOLT, "M12x35 8.8", "Screw in a tapped hole", "8.8", "bolt", { a.extrude(a.polygon(regularPolygon(18 / std::sqrt(3.0), 6)), frameAt(0, 0, 14.5), 7.5), a.extrude(a.ring(24, 13), frameAt(0, 0, 12), 2.5), a.extrude(a.circle(12), frameAt(0, 0, -20), 34.5) });
			screw->diameter = 12;
			screw->length = 35;
			screw->clash = Clash::NONE;
			for (const Vec3& p : foot_holes) { a.place(screw, foot.at(p.x, p.y, 0), stair); }
			return;
		}
		for (const Vec3& p : foot_holes) { a.place(a.anchor(12, "8.8", 110, 0, 12), foot.at(p.x, p.y, 0), stair); }
	}

	void Stair::groundStringer(const Element& stair, double radius)
	{
		constexpr double END_PLATE = 12, FLAT = 8;
		const double begin = LANDING + 0.2, end = groundStringerEnd(radius), run = radius * PI / 180;		// mm for each degree
		// joints between two treads, below their gap
		std::vector<double> ends = { begin };
		const int parts = static_cast<int>(std::ceil((end - begin) * run / 4000));
		for (int i = 1; i < parts; ++i) { ends.push_back(LANDING + std::round((end - begin) * i / parts / STEP) * STEP); }
		ends.push_back(end);
		auto constant = [&](double) { return radius; };
		// horizontal normal of a facet, away from the axis, and the slope there
		auto normal = [&](double angle) { const double corner = std::floor(angle / FACET + 1e-9) * FACET; return normalized(cross(UP, onCircle(corner + FACET, radius) - onCircle(corner, radius))); };
		auto slope = [&](double angle) { const double corner = std::floor(angle / FACET + 1e-9) * FACET; return (stringerLevel(corner + FACET) - stringerLevel(corner)) / length(onCircle(corner + FACET, radius) - onCircle(corner, radius)); };

		for (size_t i = 0; i + 1 < ends.size(); ++i)
		{
			const double from = ends[i], to = ends[i + 1];
			const bool joint_before = i > 0, joint_after = i + 2 < ends.size();
			Workpiece piece(t, "Stringer of the open stair", "GS");
			// rings of the hollow section, at the corners they lie in the plane of the mitre
			std::vector<std::vector<Vec3> > outer, inner;
			std::vector<double> angles = facetAngles(from, to);
			for (size_t j = 0; j < angles.size(); ++j)
			{
				const bool corner = j > 0 && j + 1 < angles.size();
				double angle = angles[j];
				if (j == 0 && joint_before) { angle += END_PLATE / run; }
				if (j + 1 == angles.size() && joint_after) { angle -= END_PLATE / run; }
				const Vec3 n = corner ? outwards(angle) * (1 / std::cos(FACET / 2 * PI / 180)) : normal(j == 0 ? from + 0.01 : to - 0.01), at = onFacet(angle, constant, stringerLevel(angle) + BOX_TOP - BOX_HEIGHT / 2);
				for (int side : { 0, 1 })
				{
					std::vector<Vec3> ring;
					for (const Pt& p : hollowPath(BOX_HEIGHT - 2 * side * BOX_WALL, BOX_WIDTH - 2 * side * BOX_WALL, side ? 2 : 6).points) { ring.push_back(at + n * p.x + UP * p.y); }
					(side ? inner : outer).push_back(ring);
				}
			}
			const MitredSection box = mitredTube(BOX_WALL, outer, inner);
			std::vector<int> boxes;
			for (size_t j = 0; j < box.pieces.size(); ++j)
			{
				PartDef* part = a.part(Kind::STRINGER, "RHS160x80x6", "Stringer below the open stair", "S355", "steel light", { a.mesh(box.pieces[j]) });
				part->length = std::round(box.lengths[j]);
				boxes.push_back(piece.add(part));
				if (j > 0) { piece.weld("ground stringer", boxes[j - 1], boxes[j], Frame(), std::vector<Mesh>{ box.welds[j - 1] }, 2 * (BOX_HEIGHT + BOX_WIDTH)); }
			}
			auto boxAt = [&](double angle) { size_t j = 0; while (j + 2 < angles.size() && angles[j + 1] <= angle + 1e-6) { ++j; } return boxes[j]; };

			// end plates at the joints
			const std::vector<Pt> bolts = { { -66, -55 }, { 66, -55 }, { 66, 55 }, { -66, 55 } };
			PartDef* end_plate = a.plate(Kind::FLANGE_PLATE, "Joint of the stringer", rect(-95, -88, 95, 88), END_PLATE, "S355", "steel plate", { { -66, -55, 18 }, { 66, -55, 18 }, { 66, 55, 18 }, { -66, 55, 18 } });
			for (bool after : { false, true })
			{
				if (!(after ? joint_after : joint_before)) { continue; }
				const double angle = after ? to : from, inside = after ? to - 0.01 : from + 0.01, s = slope(inside), norm = std::hypot(1, s), leg = piece.leg("ground joint");
				const Vec3 n = normal(inside), forward = cross(n, UP) * (dot(cross(n, UP), forwards(angle)) > 0 ? 1.0 : -1.0), into = after ? -forward : forward;
				// z leads from the joint into this piece
				const Frame f = { onFacet(angle, constant, stringerLevel(angle) + BOX_TOP - BOX_HEIGHT / 2), cross(UP, into), UP, into };
				const int plate = piece.add(end_plate, f);
				piece.weld("ground joint", boxAt(inside), plate, f.at(0, (after ? -s : s) * END_PLATE, END_PLATE), std::vector<Mesh>{ bead(Frame(), hollowPath(BOX_HEIGHT, BOX_WIDTH, 6), leg, leg, { 0, (after ? -s : s) / norm, 1 / norm }) }, 2 * (BOX_HEIGHT + BOX_WIDTH));
				if (after) { t.bolts(16, "8.8", 2 * END_PLATE, Frame{ f.point({ 0, 0, END_PLATE }), f.x, -f.y, -f.z }, bolts, stair); }
			}

			// plates that carry the treads and the first landing
			struct Carrier
			{
				double from, to, level;
			};
			std::vector<Carrier> carriers;
			const double margin = 25 / run;
			for (int step = 0; step < RISERS - 1; ++step) { carriers.push_back({ LANDING + step * STEP + margin, LANDING + (step + 1) * STEP - margin, (step + 1) * RISER }); }
			if (end > 90)
			{
				// between the cross beams that pass here
				const double half = 65 / run;
				const std::vector<double> beams = { crossBeamAngle(7), crossBeamAngle(8), crossBeamAngle(9) };
				carriers.push_back({ beams[0] + half, beams[1] - half, STOREY });
				carriers.push_back({ beams[1] + half, beams[2] - half, STOREY });
			}
			for (const Carrier& carrier : carriers)
			{
				if (carrier.from < from || carrier.to > to) { continue; }
				// at a corner the plate is divided
				const std::vector<double> parts_of_it = facetAngles(carrier.from, carrier.to);
				for (size_t j = 0; j + 1 < parts_of_it.size(); ++j)
				{
					const double a0 = parts_of_it[j] + (j > 0 ? 12 / run : 0), a1 = parts_of_it[j + 1] - (j + 2 < parts_of_it.size() ? 12 / run : 0);
					if ((a1 - a0) * run < 60) { continue; }
					const Vec3 p = onFacet(a0, constant, stringerLevel(a0) + BOX_TOP), q = onFacet(a1, constant, stringerLevel(a1) + BOX_TOP), d = normalized(Vec3{ q.x - p.x, q.y - p.y, 0 }), side = cross(d, UP);
					const double l = std::hypot(q.x - p.x, q.y - p.y), top = carrier.level - PLANK - BATTEN - FLAT, leg = piece.leg("ground plate");
					const Frame f = { { p.x, p.y, p.z }, d, UP, side };
					// holes for the end plate of a cross beam of the first flight
					std::vector<Vec3> plate_holes;
					for (int corner = 2; corner < 7; ++corner)
					{
						const double beam = crossBeamAngle(corner);
						if (beam > a0 && beam < a1 && outermostGroundStringer(beam) == radius)
						{
							const Frame beam_end = crossBeamEnd(beam);
							const Vec3 at = f.inverse().point(beam_end.o);
							for (const Pt& hole : CROSS_BEAM_END) { plate_holes.push_back({ at.x + hole.x, at.y, 14 }); }
							t.bolts(12, "8.8", 20, Frame{ beam_end.point({ 0, 0, 10 }), -beam_end.x, beam_end.y, -beam_end.z }, CROSS_BEAM_END, stair);
						}
					}
					PartDef* web = a.plate(Kind::CLEAT, "Plate that carries a tread", { { 0, 0 }, { l, q.z - p.z }, { l, top - p.z }, { 0, top - p.z } }, 10, "S355", "steel plate", plate_holes);
					PartDef* flange = a.plate(Kind::CLEAT, "Support of the treads", rect(0, -50, l, 50), FLAT, "S355", "steel plate");
					const int plate = piece.add(web, f.at(0, 0, -5)), upper = piece.add(flange, Frame{ { p.x, p.y, top }, d, cross(UP, d), UP });
					const Vec3 box_normal = normalized(cross(side, normalized(q - p)));
					piece.weld("ground plate", plate, boxAt((a0 + a1) / 2), f, plateBeads({ 1, 0, 0 }, { l - 1, (q.z - p.z) * (l - 1) / l, 0 }, { 0, 0, 1 }, 10, f.inverse().direction(box_normal.z > 0 ? box_normal : -box_normal), leg), 2 * l);
					piece.weld("ground plate", plate, upper, f, plateBeads({ 1, top - p.z, 0 }, { l - 1, top - p.z, 0 }, { 0, 0, 1 }, 10, { 0, -1, 0 }, leg), 2 * l);
				}
			}

			// posts, welded to the stringer. Its foot must stay clear of the raking posts and of the hull
			std::vector<double> posts = { begin + 45 / run };
			for (int corner = 2; corner * FACET < end; corner += radius > 7000 ? 1 : 2) { posts.push_back(besideCorner(corner, 50 / run)); }
			for (double angle : posts)
			{
				if (angle < from || angle > to || radius > hullFoot(angle).x - 500) { continue; }
				// lower side of the hollow section there
				const double corner = std::floor(angle / FACET + 1e-9) * FACET, below = BOX_TOP - BOX_HEIGHT;
				const Vec3 along = normalized(onCircle(corner + FACET, radius, stringerLevel(corner + FACET)) - onCircle(corner, radius, stringerLevel(corner))), up_stair = normalized(Vec3{ along.x, along.y, 0 }), side = cross(up_stair, UP);
				const Vec3 base = onFacet(angle, constant, GROUND_SLAB);
				const Frame foot = { base, side, up_stair, UP }, down = { { base.x, base.y, stringerLevel(angle) + below }, along, side, cross(along, side) };
				const std::vector<Vec3> foot_holes = { { -58, -58, 14 }, { 58, -58, 14 }, { 58, 58, 14 }, { -58, 58, 14 } };
				const int steel = post(piece, foot, down, foot_holes);
				piece.weld("ground post", steel, boxAt(angle), foot, std::vector<Mesh>{ prismBead(hollowPath(60, 60, 5).points, Frame(), foot.inverse() * down, piece.leg("ground post")) }, 240);
				for (const Vec3& p : foot_holes) { a.place(a.anchor(12, "8.8", 110, 0, 12), foot.at(p.x, p.y, 0), stair); }
			}
			piece.place(Frame(), stair);
		}
	}

	void Stair::openStair(const Element& stair)
	{
		// slab on the ground
		Polygon outline;
		for (double angle = LANDING; angle < 147; angle += FACET) { outline.push_back(flat(onCircle(angle, hullFoot(angle).x - 60))); }
		for (double angle = 146.25; angle > LANDING - 1; angle -= FACET) { outline.push_back(flat(onCircle(angle, 3350))); }
		a.place(a.part(Kind::RAFT, "Slab below the open stair", "Reinforced concrete", "C30/37", "concrete slab", { a.extrude(a.polygon(outline), frameAt(0, 0, GROUND_SLAB - 250), 250) }), Frame(), t.foundation);

		for (double radius : GROUND_STRINGERS) { groundStringer(stair, radius); }
		// the beams below the first landing rest on the stringer
		const double under = crossBeamAxis(90) - 50;
		for (int corner : { 7, 8, 9 })
		{
			const double angle = crossBeamAngle(corner);
			a.place(a.plate(Kind::CLEAT, "Packer", rect(-38, -40, 38, 40), under - BOX_TOP, "S355", "steel plate"), frameZX(onCircle(angle, GROUND_STRINGERS[0], stringerLevel(angle) + BOX_TOP), UP, outwards(angle)), stair);
		}
		// where the stringers begin
		supportStringer(stair, true, LANDING + 0.36, GROUND_SLAB);
		supportStringer(stair, false, 2 * FACET + 2.1, 0);

		// raking posts along the hull below the outer stringer, as the struts further up
		const Slot top = { 70 };
		for (int corner = 2; corner < 11; corner += 2)
		{
			const double shift = 110 / stairEdge(corner * FACET) * 180 / PI, angle = corner * FACET + (corner % 8 == 6 ? -shift : shift);
			constexpr double PLATE = 20;
			// at a right angle to the facet
			const Frame flange = flangeFrame(true, angle, STRINGER_WIDTH / 2, false);
			const Vec3 out = normalized(cross(UP, Vec3{ flange.x.x, flange.x.y, 0 })), side = cross(out, UP), to = flange.o - UP * 55, foot_line = onCircle(angle, hullFoot(angle).x - 280);
			const Vec3 from = Vec3{ to.x, to.y, GROUND_SLAB + PLATE } - out * dot(to - foot_line, out);
			const double slope = std::atan2(to.z - from.z, dot(to - from, out));
			const Slot slot = { std::ceil((25 + 50 * std::cos(slope)) / std::sin(slope) / 5) * 5 };
			Workpiece piece(t, "Foot of the raking post", "RF");
			std::vector<Vec3> foot_holes;
			for (int x : { -1, 1 }) { for (int y : { -1, 1 }) { foot_holes.push_back({ x * 80.0, y * 60.0, 18 }); } }
			const int plate = piece.add(a.plate(Kind::BASE_PLATE, "Foot of the raking post", rect(-110, -90, 110, 90), PLATE, "S355", "steel plate", foot_holes), frameAt(0, 0, -PLATE));
			const auto [low, high] = plateEnd(slope, slot.plate());
			const Frame gusset = { {}, { 1, 0, 0 }, UP, { 0, -1, 0 } };
			const int fin = piece.add(a.plate(Kind::GUSSET, "Foot of the raking post", { { -50, 0 }, { 50, 0 }, low, high }, GUSSET_THICKNESS, "S355", "steel plate", { slot.hole(slope, 0), slot.hole(slope, 1) }), gusset.at(0, 0, -GUSSET_THICKNESS / 2));
			piece.weld("strut foot", fin, plate, Frame(), plateBeads({ -50, 0, 0 }, { 50, 0, 0 }, { 0, 1, 0 }, GUSSET_THICKNESS, UP, piece.leg("strut foot")), 200);
			const Frame foot = { from, out, cross(UP, out), UP };
			piece.place(foot, stair);
			for (const Vec3& p : foot_holes) { a.place(a.anchor(16, "8.8", 160, 0, PLATE), foot.at(p.x, p.y, -PLATE), stair); }
			slottedTube(t, { Kind::STRUT, "Raking post of the open stair", "RP", "CHS100x10", "strut" }, from, to, side, slot, top, stair);
			strutHead(t, to, out, slope, top, flange.x, -flange.z, stair);
		}
	}

	void Stair::build()
	{
		const Element stair = a.group(t.spiral_stair, "Spiral stair", "From the terrace to the platform, 288 risers", Frame(), t.level[0], {
			{ "Pset_StairCommon", "NumberOfRiser", Property::COUNT, QUARTERS * RISERS }, { "Pset_StairCommon", "NumberOfTreads", Property::COUNT, QUARTERS * (RISERS - 1) },
			{ "Pset_StairCommon", "RiserHeight", Property::LENGTH, RISER }, { "Pset_StairCommon", "TreadLength", Property::LENGTH, 297 }, { "Pset_StairCommon", "HandicapAccessible", false } });
		std::map<int, std::vector<std::vector<Assembly> > > treads;
		std::map<int, std::vector<Assembly> > landings;
		for (int k = 0; k < QUARTERS; ++k)
		{
			const int model = k == QUARTERS - 1 ? k : std::min(k, 2), landing_model = std::min(k, 2);
			if (treads[model].empty()) { for (int i = 0; i < RISERS - 1; ++i) { treads[model].push_back(tread(model, i)); } }
			if (landings[landing_model].empty()) { landings[landing_model] = landing(landing_model); }
			const Element flight = a.assembly("SF", "Stair flight", "Flight " + std::to_string(k + 1), Frame(), stair, {
				{ "Flight", "NumberOfRiser", Property::COUNT, RISERS }, { "Flight", "NumberOfTreads", Property::COUNT, RISERS - 1 }, { "Flight", "RiserHeight", Property::LENGTH, RISER }, { "Flight", "TreadLength", Property::LENGTH, 297 } });
			for (const std::vector<Assembly>& pieces : treads[model]) { for (const Assembly& piece : pieces) { a.place(piece, quarter(k), flight); } }
			for (const Assembly& piece : landings[landing_model]) { a.place(piece, quarter(k), stair); }
		}
		stringers(stair);
		openStair(stair);
	}
}

void buildStair(Tower& t) { Stair(t).build(); }
