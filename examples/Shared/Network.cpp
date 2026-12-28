#include "Network.h"

#include <algorithm>
#include <array>
#include <stdexcept>


double Size::across(const Vec3& flow, const Vec3& direction) const
{
	if (round())
	{
		return w;
	}
	if (std::abs(flow.z) > 0.9)
	{
		return std::abs(direction.x) > 0.9 ? w : h;
	}
	return std::abs(direction.z) > 0.9 ? h : w;
}

std::string Network::sizeName(const Medium& m, Size s) const
{
	return s.round() ? fmt("%s %.0f", m.type == Medium::PIPE ? "Pipe" : "Round duct", s.w) : fmt("%s %.0f x %.0f", m.type == Medium::TRAY ? "Cable tray" : "Duct", s.w, s.h);
}

void Network::join(const Medium& m, int level, const Element& plant_side, const Element& room_side, const Vec3& point)
{
	if (plant_side.valid() && room_side.valid())
	{
		a.connect(t.system(m.flow, level), m.returns ? room_side : plant_side, m.returns ? plant_side : room_side, point);
		use(m, plant_side, point);
		use(m, room_side, point);
		links[&m].emplace_back(plant_side.id, room_side.id);
		if (!ends_of.count(plant_side.id))
		{
			plants[&m].insert(plant_side.id);
		}
	}
}

void Network::addEnd(const Medium& m, int level, const Element& e, const Vec3& point, const Vec3& direction, Size size)
{
	ends_of[e.id].push_back(ends.size());
	ends.push_back({ &m, e, level, point, direction, size });
}

void Network::use(const Medium& m, const Element& e, const Vec3& point)
{
	const auto it = ends_of.find(e.id);
	if (it == ends_of.end())
	{
		return;		// a machine or a device
	}
	size_t best = it->second.front();
	for (size_t i : it->second)
	{
		if (length(ends[i].point - point) < length(ends[best].point - point)) { best = i; }
	}
	if (length(ends[best].point - point) > 1)
	{
		throw std::runtime_error(fmt("join: %s %s has no end at %.0f %.0f %.0f", m.name, sizeName(m, ends[best].size).c_str(), point.x, point.y, point.z));
	}
	ends[best].used = true;
}

void Network::attach(const Medium& m, int level, const Vec3& on, const Element& element, const Vec3& other, bool plant_side)
{
	attachments.push_back({ &m, level, on, element, other, plant_side });
}

void Network::finish(std::ostream& log, bool dampers)
{
	// connections with the side of a pipe or tray
	std::map<std::pair<const Medium*, int>, std::vector<size_t> > first_ends;
	for (const auto& [element, list] : ends_of) { first_ends[{ ends[list[0]].medium, ends[list[0]].level }].push_back(list[0]); }
	for (Attachment& at : attachments)
	{
		double best = 1e9, best_other = 1e9;
		Element side;
		for (size_t i : first_ends[{ at.medium, at.level }])
		{
			const std::vector<size_t>& list = ends_of[ends[i].element.id];
			const Vec3 &p = ends[list[0]].point, &q = ends[list[1]].point, d = q - p;
			const double s = std::max(0.0, std::min(1.0, dot(at.on - p, d) / dot(d, d))), distance = length(p + d * s - at.on);
			if (distance < best) { best = distance; side = ends[i].element; }
			for (size_t k : list)
			{
				const double v = length(ends[k].point - at.other);
				if (v < best_other && !at.element.valid()) { best_other = v; if (v < 1) { at.element = ends[k].element; ends[k].used = true; } }
			}
		}
		if (best > 60 || !at.element.valid())
		{
			throw std::runtime_error(fmt("attach: no %s at %.0f %.0f %.0f", at.medium->name, at.on.x, at.on.y, at.on.z));
		}
		const Element &from = at.plant_side ? at.element : side, &to = at.plant_side ? side : at.element;
		a.connect(t.system(at.medium->flow, at.level), at.medium->returns ? to : from, at.medium->returns ? from : to, at.on);
		links[at.medium].emplace_back(from.id, to.id);
	}
	auto cell = [](double v) { return std::lround(v / 10); };
	// ends that meet
	std::map<std::array<long, 3>, std::vector<size_t> > open;
	for (size_t i = 0; i < ends.size(); ++i)
	{
		if (!ends[i].used) { open[{ cell(ends[i].point.x), cell(ends[i].point.y), cell(ends[i].point.z) }].push_back(i); }
	}
	std::map<const Medium*, std::map<int, std::vector<std::pair<int, int> > > > meeting;	// element: neighbour, end
	size_t caps = 0;
	for (size_t i = 0; i < ends.size(); ++i)
	{
		if (ends[i].used) { continue; }
		const Vec3& p = ends[i].point;
		for (long dx = -1; dx <= 1; ++dx) { for (long dy = -1; dy <= 1; ++dy) { for (long dz = -1; dz <= 1; ++dz)
		{
			const auto it = open.find({ cell(p.x) + dx, cell(p.y) + dy, cell(p.z) + dz });
			if (it == open.end()) { continue; }
			for (size_t k : it->second)
			{
				if (k > i && !ends[k].used && !ends[i].used && ends[k].medium == ends[i].medium && length(ends[k].point - p) < 1 && dot(ends[k].direction, ends[i].direction) < -0.99)
				{
					meeting[ends[i].medium][ends[i].element.id].emplace_back(ends[k].element.id, static_cast<int>(i));
					meeting[ends[i].medium][ends[k].element.id].emplace_back(ends[i].element.id, static_cast<int>(k));
					ends[i].used = ends[k].used = true;
				}
			}
		} } }
	}
	// a machine that is supplied through pipes by another one is not the plant, like a pump behind a tank. With dampers, the same for ducts: a fire damper
	for (auto& [medium, machines] : plants)
	{
		if (medium->type == Medium::PIPE || dampers) { for (const auto& link : links[medium]) { if (!ends_of.count(link.second)) { machines.erase(link.second); } } }
	}
	// from the plant through the network: the new connections get the direction in which they are reached
	std::map<const Medium*, std::set<int> > reached;
	for (const auto& [medium, machines] : plants)
	{
		std::map<int, std::vector<int> > neighbours;
		for (const auto& [p, q] : links[medium]) { neighbours[p].push_back(q); neighbours[q].push_back(p); }
		std::vector<int> queue(machines.begin(), machines.end());
		std::set<int>& seen = reached[medium];
		seen.insert(machines.begin(), machines.end());
		for (size_t i = 0; i < queue.size(); ++i)
		{
			const int e = queue[i];
			for (int next : neighbours[e]) { if (seen.insert(next).second) { queue.push_back(next); } }
			for (const auto& [next, index] : meeting[medium][e])
			{
				if (seen.insert(next).second)
				{
					const End& end = ends[index];
					Element other;
					other.id = next;
					for (size_t k : ends_of[next]) { other = ends[k].element; }
					a.connect(t.system(medium->flow, end.level), medium->returns ? other : end.element, medium->returns ? end.element : other, end.point);
					queue.push_back(next);
				}
			}
		}
	}
	for (const End& e : ends)
	{
		if (!reached[e.medium].count(e.element.id))
		{
			throw std::runtime_error(fmt("%s on level %d is not connected with a plant, at %.0f %.0f %.0f", e.medium->name, e.level, e.point.x, e.point.y, e.point.z));
		}
	}
	for (const End& e : ends)
	{
		// trays stay open, and the stacks of the waste water end above the roof
		if (e.used || e.medium->type == Medium::TRAY || e.medium->flow == Flow::WASTE_WATER)
		{
			continue;
		}
		const bool pipe = e.medium->type == Medium::PIPE;
		const double l = pipe ? std::max(6.0, std::min(30.0, e.size.w * 0.25)) : 2;
		const Frame f = frameZY(e.point, e.direction, std::abs(e.direction.z) > 0.9 ? Vec3{ 0, 1, 0 } : Vec3{ 0, 0, 1 });
		PartDef* part = a.part(pipe ? Kind::PIPE_CAP : Kind::DUCT_CAP, "End cap, " + sizeName(*e.medium, e.size), e.medium->name, e.medium->material, e.medium->style,
			{ e.size.round() ? a.cylinder({ 0, 0, 0 }, { 0, 0, l }, e.size.w) : a.box(-e.size.w / 2, -e.size.h / 2, 0, e.size.w / 2, e.size.h / 2, l) });
		a.connect(t.system(e.medium->flow, e.level), e.element, a.place(part, f, t.where(t.levelAt(e.level, e.point.z), e.point.x, e.point.y)), e.point);
		++caps;
	}
	log << "Networks: all " << ends_of.size() << " ducts, pipes, trays and fittings are connected with a plant, " << caps << " end caps\n";
}

Element Network::segment(const Medium& m, int level, const Vec3& from, const Vec3& to, Size s)
{
	const Vec3 axis = to - from;
	const double l = length(axis);
	const Frame f = frameZY(from, axis, std::abs(axis.z) > 0.9 * l ? Vec3{ 0, 1, 0 } : Vec3{ 0, 0, 1 });
	const double wall = m.type == Medium::DUCT ? 1 : s.w > 100 ? 4 : s.w > 40 ? 2.6 : 1.5;
	const Profile* profile = m.type == Medium::TRAY ? a.polygon({ { -s.w / 2, -s.h / 2 }, { s.w / 2, -s.h / 2 }, { s.w / 2, s.h / 2 }, { s.w / 2 - 1.5, s.h / 2 }, { s.w / 2 - 1.5, 1.5 - s.h / 2 }, { 1.5 - s.w / 2, 1.5 - s.h / 2 }, { 1.5 - s.w / 2, s.h / 2 }, { -s.w / 2, s.h / 2 } })
		: s.round() ? a.ring(s.w, s.w - 2 * wall) : a.hollow(s.w, s.h, wall, 0);
	PartDef* part = a.part(m.type == Medium::DUCT ? Kind::DUCT : m.type == Medium::PIPE ? Kind::PIPE : Kind::CABLE_TRAY, sizeName(m, s), m.name, m.material, m.style, { a.extrude(profile, Frame{}, l) });
	part->length = l;
	const Vec3 middle = (from + to) * 0.5;
	const Element e = a.place(part, f, t.where(t.levelAt(level, middle.z), middle.x, middle.y));
	a.assign(t.system(m.flow, level), e);
	pieces.push_back({ t.levelAt(level, middle.z), from, to, s });
	addEnd(m, level, e, from, axis * (-1 / l), s);
	addEnd(m, level, e, to, axis * (1 / l), s);
	return e;
}

Element Network::bend(const Medium& m, int level, const Vec3& corner, const Vec3& from, const Vec3& to, Size s, double leg)
{
	// drawn in the plane of the bend: x along the first leg, y along the second one
	const double turn = std::acos(std::max(-1.0, std::min(1.0, dot(from, to))));
	if (std::abs(turn - PI / 2) > 0.001) { return flatBend(m, level, corner, from, to, s, leg, turn); }
	const Frame f = { corner, from, to, cross(from, to) };
	std::vector<Body> body;
	const int n = 6;
	if (s.round())
	{
		// straight at both ends, so that the ends are square
		const double r = 0.85 * leg;
		std::vector<Vec3> path = { { -leg, 0, 0 } };
		for (int i = 0; i <= n; ++i)
		{
			const double angle = PI / 2 * i / n;
			path.push_back({ -r + r * std::sin(angle), r - r * std::cos(angle), 0 });
		}
		path.push_back({ 0, leg, 0 });
		body.push_back(a.tube(path, s.w / 2));
	}
	else
	{
		const double half = s.across(from, to) / 2, deep = s.across(from, f.z);
		Polygon p;
		for (int side = 0; side < 2; ++side)
		{
			for (int i = 0; i <= n; ++i)
			{
				const double angle = PI / 2 * (side ? n - i : i) / n, r = side ? leg - half : leg + half;
				p.push_back({ -leg + r * std::sin(angle), leg - r * std::cos(angle) });
			}
		}
		body.push_back(a.extrude(a.polygon(p), frameAt(0, 0, -deep / 2), deep));
	}
	PartDef* part = a.part(m.type == Medium::PIPE ? Kind::PIPE_BEND : Kind::DUCT_BEND, "Bend 90, " + sizeName(m, s), m.name, m.material, m.style, body);
	part->weight = s.round() ? leg * s.w * (m.type == Medium::PIPE ? 7e-5 : 4e-5) : 2 * (s.w + s.h) * leg * 1.6 * 8e-6;
	const Element e = a.place(part, f, t.where(t.levelAt(level, corner.z), corner.x, corner.y));
	a.assign(t.system(m.flow, level), e);
	addEnd(m, level, e, corner - from * leg, from * -1, s);
	addEnd(m, level, e, corner + to * leg, to, s);
	return e;
}

// Bend of a pipe with another angle
Element Network::flatBend(const Medium& m, int level, const Vec3& corner, const Vec3& from, const Vec3& to, Size s, double leg, double turn)
{
	const Vec3 side = normalized(to - from * dot(from, to));
	const Frame f = { corner, from, side, cross(from, side) };
	const double straight = 0.15 * leg, tangent = leg - straight, r = tangent / std::tan(turn / 2);
	const int n = std::max(2, static_cast<int>(std::ceil(turn / (PI / 12))));
	std::vector<Vec3> path = { { -leg, 0, 0 } };
	for (int i = 0; i <= n; ++i) { const double angle = turn * i / n; path.push_back({ -tangent + r * std::sin(angle), r - r * std::cos(angle), 0 }); }
	path.push_back({ leg * std::cos(turn), leg * std::sin(turn), 0 });
	PartDef* part = a.part(m.type == Medium::PIPE ? Kind::PIPE_BEND : Kind::DUCT_BEND, fmt("Bend %.1f, ", turn * 180 / PI) + sizeName(m, s), m.name, m.material, m.style, { a.tube(path, s.w / 2) });
	part->weight = leg * s.w * 7e-5;
	const Element e = a.place(part, f, t.where(t.levelAt(level, corner.z), corner.x, corner.y));
	a.assign(t.system(m.flow, level), e);
	addEnd(m, level, e, corner - from * leg, from * -1, s);
	addEnd(m, level, e, corner + to * leg, to, s);
	return e;
}

Element Network::tee(const Medium& m, int level, const Vec3& centre, const Vec3& along, Size s, double half, const Branch& b)
{
	// x along the main, y along the branch
	const Frame f = { centre, along, b.direction, cross(along, b.direction) };
	const double face = s.across(along, b.direction) / 2, end = face + stub(m);
	std::vector<Body> body;
	const Frame x_axis = { { -half, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
	body.push_back(s.round() ? a.extrude(a.circle(s.w), x_axis, 2 * half) : a.box(-half, -face, -s.across(along, f.z) / 2, half, face, s.across(along, f.z) / 2));
	for (double side : { 1.0, -1.0 })
	{
		if (side < 0 && !b.both)
		{
			continue;
		}
		if (b.size.round())
		{
			body.push_back(a.cylinder({ 0, side * (s.round() ? 0 : face), 0 }, { 0, side * end, 0 }, b.size.w));
		}
		else
		{
			const double bx = b.size.across(b.direction, along) / 2, bz = b.size.across(b.direction, f.z) / 2;
			body.push_back(a.box(-bx, side < 0 ? -end : face, -bz, bx, side < 0 ? -face : end, bz));
		}
	}
	PartDef* part = a.part(m.type == Medium::PIPE ? Kind::PIPE_TEE : Kind::DUCT_TEE, (b.both ? "Cross, " : "Tee, ") + sizeName(m, s) + (b.size.round() ? fmt(" / %.0f", b.size.w) : fmt(" / %.0f x %.0f", b.size.w, b.size.h)), m.name, m.material, m.style, body);
	part->weight = s.round() ? half * s.w * (m.type == Medium::PIPE ? 1.6e-4 : 6e-5) : 4 * (s.w + s.h) * half * 8e-6;
	const Element e = a.place(part, f, t.where(t.levelAt(level, centre.z), centre.x, centre.y));
	a.assign(t.system(m.flow, level), e);
	addEnd(m, level, e, centre - along * half, along * -1, s);
	addEnd(m, level, e, centre + along * half, along, s);
	addEnd(m, level, e, centre + b.direction * end, b.direction, b.size);
	if (b.both) { addEnd(m, level, e, centre - b.direction * end, b.direction * -1, b.size); }
	return e;
}

Element Network::run(const Medium& m, int level, const Element& from, const std::vector<Vec3>& path, Size size)
{
	Element last = from;
	Vec3 start = path.front();
	auto straight = [&](const Vec3& end, const Vec3& direction)
	{
		const double l = dot(end - start, direction);
		if (l < -0.01)
		{
			throw std::runtime_error(fmt("run: no space for the bends of %s %s at %.0f %.0f %.0f", m.name, sizeName(m, size).c_str(), end.x, end.y, end.z));
		}
		if (l > 1)
		{
			const Element e = segment(m, level, start, end, size);
			join(m, level, last, e, start);
			last = e;
		}
		start = end;
	};
	for (size_t i = 1; i < path.size(); ++i)
	{
		const Vec3 d = normalized(path[i] - path[i - 1]);
		if (i + 1 == path.size())
		{
			straight(path[i], d);
			break;
		}
		const Vec3 next = normalized(path[i + 1] - path[i]);
		const double leg = size.round() ? size.w * (m.type == Medium::PIPE ? 0.9 : 1.0) : size.across(d, next) / 2 + 30;
		straight(path[i] - d * leg, d);
		const Element e = bend(m, level, path[i], d, next, size, leg);
		join(m, level, last, e, start);
		last = e;
		start = path[i] + next * leg;
	}
	return last;
}

Element Network::main(const Medium& m, int level, const Vec3& from, const Vec3& to, Size size, std::vector<Branch>& branches, double feed)
{
	const Vec3 d = normalized(to - from);
	const double l = length(to - from);
	std::vector<Branch*> order;
	for (Branch& b : branches)
	{
		order.push_back(&b);
	}
	std::sort(order.begin(), order.end(), [](const Branch* p, const Branch* q) { return p->at < q->at; });
	struct Piece
	{
		Element element;
		double from, to;
	};
	std::vector<Piece> pieces;
	double x = 0;
	auto straight = [&](double end)
	{
		if (end - x < -0.01)
		{
			throw std::runtime_error(fmt("main: tees of %s overlap at %.0f %.0f %.0f", m.name, (from + d * end).x, (from + d * end).y, (from + d * end).z));
		}
		if (end - x > 1)
		{
			const double longest = m.type == Medium::PIPE ? 6000 : m.type == Medium::TRAY ? 3000 : 1e9;
			const int n = std::max(1, static_cast<int>(std::ceil((end - x) / longest - 1e-6)));
			const double step = (end - x) / n;
			for (int i = 0; i < n; ++i)
			{
				pieces.push_back({ segment(m, level, from + d * (x + i * step), from + d * (x + (i + 1) * step), size), x + i * step, x + (i + 1) * step });
			}
		}
		x = std::max(x, end);
	};
	for (Branch* b : order)
	{
		const double half = b->size.across(b->direction, d) / 2 + (m.type == Medium::PIPE ? 15 : 40), end = branchEnd(m, d, b->direction, size);
		straight(b->at - half);
		const Vec3 centre = from + d * b->at;
		b->tee = tee(m, level, centre, d, size, half, *b);
		b->end = centre + b->direction * end;
		b->end2 = centre - b->direction * end;
		pieces.push_back({ b->tee, x, b->at + half });
		x = b->at + half;
	}
	if (l > x)
	{
		straight(l);
	}
	for (size_t i = 0; i + 1 < pieces.size(); ++i)
	{
		const bool forward = pieces[i].to >= feed;
		join(m, level, pieces[forward ? i : i + 1].element, pieces[forward ? i + 1 : i].element, from + d * pieces[i].to);
	}
	return pieces.empty() ? Element{} : pieces.back().element;
}

Element Network::device(const Medium& m, int level, PartDef* part, const Frame& at, const Element& from, const Vec3& point)
{
	const Element e = a.place(part, at, t.where(level, at.o.x, at.o.y));
	a.assign(t.system(m.flow, level), e);
	join(m, level, from, e, point);
	return e;
}
