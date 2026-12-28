// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

// Spiral stair with 16 flights and 16 landings: two channels U300 as stringers, treads of larch in frames of angles L100x50, a railing with wires and lights.
// The first flight is a wide open stair ("Freitreppe") that starts on the terrace. It is carried by additional stringers on the ground.
// From the third flight on all quarters of the stair are equal, so they share their parts.

namespace
{
	constexpr double SPLICE = FACET / 2;		// joint of the stringers, in the middle of the first facet of a quarter
	constexpr double PLANK = 45, BATTEN = 50, ANGLE = 5, TREAD_THICKNESS = PLANK + BATTEN + ANGLE;
	constexpr double GROUND_SLAB = GROUND - 20;	// below the first flight
	constexpr double TIMBER = ANGLE + 3;		// from the back of the angle to the timber
	const std::vector<double> GROUND_STRINGERS = { 5160, 7650, 10150, 12450 };

	double innerWeb(double) { return INNER_WEB; }
	double outerWeb(double angle) { return stairEdge(angle) - STRINGER_WIDTH; }
	// back of the angles that carry the treads. The inner stringer has its corners towards the treads
	double innerLimit(double angle) { return facetRadius(angle, innerWeb) + 12; }
	double outerLimit(double angle) { return facetRadius(angle, outerWeb) - 3; }
	Pt flat(const Vec3& p) { return { p.x, p.y }; }
	// Point that is 'shift' further on the stair, at the limit there
	Vec3 along(double angle, double shift, const Radius& limit)
	{
		const double further = angle + std::atan2(shift, limit(angle)) * 180 / PI;
		return onCircle(further, limit(further));
	}

	// The first flight is wider than usual. Below it there are more stringers, each of them ends where the stair gets too narrow for it
	double groundStringerEnd(double radius)
	{
		double end = 0;
		while (radius < stairEdge(end + FACET) - 700)
		{
			end += FACET;
		}
		return end;
	}
	std::vector<double> groundStringers(double angle)
	{
		std::vector<double> radii;
		for (double r : GROUND_STRINGERS)
		{
			if (angle <= groundStringerEnd(r))
			{
				radii.push_back(r);
			}
		}
		return radii;
	}

	class Stair
	{
	public:
		explicit Stair(Tower& tower) : t(tower), a(tower.a) {}
		void build();

	private:
		// The parts are made for the quarters 0, 1 and 2 and placed in all quarters. At the end of the stair there are different ones
		static Frame quarter(int k) { return frameAt(0, 0, STOREY * k).turned(-90 * k); }
		Body mesh(Mesh m, int k, const std::string& style = "") { m.place(quarter(k).inverse()); return a.mesh(m, style); }
		Body extrude(const Polygon& outline, double z, double depth, int k, const std::string& style = "")
		{
			const Frame f = quarter(k).inverse();
			Polygon p;
			for (const Pt& q : outline)
			{
				p.push_back(flat(f.point({ q.x, q.y, 0 })));
			}
			return a.extrude(a.polygon(p), frameAt(0, 0, z - STOREY * k), depth, style);
		}
		// Angle L100x50 below a tread or a landing, along the web of a stringer. The tread is on the right side of the way from p to q
		Body angle(const Vec3& p, const Vec3& q, double level, int k)
		{
			const Vec3 along = normalized(Vec3{ q.x - p.x, q.y - p.y, 0 });
			const Frame f = quarter(k).inverse() * Frame{ { p.x, p.y, level - TREAD_THICKNESS }, cross(along, { 0, 0, 1 }), { 0, 0, 1 }, -along };
			const double l = std::hypot(q.x - p.x, q.y - p.y);
			return a.extrude(a.polygon({ { 0, 0 }, { 50, 0 }, { 50, ANGLE }, { ANGLE, ANGLE }, { ANGLE, TREAD_THICKNESS }, { 0, TREAD_THICKNESS } }), f.at(0, 0, -l + 3), l - 6, "steel plate");
		}
		PartDef* stringer(bool outer, double from, double to, int k);
		PartDef* flight(int k);
		PartDef* landing(int k);
		PartDef* railing(int k, double from, double to);
		void crossBeam(double angle, double shift, double level, In where);
		void splice(double angle, bool outer, In where);
		void openStair(const Element& stair);

		Tower& t;
		Author& a;
	};

	PartDef* Stair::stringer(bool outer, double from, double to, int k)
	{
		const Radius radius = outer ? Radius(stairEdge) : Radius(innerWeb);
		PartDef* part = a.part(Kind::STRINGER, "U300", outer ? "Outer stringer, channel that follows the facets of the hull" : "Inner stringer, channel that follows the facets of the hull", "S355", "steel light",
			{ mesh(sweepFacets(channel(outer), from, to, radius, stringerLevel), k) });
		std::vector<Vec3> path;
		for (double angle : facetAngles(from, to))
		{
			path.push_back(onFacet(angle, radius, stringerLevel(angle)));
		}
		part->length = pathLength(path);
		return part;
	}

	PartDef* Stair::flight(int k)
	{
		const double step = (90 - 2 * LANDING) / (RISERS - 1);
		const bool regular = k > 1;
		std::vector<Body> bodies;
		const Profile* batten = a.rectangle(BATTEN, BATTEN);
		for (int i = 0; i < RISERS - 1; ++i)
		{
			const double from = 90 * k + LANDING + i * step, to = from + step, middle = from + step / 2, level = STOREY * k + (i + 1) * RISER;
			// beside the last tread there is the edge of the platform with its hull
			const bool shortened = k == QUARTERS - 1 && i == RISERS - 2;
			auto inner = [&](double angle) { return shortened ? facetRadius(angle + 360, [&](double at) { return hullRadius(at, level); }) + 25 : innerLimit(angle) + TIMBER; };
			auto outer = [&](double angle) { return outerLimit(angle) - TIMBER; };
			constexpr double BEHIND = 25;		// the rear edge reaches below the next tread
			const Vec3 behind = forwards(to) * BEHIND;
			if (!shortened)
			{
				bodies.push_back(angle(along(to, BEHIND, innerLimit), onCircle(from, innerLimit(from)), level, k));
			}
			bodies.push_back(angle(onCircle(from, outerLimit(from)), along(to, BEHIND, outerLimit), level, k));

			const Pt inner0 = flat(onCircle(from, inner(from))), outer0 = flat(onCircle(from, outer(from)));
			const Pt inner1 = flat(along(to, BEHIND, inner)), outer1 = flat(along(to, BEHIND, outer));
			if (regular)
			{
				for (int half : { 0, 1 })
				{
					auto gap = [&](const Pt& p, const Pt& q) { return 0.5 + (half ? 3 : -3) / std::hypot(p.x - q.x, p.y - q.y); };
					bodies.push_back(extrude({ mix(inner0, inner1, half), mix(outer0, outer1, half), mix(outer0, outer1, gap(outer0, outer1)), mix(inner0, inner1, gap(inner0, inner1)) }, level - PLANK, PLANK, k));
				}
			}
			else
			{
				Polygon outline = { inner0, outer0 };
				for (double angle : facetAngles(from, to))
				{
					if (angle > from && angle < to)
					{
						outline.push_back(flat(onCircle(angle, outer(angle))));
					}
				}
				outline.push_back(outer1);
				outline.push_back(inner1);
				for (const Polygon& board : boards(outline, {}, 180 - middle, 140, 6))
				{
					bodies.push_back(extrude(board, level - PLANK, PLANK, k));
				}
			}

			// battens across the planks: at both ends, above the stringers on the ground, and between them
			std::vector<double> supports = { std::max(inner(from), inner(to)) + BATTEN / 2 + 5 };
			const std::vector<double> ground = k == 0 ? groundStringers(to) : std::vector<double>();
			supports.insert(supports.end(), ground.begin(), ground.end());
			supports.push_back(std::min(outer(from), length(along(to, BEHIND, outer))) - BATTEN / 2 - 8);
			for (size_t s = 0; s < supports.size(); ++s)
			{
				const int parts = s == 0 ? 1 : static_cast<int>(std::ceil((supports[s] - supports[s - 1]) / 1000));
				for (int j = 1; j <= parts; ++j)
				{
					const double radius = s == 0 ? supports[0] : mix(supports[s - 1], supports[s], j / static_cast<double>(parts));
					Vec3 p = onCircle(from, radius, level - PLANK - BATTEN / 2), q = onCircle(to, radius, p.z) + behind;
					const Vec3 along = normalized(q - p);
					bodies.push_back(a.extrude(batten, quarter(k).inverse() * frameZY(p + along * 12, along, { 0, 0, 1 }), length(q - p) - 24, "batten"));
				}
			}
			// stepped plates on the stringers on the ground
			for (double radius : ground)
			{
				const double a0 = from + 12 / radius * 180 / PI, a1 = to - 12 / radius * 180 / PI;
				auto constant = [&](double) { return radius; };
				const Vec3 p = onFacet(a0, constant, 0), q = onFacet(a1, constant, 0);
				const double l = length(q - p), top = level - PLANK - BATTEN;
				const Frame f = quarter(k).inverse() * Frame{ { p.x, p.y, 0 }, normalized(q - p), { 0, 0, 1 }, cross(normalized(q - p), { 0, 0, 1 }) };
				bodies.push_back(a.extrude(a.polygon({ { 0, stringerLevel(a0) - 294 }, { l, stringerLevel(a1) - 294 }, { l, top }, { 0, top } }), f.at(0, 0, -5), 10, "steel plate"));
			}
		}
		PartDef* part = a.part(t.spiral_flight, "Flight", "17 treads of larch planks on battens in frames of angles L100x50, open risers", "Larch", "larch", bodies);
		part->risers = RISERS;
		part->riser = RISER;
		part->tread = std::round(step * PI / 180 * (INNER_WEB + OUTER_EDGE) / 2);
		part->length = (90 - 2 * LANDING) * PI / 180 * (INNER_WEB + OUTER_EDGE) / 2;
		return part;
	}

	PartDef* Stair::landing(int k)
	{
		// the landing at the end of the flight
		const double centre = 90 * (k + 1), from = centre - LANDING, to = centre + LANDING, level = STOREY * (k + 1);
		std::vector<Body> bodies;
		Polygon outline;
		for (double angle : { from, centre, to })
		{
			outline.push_back(flat(onCircle(angle, outerLimit(angle) - TIMBER)));
		}
		for (double angle : { to, centre, from })
		{
			outline.push_back(flat(onCircle(angle, innerLimit(angle) + TIMBER)));
		}
		for (double begin : { from, centre })
		{
			bodies.push_back(angle(onCircle(begin + LANDING, innerLimit(begin + LANDING)), onCircle(begin, innerLimit(begin)), level, k));
			bodies.push_back(angle(onCircle(begin, outerLimit(begin)), onCircle(begin + LANDING, outerLimit(begin + LANDING)), level, k));
		}
		for (const Polygon& board : boards(outline, {}, 180 - centre, 140, 6))
		{
			bodies.push_back(extrude(board, level - PLANK, PLANK, k));
		}
		const double c = std::cos(LANDING * PI / 180), first = innerLimit(from) + TIMBER + BATTEN / 2 + 5, last = (std::min(outerLimit(from), outerLimit(to)) - TIMBER) * c - BATTEN / 2 - 10;
		const int number = static_cast<int>(std::ceil((last - first) / 950)) + 1;
		for (int b = 0; b < number; ++b)
		{
			const double r = first + (last - first) * b / (number - 1), half = r * std::tan(LANDING * PI / 180) - 20;
			const Vec3 middle = onCircle(centre, r, level - PLANK - BATTEN / 2), along = forwards(centre);
			bodies.push_back(a.extrude(a.rectangle(BATTEN, BATTEN), quarter(k).inverse() * frameZY(middle - along * half, along, { 0, 0, 1 }), 2 * half, "batten"));
		}
		PartDef* part = a.part(Kind::LANDING, "Landing", "Larch planks on battens in frames of angles L100x50", "Larch", "larch", bodies);
		part->width = TREAD_THICKNESS;
		return part;
	}

	PartDef* Stair::railing(int k, double from, double to)
	{
		// posts of flat steel at each corner, 4 wires and a handrail on the inner side
		std::vector<Body> bodies;
		const Frame inverse = quarter(k).inverse();
		auto line = [&](double inside, double height)
		{
			std::vector<Vec3> path;
			for (double angle : facetAngles(from, to))
			{
				path.push_back(inverse.point(onFacet(angle, [&](double at) { return stairEdge(at) - inside; }, stringerLevel(angle) + height)));
			}
			return path;
		};
		for (double angle : facetAngles(from, to))
		{
			if (std::abs(std::remainder(angle, FACET)) < 1e-6)
			{
				auto slope = [&](double side) { return (stringerLevel(angle + side) - stringerLevel(angle)) / length(onCircle(angle + side, stairEdge(angle + side)) - onCircle(angle, stairEdge(angle))); };
				t.railingPost(bodies, inverse * frameZX(onCircle(angle, stairEdge(angle) - 50, stringerLevel(angle)), { 0, 0, 1 }, outwards(angle)), angle > LANDING ? -slope(-FACET) : 0, slope(FACET));
			}
		}
		for (double height : RAILING_WIRES)
		{
			bodies.push_back(a.tube(line(50, height), 3, "wire"));
		}
		const std::vector<Vec3> rail = line(HANDRAIL_INSIDE, RAILING - HANDRAIL_RADIUS);
		bodies.push_back(a.tube(rail, HANDRAIL_RADIUS, "stainless", HANDRAIL_RADIUS - 3));
		PartDef* part = a.part(Kind::RAILING, "Railing", "Flat steel posts, stainless steel wires and handrail", "1.4401", "stainless", bodies);
		part->length = pathLength(rail);
		part->height = RAILING;
		return part;
	}

	void Stair::crossBeam(double angle, double shift, double level, In where)
	{
		// between the webs of both stringers, bolted to fin plates. 'shift' moves it along the stair, away from the edge of a landing
		const Vec3 e = outwards(angle), along = forwards(angle);
		auto at = [&](const Radius& web, double r) { return facetRadius(angle + std::atan2(shift, r) * 180 / PI, web) * std::cos(std::atan2(shift, r)); };
		const double r0 = at(innerWeb, INNER_WEB) + 1, r1 = at(outerWeb, outerWeb(angle)) - 1, web = steelSection("IPE140").tw / 2;
		const double z = level - STRINGER_HEIGHT + 4 + 70;
		const Vec3 base = along * shift + Vec3{ 0, 0, z };
		PartDef* beam = a.member(Kind::BEAM, "Cross beam of the stair", "IPE140", r1 - r0 - 50, "S355", "steel light");
		a.place(beam, frameZY(base + e * (r0 + 25), e, { 0, 0, 1 }), where);
		if (level > STOREY - 1 && level < STOREY + 1)
		{
			// the first landing rests on the stringers below
			for (double radius : groundStringers(angle + LANDING))
			{
				a.place(a.plate(Kind::CLEAT, "Packer", rect(-40, -36, 40, 36), 4, "S355", "steel plate"), frameZX(base + e * radius + Vec3{ 0, 0, -74 }, { 0, 0, 1 }, e), where);
			}
		}
		PartDef* fin = a.plate(Kind::CLEAT, "Fin plate of the cross beam", rect(0, -45, 95, 45), 8, "S355", "steel plate", { { 60, -22, 18 }, { 60, 22, 18 } });
		for (int side : { 0, 1 })
		{
			const Vec3 x = side == 0 ? e : -e;
			const Frame f = { base + e * (side == 0 ? r0 : r1), x, { 0, 0, 1 }, cross(x, { 0, 0, 1 }) };
			a.place(fin, f.at(0, 0, web), where);
			t.bolts(16, "8.8", 8 + 2 * web, Frame{ f.point({ 0, 0, web + 8 }), f.x, -f.y, -f.z }, { { 60, -22 }, { 60, 22 } }, where);
		}
	}

	void Stair::splice(double angle, bool outer, In where)
	{
		const std::vector<Pt> bolts = { { -95, -28 }, { -35, -28 }, { 35, -28 }, { 95, -28 }, { -95, 28 }, { -35, 28 }, { 35, 28 }, { 95, 28 } };
		std::vector<Vec3> holes;
		for (const Pt& p : bolts)
		{
			holes.push_back({ p.x, p.y, 22 });
		}
		PartDef* plate = a.plate(Kind::SPLICE_PLATE, "Joint of the stringers", rect(-135, -60, 135, 60), 10, "S355", "steel plate", holes);
		// on the web, between the flanges
		const double corner = std::floor(angle / FACET + 1e-9) * FACET;
		const Radius face = [&](double at) { return outer ? (at > TURN ? platformEdge(at) : stairEdge(at)) - 90 : INNER_WEB - 10; };
		const Vec3 along = normalized(onFacet(corner + FACET, face, 0) - onFacet(corner, face, 0)), away = outer ? cross(along, { 0, 0, -1 }) : cross(along, { 0, 0, 1 });		// away from the treads
		const Frame f = frameZX(onFacet(angle, face, stringerLevel(angle) - 215), away, along);
		a.place(plate, f, where);
		t.bolts(20, "8.8", 20, Frame{ f.point({ 0, 0, 10 }), f.x, -f.y, -f.z }, bolts, where);
	}

	void Stair::openStair(const Element& stair)
	{
		// slab on the ground
		Polygon outline;
		for (double angle = LANDING; angle < 147; angle += FACET)
		{
			outline.push_back(flat(onCircle(angle, hullFoot(angle).x - 60)));
		}
		for (double angle = 146.25; angle > LANDING - 1; angle -= FACET)
		{
			outline.push_back(flat(onCircle(angle, 3350)));
		}
		a.place(a.part(Kind::RAFT, "Slab below the open stair", "Reinforced concrete", "C30/37", "concrete slab", { a.extrude(a.polygon(outline), frameAt(0, 0, GROUND_SLAB - 250), 250) }), Frame(), t.foundation);

		const Polygon box = rect(-40, -460, 40, -300);
		for (double radius : GROUND_STRINGERS)
		{
			const double end = groundStringerEnd(radius), begin = LANDING + 0.5;
			PartDef* part = a.part(Kind::STRINGER, "RHS160x80x6", "Stringer below the open stair", "S355", "steel light", { a.mesh(sweepFacets(box, begin, end, [&](double) { return radius; }, stringerLevel)) });
			part->length = (end - begin) * PI / 180 * radius;
			part->weight = 21.7 * part->length / 1000;
			a.place(part, Frame(), stair);
		}
		// posts below the stringers, and raking posts along the hull below the outer one
		PartDef* foot = a.plate(Kind::BASE_PLATE, "Foot of the post", rect(-90, -90, 90, 90), 15, "S355", "steel plate");
		for (double angle = 22.5; angle < 120; angle += 22.5)
		{
			const Vec3 out = outwards(angle), along = forwards(angle);
			const double under_hull = hullFoot(angle).x;
			for (double radius : groundStringers(angle))
			{
				const double under = stringerLevel(angle) - 460;
				if (radius > under_hull - 700 || under < GROUND_SLAB + 200)
				{
					continue;
				}
				const double rise = (stringerLevel(angle + 0.1) - stringerLevel(angle - 0.1)) / (0.2 * PI / 180 * radius), top = under - 60;
				const Vec3 base = onCircle(angle, radius, GROUND_SLAB);
				a.place(foot, frameZX(base, { 0, 0, 1 }, out), stair);
				a.place(a.member(Kind::COLUMN, "Post below the open stair", "SHS80x5", top - GROUND_SLAB - 15, "S355", "steel light"), frameZX(base + Vec3{ 0, 0, 15 }, { 0, 0, 1 }, out), stair);
				a.place(a.plate(Kind::CLEAT, "Head of the post", { { -38, 0 }, { 38, 0 }, { 38, 60 + 38 * rise - 2 }, { -38, 60 - 38 * rise - 2 } }, 12, "S355", "steel plate"), Frame{ { base.x, base.y, top }, along, { 0, 0, 1 }, cross(along, { 0, 0, 1 }) }.at(0, 0, -6), stair);
			}
			const Vec3 low = onCircle(angle, under_hull - 280, GROUND_SLAB + 25), high = onCircle(angle, stairEdge(angle) - 50, stringerLevel(angle) - STRINGER_HEIGHT - 45);
			a.place(foot, frameZX({ low.x, low.y, GROUND_SLAB }, { 0, 0, 1 }, out), stair);
			a.place(a.member(Kind::COLUMN, "Raking post of the open stair", "CHS88.9x5", length(high - low) - 20, "S355", "steel light"), frameZY(low + normalized(high - low) * 20, high - low, along), stair);
		}
	}

	void Stair::build()
	{
		const Element stair = a.group(t.spiral_stair, "Spiral stair", "From the terrace to the platform, 288 risers", Frame(), t.level[0], {
			{ "Pset_StairCommon", "NumberOfRiser", Property::COUNT, QUARTERS * RISERS }, { "Pset_StairCommon", "NumberOfTreads", Property::COUNT, QUARTERS * (RISERS - 1) },
			{ "Pset_StairCommon", "RiserHeight", Property::LENGTH, RISER }, { "Pset_StairCommon", "TreadLength", Property::LENGTH, 297 }, { "Pset_StairCommon", "HandicapAccessible", false } });
		for (int k = 0; k < QUARTERS; ++k)
		{
			const bool top = k == QUARTERS - 1;
			const int model = top ? k : std::min(k, 2);
			const Frame f = quarter(k);
			for (bool outer : { false, true })
			{
				const double from = k == 0 ? (outer ? LANDING : 17.25) : 90 * model + SPLICE, to = top ? TURN + LANDING + (outer ? SPLICE : 0) : 90 * (model + 1) + SPLICE;
				a.place(stringer(outer, from, to, model), f, stair);
				if (k > 0)
				{
					splice(90 * k + SPLICE, outer, stair);
				}
			}
			a.place(flight(model), f, stair, "Flight " + std::to_string(k + 1));
			a.place(landing(std::min(k, 2)), f, stair, "Landing " + std::to_string(k + 1));
			const double level = STOREY * (k + 1), centre = 90 * (k + 1);
			if (k > 0)
			{
				crossBeam(centre - 45, 0, level - STOREY / 2, stair);
			}
			crossBeam(centre - LANDING, 75, level, stair);
			crossBeam(centre, 0, level, stair);
			crossBeam(centre + LANDING, -50, level, stair);
			PartDef* rail = railing(model, k == 0 ? LANDING : 90 * model + SPLICE, top ? TURN + LANDING + SPLICE : 90 * (model + 1) + SPLICE);
			a.place(rail, f, t.storeyAt(STOREY * k), "Railing " + std::to_string(k + 1));
			for (int i = k == 0 ? 1 : 0; i < 4; ++i)
			{
				const double angle = 90 * k + 22.5 * i;
				const Vec3 p = onCircle(angle, stairEdge(angle) - 71, stringerLevel(angle) + 340);
				a.assign(t.lighting, a.place(t.stairLight(), frameZX(p, -outwards(angle), { 0, 0, 1 }), t.storeyAt(STOREY * k)));
			}
		}
		splice(TURN + LANDING + SPLICE, true, stair);
		openStair(stair);
	}
}

void buildStair(Tower& t) { Stair(t).build(); }
