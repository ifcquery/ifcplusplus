#include "Welds.h"

#include <algorithm>
#include <cmath>

Mesh sweepBead(const std::vector<BeadSection>& sections, bool loop)
{
	Mesh mesh;
	mesh.exact = true;	// a weld lies on the parts that it joins
	for (const BeadSection& section : sections)
	{
		mesh.points.insert(mesh.points.end(), section.begin(), section.end());
	}
	const int n = static_cast<int>(sections.size());
	for (int i = 0; i < (loop ? n : n - 1); ++i)
	{
		const int a = 3 * i, b = 3 * ((i + 1) % n);
		for (int k = 0; k < 3; ++k)
		{
			const int next = (k + 1) % 3;
			mesh.triangles.push_back({ a + k, b + k, b + next });
			mesh.triangles.push_back({ a + k, b + next, a + next });
		}
	}
	if (!loop)
	{
		const int end = 3 * (n - 1);
		mesh.triangles.push_back({ 0, 1, 2 });
		mesh.triangles.push_back({ end, end + 2, end + 1 });
	}
	// the normals point outwards
	double six_volumes = 0;
	for (const std::array<int, 3>& t : mesh.triangles)
	{
		six_volumes += dot(mesh.points[t[0]], cross(mesh.points[t[1]], mesh.points[t[2]]));
	}
	if (six_volumes < 0)
	{
		for (std::array<int, 3>& t : mesh.triangles)
		{
			std::swap(t[1], t[2]);
		}
	}
	return mesh;
}

double BeadPath::length() const
{
	double l = 0;
	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		l += std::hypot(points[i + 1].x - points[i].x, points[i + 1].y - points[i].y);
	}
	if (loop && points.size() > 1)
	{
		l += std::hypot(points.front().x - points.back().x, points.front().y - points.back().y);
	}
	return l;
}

Mesh bead(const Frame& plane, const BeadPath& path, double leg_on_plane, double leg_up, const Vec3& up)
{
	const std::vector<Pt>& p = path.points;
	const int n = static_cast<int>(p.size());
	// direction to the right of the way from a to b
	auto right = [](const Pt& a, const Pt& b)
	{
		const double l = std::hypot(b.x - a.x, b.y - a.y);
		return Pt{ (b.y - a.y) / l, -(b.x - a.x) / l };
	};
	const Vec3 rise = plane.direction(up) * leg_up;
	std::vector<BeadSection> sections;
	for (int i = 0; i < n; ++i)
	{
		const bool has_before = i > 0 || path.loop || path.has_before, has_after = i + 1 < n || path.loop || path.has_after;
		const Pt before = i > 0 ? p[i - 1] : path.loop ? p[n - 1] : path.before, after = i + 1 < n ? p[i + 1] : path.loop ? p[0] : path.after;
		Pt out;
		if (has_before && has_after)
		{
			// corner: the bead keeps its width on both sides
			const Pt a = right(before, p[i]), b = right(p[i], after);
			const double f = 1 / (1 + a.x * b.x + a.y * b.y);
			out = { (a.x + b.x) * f, (a.y + b.y) * f };
		}
		else
		{
			out = has_before ? right(before, p[i]) : right(p[i], after);
		}
		const Vec3 root = plane.point({ p[i].x, p[i].y, 0 });
		sections.push_back({ root, plane.point({ p[i].x + out.x * leg_on_plane, p[i].y + out.y * leg_on_plane, 0 }), root + rise });
	}
	return sweepBead(sections, path.loop);
}

std::vector<Mesh> edgeBeads(const Frame& plane, double x0, double x1, double thickness, double leg, double gap, const Vec3& up)
{
	// where the faces of the plate meet the plane
	const double y = thickness / (2 * up.z);
	BeadPath a, b;
	a.points = { { x1, y }, { x0, y } };
	b.points = { { x0, -y }, { x1, -y } };
	return { bead(plane, a, leg, leg + gap, up), bead(plane, b, leg, leg + gap, up) };
}

SectionContour::SectionContour(const SteelSection& section, double stretch_y, double stretch_x, int arc_segments) : h(section.h), b(section.b), tw(section.tw), tf(section.tf), r(section.r), kx(stretch_x), ky(stretch_y)
{
	const double x0 = tw / 2, x1 = b / 2, y0 = h / 2 - tf, y1 = h / 2;
	auto add = [&](int index, double x, double y)
	{
		corner[index] = static_cast<int>(points.size());
		points.push_back({ x * kx, y * ky });
	};
	// quarter of a circle, clockwise, without its two ends
	auto arc = [&](double cx, double cy, double from)
	{
		for (int i = 1; i < arc_segments; ++i)
		{
			const double angle = (from - 90.0 * i / arc_segments) * PI / 180;
			points.push_back({ (cx + r * std::cos(angle)) * kx, (cy + r * std::sin(angle)) * ky });
		}
	};
	add(0, x0 + r, -y0);
	arc(x0 + r, -y0 + r, 270);
	add(1, x0, -y0 + r);
	add(2, x0, y0 - r);
	arc(x0 + r, y0 - r, 180);
	add(3, x0 + r, y0);
	add(4, x1, y0);
	add(5, x1, y1);
	add(6, -x1, y1);
	add(7, -x1, y0);
	add(8, -x0 - r, y0);
	arc(-x0 - r, y0 - r, 90);
	add(9, -x0, y0 - r);
	add(10, -x0, -y0 + r);
	arc(-x0 - r, -y0 + r, 360);
	add(11, -x0 - r, -y0);
	add(12, -x1, -y0);
	add(13, -x1, -y1);
	add(14, x1, -y1);
	add(15, x1, -y0);
}

BeadPath SectionContour::part(int from, int to, bool mitre_start, bool mitre_end) const
{
	BeadPath path;
	const int n = static_cast<int>(points.size()), first = corner[from], last = corner[to];
	for (int i = first; ; i = (i + 1) % n)
	{
		path.points.push_back(points[i]);
		if (i == last)
		{
			break;
		}
	}
	if (mitre_start)
	{
		path.has_before = true;
		path.before = points[(first + n - 1) % n];
	}
	if (mitre_end)
	{
		path.has_after = true;
		path.after = points[(last + 1) % n];
	}
	return path;
}

BeadPath SectionContour::around() const
{
	BeadPath path;
	path.points = points;
	path.loop = true;
	return path;
}

BeadPath SectionContour::web(int side) const
{
	return side > 0 ? part(0, 3, true, true) : part(8, 11, true, true);
}

BeadPath SectionContour::flange(int flange) const
{
	return flange > 0 ? part(3, 8, true, true) : part(11, 0, true, true);
}

std::vector<BeadPath> SectionContour::flangeWithGap(int flange, double x0, double x1) const
{
	// the outer face runs from +x to -x at the top flange, and from -x to +x at the bottom flange
	BeadPath first = flange > 0 ? part(3, 5, true, false) : part(11, 13, true, false);
	BeadPath second = flange > 0 ? part(6, 8, false, true) : part(14, 0, false, true);
	const double y = first.points.back().y;
	first.points.push_back({ flange > 0 ? std::max(x0, x1) : std::min(x0, x1), y });
	second.points.insert(second.points.begin(), { flange > 0 ? std::min(x0, x1) : std::max(x0, x1), y });
	return { first, second };
}

std::vector<BeadPath> SectionContour::flangeInside(int flange) const
{
	return flange > 0 ? std::vector<BeadPath>{ part(3, 4, true, false), part(7, 8, false, true) } : std::vector<BeadPath>{ part(11, 12, true, false), part(15, 0, false, true) };
}

BeadPath SectionContour::between(int side) const
{
	return side > 0 ? part(15, 4, false, false) : part(7, 12, false, false);
}

BeadPath SectionContour::side(int side) const
{
	return side > 0 ? part(14, 5, false, false) : part(6, 13, false, false);
}

BeadPath circlePath(double radius, int segments)
{
	BeadPath path;
	path.loop = true;
	const double outside = radius / std::cos(PI / segments);
	for (int i = 0; i < segments; ++i)
	{
		const double angle = 2 * PI * i / segments;
		path.points.push_back({ outside * std::cos(angle), outside * std::sin(angle) });
	}
	return path;
}

namespace
{
	double sign(const BevelJoint& j) { return j.y_outer > j.y_inner ? 1.0 : -1.0; }
}

Vec3 BevelJoint::root(double x) const
{
	return { x, y_inner + sign(*this) * root_face, 0 };
}

Vec3 BevelJoint::edge(double x) const
{
	// the bevel rises from the root towards the outer face. It ends where it meets this face, which rises from the plate along 'up'
	const double s = sign(*this), c = std::cos(angle * PI / 180), t = std::sin(angle * PI / 180);
	const Vec3 r = root(x);
	const double way = (y_outer - r.y) / (s * c - t * up.y / up.z);
	return { x, r.y + way * s * c, way * t };
}

Vec3 BevelJoint::cutPoint() const
{
	return root((x0 + x1) / 2);
}

Vec3 BevelJoint::cutNormal() const
{
	return { 0, sign(*this) * std::sin(angle * PI / 180), -std::cos(angle * PI / 180) };
}

Mesh BevelJoint::groove() const
{
	const double s = sign(*this);
	std::vector<BeadSection> sections;
	for (double x : { x0, x1 })
	{
		sections.push_back({ root(x), Vec3{ x, y_outer + s * cap, 0 }, edge(x) });
	}
	return sweepBead(sections);
}
