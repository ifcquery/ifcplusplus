#include "Plants.h"

#include <algorithm>
#include <functional>

PartDef* Plants::rock(int variant)
{
	PartDef*& part = made[fmt("rock%d", variant)];
	if (part) { return part; }
	// convex shape between random planes, 1 m wide: it is scaled by the choice of the variant
	Random r(300 + variant);
	const double size = variant < 4 ? 380 : variant < 8 ? 620 : 1000, tall = variant % 4 == 3 ? 1.35 : 0.62;
	std::vector<std::pair<Vec3, double> > planes;
	for (int i = 0; i < 17; ++i)
	{
		const double up = r.between(-1, 1), w = r.between(0, 2 * PI), k = std::sqrt(1 - up * up);
		planes.push_back({ { k * std::cos(w), k * std::sin(w), up }, r.between(0.36, 0.5) });
	}
	Mesh m = cushion(1, 1, 1, 2, 40, 23);
	m.transform([&](const Vec3& p)
	{
		const Vec3 d = normalized(p);
		double sum = std::exp(-0.56 * 28);		// smooth minimum: the edges between the planes are worn
		for (const auto& [n, distance] : planes) { const double c = dot(d, n); if (c > 0.05) { sum += std::exp(-distance / c * 28); } }
		const double reach = -std::log(sum) / 28;
		return Vec3{ d.x * reach * size, d.y * reach * size * 0.78, std::max(-170.0, d.z * reach * size * tall) };
	});
	part = a.part(Kind::PLANTER, fmt("Garden rock %.1f m", size / 1000), "weathered granite, set a third into the ground", "Granite", variant % 3 ? "rock" : "rock dark", { a.mesh(m) });
	part->weight = size * size * size * tall * 1e-9 * 0.36 * 2700;
	return part;
}

PartDef* Plants::clump(int variant)
{
	PartDef*& part = made[fmt("clump%d", variant)];
	if (part) { return part; }
	// 0 and 1: iris, 2: fern, 3: sedge
	Random r(500 + variant);
	Mesh m;
	const int blades = variant == 2 ? 26 : variant == 3 ? 70 : 34;
	const double height = variant == 2 ? 430 : variant == 3 ? 300 : 720, wide = variant == 2 ? 34 : variant == 3 ? 4 : 11;
	for (int i = 0; i < blades; ++i)
	{
		const double turn = r.between(0, 2 * PI), h = height * r.between(0.65, 1.1), reach = h * (variant < 2 ? r.between(0.05, 0.35) : r.between(0.3, 0.95)), b = r.between(0, variant < 2 ? 130 : 50);
		const Vec3 out = { std::cos(turn), std::sin(turn), 0 }, side = { -out.y * wide, out.x * wide, 0 };
		const Vec3 p0 = out * b, p1 = p0 + out * (reach * 0.35) + Vec3{ 0, 0, h * 0.62 }, p2 = p0 + out * reach + Vec3{ 0, 0, h * (variant < 2 ? 0.98 : 0.78) };
		const int n = static_cast<int>(m.points.size());
		for (const Vec3& p : { p0 - side * 0.4, p0 + side * 0.4, p0 + out * 3, p1 - side, p1 + side, p1 + out * 3, p2 }) { m.points.push_back(p); }
		for (const std::array<int, 3>& q : { std::array<int, 3>{ 0, 1, 2 }, { 0, 3, 4 }, { 0, 4, 1 }, { 1, 4, 5 }, { 1, 5, 2 }, { 2, 5, 3 }, { 2, 3, 0 }, { 3, 6, 4 }, { 4, 6, 5 }, { 5, 6, 3 } }) { m.triangles.push_back({ n + q[0], n + q[1], n + q[2] }); }
	}
	std::vector<Body> b = { a.mesh(m, variant == 2 ? "leaf light" : variant == 3 ? "grass" : "leaf") };
	if (variant < 2)
	{
		Mesh flowers;
		for (int i = 0; i < 5; ++i)
		{
			const Vec3 top = { r.between(-150, 150), r.between(-150, 150), r.between(690, 850) };
			b.push_back(a.cylinder({ top.x * 0.4, top.y * 0.4, 0 }, top, 8, "leaf"));
			for (int k = 0; k < 6; ++k)
			{
				Mesh petal = cushion(38, 8, 85, 2, 6, 5);
				const double w = k * PI / 3, lean = k % 2 ? 2.2 : 0.3;
				petal.place(frameZX(top + Vec3{ 26 * std::cos(w), 26 * std::sin(w), k % 2 ? 0.0 : 34.0 }, { std::cos(w) * lean, std::sin(w) * lean, k % 2 ? -0.35 : 1 }, { -std::sin(w), std::cos(w), 0 }));
				flowers.append(petal);
			}
		}
		b.push_back(a.mesh(flowers, "iris"));
	}
	const char* names[] = { "Water iris", "Water iris", "Fern", "Sedge" };
	part = a.part(Kind::GRASS, names[variant], fmt("height %.0f mm", height), "Plants", "leaf", b);
	part->weight = 2;
	return part;
}

PartDef* Plants::azalea(int variant)
{
	PartDef*& part = made[fmt("azalea%d", variant)];
	if (part) { return part; }
	Random r(520 + variant);
	const double d = variant % 2 ? 950 : 640, h = d * 0.78;
	const Vec3 middle = { 0, 0, h * 0.42 };
	Mesh body = cushion(d * 0.78, d * 0.78, h * 0.86, 2.2, 28, 14);
	body.place(frameAt(middle));
	std::vector<Body> b = { a.mesh(body, "leaf dark"), a.mesh(Furniture::leaves(r, variant % 2 ? 3000 : 1500, middle, { d * 0.5, d * 0.5, h * 0.54 }, 52, 27), variant < 2 ? "leaf" : "leaf dark") };
	if (variant >= 2) { b.push_back(a.mesh(Furniture::leaves(r, variant % 2 ? 700 : 380, middle, { d * 0.52, d * 0.52, h * 0.56 }, 42, 40), "blossom")); }
	part = a.part(Kind::GRASS, "Clipped azalea", fmt("karikomi, diameter %.0f mm", d), "Plants", "leaf dark", b);
	part->height = h;
	part->weight = d * 0.06;
	return part;
}

PartDef* Plants::maple(int variant)
{
	PartDef*& part = made[fmt("maple%d", variant)];
	if (part) { return part; }
	Random r(540 + variant);
	Mesh wood, foliage[2];
	int number = 0;
	// flat layers of leaves at the ends of the branches
	std::function<void(const Vec3&, const Vec3&, double, double, int)> grow = [&](const Vec3& from, const Vec3& direction, double length, double radius, int order)
	{
		std::vector<Vec3> path = { from };
		Vec3 d = direction;
		for (int i = 0; i < 3; ++i) { d = normalized(d + Vec3{ r.between(-0.22, 0.22), r.between(-0.22, 0.22), order == 0 ? 0.1 : -0.06 }); path.push_back(path.back() + d * (length / 3)); }
		wood.append(taperedTube(path, { radius, radius * 0.85, radius * 0.7, radius * 0.5 }, order < 2 ? 9 : 5));
		if (order == 3) { foliage[++number % 2].append(Furniture::leaves(r, 42, path[3], { 260, 260, 60 }, 78, 62)); return; }
		if (order >= 1)
		{
			for (const Vec3& p : { path[2], path[3] }) { foliage[++number % 2].append(Furniture::leaves(r, order == 1 ? 60 : 95, p + Vec3{ 0, 0, 30 }, { 400, 400, 75 }, 82, 66)); }
		}
		const int children = order == 0 ? 6 : 5;
		for (int i = 0; i < children; ++i)
		{
			const double s = (order == 0 ? 0.45 : 0.3) + (order == 0 ? 0.55 : 0.7) * i / (children - 1), k = s * 3, turn = i * 2.4 + r.between(-0.4, 0.4);
			const int j = std::min(2, static_cast<int>(k));
			const Vec3 start = path[j] + (path[j + 1] - path[j]) * (k - j), sideways = { std::cos(turn), std::sin(turn), order == 0 ? r.between(0.25, 0.7) : r.between(-0.1, 0.35) };
			grow(start, normalized(sideways + d * (order == 0 ? 0.35 : 0.7)), length * r.between(order == 0 ? 0.75 : 0.5, order == 0 ? 1.0 : 0.72), radius * 0.45, order + 1);
		}
	};
	for (int i = 0; i < 2; ++i) { const double w = 0.6 + PI * i + r.between(-0.4, 0.4); grow({ 50 * std::cos(w), 50 * std::sin(w), -160 }, normalized({ 0.42 * std::cos(w), 0.42 * std::sin(w), 1 }), 2150 + 250 * variant, 82, 0); }
	double height = 0;
	for (const Mesh& m : foliage) { for (const Vec3& p : m.points) { height = std::max(height, p.z); } }
	part = a.part(Kind::TREE, "Red maple", fmt("Acer palmatum, solitary plant, height %.1f m", height / 1000), "Plants", "leaf maple", { a.mesh(wood, "bark"), a.mesh(foliage[0], "leaf maple"), a.mesh(foliage[1], variant == 1 ? "leaf maple light" : "leaf maple") });
	part->height = height;
	part->weight = 480;
	return part;
}

PartDef* Plants::pine(bool small)
{
	PartDef*& part = made[small ? "pine small" : "pine"];
	if (part) { return part; }
	Random r(small ? 561 : 562);
	const double k = small ? 0.56 : 1;
	Mesh wood, needles, inside;
	const std::vector<Vec3> trunk = { { 0, 0, -200 }, { 110, 40, 500 }, { 460, 120, 1150 }, { 380, -120, 1800 }, { -60, -200, 2350 }, { -120, 40, 2900 }, { 90, 110, 3350 } };
	auto scaled = [&](std::vector<Vec3> p) { for (Vec3& v : p) { v = { v.x * k, v.y * k, v.z < 0 ? v.z : v.z * k }; } return p; };
	wood.append(taperedTube(scaled(trunk), { 150 * k, 125 * k, 105 * k, 88 * k, 68 * k, 48 * k, 26 * k }, 11));
	auto cloud = [&](const Vec3& c, double size)
	{
		// each cloud is flat below and round above
		Mesh m = cushion(2 * size * 0.74, 2 * size * 0.62, size * 0.5, 2.3, 24, 12);
		m.place(frameAt(c));
		m.transform([&](const Vec3& p) { return Vec3{ p.x, p.y, p.z > c.z ? p.z : c.z + (p.z - c.z) * 0.35 }; });
		inside.append(m);
		Mesh n = Furniture::leaves(r, static_cast<int>(1900 * size * size / 250000), c + Vec3{ 0, 0, size * 0.06 }, { size, size * 0.86, size * 0.36 }, 95, 9);
		needles.append(n);
	};
	struct Limb { int at; double turn, reach, rise, size; };
	for (const Limb& l : { Limb{ 1, 200, 1050, 120, 560 }, Limb{ 2, -20, 1000, 60, 600 }, Limb{ 2, 95, 1050, 150, 520 }, Limb{ 3, 250, 1050, 40, 540 }, Limb{ 3, 20, 700, 120, 440 }, Limb{ 4, 170, 950, 60, 500 }, Limb{ 4, 60, 780, 140, 440 }, Limb{ 5, 300, 640, 60, 400 }, Limb{ 5, 150, 560, 160, 340 } })
	{
		const Vec3 from = trunk[l.at], out = { std::cos(l.turn * PI / 180), std::sin(l.turn * PI / 180), 0 }, to = from + out * l.reach + Vec3{ 0, 0, l.rise };
		wood.append(taperedTube(scaled({ from, from + out * (l.reach * 0.4) + Vec3{ 0, 0, l.rise + 90 }, to }), { 46 * k, 34 * k, 16 * k }, 7));
		cloud(Vec3{ to.x, to.y, to.z + 30 } * k, l.size * k);
	}
	cloud(Vec3{ 90, 110, 3400 } * k, 470 * k);
	part = a.part(Kind::TREE, small ? "Pine bonsai" : "Cloud-pruned pine", fmt("niwaki, Pinus thunbergii, height %.1f m", 3.6 * k), "Plants", "leaf pine", { a.mesh(wood, "bark"), a.mesh(inside, "leaf dark"), a.mesh(needles, "leaf pine") });
	part->height = 3600 * k;
	part->weight = small ? 120 : 550;
	return part;
}

PartDef* Plants::bamboo(int variant)
{
	PartDef*& part = made[fmt("bamboo%d", variant)];
	if (part) { return part; }
	Random r(580 + variant);
	Mesh culms, leaves[2];
	for (int i = 0; i < 9; ++i)
	{
		const double x = r.between(-480, 480), y = r.between(-480, 480), h = r.between(3300, 4900), radius = r.between(14, 24), lean = r.between(0, 330), turn = r.between(0, 2 * PI);
		std::vector<Vec3> path;
		std::vector<double> radii;
		const int nodes = static_cast<int>(h / 300);
		auto point = [&](double z) { const double s = z / h; return Vec3{ x + lean * s * s * std::cos(turn), y + lean * s * s * std::sin(turn), z }; };
		path.push_back(point(-40)); radii.push_back(radius);
		for (int k = 1; k < nodes; ++k)
		{
			const double z = k * h / nodes, q = radius * (1 - 0.72 * z / h);
			for (const auto& [dz, thick] : { std::make_pair(-9.0, 1.0), std::make_pair(0.0, 1.22), std::make_pair(9.0, 1.0) }) { path.push_back(point(z + dz)); radii.push_back(q * thick); }
		}
		path.push_back(point(h)); radii.push_back(2);
		culms.append(taperedTube(path, radii, 7));
		for (int k = 0; k < 6; ++k) { leaves[(i + k) % 2].append(Furniture::leaves(r, 38, point(h * (0.42 + 0.115 * k)) + Vec3{ r.between(-150, 150), r.between(-150, 150), 0 }, { 330 - 25.0 * k, 330 - 25.0 * k, 230 }, 165, 21)); }
	}
	part = a.part(Kind::TREE, "Bamboo", "Phyllostachys, height 3.3 to 4.9 m, with a root barrier", "Plants", "bamboo green", { a.mesh(culms, "bamboo green"), a.mesh(leaves[0], "leaf bamboo"), a.mesh(leaves[1], "leaf light") });
	part->height = 4900;
	part->weight = 90;
	return part;
}

PartDef* Plants::planting(int variant)
{
	PartDef*& part = plantings[variant];
	if (part) { return part; }
	Random r(900 + variant);
	std::vector<Body> bodies;
	auto clump = [&](double x, double y, double height, int blades, const std::string& style)
	{
		// each blade is bent outwards, with a triangular cross section
		Mesh m;
		for (int i = 0; i < blades; ++i)
		{
			const double turn = r.between(0, 2 * PI), h = height * r.between(0.65, 1.1), reach = h * r.between(0.12, 0.62), w = r.between(3.5, 6), b = r.between(0, 70);
			const Vec3 out = { std::cos(turn), std::sin(turn), 0 }, side = { -out.y * w, out.x * w, 0 };
			const Vec3 p0 = Vec3{ x, y, 0 } + out * b, p1 = p0 + out * (reach * 0.32) + Vec3{ 0, 0, h * 0.62 }, p2 = p0 + out * reach + Vec3{ 0, 0, h * 0.93 };
			const int n = static_cast<int>(m.points.size());
			for (const Vec3& p : { p0 - side, p0 + side, p0 + out * 3, p1 - side, p1 + side, p1 + out * 3, p2 }) { m.points.push_back(p); }
			for (const std::array<int, 3>& f : { std::array<int, 3>{ 0, 1, 2 }, { 0, 3, 4 }, { 0, 4, 1 }, { 1, 4, 5 }, { 1, 5, 2 }, { 2, 5, 3 }, { 2, 3, 0 }, { 3, 6, 4 }, { 4, 6, 5 }, { 5, 6, 3 } }) { m.triangles.push_back({ n + f[0], n + f[1], n + f[2] }); }
		}
		bodies.push_back(a.mesh(m, style));
	};
	auto shrub = [&](double x, double y, double size, const std::string& style) { bodies.push_back(a.mesh(Furniture::leaves(r, 190, { x, y, size * 0.62 }, { size * 0.75, size * 0.75, size * 0.6 }, 95, 42), style)); };
	const char* names[] = { "Feather grass", "Low shrubs", "Fountain grass with shrubs", "Sedge" };
	for (int i = 0; i < 3; ++i)
	{
		for (int k = 0; k < 3; ++k)
		{
			const double x = -450 + 450 * i + r.between(-90, 90), y = -450 + 450 * k + r.between(-90, 90);
			switch (variant % 4)
			{
			case 0: clump(x, y, r.between(480, 700), 46, (i + k) % 3 ? "grass" : "grass dry"); break;
			case 1: shrub(x, y, r.between(330, 460), (i + k) % 2 ? "leaf dark" : "leaf"); break;
			case 2: if ((i + k) % 2) { shrub(x, y, r.between(280, 380), "leaf light"); } else { clump(x, y, r.between(560, 800), 60, "grass"); } break;
			default: clump(x, y, r.between(330, 460), 56, (i * k) % 2 ? "leaf light" : "grass"); break;
			}
		}
	}
	part = a.part(Kind::GRASS, names[variant % 4], "planting, 9 plants on 1.35 x 1.35 m", "Plants", "grass", bodies);
	part->weight = 12;
	return part;
}

PartDef* Plants::seat(double length)
{
	// block with a shadow gap and a light at its base
	PartDef* p = a.part(Kind::BENCH, fmt("Seat block %.1f m", length / 1000), "precast concrete, 450 mm high, LED line at the base", "C30/37", "concrete outside", { bx(-length / 2 + 40, -165, 0, length / 2 - 40, 185, 60, "black"), bx(-length / 2, -225, 60, length / 2, 225, 450), bx(-length / 2 + 60, -180, 38, length / 2 - 60, -165, 58, "led") });
	p->length = length;
	return p;
}

PartDef* Plants::tree(int variant)
{
	PartDef*& part = tree_parts[variant];
	if (part) { return part; }
	Random r(1200 + variant);
	const bool large = variant >= 10;
	Mesh wood, foliage[3];
	int twig_number = 0;
	auto twig = [&](const Vec3& from, const Vec3& direction, double length, double cloud, int number)
	{
		const Vec3 to = from + direction * length;
		wood.append(taperedTube({ from, from + direction * (length * 0.5) + Vec3{ 0, 0, length * 0.04 }, to }, { 6, 4.5, 2.5 }, 4));
		foliage[++twig_number % 3].append(Furniture::leaves(r, number, to - direction * (length * 0.25), { cloud, cloud, cloud * 0.62 }, large ? 125 : 105, large ? 66 : 55));
	};
	auto branch = [&](const Vec3& from, const Vec3& direction, double length, double radius, int twigs, double cloud, int number)
	{
		std::vector<Vec3> path = { from };
		Vec3 d = direction;
		for (int i = 0; i < 3; ++i) { d = normalized(d + Vec3{ r.between(-0.15, 0.15), r.between(-0.15, 0.15), 0.12 }); path.push_back(path.back() + d * (length / 3)); }
		wood.append(taperedTube(path, { radius, radius * 0.75, radius * 0.5, radius * 0.25 }, 6));
		for (int i = 0; i < twigs; ++i)
		{
			const double s = 0.35 + 0.65 * i / (twigs - 1.0), k = s * 3;
			const int j = std::min(2, static_cast<int>(k));
			const Vec3 at = path[j] + (path[j + 1] - path[j]) * (k - j), side = normalized(cross(d, { 0, 0, 1 })) * (i % 2 ? 1.0 : -1.0);
			twig(at, normalized(d * r.between(0.4, 0.9) + side * (i == twigs - 1 ? 0.1 : r.between(0.5, 1)) + Vec3{ 0, 0, r.between(-0.1, 0.5) }), length * r.between(0.26, 0.42), cloud, number);
		}
	};
	double height = 0;
	if (large)
	{
		height = variant % 2 ? 9400 : 10300;
		std::vector<Vec3> trunk;
		std::vector<double> radii;
		for (int i = 0; i <= 8; ++i) { const double s = i / 8.0; trunk.push_back({ 160 * std::sin(3 * s + variant), 130 * std::sin(4 * s), -250 + (height * 0.9) * s }); radii.push_back(150 * std::pow(1 - s, 0.7) + 14); }
		radii[0] = 185;
		wood.append(taperedTube(trunk, radii, 12));
		for (int i = 0; i < 24; ++i)
		{
			const double s = 0.3 + 0.68 * i / 23, k = s * 8, turn = i * 2.4 + r.between(-0.3, 0.3), width = std::sin(PI * std::pow((s - 0.22) / 0.82, 0.75));
			const int j = std::min(7, static_cast<int>(k));
			branch(trunk[j] + (trunk[j + 1] - trunk[j]) * (k - j), normalized({ std::cos(turn), std::sin(turn), 0.25 + 0.9 * s }), 900 + 2300 * width, 58 - 40 * s, 7, 560, 68);
		}
	}
	else
	{
		height = 4700 + 250 * (variant % 4);
		const int stems = 6 + variant % 2;
		for (int n = 0; n < stems; ++n)
		{
			const double turn = 2 * PI * n / stems + r.between(-0.3, 0.3), spread = r.between(700, 1250), top = height * r.between(0.62, 0.74);
			std::vector<Vec3> path;
			for (int i = 0; i <= 5; ++i) { const double s = i / 5.0, out = 90 + spread * std::pow(s, 1.25); path.push_back({ out * std::cos(turn) + 45 * std::sin(5 * s + n), out * std::sin(turn) + 45 * std::cos(4 * s + n), -120 + top * s }); }
			wood.append(taperedTube(path, { 46, 39, 33, 28, 22, 15 }, 7));
			for (int i = 0; i < 6; ++i)
			{
				const double s = 0.46 + 0.53 * i / 5, k = s * 5, w = turn + (i % 2 ? 1 : -1) * r.between(0.3, 1.25);
				const int j = std::min(4, static_cast<int>(k));
				branch(path[j] + (path[j + 1] - path[j]) * (k - j), normalized({ std::cos(w), std::sin(w), r.between(0.45, 1.1) }), r.between(850, 1350), 15, 5, 370, 56);
			}
		}
	}
	part = a.part(Kind::TREE, large ? "Honey locust" : "Juneberry, several stems", fmt("height %.1f m", height / 1000), "Plants", "leaf", { a.mesh(wood, "bark"), a.mesh(foliage[0], "leaf"), a.mesh(foliage[1], "leaf light"), a.mesh(foliage[2], "leaf dark") });
	part->height = height;
	part->weight = large ? 1400 : 350;
	return part;
}
