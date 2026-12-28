#include "Furniture.h"

#include <algorithm>

namespace
{
	// Closed panel with constant thickness: 'middle' gives the points of its middle surface, 'normal' the direction of the thickness
	Mesh panel(int nu, int nv, double thickness, const std::function<Vec3(double, double)>& middle)
	{
		Mesh mesh;
		auto normal = [&](double u, double v)
		{
			const double e = 0.01;
			return normalized(cross(middle(std::min(u + e, 1.0), v) - middle(std::max(u - e, 0.0), v), middle(u, std::min(v + e, 1.0)) - middle(u, std::max(v - e, 0.0))));
		};
		for (int side = 0; side < 2; ++side)
		{
			for (int j = 0; j <= nv; ++j)
			{
				for (int i = 0; i <= nu; ++i)
				{
					const double u = double(i) / nu, v = double(j) / nv;
					mesh.points.push_back(middle(u, v) + normal(u, v) * (side == 0 ? thickness / 2 : -thickness / 2));
				}
			}
		}
		const int back = (nu + 1) * (nv + 1);
		auto id = [&](int i, int j) { return j * (nu + 1) + i; };
		auto quad = [&](int p, int q, int r, int s) { mesh.triangles.push_back({ p, q, r }); mesh.triangles.push_back({ p, r, s }); };
		for (int j = 0; j < nv; ++j)
		{
			for (int i = 0; i < nu; ++i)
			{
				quad(id(i, j), id(i + 1, j), id(i + 1, j + 1), id(i, j + 1));
				quad(back + id(i, j + 1), back + id(i + 1, j + 1), back + id(i + 1, j), back + id(i, j));
			}
		}
		for (int i = 0; i < nu; ++i)
		{
			quad(back + id(i, 0), back + id(i + 1, 0), id(i + 1, 0), id(i, 0));
			quad(id(i, nv), id(i + 1, nv), back + id(i + 1, nv), back + id(i, nv));
		}
		for (int j = 0; j < nv; ++j)
		{
			quad(id(0, j), id(0, j + 1), back + id(0, j + 1), back + id(0, j));
			quad(back + id(nu, j), back + id(nu, j + 1), id(nu, j + 1), id(nu, j));
		}
		return mesh;
	}
}

Body Furniture::soft(double dx, double dy, double dz, const Vec3& centre, const std::string& style, double exponent)
{
	Mesh m = cushion(dx, dy, dz, exponent, 20, 8);
	m.place(frameAt(centre));
	return a.mesh(m, style);
}

PartDef* Furniture::piece(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double weight, const std::vector<Body>& bodies)
{
	PartDef* p = a.part(kind, name, description, material, style, bodies);
	p->weight = weight;
	return p;
}

// ---- work places --------------------------------------------------------------------------------------------------
PartDef* Furniture::desk(bool oak)
{
	return once(fmt("desk%d", oak), [&]
	{
		const std::string top = oak ? "oak" : "white";
		std::vector<Body> b = { slab(1600, 800, 715, 740, 25, top) };
		for (double x : { -640.0, 640.0 })
		{
			b.push_back(slab(70, 700, 0, 28, 20, "white", x));
			b.push_back(bx(x - 40, -30, 28, x + 40, 30, 420, "white"));
			b.push_back(bx(x - 33, -24, 420, x + 33, 24, 685, "chrome"));
			b.push_back(bx(x - 25, -330, 685, x + 25, 330, 715, "white"));
		}
		b.push_back(bx(-600, -25, 640, 600, 25, 685, "white"));
		b.push_back(bx(-450, 150, 590, 450, 155, 690, "white"));		// cable tray
		b.push_back(bx(-450, 155, 590, 450, 285, 594, "white"));
		b.push_back(bx(520, -390, 690, 610, -340, 712, "black"));		// switch for the height
		PartDef* p = piece(Kind::DESK, "Desk 1600 x 800", "adjustable height 650 - 1250 mm", "Melamine board", top, 42, b);
		p->length = 1600; p->width = 800; p->height = 740;
		p->with({ "Pset_FurnitureTypeDesk", "WorksurfaceArea", Property::AREA, 1.28 })->constituents = { { "Top", "Melamine board" }, { "Frame", "S235" } };
		return p;
	});
}

PartDef* Furniture::taskChair()
{
	return once("task chair", [&]
	{
		std::vector<Body> b;
		for (int i = 0; i < 5; ++i)
		{
			const double angle = 2 * PI * i / 5 + 0.3, c = std::cos(angle), s = std::sin(angle);
			b.push_back(a.mesh(taperedTube({ { 20 * c, 20 * s, 105 }, { 180 * c, 180 * s, 92 }, { 310 * c, 310 * s, 74 } }, { 24, 18, 13 }, 6), "chrome"));
			b.push_back(a.cylinder(Vec3{ 310 * c - 22 * s, 310 * s + 22 * c, 29 }, Vec3{ 310 * c + 22 * s, 310 * s - 22 * c, 29 }, 58, "black"));
		}
		b.push_back(a.cylinder({ 0, 0, 80 }, { 0, 0, 260 }, 52, "black"));
		b.push_back(a.cylinder({ 0, 0, 260 }, { 0, 0, 395 }, 28, "chrome"));
		b.push_back(slab(200, 260, 395, 425, 40, "black"));
		b.push_back(soft(500, 480, 78, { 0, 20, 458 }, "fabric grey", 4.5));
		// back: curved net in a frame, on an arm below the seat
		auto back = [](double u, double v)
		{
			const double w = 225 - 30 * v * v, x = (2 * u - 1) * w, z = 560 + 500 * v;
			return Vec3{ -x, -235 - 45 * v + 55 * (x / w) * (x / w) + 30 * std::sin(PI * v), z };
		};
		b.push_back(a.mesh(panel(8, 8, 7, back), "mesh fabric"));
		std::vector<Vec3> edge;
		for (int i = 0; i <= 6; ++i) { edge.push_back(back(0, i / 6.0)); }
		for (int i = 1; i <= 6; ++i) { edge.push_back(back(i / 6.0, 1)); }
		for (int i = 5; i >= 0; --i) { edge.push_back(back(1, i / 6.0)); }
		for (int i = 5; i >= 0; --i) { edge.push_back(back(i / 6.0, 0)); }
		b.push_back(a.mesh(taperedTube(edge, std::vector<double>(edge.size(), 9), 6), "black"));
		b.push_back(a.tube({ { 0, -60, 410 }, { 0, -250, 420 }, { 0, -290, 560 }, { 0, -262, 760 } }, 17, "black"));
		for (double s : { -1.0, 1.0 })
		{
			b.push_back(a.tube({ { s * 90, 0, 410 }, { s * 285, 0, 420 }, { s * 285, -10, 640 } }, 13, "black"));
			b.push_back(soft(82, 250, 28, { s * 285, 15, 652 }, "black", 4));
		}
		PartDef* p = piece(Kind::CHAIR, "Office chair", "synchronous mechanism, net back, armrests", "Polyamide", "black", 17, b);
		p->with({ "Pset_FurnitureTypeChair", "SeatingHeight", Property::LENGTH, 480 });
		return p;
	});
}

PartDef* Furniture::monitor(int variant)
{
	return once(fmt("monitor%d", variant), [&]
	{
		std::vector<Body> b = { a.cylinder({ 0, 300, 740 }, { 0, 300, 1010 }, 36, "graphite"), slab(110, 90, 740, 752, 15, "graphite", 0, 300) };
		auto screen = [&](double x, double y, double w, double h, double z, double degrees)
		{
			const Frame f = frameAt(x, y, z).turned(degrees);
			b.push_back(a.extrude(a.rectangle(w, 14), f, h, "black"));
			b.push_back(a.extrude(a.rectangle(w - 16, 2), f.at(0, -8, 8), h - 24, "screen on"));
			b.push_back(a.extrude(a.rectangle(110, 30), f.at(0, 22, h / 2 - 55), 110, "graphite"));
			b.push_back(a.tube({ { 0, 300, 990 }, { x * 0.6, 250, 990 }, f.point({ 0, 37, h / 2 }) }, 15, "graphite"));
		};
		if (variant == 0)
		{
			screen(0, 170, 815, 360, 880, 0);
		}
		else
		{
			screen(-292, 165, 560, 335, 880, -10);
			screen(292, 165, 560, 335, 880, 10);
		}
		PartDef* p = piece(Kind::MONITOR, variant == 0 ? "Monitor 34 inch" : "Two monitors 24 inch", "on an arm at the edge of the desk", "Electronics", "black", variant == 0 ? 9 : 11, b);
		p->with({ "Pset_ElectricalDeviceCommon", "RatedVoltage", Property::ELECTRIC_VOLTAGE, 230 });
		return p;
	});
}

PartDef* Furniture::deskSet(int variant)
{
	return once(fmt("desk set%d", variant), [&]
	{
		const double z = 740;
		std::vector<Body> b = { slab(430, 125, z, z + 14, 12, variant % 2 ? "white" : "graphite", -40, -170), soft(62, 105, 34, { 265, -170, z + 17 }, variant % 2 ? "white" : "graphite", 2.6), slab(270, 220, z, z + 2, 10, "graphite", 265, -170) };
		if (variant == 0 || variant == 3)
		{
			// open notebook
			b.push_back(slab(320, 225, z, z + 14, 12, "equipment", -560, -120));
			b.push_back(a.extrude(a.rectangle(320, 220), Frame{ { -560, 30, z + 118 }, { 1, 0, 0 }, normalized({ 0, 0.35, 1 }), normalized({ 0, -1, 0.35 }) }, 6, "equipment"));
			b.push_back(a.extrude(a.rectangle(304, 200), Frame{ { -560, 29, z + 120 }, { 1, 0, 0 }, normalized({ 0, 0.35, 1 }), normalized({ 0, -1, 0.35 }) }.at(0, 0, 6), 1.5, "screen on"));
		}
		if (variant == 1 || variant == 3)
		{
			// lamp
			b.push_back(a.cylinder({ 640, 250, z }, { 640, 250, z + 16 }, 170, "black"));
			b.push_back(a.tube({ { 640, 250, z + 16 }, { 640, 270, z + 420 }, { 560, 40, z + 520 } }, 8, "black"));
			b.push_back(a.mesh([&] { Mesh m = turned({ { 0, 0 }, { 75, 0 }, { 30, 70 }, { 0, 70 } }, 16); m.place(frameAt(560, 40, z + 455)); return m; }(), "black"));
		}
		if (variant == 1 || variant == 2)
		{
			// paper, notebook and pens
			b.push_back(bx(-640, -200, z, -430, 97, z + 9, "white"));
			b.push_back(slab(150, 210, z, z + 16, 6, "book b", -330, 90));
			b.push_back(a.cylinder({ -640, 260, z }, { -640, 260, z + 100 }, 76, "graphite"));
			for (int i = 0; i < 4; ++i)
			{
				b.push_back(a.cylinder({ -640.0 + 8 * i, 252, z + 12 }, { -660.0 + 14 * i, 262, z + 165 }, 8, i % 2 ? "book a" : "book c"));
			}
		}
		// mug, small plant or telephone
		if (variant % 2 == 0)
		{
			Mesh cup = turned({ { 0, 0 }, { 38, 0 }, { 41, 95 }, { 37, 95 }, { 34, 8 }, { 0, 8 } }, 16);
			cup.place(frameAt(480, 40, z));
			b.push_back(a.mesh(cup, "ceramic"));
			b.push_back(a.tube({ { 520, 40, z + 75 }, { 545, 40, z + 70 }, { 545, 40, z + 30 }, { 518, 40, z + 25 } }, 5, "ceramic"));
		}
		if (variant == 2)
		{
			Mesh pot = turned({ { 0, 0 }, { 50, 0 }, { 65, 110 }, { 58, 110 }, { 56, 92 }, { 0, 92 } }, 16);
			pot.place(frameAt(675, 235, z));
			b.push_back(a.mesh(pot, "white"));
			Random random(7);
			b.push_back(a.mesh(leaves(random, 40, { 675, 235, z + 190 }, { 70, 70, 110 }, 90, 45), "leaf"));
		}
		return piece(Kind::COMPUTER, "Desk equipment", "keyboard, mouse, notebook and accessories", "Electronics", "graphite", 3.5, b);
	});
}

PartDef* Furniture::deskScreen(const std::string& fabric)
{
	return once("desk screen" + fabric, [&]
	{
		PartDef* p = piece(Kind::SCREEN, "Desk screen 1600", "felt on both sides, sound absorbing", "Felt", fabric, 9, { a.extrude(a.roundedRectangle(1590, 550, 40), Frame{ { 0, 14, 925 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, 28, fabric), bx(-600, -12, 640, -560, 12, 660, "graphite"), bx(560, -12, 640, 600, 12, 660, "graphite") });
		p->length = 1590;
		return p;
	});
}

PartDef* Furniture::pedestal()
{
	return once("pedestal", [&]
	{
		std::vector<Body> b = { bx(-210, -265, 60, 210, 280, 540, "white"), soft(415, 540, 50, { 0, 5, 561 }, "fabric petrol", 6) };
		for (double z : { 65.0, 225.0, 385.0 })
		{
			b.push_back(bx(-208, -282, z, 208, -265, z + 152, "white"));
			b.push_back(bx(-60, -290, z + 125, 60, -282, z + 137, "graphite"));
		}
		for (double x : { -160.0, 160.0 }) { for (double y : { -210.0, 220.0 }) { b.push_back(a.cylinder({ x - 12, y, 30 }, { x + 12, y, 30 }, 60, "black")); } }
		return piece(Kind::CABINET, "Mobile pedestal", "three drawers, seat cushion", "Melamine board", "white", 27, b);
	});
}

PartDef* Furniture::cabinet(int doors, double height, const std::string& front, bool plants)
{
	return once(fmt("cabinet%d %.0f %d", doors, height, plants) + front, [&]
	{
		const double w = doors * 800.0, x0 = -w / 2;
		std::vector<Body> b = { bx(x0 + 20, -190, 0, -x0 - 20, 200, 60, "black"), bx(x0, -205, 60, -x0, 225, height - 22, front == "oak" ? "oak" : "white"), bx(x0 - 3, -228, height - 22, -x0 + 3, 228, height, front == "oak" ? "oak" : "white") };
		for (int i = 0; i < 2 * doors; ++i)
		{
			b.push_back(bx(x0 + i * 400 + 2, -225, 64, x0 + (i + 1) * 400 - 2, -205, height - 26, front));
			const double hx = i % 2 == 0 ? x0 + (i + 1) * 400 - 40 : x0 + i * 400 + 40;
			b.push_back(bx(hx - 5, -245, height / 2 - 80, hx + 5, -225, height / 2 + 80, "graphite"));
		}
		if (plants)
		{
			// planter box on top, divides the space
			b.push_back(bx(x0 + 40, -150, height, -x0 - 40, 150, height + 200, "graphite"));
			b.push_back(bx(x0 + 60, -130, height + 200, -x0 - 60, 130, height + 205, "soil"));
			Random random(31 + doors);
			b.push_back(a.mesh(leaves(random, 110 * doors, { 0, 0, height + 390 }, { w / 2 - 80, 170, 190 }, 210, 62), "leaf"));
			b.push_back(a.mesh(leaves(random, 50 * doors, { 0, 0, height + 360 }, { w / 2 - 80, 180, 170 }, 180, 40), "leaf light"));
		}
		PartDef* p = piece(Kind::CABINET, plants ? "Sideboard with plants" : "Sideboard", fmt("%d doors, %.0f x 450 x %.0f mm", 2 * doors, w, height), front == "oak" ? "Oak veneer" : "Melamine board", front, 38.0 * doors + (plants ? 25 * doors : 0), b);
		p->length = w; p->width = 450; p->height = height;
		return p;
	});
}

PartDef* Furniture::locker(int columns)
{
	return once(fmt("locker%d", columns), [&]
	{
		const double w = columns * 400.0, x0 = -w / 2;
		std::vector<Body> b = { bx(x0 + 10, -220, 0, -x0 - 10, 245, 60, "black"), bx(x0, -230, 60, -x0, 250, 2100, "graphite") };
		for (int i = 0; i < columns; ++i)
		{
			for (int j = 0; j < 5; ++j)
			{
				const double z0 = 64 + j * 407.0, x = x0 + i * 400;
				b.push_back(bx(x + 3, -250, z0, x + 397, -230, z0 + 401, (i * 7 + j * 3) % 5 == 0 ? "fabric petrol" : "oak"));
				b.push_back(a.cylinder({ x + 350, -262, z0 + 200 }, { x + 350, -250, z0 + 200 }, 34, "stainless"));
				b.push_back(bx(x + 30, -251, z0 + 350, x + 70, -250, z0 + 370, "white"));
			}
		}
		PartDef* p = piece(Kind::CABINET, "Lockers", fmt("%d lockers with electronic locks", columns * 5), "Oak veneer", "oak", 48.0 * columns, b);
		p->length = w; p->width = 500; p->height = 2100;
		return p;
	});
}

PartDef* Furniture::bookShelf(double width, int seed)
{
	return once(fmt("shelf%.0f %d", width, seed), [&]
	{
		Random random(100 + seed);
		const double x0 = -width / 2, h = 2200, d = 170;
		std::vector<Body> b = { bx(x0, -d, 0, x0 + 22, d, h, "graphite"), bx(-x0 - 22, -d, 0, -x0, d, h, "graphite") };
		const int bays = std::max(1, static_cast<int>(width / 900));
		for (int i = 1; i < bays; ++i) { b.push_back(bx(x0 + i * width / bays - 9, -d + 5, 0, x0 + i * width / bays + 9, d - 5, h - 22, "graphite")); }
		for (int j = 0; j <= 6; ++j)
		{
			const double z = 60 + j * (h - 82) / 6;
			for (int i = 0; i < bays; ++i)
			{
				const double s0 = x0 + i * width / bays + (i == 0 ? 22 : 9), s1 = x0 + (i + 1) * width / bays - (i == bays - 1 ? 22 : 9);
				b.push_back(bx(s0, -d + 3, z, s1, d - 3, z + 22, "oak"));
				if (j == 6) { continue; }
				const char* colours[] = { "book a", "book b", "book c", "white", "graphite", "fabric sand" };
				const int content = random.below(5);
				if (content == 4)
				{
					Mesh vase = turned({ { 0, 0 }, { 60, 0 }, { 95, 90 }, { 70, 190 }, { 35, 230 }, { 28, 230 }, { 60, 185 }, { 0, 10 } }, 16);
					vase.place(frameAt((s0 + s1) / 2, 0, z + 22));
					b.push_back(a.mesh(vase, random.below(2) ? "ceramic" : "fabric rust"));
					continue;
				}
				double x = s0 + 5;
				const double end = s0 + (s1 - s0) * random.between(0.45, 0.98);
				while (x < end - 60)
				{
					const double w = std::round(random.between(18, 58)), bh = std::round(random.between(190, 295)), bd = std::round(random.between(170, 240));
					b.push_back(bx(x, -d + 20, z + 22, x + w, -d + 20 + bd, z + 22 + bh, colours[random.below(6)]));
					x += w + 1;
				}
			}
		}
		PartDef* p = piece(Kind::SHELF, "Shelf with books", fmt("%.0f x 340 x %.0f mm, steel and oak", width, h), "Oak", "oak", width * 0.09, b);
		p->length = width; p->height = h;
		return p;
	});
}

PartDef* Furniture::printer()
{
	return once("printer", [&]
	{
		std::vector<Body> b = { bx(-300, -330, 40, 300, 330, 700, "equipment light"), bx(-300, -330, 760, 300, 330, 1010, "equipment light"), bx(-300, -100, 700, 300, 330, 760, "graphite"), bx(-290, -300, 1010, 290, 320, 1100, "graphite"), bx(120, -430, 1000, 300, -330, 1015, "black"), bx(130, -425, 1015, 290, -340, 1017, "screen on"),
			bx(-480, -230, 640, -300, 230, 655, "graphite"), bx(-280, -90, 700, 280, 200, 712, "white") };
		for (double z : { 60.0, 220.0, 380.0, 540.0 }) { b.push_back(bx(-290, -345, z, 290, -330, z + 145, "equipment light")); b.push_back(bx(-90, -352, z + 105, 90, -345, z + 125, "graphite")); }
		for (double x : { -250.0, 250.0 }) { for (double y : { -270.0, 270.0 }) { b.push_back(a.cylinder({ x, y, 0 }, { x, y, 40 }, 50, "black")); } }
		PartDef* p = piece(Kind::PRINTER, "Multifunction printer A3", "print, copy, scan", "Electronics", "equipment light", 118, b);
		p->with({ "Pset_ElectricalDeviceCommon", "RatedVoltage", Property::ELECTRIC_VOLTAGE, 230 });
		return p;
	});
}

// ---- meeting and lounge -------------------------------------------------------------------------------------------
PartDef* Furniture::visitorChair(const std::string& fabric)
{
	return once("visitor chair" + fabric, [&]
	{
		// shell: seat and back are one surface
		auto shell = [](double u, double v)
		{
			const double w = v < 0.5 ? 235 : 235 - 60 * std::pow((v - 0.5) * 2, 2), x = (2 * u - 1) * w, q = (x / w) * (x / w);
			if (v < 0.45)
			{
				const double s = v / 0.45;
				return Vec3{ x, 220 - 380 * s, 452 - 14 * std::sin(PI * s) + 26 * q * s };
			}
			const double s = (v - 0.45) / 0.55, r = std::min(1.0, s * 2.2);
			return Vec3{ x, -160 - 75 * std::sin(r * PI / 2) - 45 * s + 55 * q * s, 452 + 26 * q * (1 - s) + 370 * s - 40 * (1 - s) * s };
		};
		std::vector<Body> b = { a.mesh(panel(8, 12, 22, shell), fabric) };
		for (double sx : { -1.0, 1.0 })
		{
			b.push_back(a.mesh(taperedTube({ { sx * 225, 235, 5 }, { sx * 130, 130, 435 } }, { 9, 14 }, 8), "oak"));
			b.push_back(a.mesh(taperedTube({ { sx * 225, -245, 5 }, { sx * 130, -120, 435 } }, { 9, 14 }, 8), "oak"));
			b.push_back(a.tube({ { sx * 130, -130, 425 }, { sx * 130, 140, 425 } }, 9, "black"));
		}
		b.push_back(a.tube({ { -130, 0, 425 }, { 130, 0, 425 } }, 9, "black"));
		return piece(Kind::CHAIR, "Meeting chair", "upholstered shell on wooden legs", "Fabric", fabric, 7.5, b);
	});
}

PartDef* Furniture::table(double length, double width, double height, const std::string& top, bool rounded)
{
	return once(fmt("table%.0f %.0f %.0f %d", length, width, height, rounded) + top, [&]
	{
		std::vector<Body> b = { slab(length, width, height - 28, height, rounded ? width / 2 - 5 : 40, top) };
		const int frames = std::max(2, static_cast<int>(std::ceil(length / 2200)) + 1);
		const double span = length - (rounded ? width * 0.75 : 500);
		for (int i = 0; i < frames; ++i)
		{
			const double x = -span / 2 + span * i / (frames - 1), y = width / 2 - 120;
			b.push_back(a.tube({ { x - 40, -y, 8 }, { x, -y + 90, height - 40 } }, 16, "black"));
			b.push_back(a.tube({ { x - 40, y, 8 }, { x, y - 90, height - 40 } }, 16, "black"));
			b.push_back(a.tube({ { x + 40, -y, 8 }, { x, -y + 90, height - 40 } }, 16, "black"));
			b.push_back(a.tube({ { x + 40, y, 8 }, { x, y - 90, height - 40 } }, 16, "black"));
			b.push_back(bx(x - 30, -y + 60, height - 48, x + 30, y - 60, height - 28, "black"));
		}
		b.push_back(bx(-span / 2 + 30, -30, height - 60, span / 2 - 30, 30, height - 48, "black"));
		if (length > 2000 && height < 800)
		{
			b.push_back(bx(-220, -65, height, 220, 65, height + 3, "graphite"));		// sockets
			b.push_back(slab(150, 150, height + 3, height + 32, 40, "black", 0, 0));	// conference telephone
		}
		PartDef* p = piece(Kind::TABLE, height > 800 ? "High table" : length > 1500 ? "Meeting table" : "Table", fmt("%.0f x %.0f x %.0f mm", length, width, height), top == "oak" || top == "oak dark" ? "Oak veneer" : "Melamine board", top, length * width * 2.3e-5 + 14, b);
		p->length = length; p->width = width; p->height = height;
		return p;
	});
}

PartDef* Furniture::roundTable(double diameter, double height, const std::string& top)
{
	return once(fmt("round%.0f %.0f", diameter, height) + top, [&]
	{
		PartDef* p = piece(Kind::TABLE, height < 500 ? "Coffee table" : "Round table", fmt("diameter %.0f mm, height %.0f mm", diameter, height), top == "white" ? "Melamine board" : "Oak veneer", top, 12 + diameter * 0.01,
			{ a.cylinder({ 0, 0, height - 22 }, { 0, 0, height }, diameter, top), a.cylinder({ 0, 0, 12 }, { 0, 0, height - 22 }, 60, "black"), a.mesh(turned({ { 0, 0 }, { diameter * 0.3, 0 }, { diameter * 0.3, 8 }, { 40, 22 }, { 0, 22 } }, 28), "black") });
		p->length = p->width = diameter; p->height = height;
		return p;
	});
}

PartDef* Furniture::stool(double height, const std::string& fabric)
{
	return once(fmt("stool%.0f", height) + fabric, [&]
	{
		std::vector<Body> b = { soft(370, 370, 70, { 0, 0, height - 30 }, fabric, 3.2), a.cylinder({ 0, 0, height - 75 }, { 0, 0, height - 60 }, 300, "black") };
		for (int i = 0; i < 4; ++i)
		{
			const double angle = PI / 4 + i * PI / 2, c = std::cos(angle), s = std::sin(angle);
			b.push_back(a.tube({ { 235 * c, 235 * s, 6 }, { 120 * c, 120 * s, height - 75 } }, 10, "black"));
		}
		if (height > 600)
		{
			const double r = 200;
			b.push_back(a.tube({ { r, 0, 250 }, { r * 0.707, r * 0.707, 250 }, { 0, r, 250 }, { -r * 0.707, r * 0.707, 250 }, { -r, 0, 250 }, { -r * 0.707, -r * 0.707, 250 }, { 0, -r, 250 }, { r * 0.707, -r * 0.707, 250 }, { r, 0.1, 250 } }, 8, "black"));
		}
		return piece(Kind::CHAIR, "Stool", fmt("seat height %.0f mm", height), "Fabric", fabric, 6, b);
	});
}

PartDef* Furniture::sofa(int seats, const std::string& fabric)
{
	return once(fmt("sofa%d", seats) + fabric, [&]
	{
		const double w = seats * 720.0 + 260;
		std::vector<Body> b = { slab(w - 40, 780, 130, 260, 40, fabric) };
		for (int i = 0; i < seats; ++i)
		{
			const double x = -seats * 360.0 + 360 + i * 720;
			b.push_back(soft(715, 640, 190, { x, 60, 345 }, fabric, 6));
			Mesh back = cushion(700, 200, 460, 5, 20, 8);
			back.place(Frame{ { x, -265, 630 }, { 1, 0, 0 }, normalized({ 0, 1, 0.16 }), normalized({ 0, -0.16, 1 }) });
			b.push_back(a.mesh(back, fabric));
		}
		for (double s : { -1.0, 1.0 })
		{
			b.push_back(soft(140, 800, 420, { s * (w / 2 - 70), 0, 400 }, fabric, 7));
			b.push_back(a.tube({ { s * (w / 2 - 120), 330, 0 }, { s * (w / 2 - 120), 330, 135 } }, 14, "black"));
			b.push_back(a.tube({ { s * (w / 2 - 120), -330, 0 }, { s * (w / 2 - 120), -330, 135 } }, 14, "black"));
		}
		b.push_back(soft(w - 40, 130, 500, { 0, -375, 460 }, fabric, 7));
		b.push_back(soft(420, 130, 420, { -w / 2 + 330, -90, 640 }, "fabric mustard", 2.8));
		PartDef* p = piece(Kind::SOFA, fmt("Sofa for %d", seats), "upholstered, steel feet", "Fabric", fabric, 28.0 * seats + 15, b);
		p->length = w;
		return p;
	});
}

PartDef* Furniture::armchair(const std::string& fabric)
{
	return once("armchair" + fabric, [&]
	{
		auto shell = [](double u, double v)
		{
			const double angle = PI * (-0.12 + 1.24 * u) + PI, r = 350 + 30 * v;		// around the back and the sides
			return Vec3{ -r * std::cos(angle), r * 0.95 * std::sin(angle), 250 + (330 + 170 * std::pow(std::sin(PI * u), 2)) * v };
		};
		std::vector<Body> b = { a.mesh(panel(18, 5, 70, shell), fabric), soft(600, 600, 180, { 0, 20, 350 }, fabric, 4), slab(560, 560, 210, 270, 200, fabric) };
		for (double x : { -210.0, 210.0 }) { for (double y : { -210.0, 210.0 }) { b.push_back(a.mesh(taperedTube({ { x * 1.15, y * 1.15, 0 }, { x, y, 215 } }, { 9, 15 }, 8), "oak")); } }
		return piece(Kind::SOFA, "Armchair", "round shell on wooden feet", "Fabric", fabric, 21, b);
	});
}

PartDef* Furniture::pouf(const std::string& fabric)
{
	return once("pouf" + fabric, [&] { return piece(Kind::SOFA, "Pouf", "diameter 480 mm", "Fabric", fabric, 6, { a.mesh(turned({ { 0, 0 }, { 215, 0 }, { 240, 40 }, { 245, 330 }, { 215, 395 }, { 120, 420 }, { 0, 425 } }, 24), fabric) }); });
}

PartDef* Furniture::booth()
{
	return once("booth", [&]
	{
		const double w = 550, d = 500, h = 2250;
		std::vector<Body> b = { bx(-w, -d, 0, w, d, 90, "graphite"), bx(-w, -d, h - 110, w, d, h, "white"), bx(-w, -d, 90, -w + 90, d, h - 110, "white"), bx(w - 90, -d, 90, w, d, h - 110, "white"), bx(-w + 90, d - 90, 90, w - 90, d, h - 110, "white"),
			bx(-w + 90, d - 120, 90, w - 90, d - 90, h - 110, "fabric petrol"), bx(-w + 90, -d + 80, 90, -w + 115, d - 120, h - 110, "fabric petrol"), bx(w - 115, -d + 80, 90, w - 90, d - 120, h - 110, "fabric petrol"),
			bx(-w + 95, -d, 95, -w + 140, -d + 45, h - 115, "graphite"), bx(w - 140, -d, 95, w - 95, -d + 45, h - 115, "graphite"), bx(-w + 140, -d, 95, w - 140, -d + 45, 140, "graphite"), bx(-w + 140, -d, h - 160, w - 140, -d + 45, h - 115, "graphite"), bx(-w + 140, -d + 16, 140, w - 140, -d + 28, h - 160, "glass clear"),
			a.tube({ { w - 165, -d + 16, 950 }, { w - 165, -d - 30, 950 }, { w - 165, -d - 30, 1300 }, { w - 165, -d + 16, 1300 } }, 9, "stainless"),
			bx(-300, 90, 1030, 300, d - 120, 1055, "oak"), a.cylinder({ -150, 0, h - 116 }, { -150, 0, h - 110 }, 120, "light warm"), a.cylinder({ 150, 0, h - 116 }, { 150, 0, h - 110 }, 120, "light warm") };
		b.push_back(a.cylinder({ 0, -40, 90 }, { 0, -40, 760 }, 50, "black"));
		b.push_back(a.cylinder({ 0, -40, 760 }, { 0, -40, 810 }, 330, "fabric petrol"));
		PartDef* p = piece(Kind::FURNITURE, "Telephone booth", "for one person, sound insulation 35 dB, own fan and light", "Felt", "white", 360, b);
		p->length = 2 * w; p->width = 2 * d; p->height = h;
		return p;
	});
}

PartDef* Furniture::highBackSofa(const std::string& fabric)
{
	return once("high back" + fabric, [&]
	{
		std::vector<Body> b;
		for (double s : { -1.0, 1.0 })
		{
			auto y = [&](double from, double to) { return std::make_pair(std::min(s * from, s * to), std::max(s * from, s * to)); };
			const auto back = y(1010, 1100), seat = y(480, 1000);
			b.push_back(bx(-750, back.first, 120, 750, back.second, 1400, fabric));
			b.push_back(bx(-750, seat.first, 120, 750, seat.second, 300, fabric));
			b.push_back(soft(740, 520, 160, { -372, s * 745, 375 }, fabric, 6));
			b.push_back(soft(740, 520, 160, { 372, s * 745, 375 }, fabric, 6));
			b.push_back(soft(1480, 110, 420, { 0, s * 955, 660 }, fabric, 6));
			for (double x : { -650.0, 650.0 }) { b.push_back(a.cylinder({ x, s * 550, 0 }, { x, s * 550, 120 }, 30, "black")); b.push_back(a.cylinder({ x, s * 1050, 0 }, { x, s * 1050, 120 }, 30, "black")); }
		}
		b.push_back(slab(1300, 700, 712, 740, 60, "oak", 40));
		b.push_back(a.cylinder({ 40, 0, 15 }, { 40, 0, 712 }, 70, "black"));
		b.push_back(a.cylinder({ 40, 0, 0 }, { 40, 0, 15 }, 520, "black"));
		return piece(Kind::SOFA, "Meeting nook", "two benches with high backs and a table, for four persons", "Fabric", fabric, 145, b);
	});
}

PartDef* Furniture::display(double width, double centre)
{
	return once(fmt("display%.0f %.0f", width, centre), [&]
	{
		const double h = width * 9 / 16;
		PartDef* p = piece(Kind::MONITOR, fmt("Display %.0f inch", std::hypot(width, h) / 25.4), "on the wall, with camera and speakers", "Electronics", "black", width * 0.025,
			{ bx(-300, -30, centre - 200, 300, 0, centre + 200, "graphite"), bx(-width / 2, -75, centre - h / 2, width / 2, -30, centre + h / 2, "black"), bx(-width / 2 + 12, -77, centre - h / 2 + 12, width / 2 - 12, -75, centre + h / 2 - 12, "screen on"), bx(-350, -90, centre - h / 2 - 95, 350, -20, centre - h / 2 - 25, "black") });
		p->length = width; p->height = h;
		return p;
	});
}

PartDef* Furniture::whiteboard(double width)
{
	return once(fmt("whiteboard%.0f", width), [&]
	{
		std::vector<Body> b = { bx(-width / 2, -22, 700, width / 2, 0, 2000, "graphite"), bx(-width / 2 + 12, -24, 712, width / 2 - 12, -22, 1988, "white"), bx(-width / 4, -85, 690, width / 4, -22, 700, "graphite") };
		for (int i = 0; i < 4; ++i) { b.push_back(a.cylinder({ -150.0 + 70 * i, -55, 708 }, { -100.0 + 70 * i, -55, 708 }, 15, i % 3 == 0 ? "red" : i % 3 == 1 ? "book b" : "black")); }
		return piece(Kind::FURNITURE, "Whiteboard", fmt("%.0f x 1300 mm, magnetic", width), "Glass", "white", width * 0.02, b);
	});
}

PartDef* Furniture::lectern()
{
	return once("lectern", [&] { return piece(Kind::FURNITURE, "Lectern", "with microphone and display", "Oak veneer", "oak", 45, { bx(-300, -200, 0, 300, 200, 40, "graphite"), bx(-250, -40, 40, 250, 180, 1050, "oak"), a.extrude(a.rectangle(640, 460), Frame{ { 0, 0, 1080 }, { 1, 0, 0 }, normalized({ 0, 1, 0.25 }), normalized({ 0, -0.25, 1 }) }, 30, "oak"), a.tube({ { 180, 150, 1140 }, { 180, 120, 1330 }, { 160, 0, 1400 } }, 6, "black") }); });
}

PartDef* Furniture::rug(double dx, double dy, const std::string& style)
{
	return once(fmt("rug%.0f %.0f", dx, dy) + style, [&] { PartDef* p = piece(Kind::FLOORING, "Rug", fmt("%.0f x %.0f mm", dx, dy), "Fabric", style, dx * dy * 2.5e-6, { a.extrude(a.roundedRectangle(dx, dy, 300), frameAt(0, 0, 0), 10, style) }); p->width = 10; p->clash = Clash::NONE; return p; });		// the furniture on it stands on the floor
}

// ---- kitchen, café and reception ----------------------------------------------------------------------------------
PartDef* Furniture::pantry(double width)
{
	return once(fmt("pantry%.0f", width), [&]
	{
		const double x0 = -width / 2, x1 = width / 2;
		const int units = static_cast<int>(std::lround((width - 600) / 600));
		std::vector<Body> b = { bx(x0, -240, 0, x1 - 600, 350, 100, "black"), bx(x0, -280, 100, x1 - 600, 350, 860, "white") };
		const double uw = (width - 600) / units;
		for (int i = 0; i < units; ++i)
		{
			const double u = x0 + i * uw;
			b.push_back(bx(u + 2, -300, 104, u + uw - 2, -280, 856, "graphite"));
			b.push_back(bx(u + 30, -312, 815, u + uw - 30, -300, 827, "stainless"));
			b.push_back(bx(u + 2, 0, 1500, u + uw - 2, 350, 2240, "oak"));
		}
		// worktop with the cut-out for the sink
		const double sx = x0 + 1.5 * uw;
		b.push_back(a.extrude(a.polygon(rect(x0, -310, x1 - 600, 350), { roundedRect(sx - 230, -190, sx + 230, 190, 50) }), frameAt(0, 0, 860), 30, "granite polished"));
		b.push_back(a.extrude(a.polygon(roundedRect(sx - 232, -192, sx + 232, 192, 52), { roundedRect(sx - 225, -185, sx + 225, 185, 45) }), frameAt(0, 0, 861), 28, "stainless"));
		b.push_back(a.tube({ { sx, 260, 890 }, { sx, 260, 1200 }, { sx, 170, 1260 }, { sx, 70, 1200 }, { sx, 60, 1130 } }, 11, "stainless"));
		b.push_back(bx(x0, 335, 890, x1 - 600, 350, 1500, "tile light"));
		b.push_back(bx(x0 + 20, 20, 1488, x1 - 620, 60, 1500, "led"));
		// tall unit with the fridge, dishwasher front next to the sink
		b.push_back(bx(x1 - 600, -300, 0, x1, 350, 2240, "oak"));
		b.push_back(bx(x1 - 596, -322, 100, x1 - 4, -300, 1300, "stainless"));
		b.push_back(bx(x1 - 596, -322, 1304, x1 - 4, -300, 2236, "stainless"));
		b.push_back(a.tube({ { x1 - 560, -322, 850 }, { x1 - 560, -360, 850 }, { x1 - 560, -360, 1250 }, { x1 - 560, -322, 1250 } }, 8, "stainless"));
		PartDef* p = piece(Kind::FURNITURE, "Pantry kitchen", fmt("%.0f mm: sink, dishwasher, fridge, wall units with light", width), "Melamine board", "white", width * 0.09, b);
		p->length = width;
		return p;
	});
}

PartDef* Furniture::counter(double length, double depth, double height, const std::string& front, const std::string& top)
{
	return once(fmt("counter%.0f %.0f %.0f", length, depth, height) + front, [&]
	{
		std::vector<Body> b = { bx(-length / 2 + 60, -depth / 2 + 100, 0, length / 2 - 60, depth / 2 - 60, 90, "black"), bx(-length / 2, -depth / 2 + 40, 90, length / 2, depth / 2, height - 40, "graphite"), slab(length + 40, depth + 40, height - 40, height, 20, top) };
		const int slats = static_cast<int>(length / 60);
		for (int i = 0; i < slats; ++i)
		{
			const double x = -length / 2 + (i + 0.5) * length / slats;
			b.push_back(bx(x - 20, -depth / 2 + 10, 95, x + 20, -depth / 2 + 40, height - 45, front));
		}
		b.push_back(bx(-length / 2 + 80, -depth / 2 + 60, 80, length / 2 - 80, -depth / 2 + 90, 90, "led"));
		PartDef* p = piece(Kind::FURNITURE, "Counter", fmt("%.0f x %.0f x %.0f mm, wooden slats", length, depth, height), "Oak", front, length * 0.12, b);
		p->length = length; p->height = height;
		return p;
	});
}

PartDef* Furniture::coffeeMachine()
{
	return once("coffee", [&] { return piece(Kind::KITCHEN_MACHINE, "Coffee machine", "stands on the counter, origin at its base", "1.4301", "stainless", 32, { bx(-200, -230, 0, 200, 230, 60, "black"), bx(-200, -40, 60, 200, 230, 480, "stainless"), bx(-200, -230, 360, 200, -40, 480, "stainless"), bx(-90, -232, 385, 90, -230, 465, "screen on"), bx(-40, -160, 300, 40, -100, 360, "black"), a.mesh([&] { Mesh m = turned({ { 0, 0 }, { 60, 0 }, { 95, 110 }, { 0, 110 } }, 16); m.place(frameAt(-80, 80, 480)); return m; }(), "glass dark"), bx(-170, -215, 60, 170, -60, 66, "chrome") }); });
}

PartDef* Furniture::receptionDesk()
{
	return once("reception", [&]
	{
		// two heights: standing visitors, and a low part for wheelchair users
		std::vector<Body> b = { bx(-2600, -420, 0, 2600, 420, 80, "led"), a.extrude(a.polygon(roundedRect(-2700, -480, 1500, 480, 120)), frameAt(0, 0, 80), 1010, "granite polished"), a.extrude(a.polygon(roundedRect(-2720, -500, 1520, -60, 100)), frameAt(0, 0, 1090), 50, "bronze light"),
			bx(1500, -440, 80, 2700, 440, 710, "oak"), bx(1500, -500, 710, 2750, 480, 750, "bronze light") };
		for (double x : { -1700.0, -300.0 })
		{
			b.push_back(bx(x - 300, 90, 1180, x + 300, 105, 1520, "black"));
			b.push_back(bx(x - 290, 105, 1190, x + 290, 107, 1510, "screen on"));
			b.push_back(bx(x - 25, 60, 1090, x + 25, 90, 1300, "graphite"));
		}
		PartDef* p = piece(Kind::FURNITURE, "Reception desk", "5.4 m, natural stone and oak, with a low part for wheelchair users", "Granite", "granite polished", 1150, b);
		p->length = 5420; p->height = 1140;
		return p;
	});
}

PartDef* Furniture::turnstile(bool end)
{
	return once(fmt("turnstile%d", end), [&]
	{
		// cabinet along y, glass panel towards +x (900 clear width between two cabinets)
		std::vector<Body> b = { a.extrude(a.polygon(roundedRect(-90, -800, 90, 800, 80)), frameAt(0, 0, 0), 950, "stainless"), a.extrude(a.polygon(roundedRect(-95, -805, 95, 805, 82)), frameAt(0, 0, 950), 40, "black"), bx(-40, -760, 990, 40, -600, 994, "sign green"), bx(-40, 600, 990, 40, 760, 994, "sign green"), bx(-91, -700, 300, -90, 700, 312, "led") };
		if (!end) { b.push_back(bx(95, -60, 150, 535, -48, 1500, "glass clear")); }
		PartDef* p = piece(Kind::TURNSTILE, end ? "Speed gate, end cabinet" : "Speed gate", "clear width 900 mm, opens in case of fire", "1.4301", "stainless", 160, b);
		p->width = 900; p->height = 990;
		p->operation = "Speed gate";
		p->with({ "Pset_DoorCommon", "FireExit", true });
		return p;
	});
}

PartDef* Furniture::bench(double length)
{
	return once(fmt("bench%.0f", length), [&] { PartDef* p = piece(Kind::SOFA, "Upholstered bench", fmt("%.0f mm", length), "Leather", "leather", length * 0.03, { slab(length, 620, 330, 440, 60, "leather"), slab(length - 40, 580, 270, 330, 40, "oak dark"), bx(-length / 2 + 150, -200, 0, -length / 2 + 200, 200, 270, "bronze"), bx(length / 2 - 200, -200, 0, length / 2 - 150, 200, 270, "bronze"), bx(-25, -200, 0, 25, 200, 270, "bronze") }); p->length = length; return p; });
}

PartDef* Furniture::pendant(double drop)
{
	return once(fmt("pendant%.0f", drop), [&]
	{
		Mesh shade = turned({ { 0, 0 }, { 150, 0 }, { 185, 25 }, { 150, 150 }, { 60, 225 }, { 0, 230 } }, 24);
		shade.place(frameAt(0, 0, -drop));
		PartDef* p = piece(Kind::LIGHT_POINT, "Pendant lamp", "LED 15 W, 3000 K", "Aluminium", "bronze", 1.8, { a.cylinder({ 0, 0, -25 }, { 0, 0, 0 }, 110, "black"), a.cylinder({ 0, 0, -drop + 230 }, { 0, 0, -25 }, 5, "black"), a.mesh(shade, "bronze"), a.cylinder({ 0, 0, -drop - 5 }, { 0, 0, -drop }, 250, "light warm") });
		p->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SUSPENDED" });
		return p;
	});
}

PartDef* Furniture::ringLight(double diameter, double drop)
{
	return once(fmt("ring%.0f %.0f", diameter, drop), [&]
	{
		const double r = diameter / 2;
		std::vector<Body> b = { a.extrude(a.ring(diameter, diameter - 90), frameAt(0, 0, -drop), 60, "bronze"), a.extrude(a.ring(diameter - 14, diameter - 76), frameAt(0, 0, -drop - 6), 6, "led") };
		for (int i = 0; i < 3; ++i) { const double w = 2 * PI * i / 3, x = (r - 22) * std::cos(w), y = (r - 22) * std::sin(w); b.push_back(a.cylinder({ x, y, -drop + 60 }, { x, y, 0 }, 4, "black")); }
		PartDef* p = piece(Kind::LIGHT, fmt("Ring lamp %.0f", diameter), "LED, suspended", "Aluminium", "bronze", diameter * 0.008, b);
		p->with({ "Pset_LightFixtureTypeCommon", "LightFixtureMountingType", "SUSPENDED" });
		return p;
	});
}

// ---- plants -------------------------------------------------------------------------------------------------------
// Folded leaves around the surface of an ellipsoid. Each leaf is a closed body with four triangles
Mesh Furniture::leaves(Random& random, int number, const Vec3& centre, const Vec3& size, double leaf_length, double leaf_width)
{
	Mesh mesh;
	for (int i = 0; i < number; ++i)
	{
		const double turn = random.between(0, 2 * PI), up = random.between(-0.85, 1), r = std::sqrt(1 - up * up), depth = random.between(0.5, 1);
		const Vec3 out = { r * std::cos(turn), r * std::sin(turn), up };
		const Vec3 base = centre + Vec3{ out.x * size.x * depth, out.y * size.y * depth, out.z * size.z * depth };
		const Vec3 direction = normalized(out + Vec3{ random.between(-0.5, 0.5), random.between(-0.5, 0.5), random.between(-0.55, 0.35) });
		const Frame f = frameZX(base, direction, std::abs(direction.z) > 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ -direction.y, direction.x, 0.01 });
		const double l = leaf_length * random.between(0.7, 1.15), w = leaf_width * random.between(0.8, 1.15) / 2, fold = w * 0.35;
		const int n = static_cast<int>(mesh.points.size());
		for (const Vec3& p : { Vec3{ 0, 0, 0 }, Vec3{ w, fold, l * 0.45 }, Vec3{ 0, -l * 0.08, l }, Vec3{ -w, fold, l * 0.45 } }) { mesh.points.push_back(f.point(p)); }
		mesh.triangles.push_back({ n, n + 1, n + 2 });
		mesh.triangles.push_back({ n, n + 2, n + 3 });
		mesh.triangles.push_back({ n, n + 3, n + 1 });
		mesh.triangles.push_back({ n + 1, n + 3, n + 2 });
	}
	return mesh;
}

PartDef* Furniture::plant(int kind)
{
	return once(fmt("plant%d", kind), [&]
	{
		Random random(50 + kind);
		std::vector<Body> b;
		auto pot = [&](double r, double h, const std::string& style)
		{
			b.push_back(a.mesh(turned({ { 0, 0 }, { r * 0.78, 0 }, { r, h }, { r - 18, h }, { r - 22, h - 40 }, { 0, h - 40 } }, 28), style));
			b.push_back(a.cylinder({ 0, 0, h - 40 }, { 0, 0, h - 30 }, 2 * r - 60, "soil"));
		};
		std::string name = "Plant";
		if (kind == 0)
		{
			name = "Fig tree in a pot";
			pot(230, 440, "graphite");
			b.push_back(a.mesh(taperedTube({ { 0, 0, 410 }, { 25, 10, 800 }, { -10, 25, 1250 } }, { 26, 21, 15 }, 8), "bark"));
			for (int i = 0; i < 5; ++i)
			{
				const double w = 2 * PI * i / 5 + 0.4;
				b.push_back(a.mesh(taperedTube({ { 5, 18, 1000 + 45.0 * i }, { 190 * std::cos(w), 190 * std::sin(w), 1330 + 45.0 * i } }, { 11, 5 }, 5), "bark"));
			}
			b.push_back(a.mesh(leaves(random, 210, { 0, 0, 1500 }, { 330, 330, 430 }, 200, 100), "leaf dark"));
			b.push_back(a.mesh(leaves(random, 90, { 0, 0, 1540 }, { 340, 340, 430 }, 190, 90), "leaf"));
		}
		else if (kind == 1)
		{
			name = "Palm in a pot";
			pot(210, 420, "white");
			for (int i = 0; i < 16; ++i)
			{
				// arched stems with narrow leaflets on both sides
				const double w = i * 2.4, reach = random.between(230, 440), h = random.between(900, 1500);
				std::vector<Vec3> path;
				for (int k = 0; k <= 5; ++k) { const double s = k / 5.0; path.push_back({ reach * std::pow(s, 1.7) * std::cos(w), reach * std::pow(s, 1.7) * std::sin(w), 385 + h * (s - 0.28 * s * s * s) }); }
				b.push_back(a.mesh(taperedTube(path, { 8, 7, 6, 5, 4, 3 }, 5), "leaf dark"));
				Mesh fronds;
				for (int k = 2; k <= 10; ++k)
				{
					const double s = k / 10.0;
					const Vec3 at = { reach * std::pow(s, 1.7) * std::cos(w), reach * std::pow(s, 1.7) * std::sin(w), 385 + h * (s - 0.28 * s * s * s) };
					for (double side : { -1.0, 1.0 })
					{
						const Vec3 d = normalized({ std::cos(w) * 0.6 - side * std::sin(w), std::sin(w) * 0.6 + side * std::cos(w), 0.1 - 0.5 * s });
						const Frame f = frameZX(at, d, { 0, 0, 1 });
						const double l = 260 * (1.1 - 0.6 * s);
						const int n = static_cast<int>(fronds.points.size());
						for (const Vec3& p : { Vec3{ 0, 0, 0 }, Vec3{ 4, 14, l * 0.4 }, Vec3{ -l * 0.12, 0, l }, Vec3{ 4, -14, l * 0.4 } }) { fronds.points.push_back(f.point(p)); }
						fronds.triangles.push_back({ n, n + 1, n + 2 });
						fronds.triangles.push_back({ n, n + 2, n + 3 });
						fronds.triangles.push_back({ n, n + 3, n + 1 });
						fronds.triangles.push_back({ n + 1, n + 3, n + 2 });
					}
				}
				b.push_back(a.mesh(fronds, i % 3 ? "leaf" : "leaf light"));
			}
		}
		else if (kind == 2)
		{
			name = "Upright leaves in a pot";
			pot(180, 480, "fabric rust");
			for (int i = 0; i < 20; ++i)
			{
				const double w = i * 2.4, r = 20 + 6.0 * i, h = random.between(500, 880), lean = random.between(0.05, 0.2);
				const Vec3 base = { r * std::cos(w), r * std::sin(w), 440 }, d = { lean * std::cos(w), lean * std::sin(w), 1 };
				auto ring = [&](double s, double half) { const Frame f = frameZX(base + d * (h * s), normalized(d), { -std::sin(w), std::cos(w), 0 }); return std::vector<Vec3>{ f.point({ half, 0, 0 }), f.point({ 0, 5, 0 }), f.point({ -half, 0, 0 }), f.point({ 0, -5, 0 }) }; };
				b.push_back(a.mesh(loft({ ring(0, 22), ring(0.4, 32), ring(0.8, 20), { base + d * h } }), i % 2 ? "leaf dark" : "leaf light"));
			}
		}
		else
		{
			name = "Bush";
			b.push_back(a.mesh(leaves(random, 260, { 0, 0, 170 }, { 330, 180, 190 }, 170, 60), "leaf"));
		}
		PartDef* p = piece(Kind::INDOOR_PLANT, name, kind == 3 ? "in a plant box" : "with water reservoir", "Plants", "leaf", kind == 3 ? 3 : 38, b);
		if (kind == 3) { p->clash = Clash::NONE; }		// it grows in the soil
		return p;
	});
}

// ---- sanitary -----------------------------------------------------------------------------------------------------
PartDef* Furniture::toilet()
{
	return once("toilet", [&]
	{
		auto oval = [](double w, double front, double back, double z) { std::vector<Vec3> r; for (int i = 0; i < 24; ++i) { const double u = 2 * PI * i / 24; r.push_back({ w * std::cos(u), std::sin(u) > 0 ? -210 + back * std::sin(u) : -210 + front * std::sin(u), z }); } return r; };
		std::vector<Body> b = { a.mesh(loft({ { { 0, -160, 60 } }, oval(95, 110, 160, 70), oval(130, 200, 205, 190), oval(180, 315, 207, 330), oval(182, 320, 207, 390), oval(140, 270, 120, 390), oval(110, 200, 90, 280), oval(60, 90, 50, 190), { { 0, -200, 185 } } }), "ceramic"),
			a.mesh(loft({ oval(184, 322, 160, 392), oval(184, 322, 160, 418) }), "white"), bx(-110, -60, 392, 110, -20, 430, "white"), bx(-125, -18, 960, 125, 0, 1125, "stainless"), a.cylinder({ -45, -24, 1042 }, { -45, -18, 1042 }, 80, "chrome"), a.cylinder({ 55, -24, 1042 }, { 55, -18, 1042 }, 50, "chrome"),
			bx(-430, -120, 540, -300, -5, 660, "stainless") };
		PartDef* p = piece(Kind::WC_PAN, "Toilet, wall hung", "flush 4.5 / 3 litres, soft closing seat", "Ceramic", "ceramic", 28, b);
		p->with({ "Pset_SanitaryTerminalTypeToiletPan", "PanMounting", "WALL_HUNG" });
		return p;
	});
}

PartDef* Furniture::urinal()
{
	return once("urinal", [&]
	{
		auto ring = [](double w, double d, double z) { std::vector<Vec3> r; for (int i = 0; i < 20; ++i) { const double u = 2 * PI * i / 20; r.push_back({ w * std::cos(u), std::min(-2.0, -d * 0.42 + d * 0.58 * std::sin(u)), z }); } return r; };
		return piece(Kind::URINAL, "Urinal", "with sensor", "Ceramic", "ceramic", 16, { a.mesh(loft({ ring(90, 180, 560), ring(160, 330, 660), ring(175, 350, 720), ring(150, 200, 1000), ring(130, 120, 1130) }), "ceramic"), bx(-45, -14, 1220, 45, 0, 1310, "stainless") });
	});
}

PartDef* Furniture::basins(int number, double width)
{
	return once(fmt("basins%d %.0f", number, width), [&]
	{
		std::vector<Polygon> holes;
		std::vector<Body> b;
		for (int i = 0; i < number; ++i)
		{
			const double x = width * ((i + 0.5) / number - 0.5);
			Polygon hole;
			for (int k = 0; k < 24; ++k) { hole.push_back({ x + 200 * std::cos(2 * PI * k / 24), -270 + 150 * std::sin(2 * PI * k / 24) }); }
			holes.push_back(hole);
			Mesh bowl = turned({ { 0, -150 }, { 70, -150 }, { 170, -90 }, { 199, 0 }, { 188, 0 }, { 158, -82 }, { 60, -138 }, { 0, -138 } }, 24);
			bowl.scale(1, 0.75, 1);
			bowl.place(frameAt(x, -270, 860));
			b.push_back(a.mesh(bowl, "ceramic"));
			b.push_back(a.tube({ { x, -70, 860 }, { x, -70, 990 }, { x, -190, 985 }, { x, -195, 965 } }, 12, "chrome"));
			b.push_back(a.tube({ { x, -270, 712 }, { x, -270, 600 }, { x, -140, 600 }, { x, -20, 560 } }, 16, "chrome"));
			b.push_back(a.cylinder({ x + 250, -60, 860 }, { x + 250, -60, 1010 }, 60, "white"));
		}
		b.push_back(a.extrude(a.polygon(rect(-width / 2, -520, width / 2, 0), holes), frameAt(0, 0, 820), 40, "granite polished"));
		b.push_back(bx(-width / 2, -520, 700, width / 2, -500, 820, "granite polished"));
		PartDef* p = piece(Kind::BASIN, fmt("Wash table with %d basin%s", number, number > 1 ? "s" : ""), "taps with sensor, soap dispenser", "Ceramic", "ceramic", 35.0 * number, b);
		p->length = width;
		return p;
	});
}

PartDef* Furniture::mirror(double width) { return once(fmt("mirror%.0f", width), [&] { return piece(Kind::MIRROR, "Mirror", fmt("%.0f x 1000 mm with light", width), "Glass", "mirror", width * 0.015, { bx(-width / 2, -20, 1080, width / 2, 0, 2080, "graphite"), bx(-width / 2, -26, 1080, width / 2, -20, 2080, "mirror"), bx(-width / 2, -45, 2080, width / 2, 0, 2110, "led") }); }); }

PartDef* Furniture::cubicle(double width, double depth)
{
	return once(fmt("cubicle%.0f %.0f", width, depth), [&]
	{
		const double h = 2050, z = 120, door = 700;
		std::vector<Body> b = { bx(0, 0, z, width - door - 80, 28, h, "oak"), bx(width - 80, 0, z, width, 28, h, "oak"), bx(width - door - 77, 2, z, width - 83, 26, h - 40, "graphite"), bx(width - 28, 28, z, width, depth, h, "oak"), bx(0, -6, h, width, 34, h + 40, "stainless") };
		for (double x : { 60.0, width - 40 }) { b.push_back(a.cylinder({ x, 14, 0 }, { x, 14, z }, 30, "stainless")); }
		b.push_back(a.cylinder({ width - door - 30, -45, 1020 }, { width - door - 30, 2, 1020 }, 36, "stainless"));
		b.push_back(a.cylinder({ width - 40, 14 + depth * 0.7, 0 }, { width - 40 + 0.01, 14 + depth * 0.7, z }, 30, "stainless"));
		PartDef* p = piece(Kind::CUBICLE, "Toilet cubicle", fmt("%.0f x %.0f mm, compact laminate 28 mm", width, depth), "Melamine board", "oak", 75, b);
		p->length = width; p->height = h;
		return p;
	});
}

PartDef* Furniture::grabRails()
{
	return once("grab rails", [&] { std::vector<Body> b; for (double x : { -350.0, 350.0 }) { b.push_back(a.tube({ { x, 0, 850 }, { x, -830, 850 }, { x, -830, 750 }, { x, 0, 750 } }, 16, "stainless")); b.push_back(bx(x - 50, -8, 700, x + 50, 0, 900, "stainless")); } PartDef* p = piece(Kind::FURNITURE, "Folding grab rails", "for the accessible toilet, distance 700 mm, height 850 mm", "1.4301", "stainless", 9, b); return p; });
}

PartDef* Furniture::towelDispenser() { return once("towels", [&] { return piece(Kind::FURNITURE, "Paper towels and waste bin", "stainless steel, in one unit", "1.4301", "stainless", 14, { bx(-160, -190, 500, 160, 0, 1450, "stainless"), bx(-120, -192, 1180, 120, -190, 1230, "black"), bx(-120, -192, 820, 120, -190, 980, "black") }); }); }

PartDef* Furniture::shower() { return once("shower", [&] { return piece(Kind::SHOWER, "Shower 900 x 900", "level with the floor, glass screen", "1.4301", "chrome", 38, { bx(-450, -900, 0, 450, 0, 6, "tile dark"), bx(-450, -900, 20, -440, 0, 2020, "glass clear"), a.tube({ { 0, -10, 1100 }, { 0, -60, 1100 }, { 0, -60, 2150 }, { 0, -350, 2200 } }, 11, "chrome"), a.cylinder({ 0, -350, 2150 }, { 0, -350, 2200 }, 250, "chrome"), bx(-140, -80, 1080, 140, -10, 1130, "chrome") }); }); }

// ---- basement -----------------------------------------------------------------------------------------------------
PartDef* Furniture::bicycleStand()
{
	return once("bicycle stand", [&]
	{
		// stand with one bicycle, the wheels along y
		std::vector<Body> b = { a.tube({ { -280, -350, 0 }, { -280, -350, 780 }, { -280, 350, 780 }, { -280, 350, 0 } }, 24, "stainless") };
		auto wheel = [&](double y) { std::vector<Vec3> p; for (int i = 0; i <= 20; ++i) { const double w = 2 * PI * i / 20; p.push_back({ 0, y + 330 * std::cos(w), 345 + 330 * std::sin(w) }); } b.push_back(a.tube(p, 15, "black")); b.push_back(a.cylinder({ -40, y, 345 }, { 40, y, 345 }, 40, "chrome")); for (int i = 0; i < 6; ++i) { const double w = PI * i / 6; b.push_back(a.tube({ { 0, y - 325 * std::cos(w), 345 - 325 * std::sin(w) }, { 0, y + 325 * std::cos(w), 345 + 325 * std::sin(w) } }, 2, "chrome")); } };
		wheel(-520);
		wheel(520);
		for (const auto& path : std::vector<std::vector<Vec3> >{ { { 0, -520, 345 }, { 0, -60, 300 }, { 0, -210, 820 }, { 0, -520, 345 } }, { { 0, -60, 300 }, { 0, 380, 780 }, { 0, -190, 760 } }, { { 0, 520, 345 }, { 0, 370, 860 }, { 0, 420, 980 } }, { { 0, -210, 820 }, { 0, -230, 930 } }, { { -280, 340, 1000 }, { 0, 420, 985 }, { 280, 340, 1000 } } }) { b.push_back(a.tube(path, 15, "book b")); }
		b.push_back(soft(140, 270, 60, { 0, -240, 950 }, "black", 2.6));
		return piece(Kind::FURNITURE, "Bicycle stand", "with bicycle", "S235", "stainless", 28, b);
	});
}

PartDef* Furniture::wasteContainer()
{
	return once("waste container", [&]
	{
		PartDef* p = a.part(Kind::FURNITURE, "Waste container 1100 l", "plastic, on wheels", "Plastic", "graphite", { a.box(-660, -500, 180, 660, 500, 1150, "graphite"), a.mesh([] { Mesh m = cushion(1400, 1080, 300, 5); m.place(frameAt(0, 0, 1220)); return m; }(), "fabric petrol"), a.cylinder({ -560, -400, 90 }, { -500, -400, 90 }, 180, "black"), a.cylinder({ 500, -400, 90 }, { 560, -400, 90 }, 180, "black"), a.cylinder({ -560, 400, 90 }, { -500, 400, 90 }, 180, "black"), a.cylinder({ 500, 400, 90 }, { 560, 400, 90 }, 180, "black") });
		p->weight = 65;
		return p;
	});
}
