// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include <map>
#include "Stringers.h"

// Railing of the stair and the platform, also used at the openings of the restaurant and on the wall beside the ramp: posts of flat steel with arms for the handrail, and four wires. It is made of welded segments that two people can carry,
// about 2 m long and 1.1 m high. Each post stands with two bolts on the upper flange of the stringer or on concrete. The handrail has a sleeve at each joint. The wires are drawn through the posts on the site.

namespace
{
	const Vec3 UP = { 0, 0, 1 };
	constexpr double POST_AXIS = 50, POST_DEPTH = 60, POST_WIDTH = 15;		// distance from the tips of the stringer, flat steel at a right angle to the edge
	constexpr double BASE_PLATE = 15, PAD = 3, BASE_BOLT = 35;
	constexpr double ARM = 12, NOTCH = HANDRAIL_RADIUS + 0.3;
	constexpr double RAIL_LEVEL = RAILING - HANDRAIL_RADIUS;				// axis of the handrail above the stringer

	// A post stands beside a corner, where the flange is flat. x points outwards, y down the stair, the origin is on the flange
	struct Post
	{
		double angle;
		Frame frame;
		double slope;		// of the stringer along y
		Frame flange;		// in the coordinates of the post, z is the normal of the flange
		Vec3 lower, higher;	// axis of the handrail, on both sides of the post
	};

	class Railing
	{
	public:
		explicit Railing(Tower& tower) : t(tower), a(tower.a) {}
		void build();
		std::vector<Vec3> onConcrete(const std::vector<Vec3>& corners, double embedment, In where);

	private:
		static Frame quarter(int k) { return frameAt(0, 0, STOREY * k).turned(-90 * k); }
		Vec3 line(double angle, double inside, double height) const { return onFacet(angle, [&](double at) { return outerEdge(at) - inside; }, stringerLevel(angle) + height); }
		std::vector<double> joints() const;
		std::vector<Post> posts(double from, double to) const;
		void addPost(Workpiece& piece, int handrail, const Post& post, const Frame& inverse);
		Workpiece segment(std::vector<Vec3> path, const std::vector<Post>& posts, const Frame& local);
		void sleeve(const Vec3& middle, const Vec3& direction, In where);
		PartDef* pad() { return a.part(Kind::GROUT, "Pad 84x110x3", "Separates the stainless steel from the galvanised steel", "EPDM", "anthracite", { a.extrude(a.polygon(rect(-42, -55, 42, 55), {}, { { 0, -BASE_BOLT, 14 }, { 0, BASE_BOLT, 14 } }), Frame(), PAD) }); }
		void wires(const std::vector<Post>& all, const std::function<In(double)>& where);

		Tower& t;
		Author& a;
	};

	std::vector<double> Railing::joints() const
	{
		// in the middle of a facet: each one while the stair is wide, then each second one
		std::vector<double> result = { LANDING };
		for (double angle = 1.5 * FACET; angle < PLATFORM_END - FACET; angle += angle < 80 ? FACET : 2 * FACET) { result.push_back(angle); }
		result.push_back(PLATFORM_END);
		return result;
	}

	std::vector<Post> Railing::posts(double from, double to) const
	{
		std::vector<Post> result;
		const std::vector<double>& splices = stringerJoints(true);
		for (int i = static_cast<int>(std::floor(from / FACET + 1e-6)); i * FACET < to - 1e-6; ++i)
		{
			const double begin = i * FACET;
			const Vec3 p = line(begin, POST_AXIS, 0), q = line(begin + FACET, POST_AXIS, 0);
			const double l = std::hypot(q.x - p.x, q.y - p.y), first = 100;
			// no post on the plates of a joint of the stringer or below a joint of the handrail
			const bool splice = std::any_of(splices.begin(), splices.end(), [&](double joint) { return std::abs(joint - begin - FACET / 2) < 0.1; });
			const double clear = splice ? std::min(345.0, l / 2 - 62) : 110;
			std::vector<double> places;
			for (int n = std::max(1, static_cast<int>(std::ceil(l / 1250))); ; ++n)
			{
				places.clear();
				for (int j = 0; j < n; ++j)
				{
					double s = first + j * l / n;
					if (std::abs(s - l / 2) < clear) { s = l / 2 + (s < l / 2 ? -clear : clear); }
					places.push_back(s);
				}
				double longest = l + first - places.back();
				for (int j = 1; j < n; ++j) { longest = std::max(longest, places[j] - places[j - 1]); }
				if (longest < 1251) { break; }
			}
			if (begin + FACET > PLATFORM_END - 1e-6) { places.push_back(l - 80); }		// at the end of the platform
			const Vec3 along = normalized(Vec3{ p.x - q.x, p.y - q.y, 0 });
			for (double s : places)
			{
				const double angle = begin + FACET * s / l;
				if (angle < from || angle > to) { continue; }
				const Frame post = { line(angle, POST_AXIS, 0), cross(along, UP), along, UP }, flange = flangeFrame(true, angle, POST_AXIS, true);
				result.push_back({ angle, post, (p.z - q.z) / l, post.inverse() * Frame{ flange.o, flange.y, -flange.x, flange.z }, line(begin, HANDRAIL_INSIDE, RAIL_LEVEL), line(begin + FACET, HANDRAIL_INSIDE, RAIL_LEVEL) });
			}
		}
		return result;
	}

	void Railing::addPost(Workpiece& piece, int handrail, const Post& post, const Frame& inverse)
	{
		const Frame f = inverse * post.frame;
		const double slope = post.slope, norm = std::hypot(1, slope);
		const Frame& flange = post.flange;
		const int base = piece.add(a.plate(Kind::BASE_PLATE, "Base plate of the post", rect(-42, -55, 42, 55), BASE_PLATE, "1.4401", "stainless", { { 0, -BASE_BOLT, 14 }, { 0, BASE_BOLT, 14 } }), f * flange.at(0, 0, PAD));

		// flat steel with slots for the wires, its lower end follows the slope
		std::vector<Polygon> slots;
		for (double height : RAILING_WIRES)
		{
			constexpr double half = 9.5;		// enough for the slope of the stair, also beside a landing
			slots.push_back({ { -4, height - half + 2 }, { -2, height - half }, { 2, height - half }, { 4, height - half + 2 }, { 4, height + half - 2 }, { 2, height + half }, { -2, height + half }, { -4, height + half - 2 } });
		}
		const Frame plate = { { 0, POST_WIDTH / 2, 0 }, { 1, 0, 0 }, UP, { 0, -1, 0 } };
		const double top = RAILING - 30;
		const Vec3 foot = flange.z * (PAD + BASE_PLATE);
		const bool level = std::abs(flange.z.y) < 1e-6;
		Body body = a.extrude(a.polygon(rect(-POST_DEPTH / 2, level ? foot.z : 0, POST_DEPTH / 2, top), slots), Frame(), POST_WIDTH);
		if (!level) { body.cuts = { { plate.inverse().point(foot), plate.inverse().direction(-flange.z) } }; }
		PartDef* steel = a.part(Kind::MEMBER, "FL60x15", "Post of the railing", "1.4401", "stainless", { body });
		steel->length = std::round(top - foot.z);
		const int number = piece.add(steel, f * plate);
		const Frame upper = flange.at(0, 0, PAD + BASE_PLATE);
		const double x = POST_DEPTH / 2, y = POST_WIDTH / 2;
		piece.weld("railing post", number, base, f, std::vector<Mesh>{ prismBead(rect(-x, -y, x, y), Frame(), upper, piece.leg("railing post")) }, 2 * (POST_DEPTH + POST_WIDTH));

		// arm at the side of the post. The handrail lies in its notch
		const Vec3 lower = post.frame.inverse().point(post.lower), higher = post.frame.inverse().point(post.higher);
		auto axis = [&](double at) { return mix(lower, higher, (at - lower.y) / (higher.y - lower.y)); };		// of the handrail
		const Vec3 along = normalized(lower - higher);		// y > 0
		const double near = POST_WIDTH / 2, far = near + ARM, arm_top = RAIL_LEVEL - 12, arm_bottom = RAIL_LEVEL - 75, end = 25, open = 65 * PI / 180;
		constexpr int STEPS = 10;
		auto around_rail = [&](double at, double radius, int i)
		{
			const double w = open * (1 - 2.0 * i / STEPS);
			return axis(at) + Vec3{ radius * std::sin(w), 0, -radius * norm * std::cos(w) };
		};
		std::vector<std::vector<Vec3> > faces;
		Polygon outline;
		for (double at : { near, far })
		{
			const double left = axis(0).x - HANDRAIL_RADIUS - 8;
			std::vector<Vec3> face = { { left, at, arm_bottom }, { end, at, arm_bottom }, { end, at, arm_top }, { axis(0).x + HANDRAIL_RADIUS + 6, at, arm_top } };
			for (int i = 0; i <= STEPS; ++i) { face.push_back(around_rail(at, NOTCH, i)); }
			face.push_back({ left, at, face.back().z });
			if (outline.empty()) { for (const Vec3& p : face) { outline.push_back({ p.x, p.z }); } }
			faces.push_back(face);
		}
		Mesh mesh = sweep(faces, outline, outline);
		mesh.exact = true;
		PartDef* arm = a.part(Kind::CLEAT, "PL12x63x145", "Arm of the handrail", "1.4401", "stainless", { a.mesh(mesh) });
		arm->width = ARM;
		const int holder = piece.add(arm, f);
		const double arm_leg = piece.leg("railing arm");
		BeadPath lap;
		lap.points = { { arm_top, -x }, { arm_top, end }, { arm_bottom, end }, { arm_bottom, -x } };
		piece.weld("railing arm", holder, number, f, std::vector<Mesh>{ bead(Frame{ { 0, near, 0 }, UP, { 1, 0, 0 }, { 0, 1, 0 } }, lap, arm_leg, arm_leg), lineBead({ -x, near, arm_bottom }, { -x, near, arm_top }, { -arm_leg, 0, 0 }, { 0, -arm_leg, 0 }) }, 2 * (x + end) + 2 * (arm_top - arm_bottom));

		// on both sides of the arm around the lower half of the handrail
		const double saddle = piece.leg("railing saddle");
		std::vector<Mesh> beads;
		for (double at : { near, far })
		{
			std::vector<BeadSection> sections;
			for (int i = 0; i <= STEPS; ++i)
			{
				const Vec3 root = around_rail(at, HANDRAIL_RADIUS, i), away = normalized(Vec3{ (root.x - axis(at).x) * norm * norm, 0, root.z - axis(at).z });
				sections.push_back({ root, root + away * saddle, root + along * (at == near ? -saddle : saddle) });
			}
			beads.push_back(sweepBead(sections));
		}
		piece.weld("railing saddle", handrail, holder, f, beads, 2 * std::round(2 * open * HANDRAIL_RADIUS));
	}

	Workpiece Railing::segment(std::vector<Vec3> path, const std::vector<Post>& all, const Frame& local)
	{
		const Frame inverse = local.inverse();
		Workpiece piece(t, "Segment of the railing", "RS", true);
		for (Vec3& p : path) { p = inverse.point(p); }
		// open joint of 2 mm
		path.front() = path.front() + normalized(path[1] - path[0]);
		path.back() = path.back() + normalized(path[path.size() - 2] - path.back());
		PartDef* rail = a.part(Kind::HANDRAIL, "CHS50x3", "Handrail, bent at the corners", "1.4401", "stainless", { a.tube(path, HANDRAIL_RADIUS, "", HANDRAIL_RADIUS - 3) });
		rail->length = std::round(pathLength(path));
		rail->height = RAILING;
		const int handrail = piece.add(rail);
		for (const Post& post : all) { addPost(piece, handrail, post, inverse); }
		return piece;
	}

	void Railing::sleeve(const Vec3& middle, const Vec3& direction, In where)
	{
		PartDef* part = a.part(Kind::HANDRAIL, "Sleeve 43.6x3", "Joint of the handrail, glued and secured with set screws", "1.4401", "stainless", { a.tube({ { 0, 0, -60 }, { 0, 0, 60 } }, 21.8, "", 18.8) });
		part->length = 120;
		a.place(part, frameZY(middle, direction, UP), where);
	}

	void Railing::wires(const std::vector<Post>& all, const std::function<In(double)>& where)
	{
		// each one passes about 8 posts and has a terminal at both ends
		constexpr int SPANS = 8;
		for (size_t first = 0; first + 1 < all.size();)
		{
			size_t last = std::min(first + SPANS, all.size() - 1);
			if (all.size() - 1 - last < SPANS / 2) { last = all.size() - 1; }
			const Frame local = all[first].frame;
			for (double height : RAILING_WIRES)
			{
				std::vector<Vec3> path;
				for (size_t i = first; i <= last; ++i) { path.push_back(local.inverse().point(all[i].frame.point({ 0, 0, height }))); }
				const Vec3 start = normalized(path[1] - path[0]), end = normalized(path[path.size() - 2] - path.back());
				path.front() = path.front() + start * (POST_WIDTH / 2 + 3);
				path.back() = path.back() + end * (POST_WIDTH / 2 + 3);
				PartDef* wire = a.part(Kind::TIE, "Wire 6 mm", "Wire of the railing with threaded terminals", "1.4401", "wire", { a.tube(path, 3), a.cylinder(path.front(), path.front() + start * 45, 12, "stainless"), a.cylinder(path.back(), path.back() + end * 45, 12, "stainless") });
				wire->length = std::round(pathLength(path));
				a.place(wire, local, where(all[first].angle));
			}
			first = last;
		}
	}

	void Railing::build()
	{
		std::vector<Element> groups;
		for (int k = 0; k <= QUARTERS; ++k) { groups.push_back(a.group(Kind::RAILING, k < QUARTERS ? "Railing " + std::to_string(k + 1) : "Railing of the platform", "Posts of flat steel, handrail and wires of stainless steel", Frame(), t.level[k], { { "Pset_RailingCommon", "Height", Property::LENGTH, RAILING } })); }
		auto where = [&](double angle) { return In(groups[std::clamp(static_cast<int>((angle - 1.4 * FACET) / 90), 0, QUARTERS)]); };
		std::map<int, Workpiece> regular;
		std::vector<Post> all;
		const std::vector<double> ends = joints();
		for (size_t i = 0; i + 1 < ends.size(); ++i)
		{
			const double from = ends[i], to = ends[i + 1];
			const int k = static_cast<int>(from / 90);
			// from the second half turn on all quarters are equal
			const int key = from > 180 && to < TURN ? static_cast<int>(std::round((from - 90 * k) * 100)) : -static_cast<int>(i) - 1;
			auto known = regular.find(key);
			if (known == regular.end())
			{
				std::vector<Vec3> path;
				for (double angle : facetAngles(from, to)) { path.push_back(line(angle, HANDRAIL_INSIDE, RAIL_LEVEL)); }
				known = regular.emplace(key, segment(path, posts(from, to), quarter(k))).first;
			}
			known->second.place(quarter(k), where(from));
			if (i > 0)
			{
				const Vec3 middle = line(from, HANDRAIL_INSIDE, RAIL_LEVEL);
				sleeve(middle, normalized(line(from + 0.1, HANDRAIL_INSIDE, RAIL_LEVEL) - middle), where(from));
			}
			bool light = true;
			for (const Post& post : posts(from, to))
			{
				all.push_back(post);
				const Frame flange = post.frame * post.flange;
				a.place(pad(), flange, where(from));
				const double grip = PAD + BASE_PLATE + 16 * flange.z.z;
				t.bolts(12, "A4-70", grip, Frame{ flange.point({ 0, 0, PAD + BASE_PLATE }), flange.x, -flange.y, -flange.z }, { { 0, -BASE_BOLT }, { 0, BASE_BOLT } }, where(from));
				if (light) { a.assign(t.lighting, a.place(t.stairLight(), Frame{ post.frame.point({ -POST_DEPTH / 2, 0, 340 }), -post.frame.y, UP, -post.frame.x }, where(from))); }
				light = false;
			}
		}
		wires(all, where);
	}

	std::vector<Vec3> Railing::onConcrete(const std::vector<Vec3>& corners, double embedment, In where)
	{
		const size_t fields = corners.size() - 1;
		std::vector<Pt> plan;
		for (const Vec3& p : corners) { plan.push_back({ p.x, p.y }); }
		plan = offsetLine(plan, POST_AXIS - HANDRAIL_INSIDE);
		std::vector<Vec3> rail;
		for (size_t i = 0; i <= fields; ++i) { rail.push_back({ plan[i].x, plan[i].y, corners[i].z + RAIL_LEVEL }); }
		// a post near the beginning of each field and at the end. The joints of the handrail are near the end of each second field
		std::vector<Post> all;
		std::vector<double> places;
		for (size_t i = 0; i < fields; ++i) { places.push_back(i + (fields == 1 ? 0.12 : 0.25)); }
		places.push_back(fields - 0.12);
		for (double place : places)
		{
			const size_t i = static_cast<size_t>(place);
			const Vec3 &p = corners[i], &q = corners[i + 1], up = normalized(q - p), along = normalized(Vec3{ p.x - q.x, p.y - q.y, 0 });
			const Frame post = { mix(p, q, place - i), cross(along, UP), along, UP };
			all.push_back({ place, post, (p.z - q.z) / std::hypot(q.x - p.x, q.y - p.y), post.inverse() * Frame{ post.o, post.x, -up, cross(post.x, -up) }, rail[i], rail[i + 1] });
		}
		auto on_rail = [&](double place) { const size_t i = std::min(static_cast<size_t>(place), fields - 1); return mix(rail[i], rail[i + 1], place - i); };
		std::vector<double> ends = { 0 };
		for (size_t i = 1; i + 2 < fields; i += 2) { ends.push_back(i + 0.7); }
		ends.push_back(static_cast<double>(fields));
		for (size_t n = 0; n + 1 < ends.size(); ++n)
		{
			std::vector<Vec3> path = { on_rail(ends[n]) };
			for (double i = std::floor(ends[n]) + 1; i < ends[n + 1]; ++i) { path.push_back(on_rail(i)); }
			path.push_back(on_rail(ends[n + 1]));
			std::vector<Post> some;
			std::copy_if(all.begin(), all.end(), std::back_inserter(some), [&](const Post& post) { return post.angle > ends[n] && post.angle < ends[n + 1]; });
			segment(path, some, some.front().frame).place(some.front().frame, where);
			if (n > 0) { sleeve(path[0], normalized(path[1] - path[0]), where); }
		}
		std::vector<Vec3> anchors;
		for (const Post& post : all)
		{
			const Frame foot = post.frame * post.flange;
			a.place(pad(), foot, where);
			for (double y : { -BASE_BOLT, BASE_BOLT })
			{
				a.place(a.anchor(12, "A4-70", embedment, PAD, BASE_PLATE, "stainless"), foot.at(0, y, PAD), where);
				anchors.push_back(foot.point({ 0, y, 0 }));
			}
		}
		wires(all, [&](double) { return where; });
		return anchors;
	}
}

void buildRailing(Tower& t) { Railing(t).build(); }
std::vector<Vec3> railingOnConcrete(Tower& t, const std::vector<Vec3>& corners, double embedment, In where) { return Railing(t).onConcrete(corners, embedment, where); }
