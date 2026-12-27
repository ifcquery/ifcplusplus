#include <algorithm>
#include <functional>
#include "Furniture.h"
#include "Tower.h"

// Roof garden in the Japanese style on the wing: pond, lawn, moss, raked gravel, a timber pavilion with the cafe, and the terrace below the overhang.
// Heights in this file are above the surface of the garden. The terrace lies 290 mm lower, level with the office floor

namespace
{
	constexpr double TERRACE = 10 - GARDEN, BOARD = 50 - GARDEN;	// top of the timber terrace, top of the drainage board below the garden
	constexpr double SOIL = -60;									// top of the substrate, below moss, lawn and stones
	const Vec3 UP = { 0, 0, 1 };
	const Rect VERANDA = { 10950, 39750, 22050, 58050 }, GRAVEL = { 12300, 36450, 23300, 39250 };
	// The pavilion is symmetrical, distances from its ridge: posts of the veranda, posts of the cafe, and the eaves.
	// Its roof is split so that it looks light: a small copper roof floats above a band of glass, thin roofs lean against the cafe below it, and glass on cedar slats covers the way along the core
	constexpr double RIDGE = 16500, OUTER = 5400, INNER = 3600, EAVES = 4500, LOW_EAVES = 5725;
	constexpr double ROOF_Y0 = 46500, ROOF_Y1 = 57600, LOW_Y0 = 47035, LOW_Y1 = 56600, ROOM_Y0 = 47100, ROOM_Y1 = 56100, BAY = 1800;
	constexpr double RAFTER = 47325;									// first rafter behind the south gable, the others follow every 450 mm
	constexpr double SLOPE = 0.30, RAFTER_V = 146, LOW_SLOPE = 0.14, LOW_V = 91;	// 17 and 8 degrees; vertical height of the rafters 50 x 140 and 40 x 90
	constexpr double CORE_TOP = GARDEN_CORE + 300;						// roof of core 2
	constexpr double TIE_TOP = 3620, LOW_PLATE = 2310, RIDGE_TOP = TIE_TOP + (INNER + 60 - 70) * SLOPE, LINTEL = 2100, BAND = 2620;		// BAND: transom between the lattice and the band of glass
	const std::vector<double> VERANDA_POSTS = { 40500, 44100, 47100, 50100, 53100, 56100 };
	double rafterAt(double from_ridge) { return TIE_TOP + (INNER + 60 - std::abs(from_ridge)) * SLOPE; }			// underside of the rafters of the main roof
	double lowAt(double from_ridge) { return LOW_PLATE + (OUTER + 50 - std::abs(from_ridge)) * LOW_SLOPE; }		// of the veranda roofs

	// closed curve through the points, which are given in m
	Polygon smooth(const std::vector<Pt>& p, int steps = 5)
	{
		Polygon result;
		const size_t n = p.size();
		for (size_t i = 0; i < n; ++i)
		{
			const Pt &a = p[(i + n - 1) % n], &b = p[i], &c = p[(i + 1) % n], &d = p[(i + 2) % n];
			for (int k = 0; k < steps; ++k)
			{
				const double s = k / static_cast<double>(steps), s2 = s * s, s3 = s2 * s;
				auto f = [&](double u, double v, double w, double x) { return 500 * (2 * v + (w - u) * s + (2 * u - 5 * v + 4 * w - x) * s2 + (3 * v - u - 3 * w + x) * s3); };
				result.push_back({ f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y) });
			}
		}
		return result;
	}
	const std::vector<Pt> POND = { { 9.9, 45.2 }, { 10.3, 47 }, { 10.3, 49.5 }, { 10, 51.8 }, { 8.8, 53.4 }, { 6.6, 53.9 }, { 4.6, 53.1 }, { 3.6, 51.2 }, { 2.2, 49.9 }, { 0.4, 49.6 }, { -0.8, 48.5 }, { -0.9, 46.7 }, { 0.3, 45.3 }, { 2.3, 44.9 }, { 4.2, 45.4 }, { 5.6, 44.7 }, { 7.4, 43.6 }, { 9, 43.9 } };
	const std::vector<Pt> LAWN_SOUTH = { { -3.6, 37.9 }, { -1, 37.7 }, { 3, 37.75 }, { 8.4, 37.75 }, { 8.7, 41.5 }, { 7.6, 42.8 }, { 5.4, 43.9 }, { 3.9, 44.5 }, { 1.8, 44 }, { -0.5, 44.3 }, { -2.2, 45.9 }, { -3.7, 46.3 } };
	const std::vector<Pt> LAWN_NORTH = { { -3.4, 53.9 }, { -1.5, 52.5 }, { 1.5, 52.3 }, { 4, 54.6 }, { 7.5, 55.5 }, { 9.7, 55.3 }, { 9.9, 58.6 }, { 5, 59 }, { 0, 59.2 }, { -3.5, 59.1 } };

	class RoofGarden
	{
	public:
		explicit RoofGarden(Tower& tower) : t(tower), a(tower.a), f(tower.a), storey(tower.storey[L8]) {}
		void build();

	private:
		void spaces();
		void terrace();
		void ground();
		void pond();
		void dryGarden();
		void paths();
		void plants();
		void ornaments();
		void pavilionStructure();
		void pavilionRoof();
		void pavilionWalls();
		void pavilionFloor();
		void cafe();
		void core();

		static Frame at(double x, double y, double z = 0) { return frameAt(x, y, floorLevel(L8) + GARDEN + z); }
		Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "") { return a.box(x0, y0, z0, x1, y1, z1, style); }
		// profile in the plane of x and z, extruded from y0 to y1
		Body side(const Polygon& p, double y0, double y1, const std::string& style = "") { return a.extrude(a.polygon(p), Frame{ { 0, y1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, y1 - y0, style); }
		Element put(PartDef* part, const Frame& frame) { return a.place(part, frame, garden); }
		void light(PartDef* part, const Frame& frame, int where) { a.assign(t.system(Flow::LIGHTING, L8), a.place(part, frame, where)); }
		Element timber(Kind kind, const std::string& name, double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "cedar");
		void deck(const Rect& r, bool along_y, const std::vector<Pt>& posts);
		PartDef* rock(int variant);
		PartDef* clump(int variant);
		PartDef* azalea(int variant);
		PartDef* maple(int variant);
		PartDef* pine(bool small);
		PartDef* bamboo(int variant);
		void mound(double x, double y, double rx, double ry, double h);
		void slabs(const Rect& r, int seed);
		void bay(const Frame& wall, bool open, int screens);

		Tower& t;
		Author& a;
		Furniture f;
		int storey, garden = -1, covered = -1, room = -1;
		Random random{ 808 };
		std::map<std::string, PartDef*> made;
	};
}

void RoofGarden::spaces()
{
	auto add = [&](const std::string& number, const std::string& name, const std::string& use, int persons, bool external, const Region& region, double z, double height)
	{
		SpaceInfo info;
		info.number = number; info.name = name; info.occupancy = use; info.persons = persons; info.external = external; info.publicArea = external;
		t.rooms.push_back({ L8, a.addSpace(storey, info, region, floorLevel(L8) + GARDEN + z, height), region });
		return t.rooms.back().space;
	};
	garden = add("8.90", "Roof garden", "Garden", 60, true, { { { -4080, 28920 }, { -20, 28920 }, { -20, 36010 }, { 23580, 36010 }, { 23580, 59580 }, { -4080, 59580 } }, { rect(VERANDA.x0, VERANDA.y0, VERANDA.x1, VERANDA.y1) } }, 0, 2600);
	covered = add("8.91", "Covered terrace", "Terrace", 50, true, { rect(20, 28520, 23980, 35990), {} }, TERRACE, 2600);
	room = add("8.92", "Garden cafe", "Cafe", 28, false, { rect(RIDGE - INNER + 60, ROOM_Y0 + 60, RIDGE + INNER - 60, ROOM_Y1 - 60), {} }, 0, 3300);
	add("8.93", "Stair 3, exit to the garden", "Escape stair", 0, false, { rect(13650, 40650, 16400, 46650), {} }, 0, 3400);
	const int toilet = add("8.94", "Accessible toilet of the garden", "Toilets", 0, false, { rect(16650, 43450, 19350, 46650), {} }, 0, 2700);

	PartDef* tiles = a.part(Kind::FLOORING, "Floor 150", "ceramic tiles 12 mm on screed, insulation and separating layer", "Ceramic", "tile dark", { bx(16650, 43450, -148, 19350, 46650, 0) });
	tiles->width = 148;
	a.place(tiles, at(0, 0), toilet);
	PartDef* ceiling = a.part(Kind::CEILING, "Plain ceiling", "gypsum boards on a steel grid, moisture resistant", "Gypsum board", "white", { bx(16655, 43455, 0, 19345, 46645, 15) });
	ceiling->width = 15;
	a.place(ceiling, at(0, 0, 2700), toilet);
	const Frame wall = at(17700, 46650), south = at(17300, 43450).turned(180);
	a.assign(t.system(Flow::WASTE_WATER, L8), a.place(f.toilet(), wall, toilet));
	a.place(f.grabRails(), wall, toilet);
	a.assign(t.system(Flow::WASTE_WATER, L8), a.place(f.basins(1, 700), south, toilet));
	a.place(f.mirror(700), south, toilet);
	++t.toilets[L8];
}

// ---- terrace below the overhang -----------------------------------------------------------------------------------
void RoofGarden::terrace()
{
	// broad steps, ramp of 6 % and kerbs
	PartDef* kerb = a.part(Kind::KERB, "Kerb 200", "granite, on the drainage board, edge of the garden", "Granite", "granite mid", { bx(5, 0, BOARD, 23590, 200, 0) });
	kerb->length = 23585;
	put(kerb, at(0, 36010));
	PartDef* west = a.part(Kind::KERB, "Kerb 200", "granite, on the drainage board, edge of the bamboo grove", "Granite", "granite mid", { bx(0, 0, BOARD, 200, 7100, 0) });
	west->length = 7100;
	put(west, at(-210, 28910));
	PartDef* step = a.part(Kind::PAVING, "Step 8.4 m", "granite blocks 145 x 350 mm, flamed", "Granite", "granite light", { bx(0, 0, 0, 2795, 350, 145), bx(2800, 0, 0, 5595, 350, 145), bx(5600, 0, 0, 8400, 350, 145) });
	step->width = 145;
	put(step, at(3600, 35650, TERRACE));
	const double y0 = 31170, y1 = 36005, rise = -TERRACE;
	PartDef* ramp = a.part(Kind::PAVING, "Ramp 1.5 m, 6 %", "granite slabs on a wedge of concrete, clear width 1.40 m", "Granite", "granite light", { a.extrude(a.polygon({ { 0, 0 }, { y1 - y0, 0 }, { y1 - y0, rise } }), Frame{ {}, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, 1500) });
	ramp->width = rise;
	put(ramp, at(500, y0, TERRACE));
	PartDef* rail = a.part(Kind::HANDRAIL, "Handrail of the ramp", "bronze, two rails at 700 and 900 mm", "CuZn", "bronze", [&]
	{
		std::vector<Body> b;
		for (double z : { 700.0, 900.0 }) { b.push_back(a.tube({ { 0, -300, z }, { 0, 0, z }, { 0, y1 - y0, z + rise }, { 0, y1 - y0 + 150, z + rise } }, 20)); }
		for (int i = 0; i < 5; ++i) { const double s = i / 4.0, y = 60 + s * (y1 - y0 - 120); b.push_back(a.cylinder({ 0, y, y * rise / (y1 - y0) - 2 + 6 }, { 0, y, 900 + y * rise / (y1 - y0) }, 28)); }
		return b;
	}());
	rail->length = y1 - y0 + 450;
	for (double x : { 535.0, 1965.0 }) { a.place(rail, at(x, y0, TERRACE), covered); }

	// boards in lengths of 4 m, with a collar around the columns
	std::vector<Rect> holes;
	for (double x : { 4500.0, 13500.0, 22500.0 }) { holes.push_back({ x - 352, 31148, x + 352, 31852 }); }
	const int rows = 50;
	const double wide = (35995 - SETBACK_Y - 5) / rows;
	for (int part = 0; part < 6; ++part)
	{
		std::vector<Body> b;
		for (int i = 0; i < rows; ++i)
		{
			const double shift = 800.0 * (i * 2 % 5), x0 = std::max(5.0, 4000.0 * part - 1600 + shift), x1 = std::min(SETBACK_X - 5, 4000.0 * (part + 1) - 1600 + shift);
			for (const Rect& r : { Rect{ x0, 0, part == 5 ? SETBACK_X - 5 : x1, 0 } })
			{
				for (double from = r.x0; from < r.x1 - 1; from += 4000) { for (const Region& piece : rectRegion({ { from + 2, SETBACK_Y + 5 + wide * i + 2.5, std::min(r.x1, from + 4000) - 2, SETBACK_Y + 5 + wide * (i + 1) - 2.5 } }, holes)) { b.push_back(a.extrude(a.polygon(piece.outline, piece.voids), Frame{}, 25)); } }
			}
		}
		PartDef* deck = a.part(Kind::FLOORING, "Terrace boards", "thermally treated ash 145 x 25 mm on adjustable battens, level with the floor inside", "Wood", "timber outside", b);
		deck->width = 25;
		a.place(deck, at(0, 0, TERRACE - 25), covered);
	}
	PartDef* collar = a.part(Kind::FLOORING, "Collar 700 x 700", "steel plate 10 mm around the column", "1.4301", "bronze", { a.extrude(a.polygon(rect(-350, -350, 350, 350), {}, { { 0, 0, 620 } }), Frame{}, 10) });
	collar->width = 10;
	for (double x : { 4500.0, 13500.0, 22500.0 }) { a.place(collar, at(x, 31500, TERRACE - 10), covered); }

	// tables, between the doors and the steps
	const char* colours[] = { "fabric sand", "fabric rust", "fabric grey", "fabric petrol" };
	int n = 0;
	for (const Pt& p : { Pt{ 9000, 30300 }, Pt{ 11300, 30600 }, Pt{ 15700, 30500 }, Pt{ 20200, 30300 }, Pt{ 6900, 33400 }, Pt{ 9400, 33500 }, Pt{ 11700, 33700 }, Pt{ 15700, 33400 }, Pt{ 18000, 33600 }, Pt{ 20400, 33500 } })
	{
		const Frame table = at(p.x, p.y, TERRACE);
		a.place(f.roundTable(800, 740, "oak"), table, covered);
		const int seats = n % 3 == 1 ? 3 : 4;
		for (int k = 0; k < seats; ++k) { a.place(f.visitorChair(colours[n % 4]), table.turned(20 + 37 * n + 360.0 * k / seats).at(0, -700, 0).turned(random.between(-12, 12)), covered); }
		++n;
	}
	const Frame lounge = at(22700, 34600, TERRACE);
	a.place(f.sofa(2, "fabric grey"), lounge.turned(90), covered);
	const Frame corner = at(3300, 29700, TERRACE);
	a.place(f.armchair("fabric rust"), corner.at(-700, 0, 0).turned(-90), covered);
	a.place(f.armchair("fabric sand"), corner.at(700, 0, 0).turned(90), covered);
	a.place(f.roundTable(450, 520, "oak"), corner, covered);
	PartDef* trough = a.part(Kind::PLANTER, "Cedar trough 1500", "with irrigation, dwarf bamboo", "Wood", "cedar", [&]
	{
		Random r(61);
		std::vector<Body> b = { a.extrude(a.polygon(rect(-750, -220, 750, 220), { rect(-710, -180, 710, 180) }), frameAt(0, 0, 20), 480, "cedar"), bx(-710, -180, 20, 710, 180, 430, "soil") };
		for (int i = 0; i < 5; ++i) { b.push_back(a.mesh(Furniture::leaves(r, 150, { -560 + 280.0 * i, 0, 820 }, { 210, 200, 420 }, 170, 24), i % 2 ? "leaf bamboo" : "leaf")); }
		return b;
	}());
	trough->weight = 260;
	for (const Pt& p : { Pt{ 13500, 29100 }, Pt{ 21400, 29100 }, Pt{ 13900, 35600 }, Pt{ 16900, 35600 }, Pt{ 19900, 35600 } }) { put(trough, at(p.x, p.y, TERRACE)); }
}

// ---- soil, moss and lawn ------------------------------------------------------------------------------------------
void RoofGarden::ground()
{
	const Polygon area = { { -4090, 28910 }, { -215, 28910 }, { -215, 36215 }, { 23590, 36215 }, { 23590, 59590 }, { -4090, 59590 } };
	const Polygon pavilion = rect(VERANDA.x0 - 15, VERANDA.y0 - 15, VERANDA.x1 + 15, VERANDA.y1 + 15), pond = smooth(POND);
	auto layer = [&](Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const Polygon& outline, const std::vector<Polygon>& voids, double z0, double z1)
	{
		PartDef* p = a.part(kind, name, description, material, style, { a.extrude(a.polygon(outline, voids), Frame{}, z1 - z0) });
		p->width = z1 - z0;
		put(p, at(0, 0, z0));
	};
	layer(Kind::SOIL, "Light substrate 190", "for intensive green roofs, 1100 kg/m3 when wet, filter fleece below it, drip irrigation", "Substrate", "soil", area, { pavilion, pond }, BOARD, SOIL);
	layer(Kind::GRASS, "Moss", "haircap and cushion moss with ferns", "Plants", "moss", area, { pavilion, pond, rect(GRAVEL.x0, GRAVEL.y0, GRAVEL.x1, GRAVEL.y1) }, SOIL, -15);
	layer(Kind::GRASS, "Lawn", "zoysia turf, cut to 40 mm", "Plants", "lawn", smooth(LAWN_SOUTH), {}, SOIL, 0);
	layer(Kind::GRASS, "Lawn", "zoysia turf, cut to 40 mm", "Plants", "lawn", smooth(LAWN_NORTH), {}, SOIL, 0);
	layer(Kind::SUBBASE, "Drip strip", "dark river pebbles 30/60, takes the water from the eaves", "Gravel", "pebbles", rect(VERANDA.x0 - 350, VERANDA.y0 - 350, VERANDA.x1 + 350, VERANDA.y1 + 350), { pavilion }, SOIL, -8);
	PartDef* drain = a.part(Kind::DRAIN, "Inspection box 300 x 300", "above a roof drain DN 100, with a grating", "1.4301", "stainless", { bx(-150, -150, BOARD, 150, 150, -4), bx(-130, -130, -4, 130, 130, 0, "graphite") });
	for (const Pt& p : { Pt{ -3700, 36900 }, Pt{ -3700, 59000 }, Pt{ 10250, 59000 }, Pt{ 22700, 59000 }, Pt{ 23350, 39600 } }) { a.assign(t.system(Flow::RAINWATER, L8), put(drain, at(p.x, p.y))); }
}

// Soil modelled on a core of foam glass, so that trees have enough depth
void RoofGarden::mound(double x, double y, double rx, double ry, double h)
{
	Mesh m = cushion(2 * rx, 2 * ry, 2 * h, 2, 72, 26);
	m.transform([&](const Vec3& p)
	{
		const double w = std::atan2(p.y, p.x), k = 1 + 0.10 * std::sin(3 * w + x) + 0.06 * std::sin(5 * w + y);
		return Vec3{ p.x * k, p.y * k, p.z > 0 ? p.z : p.z * 60 / h };
	});
	PartDef* p = a.part(Kind::SOIL, fmt("Mound %.0f mm", h), "substrate on a core of foam glass gravel, covered with moss", "Substrate", "moss", { a.mesh(m) });
	p->height = h;
	p->weight = rx * ry * h * 1e-9 * 1300;
	put(p, at(x, y, -15));
}

PartDef* RoofGarden::rock(int variant)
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

// ---- pond ---------------------------------------------------------------------------------------------------------
void RoofGarden::pond()
{
	const Polygon shore = smooth(POND), wall = offsetPolygon(shore, { -70 });
	PartDef* basin = a.part(Kind::WATER_BASIN, "Pond", "liner on a protection fleece, dark pebbles, edge of natural stone. Water 130 mm deep, circulated through a planted filter", "Water", "water pond",
		{ a.extrude(a.polygon(wall, { shore }), frameAt(0, 0, BOARD), -30 - BOARD, "rock dark"), a.extrude(a.polygon(shore), frameAt(0, 0, BOARD), 40, "pebbles"), a.extrude(a.polygon(offsetPolygon(shore, { 3 })), frameAt(0, 0, BOARD + 42), 128, "water pond") });
	basin->weight = std::abs(signedArea(shore)) * 1e-6 * (0.04 * 1800 + 0.13 * 1000);
	put(basin, at(0, 0));
	const double water = BOARD + 170;

	// stones along the shore, and a beach of pebbles on the west side
	Mesh pebbles;
	for (size_t i = 0; i < shore.size(); ++i)
	{
		const Pt &p = shore[i], &q = shore[(i + 1) % shore.size()];
		const double l = std::hypot(q.x - p.x, q.y - p.y), nx = -(q.y - p.y) / l, ny = (q.x - p.x) / l;	// to the water
		const bool beach = p.x < 2600 && p.y > 48300, bridge = std::abs(p.x - 3100) < 700, veranda = p.x > 10000;
		if (beach)
		{
			for (int k = 0; k < 42; ++k)
			{
				const double s = random.next(), in = random.between(-260, 520), size = random.between(35, 90);
				Mesh m = cushion(size, size * 0.8, size * 0.5, 2.4, 7, 5);
				m.place(frameAt(p.x + (q.x - p.x) * s + nx * in, p.y + (q.y - p.y) * s + ny * in, in < 40 ? -10 : -10 - (in - 40) * 0.36).turned(random.between(0, 180)));
				pebbles.append(m);
			}
			continue;
		}
		if (bridge) { continue; }
		double along = random.between(0, 90);
		while (along < l)
		{
			const int kind = random.next() < 0.62 ? random.below(3) : random.next() < 0.75 ? 4 + random.below(3) : veranda ? 1 : 8 + random.below(3);
			const double x = p.x + (q.x - p.x) * along / l - nx * 20, y = p.y + (q.y - p.y) * along / l - ny * 20, turn = random.between(0, 360), half = kind < 4 ? 200 : kind < 8 ? 330 : 520;
			const bool at_bridge = std::abs(x - 3000) < 370 + half && (y < 46000 || y > 49500), at_light = std::hypot(x - 3900, y - 51900) < 140 + half;
			if (!at_bridge && !at_light) { put(rock(kind), at(x, y, kind < 4 ? -45 : -70).turned(turn)); }
			along += kind < 4 ? 330 : kind < 8 ? 520 : 830;
		}
	}
	PartDef* beach = a.part(Kind::SUBBASE, "Pebble beach", "river pebbles 40/90, flat access for birds", "Gravel", "gravel", { a.mesh(pebbles, "gravel") });
	beach->weight = 420;
	put(beach, at(0, 0));
	for (const Vec3& p : { Vec3{ 6700, 49300, 9 }, Vec3{ 7500, 49700, 5 }, Vec3{ 6300, 50000, 1 } }) { put(rock(static_cast<int>(p.z)), at(p.x, p.y, -72).turned(p.x * 0.07)); }

	// water lilies
	PartDef* lily = a.part(Kind::GRASS, "Water lily", "dwarf variety for shallow water, in a basket", "Plants", "leaf", [&]
	{
		Random r(71);
		std::vector<Body> b;
		for (int i = 0; i < 8; ++i)
		{
			const double w = i * 2.4, d = 60 + 85 * std::sqrt(i), size = r.between(75, 130);
			Polygon pad;
			for (int k = 0; k < 15; ++k) { const double v = w + 0.25 + k * (2 * PI - 0.5) / 14; pad.push_back({ size * std::cos(v), size * std::sin(v) }); }
			pad.push_back({ 0, 0 });
			b.push_back(a.extrude(a.polygon(pad), frameAt(d * std::cos(w), d * std::sin(w), 1 + i % 3), 3, i % 3 ? "leaf" : "leaf light"));
		}
		Mesh petals;
		for (int i = 0; i < 16; ++i)
		{
			Mesh m = cushion(16, 6, 62, 2, 6, 6);
			const double w = i * 2.4, lean = i < 8 ? 0.95 : 0.45;
			m.place(frameZX({ 22 * std::cos(w), 22 * std::sin(w), 28 }, { std::cos(w) * lean, std::sin(w) * lean, 1 }, { -std::sin(w), std::cos(w), 0 }));
			petals.append(m);
		}
		b.push_back(a.mesh(petals, "blossom"));
		return b;
	}());
	lily->weight = 3;
	for (const Vec3& p : { Vec3{ 5200, 47000, 0 }, Vec3{ 5900, 46400, 70 }, Vec3{ 8900, 50900, 140 }, Vec3{ 8200, 51600, 200 }, Vec3{ 1200, 47200, 250 }, Vec3{ 5100, 51600, 30 } }) { put(lily, at(p.x, p.y, water).turned(p.z)); }

	// bridge that zigzags across the water, planks without a railing 230 mm above the ground of the pond
	PartDef* plank = a.part(Kind::BENCH, "Bridge plank 2.45 m", "yatsuhashi: two larch planks 340 x 60 mm on posts", "Wood", "timber outside", { bx(-350, 0, -60, -5, 2450, 0), bx(5, 0, -60, 350, 2450, 0), bx(-370, 200, -140, 370, 280, -60, "timber charred"), bx(-370, 2170, -140, 370, 2250, -60, "timber charred"),
		a.cylinder({ -290, 240, BOARD - 60 + 40 }, { -290, 240, -140 }, 90, "timber charred"), a.cylinder({ 290, 240, BOARD - 60 + 40 }, { 290, 240, -140 }, 90, "timber charred"), a.cylinder({ -290, 2210, BOARD - 60 + 40 }, { -290, 2210, -140 }, 90, "timber charred"), a.cylinder({ 290, 2210, BOARD - 60 + 40 }, { 290, 2210, -140 }, 90, "timber charred") });
	plank->length = 2450;
	plank->weight = 75;
	for (const Pt& p : { Pt{ 3000, 44350 }, Pt{ 3720, 46500 }, Pt{ 3000, 48650 } }) { put(plank, at(p.x, p.y, 60)); }
}

// ---- dry garden ---------------------------------------------------------------------------------------------------
void RoofGarden::dryGarden()
{
	const Rect& r = GRAVEL;
	const double w = 140, x0 = r.x0 + w, y0 = r.y0 + w, step = 30;
	const int nx = static_cast<int>((r.x1 - r.x0 - 2 * w) / step), ny = static_cast<int>((r.y1 - r.y0 - 2 * w) / step);
	const std::vector<Vec3> islands = { { 15000, 37950, 640 }, { 18300, 37450, 430 }, { 21300, 37950, 880 } };		// x, y, radius
	Mesh m;
	for (int k = 0; k <= ny; ++k)
	{
		for (int i = 0; i <= nx; ++i)
		{
			// raked: rings around the islands, straight lines between them
			const double x = x0 + i * (r.x1 - r.x0 - 2 * w) / nx, y = y0 + k * (r.y1 - r.y0 - 2 * w) / ny;
			double d = 1e9;
			for (const Vec3& c : islands) { d = std::min(d, std::hypot(x - c.x, y - c.y) - c.z); }
			m.points.push_back({ x, y, -22 + 9 * std::cos(2 * PI * (d < 480 ? d : y - y0) / 120) });
		}
	}
	auto id = [&](int i, int k) { return k * (nx + 1) + i; };
	for (int k = 0; k < ny; ++k) { for (int i = 0; i < nx; ++i) { m.triangles.push_back({ id(i, k), id(i + 1, k), id(i + 1, k + 1) }); m.triangles.push_back({ id(i, k), id(i + 1, k + 1), id(i, k + 1) }); } }
	std::vector<int> edge;
	for (int i = 0; i < nx; ++i) { edge.push_back(id(i, 0)); }
	for (int k = 0; k < ny; ++k) { edge.push_back(id(nx, k)); }
	for (int i = nx; i > 0; --i) { edge.push_back(id(i, ny)); }
	for (int k = ny; k > 0; --k) { edge.push_back(id(0, k)); }
	const int n = static_cast<int>(edge.size()), first = static_cast<int>(m.points.size());
	for (int e : edge) { const Vec3 p = m.points[e]; m.points.push_back({ p.x, p.y, SOIL }); }
	m.points.push_back({ (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, SOIL });
	for (int i = 0; i < n; ++i)
	{
		const int j = (i + 1) % n;
		m.triangles.push_back({ edge[i], first + i, first + j });
		m.triangles.push_back({ edge[i], first + j, edge[j] });
		m.triangles.push_back({ first + n, first + j, first + i });
	}
	PartDef* gravel = a.part(Kind::SUBBASE, "Raked gravel", "karesansui: white granite grit 5/8, raked in lines of 120 mm", "Gravel", "gravel white", { a.mesh(m) });
	gravel->weight = (r.x1 - r.x0) * (r.y1 - r.y0) * 1e-6 * 65;
	put(gravel, at(0, 0));
	PartDef* frame = a.part(Kind::KERB, "Frame of the dry garden", "granite 140 x 80 mm", "Granite", "granite dark", { a.extrude(a.polygon(rect(r.x0, r.y0, r.x1, r.y1), { rect(r.x0 + w, r.y0 + w, r.x1 - w, r.y1 - w) }), Frame{}, 80) });
	put(frame, at(0, 0, SOIL));
	// islands of moss and rocks: three stones, one stone, a pine
	for (const Vec3& c : islands) { mound(c.x, c.y, c.z * 0.9, c.z * 0.82, c.z > 800 ? 260 : 90); }
	put(rock(11), at(15050, 38050, 30).turned(25));
	put(rock(6), at(14650, 37750, 30).turned(110));
	put(rock(5), at(15430, 37720, 30).turned(200));
	put(rock(7), at(18300, 37450, 40).turned(60));
	put(rock(9), at(20800, 37600, 60).turned(15));
	put(pine(true), at(21450, 38050, 170).turned(130));
}

// ---- paths --------------------------------------------------------------------------------------------------------
void RoofGarden::slabs(const Rect& r, int seed)
{
	// long and short slabs mixed, as in the paths of a tea garden
	Random q(seed);
	std::vector<Body> b;
	const bool along_x = r.x1 - r.x0 > r.y1 - r.y0;
	const double length = along_x ? r.x1 - r.x0 : r.y1 - r.y0, width = along_x ? r.y1 - r.y0 : r.x1 - r.x0;
	const int rows = std::max(2, static_cast<int>(width / 430));
	for (int i = 0; i < rows; ++i)
	{
		const double v0 = width * i / rows + 4, v1 = width * (i + 1) / rows - 4;
		for (double u = 0; u < length - 1;)
		{
			double l = i % 2 ? q.between(420, 760) : q.between(800, 1500);
			if (length - u - l < 400) { l = length - u; }
			const double c = q.next();
			const std::string style = c < 0.5 ? "granite light" : c < 0.85 ? "granite mid" : "granite dark";
			b.push_back(along_x ? bx(u + 4, v0, 0, u + l - 4, v1, 55, style) : bx(v0, u + 4, 0, v1, u + l - 4, 55, style));
			u += l;
		}
	}
	PartDef* p = a.part(Kind::PAVING, fmt("Garden path %.1f m", width / 1000), "nobedan: granite slabs of different lengths, level and slip resistant", "Granite", "granite light", b);
	p->width = 55; p->length = length;
	put(p, at(r.x0, r.y0, SOIL + 5));
}

void RoofGarden::paths()
{
	slabs({ 260, 36215, 12100, 37520 }, 31);
	slabs({ 8950, 37530, 10560, 42150 }, 32);
	slabs({ 10570, 40700, VERANDA.x0 - 12, 42150 }, 33);		// level access across the drip strip
	slabs({ 10250, 56200, VERANDA.x0 - 12, 57400 }, 34);
	// stepping stones through the grass, to the bridge and on to the north veranda
	const std::vector<std::vector<Vec3> > lines = { { { 3200, 37850, 0 }, { 3500, 39700, 0 }, { 2700, 41900, 0 }, { 3000, 44100, 0 } }, { { 3000, 51350, 0 }, { 3500, 53300, 0 }, { 5500, 54900, 0 }, { 8000, 55900, 0 }, { 10000, 56700, 0 } }, { { 2050, 41350, 0 }, { 1100, 41500, 0 }, { -300, 41200, 0 } } };
	for (const auto& line : lines)
	{
		double rest = 0;
		int count = 0;
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const Vec3 d = line[i + 1] - line[i];
			const double l = length(d);
			for (; rest < l; rest += 590, ++count)
			{
				const Vec3 p = line[i] + d * (rest / l) + normalized(Vec3{ -d.y, d.x, 0 }) * (count % 2 ? 95.0 : -95.0);
				const int variant = count % 6;
				Random r(400 + variant);
				std::vector<Pt> shape;
				for (int k = 0; k < 8; ++k) { const double w = 2 * PI * k / 8; shape.push_back({ 0.29 * r.between(0.86, 1.1) * std::cos(w), 0.225 * r.between(0.86, 1.1) * std::sin(w) }); }
				PartDef* stone = a.part(Kind::PAVING, "Stepping stone", "tobi-ishi: natural slab, 40 mm above the moss", "Granite", variant % 2 ? "granite mid" : "rock", { a.extrude(a.polygon(smooth(shape, 4)), Frame{}, 90) });
				stone->width = 90;
				put(stone, at(p.x, p.y, -60).turned(std::atan2(d.y, d.x) * 180 / PI + 90));
			}
			rest -= l;
		}
	}
}

// ---- plants -------------------------------------------------------------------------------------------------------
PartDef* RoofGarden::clump(int variant)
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

PartDef* RoofGarden::azalea(int variant)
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

PartDef* RoofGarden::maple(int variant)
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

PartDef* RoofGarden::pine(bool small)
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

PartDef* RoofGarden::bamboo(int variant)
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

void RoofGarden::plants()
{
	mound(-2450, 50300, 1350, 2700, 620);
	mound(900, 57200, 2500, 1500, 680);
	mound(6500, 57500, 1500, 1250, 420);
	mound(6500, 41500, 1150, 950, 330);
	mound(-3000, 40300, 950, 1700, 380);
	mound(23000, 46500, 520, 2300, 280);
	mound(23000, 54500, 520, 1900, 320);
	put(maple(0), at(6500, 41400, 300).turned(40));
	put(maple(1), at(-2300, 50900, 560).turned(200));
	put(maple(2), at(6600, 57500, 380).turned(100));
	put(pine(false), at(900, 57100, 620).turned(-60));
	int n = 0;
	for (double y = 29550; y < 36500; y += 1150) { for (double x : { -3400.0, -2350.0, -1150.0 }) { put(bamboo(n % 3), at(x + random.between(-120, 120), y + random.between(-120, 120), -30).turned(90 * (n % 4) + 10)); ++n; } }
	for (const Pt& p : { Pt{ -3350, 47400 }, Pt{ -3400, 53200 }, Pt{ -3400, 58900 } }) { put(bamboo(n % 3), at(p.x, p.y, -30).turned(90 * (n % 4))); ++n; }
	// clipped shrubs in groups, those with flowers next to the water
	for (const Vec3& p : { Vec3{ -3200, 39200, 1 }, Vec3{ -2700, 40100, 0 }, Vec3{ -3250, 41100, 3 }, Vec3{ -2500, 41600, 2 }, Vec3{ 8000, 42350, 2 }, Vec3{ 5600, 41900, 0 }, Vec3{ 7500, 41100, 1 }, Vec3{ -1500, 48900, 3 }, Vec3{ -1750, 47700, 0 }, Vec3{ -2900, 52000, 1 }, Vec3{ -1500, 52100, 2 }, Vec3{ -700, 56900, 1 }, Vec3{ -200, 58100, 0 }, Vec3{ 2500, 57900, 1 }, Vec3{ 2900, 57000, 2 }, Vec3{ 9400, 58300, 1 }, Vec3{ 5500, 58200, 3 },
		Vec3{ 22950, 44900, 1 }, Vec3{ 22950, 45900, 2 }, Vec3{ 23000, 47000, 0 }, Vec3{ 22950, 48000, 1 }, Vec3{ 22950, 53400, 3 }, Vec3{ 22950, 54600, 0 }, Vec3{ 22950, 55700, 1 }, Vec3{ 13400, 58900, 1 }, Vec3{ 14400, 59000, 2 }, Vec3{ 16500, 58950, 1 }, Vec3{ 18600, 58900, 3 }, Vec3{ 19600, 59000, 0 } })
	{
		// on the mounds they stand higher
		double z = -20;
		struct Hill { double x, y, rx, ry, h; };
		for (const Hill& m : { Hill{ -2450, 50300, 1350, 2700, 620 }, Hill{ 900, 57200, 2500, 1500, 680 }, Hill{ 6500, 57500, 1500, 1250, 420 }, Hill{ 6500, 41500, 1150, 950, 330 }, Hill{ -3000, 40300, 950, 1700, 380 }, Hill{ 23000, 46500, 520, 2300, 280 }, Hill{ 23000, 54500, 520, 1900, 320 } })
		{
			const double q = std::pow((p.x - m.x) / m.rx, 2) + std::pow((p.y - m.y) / m.ry, 2);
			if (q < 1) { z = m.h * std::sqrt(1 - q) - 60; }
		}
		put(azalea(static_cast<int>(p.z)), at(p.x, p.y, z).turned(p.x * 0.1));
	}
	for (const Vec3& p : { Vec3{ 9500, 44700, 0 }, Vec3{ 9750, 45400, 1 }, Vec3{ 9900, 52000, 1 }, Vec3{ 9300, 52900, 0 }, Vec3{ 7100, 53500, 1 }, Vec3{ 5000, 52900, 0 }, Vec3{ -350, 46100, 1 }, Vec3{ 500, 45600, 0 }, Vec3{ 6200, 44700, 1 }, Vec3{ 4700, 45600, 0 } }) { put(clump(static_cast<int>(p.z)), at(p.x, p.y, -110).turned(p.y * 0.3)); }
	for (int i = 0; i < 70; ++i)
	{
		// ferns and sedge along the edges
		const double s = random.next();
		const Pt p = i % 3 == 0 ? Pt{ random.between(-3900, -3300), 37500 + s * 21500 } : i % 3 == 1 ? Pt{ -3500 + s * 26500, random.between(59150, 59450) } : Pt{ random.between(22600, 23350), 39800 + s * 19000 };
		put(clump(2 + random.below(2)), at(p.x, p.y, -25).turned(random.between(0, 360)));
	}
}

// ---- lanterns, fences, water basin and seats ----------------------------------------------------------------------
void RoofGarden::ornaments()
{
	auto hexagonal = [&](std::vector<Pt> profile, const std::string& style) { return a.mesh(turned(profile, 6), style); };
	const std::string stone = "granite mid";
	std::vector<Body> tall = { hexagonal({ { 0, -40 }, { 280, -40 }, { 280, 90 }, { 200, 150 }, { 0, 150 } }, stone), a.mesh(turned({ { 0, 150 }, { 105, 150 }, { 92, 450 }, { 105, 480 }, { 92, 510 }, { 105, 820 }, { 0, 820 } }, 18), stone), hexagonal({ { 0, 820 }, { 150, 820 }, { 255, 930 }, { 255, 990 }, { 0, 990 } }, stone), a.cylinder({ 0, 0, 990 }, { 0, 0, 1250 }, 230, "light warm"),
		hexagonal({ { 0, 1250 }, { 210, 1250 }, { 390, 1275 }, { 380, 1320 }, { 200, 1410 }, { 90, 1520 }, { 0, 1520 } }, stone), a.mesh(turned({ { 0, 1520 }, { 70, 1520 }, { 85, 1580 }, { 45, 1650 }, { 0, 1710 } }, 14), stone) };
	std::vector<Body> wide = { hexagonal({ { 0, 380 }, { 230, 380 }, { 290, 430 }, { 290, 470 }, { 0, 470 } }, stone), a.cylinder({ 0, 0, 470 }, { 0, 0, 690 }, 280, "light warm"), hexagonal({ { 0, 690 }, { 260, 690 }, { 560, 700 }, { 550, 745 }, { 300, 830 }, { 90, 890 }, { 0, 890 } }, stone), a.mesh(turned({ { 0, 890 }, { 60, 890 }, { 75, 940 }, { 40, 995 }, { 0, 1030 } }, 14), stone) };
	for (int i = 0; i < 6; ++i)
	{
		const double w = PI / 3 * i, c = std::cos(w), s = std::sin(w);
		tall.push_back(a.cylinder({ 175 * c, 175 * s, 990 }, { 175 * c, 175 * s, 1250 }, 60, stone));
		wide.push_back(a.cylinder({ 205 * c, 205 * s, 470 }, { 205 * c, 205 * s, 690 }, 60, stone));
		if (i % 2 == 0) { wide.push_back(a.mesh(taperedTube({ { 210 * c, 210 * s, 385 }, { 330 * c, 330 * s, 260 }, { 345 * c, 345 * s, 110 }, { 315 * c, 315 * s, -60 } }, { 75, 70, 58, 66 }, 8), stone)); }
	}
	PartDef* lantern = a.part(Kind::SITE_LIGHT, "Stone lantern 1.7 m", "tachi-gata, granite, LED 6 W, 2200 K, IP 65", "Granite", stone, tall);
	lantern->height = 1710; lantern->weight = 330;
	PartDef* snow = a.part(Kind::SITE_LIGHT, "Snow-viewing lantern", "yukimi-gata, granite on three legs, LED 6 W, 2200 K, IP 65", "Granite", stone, wide);
	snow->height = 1030; snow->weight = 290;
	for (const Vec3& p : { Vec3{ 8450, 39000, 15 }, Vec3{ -1300, 55000, 40 }, Vec3{ 22900, 40700, 0 } }) { light(lantern, at(p.x, p.y).turned(p.z), garden); }
	light(snow, at(5900, 43900, 10).turned(20), garden);
	light(snow, at(6900, 54600, 10).turned(-10), garden);

	PartDef* path = a.part(Kind::SITE_LIGHT, "Path light", "andon: cedar frame with acrylic paper, LED 4 W, 2200 K", "Wood", "timber charred", { bx(-85, -85, -40, 85, 85, 30, "timber charred"), bx(-62, -62, 30, 62, 62, 350, "light warm"), bx(-80, -80, 30, -62, -62, 350), bx(62, -80, 30, 80, -62, 350), bx(-80, 62, 30, -62, 80, 350), bx(62, 62, 30, 80, 80, 350), bx(-95, -95, 350, 95, 95, 375) });
	path->height = 415;
	for (const Pt& p : { Pt{ 1300, 37720 }, Pt{ 4600, 37720 }, Pt{ 7400, 37720 }, Pt{ 11700, 37750 }, Pt{ 8750, 41900 }, Pt{ 2250, 39700 }, Pt{ 1900, 43400 }, Pt{ 3900, 52060 }, Pt{ 6700, 56100 }, Pt{ 8800, 57060 }, Pt{ -400, 40500 } }) { light(path, at(p.x, p.y, -10), garden); }
	PartDef* uplight = a.part(Kind::SITE_LIGHT, "Uplight", "spot on a spike, 9 W, 2700 K, IP 67", "1.4404", "graphite", { a.cylinder({ 0, 0, -60 }, { 0, 0, 70 }, 90, "graphite"), a.cylinder({ 0, 0, 70 }, { 0, 0, 74 }, 76, "light warm") });
	for (const Vec3& p : { Vec3{ 5900, 40500, 0 }, Vec3{ 7500, 40600, 0 }, Vec3{ -1100, 50600, 160 }, Vec3{ -2400, 48700, 480 }, Vec3{ -300, 56000, 260 }, Vec3{ 2000, 56100, 260 }, Vec3{ 7500, 56600, 100 }, Vec3{ 20900, 38500, 60 }, Vec3{ -1700, 30200, -10 }, Vec3{ -1700, 32500, -10 }, Vec3{ -1700, 34800, -10 } }) { light(uplight, at(p.x, p.y, p.z), garden); }

	// bamboo fence in front of the parapet
	PartDef* fence = a.part(Kind::PLANTER, "Bamboo fence 1.8 m", "kenninji-gaki: upright bamboo, held by three pairs of split culms and black palm rope", "Wood", "bamboo", [&]
	{
		std::vector<Body> b;
		for (int i = 0; i < 40; ++i) { const double x = -878 + i * 45.0; b.push_back(a.cylinder({ x, 0, -20 }, { x, 0, 1055 - 6.0 * (i % 3) }, 40, i % 7 == 3 ? "bamboo green" : "bamboo")); }
		for (double z : { 170.0, 540.0, 910.0 })
		{
			b.push_back(a.cylinder({ -895, -34, z }, { 895, -34, z }, 34, "bamboo"));
			for (double x : { -720.0, -240.0, 240.0, 720.0 }) { b.push_back(bx(x - 14, -54, z - 22, x + 14, -15, z + 22, "black")); }
		}
		return b;
	}());
	fence->length = 1800; fence->height = 1055; fence->weight = 22;
	for (int i = 0; i < 15; ++i) { put(fence, at(-3000 + 1830.0 * i, 59560)); }
	for (int i = 0; i < 16; ++i) { put(fence, at(-4060, 30000 + 1830.0 * i).turned(90)); }
	for (int i = 0; i < 12; ++i) { put(fence, at(23560, 38300 + 1830.0 * i).turned(-90)); }

	// basin for washing the hands, next to the path to the pavilion
	const Frame basin = at(10000, 43000, -20);
	PartDef* tsukubai = a.part(Kind::WATER_BASIN, "Water basin with bamboo spout", "tsukubai: hollowed granite, circulating water, ladle", "Granite", "rock", { a.mesh(turned({ { 0, 0 }, { 255, 0 }, { 300, 190 }, { 275, 430 }, { 205, 430 }, { 190, 330 }, { 0, 320 } }, 22), "rock"), a.cylinder({ 0, 0, 330 }, { 0, 0, 405 }, 380, "water pond"),
		a.cylinder({ 470, 120, -30 }, { 470, 120, 820 }, 75, "bamboo"), a.tube({ { 500, 128, 700 }, { 90, 20, 610 } }, 22, "bamboo"), a.cylinder({ 95, 20, 600 }, { 85, 18, 405 }, 9, "water jet"), a.cylinder({ -290, -150, 448 }, { 230, 60, 448 }, 16, "bamboo"), a.cylinder({ -120, -80, 452 }, { -120, -80, 510 }, 85, "cedar") });
	tsukubai->weight = 210;
	put(tsukubai, basin.turned(200));
	put(rock(2), basin.at(-430, -230, 0));
	put(rock(0), basin.at(-150, -520, 0).turned(80));

	// bench with a red cloth below a paper umbrella, as for a tea ceremony in the open
	PartDef* seat = a.part(Kind::BENCH, "Tea bench 1.8 m", "cedar, with a red felt cloth", "Wood", "cedar", { bx(-900, -400, 340, 900, 400, 385, "cedar"), bx(-820, -350, 0, -740, -270, 340), bx(740, -350, 0, 820, -270, 340), bx(-820, 270, 0, -740, 350, 340), bx(740, 270, 0, 820, 350, 340), bx(-620, -408, 385, 620, 408, 393, "red"), bx(-620, -412, 230, 620, -402, 393, "red"), bx(-620, 402, 230, 620, 412, 393, "red") });
	seat->length = 1800; seat->weight = 58;
	PartDef* umbrella = a.part(Kind::BENCH, "Tea umbrella", "nodate-gasa: red oiled paper on 24 bamboo ribs, granite base", "Wood", "red", [&]
	{
		std::vector<Body> b = { a.mesh(turned({ { 0, 0 }, { 230, 0 }, { 230, 80 }, { 60, 130 }, { 0, 130 } }, 20), "granite mid"), a.cylinder({ 0, 0, 130 }, { 0, 0, 2560 }, 46, "timber charred"), a.mesh(turned({ { 0, 2470 }, { 1300, 2120 }, { 1304, 2132 }, { 0, 2486 } }, 24), "red"), a.mesh(turned({ { 24, 1950 }, { 60, 1950 }, { 60, 2020 }, { 24, 2020 } }, 12), "timber charred") };
		for (int i = 0; i < 24; ++i) { const double w = PI / 12 * i, c = std::cos(w), s = std::sin(w); b.push_back(a.cylinder({ 40 * c, 40 * s, 1990 }, { 760 * c, 760 * s, 2255 }, 9, "bamboo")); b.push_back(a.cylinder({ 60 * c, 60 * s, 2440 }, { 1270 * c, 1270 * s, 2114 }, 11, "bamboo")); }
		return b;
	}());
	umbrella->height = 2560; umbrella->weight = 85;
	put(umbrella, at(-350, 42350));
	put(seat, at(-760, 41330).turned(4));
	put(seat, at(-1600, 42850).turned(80));
	put(seat, at(3900, 55900).turned(28));
}

// ---- timber pavilion ----------------------------------------------------------------------------------------------
Element RoofGarden::timber(Kind kind, const std::string& name, double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style)
{
	std::array<double, 3> d = { x1 - x0, y1 - y0, z1 - z0 };
	PartDef* p = a.part(kind, name, "glued laminated cedar, strength class GL24h, oiled", "Wood", style, { bx(0, 0, 0, d[0], d[1], d[2]) });
	std::sort(d.begin(), d.end());
	p->width = d[0]; p->height = d[1]; p->length = d[2];
	return a.place(p, at(x0, y0, z0), storey);
}

void RoofGarden::pavilionStructure()
{
	PartDef* raft = a.part(Kind::SLAB, "Slab 120 of the pavilion", "on the drainage board, spreads the loads of the posts. The waterproofing below it is not penetrated", "C30/37", "concrete", { a.extrude(a.polygon(rect(VERANDA.x0, VERANDA.y0, VERANDA.x1, VERANDA.y1), { rect(CORE_2.x0 - 20, CORE_2.y0 - 20, CORE_2.x1 + 20, CORE_2.y1 + 20) }), Frame{}, 118) });
	raft->width = 118;
	a.place(raft, at(0, 0, BOARD), storey);
	const double foot = -132 + 2, h = 60, plate = TIE_TOP - 200, ridge = RIDGE_TOP - 320, wall = CORE_2.x1 + 46 - RIDGE;
	auto post = [&](double x, double y, double top, double half = 60) { timber(Kind::COLUMN, half > 60 ? "Main post 240 x 240" : fmt("Post %.0f x %.0f", 2 * half, 2 * half), x - half, y - half, foot, x + half, y + half, top); };
	for (double s : { -1.0, 1.0 })
	{
		auto along = [&](Kind kind, const std::string& name, double x0, double x1, double y0, double y1, double z0, double z1) { timber(kind, name, RIDGE + std::min(s * x0, s * x1), y0, z0, RIDGE + std::max(s * x0, s * x1), y1, z1); };
		for (double y : VERANDA_POSTS) { post(RIDGE + s * OUTER, y, LOW_PLATE - 180, 50); }
		for (int i = 0; i < 6; ++i) { post(RIDGE + s * INNER, ROOM_Y0 + BAY * i, plate); }
		along(Kind::PURLIN, "Wall plate 100 x 180", OUTER - 50, OUTER + 50, CORE_2.y0 - 100, LOW_Y1 - 50, LOW_PLATE - 180, LOW_PLATE);
		along(Kind::PURLIN, "Wall plate 120 x 200", INNER - h, INNER + h, ROOF_Y0 + 50, ROOF_Y1 - 50, plate, TIE_TOP);
		along(Kind::PURLIN, "Ledger 60 x 120", INNER + 61, INNER + 121, ROOM_Y0 - h, LOW_Y1 - 50, lowAt(INNER + 121) - 120, lowAt(INNER + 121));
		along(Kind::PURLIN, "Ledger 60 x 120", wall + 1, wall + 61, CORE_2.y0 - 40, ROOM_Y0 - 100, lowAt(wall + 61) - 120, lowAt(wall + 61));
		for (double y : { ROOM_Y0, ROOM_Y1 }) { post(RIDGE + s * BAY, y, plate); }
	}
	// the ridge beam spans from gable to gable over the main post, the tie beams carry nothing but the lamps
	timber(Kind::BEAM, "Ridge beam 140 x 320", RIDGE - 70, ROOF_Y0 + 50, ridge, RIDGE + 70, ROOF_Y1 - 50, RIDGE_TOP);
	for (double y : { ROOM_Y0, 52500.0, ROOM_Y1 }) { post(RIDGE, y, ridge, y == 52500 ? 120 : 60); }
	for (int i = 0; i < 6; ++i)
	{
		const double y = ROOM_Y0 + BAY * i, half = i == 0 || i == 5 ? 60 : i == 3 ? 120 : 0;
		if (half > 0)
		{
			timber(Kind::BEAM, "Tie beam 120 x 200", RIDGE - INNER + h, y - h, plate, RIDGE - half, y + h, TIE_TOP);
			timber(Kind::BEAM, "Tie beam 120 x 200", RIDGE + half, y - h, plate, RIDGE + INNER - h, y + h, TIE_TOP);
		}
		else
		{
			timber(Kind::BEAM, "Tie beam 120 x 200", RIDGE - INNER + h, y - h, plate, RIDGE + INNER - h, y + h, TIE_TOP);
		}
	}
	// rafters get thinner outside, so that the eaves are only 90 mm high
	auto rafter = [&](const std::string& name, const std::string& description, double width, double height, double x0, double x1, double thin, double tail, double v, double (*under)(double))
	{
		PartDef* p = a.part(Kind::MEMBER, name, description, "Wood", "cedar", { side({ { -x1, under(x1) + v - tail }, { -thin, under(thin) }, { -x0, under(x0) }, { -x0, under(x0) + v }, { -x1, under(x1) + v } }, -width / 2, width / 2) });
		p->width = width; p->height = height; p->length = std::hypot(x1 - x0, under(x0) - under(x1));
		return p;
	};
	PartDef* high = rafter("Rafter 50 x 140", "glued laminated cedar, strength class GL24h, 450 mm apart, tapered at the eaves", 50, 140, 0, EAVES, INNER + 200, 62, RAFTER_V, rafterAt);
	PartDef* low = rafter("Rafter 40 x 90", "glued laminated cedar, strength class GL24h, 450 mm apart, tapered at the eaves", 40, 90, INNER + 64, LOW_EAVES, OUTER + 100, 45, LOW_V, lowAt);
	PartDef* slat = rafter("Slat 40 x 90", "glued laminated cedar, strength class GL24h, 150 mm apart below the glass roof", 40, 90, wall + 4, LOW_EAVES, OUTER + 100, 45, LOW_V, lowAt);
	for (double turn : { 0.0, 180.0 })
	{
		for (int i = -1; i < 23; ++i) { a.place(high, at(RIDGE, RAFTER + 450.0 * i).turned(turn), storey); }
		for (int i = 0; i < 21; ++i) { a.place(low, at(RIDGE, RAFTER + 450.0 * i).turned(turn), storey); }
		for (int i = 0; i < 45; ++i) { a.place(slat, at(RIDGE, CORE_2.y0 + 150.0 * i).turned(turn), storey); }
	}
}

void RoofGarden::pavilionRoof()
{
	// one side of a roof from x0 to the eaves at x1: cedar boards, membrane, copper with standing seams 450 mm apart, and thin boards at the verges
	auto slope = [&](const std::string& name, const std::string& description, double x0, double x1, double y0, double y1, double v, double (*under)(double))
	{
		std::vector<Body> b;
		const double half = (y1 - y0) / 2, b0 = v + 1, b1 = b0 + 24, top = b1 + 3;
		auto layer = [&](double v0, double v1, double from, double to, double l0, double l1, const std::string& style) { return side({ { -to, under(to) + v0 }, { -from, under(from) + v0 }, { -from, under(from) + v1 }, { -to, under(to) + v1 } }, l0, l1, style); };
		b.push_back(layer(b1, top, x0, x1 + 20, -half, half, "copper"));
		b.push_back(layer(b0, b1, x0, x1, -half + 32, half - 32, "cedar"));
		b.push_back(layer(b1 - 45, b1, x1 + 17, x1 + 20, -half, half, "copper"));
		for (double s : { -1.0, 1.0 }) { b.push_back(layer(b1 - 90, b1, x0, x1 + 16, std::min(s * (half - 2), s * (half - 30)), std::max(s * (half - 2), s * (half - 30)), "cedar")); }
		const int seams = static_cast<int>(std::lround((2 * half - 20) / 450));
		for (int i = 0; i <= seams; ++i) { const double y = -half + 10 + i * (2 * half - 20) / seams; b.push_back(layer(top, top + 25, x0 < 1 ? 96 : x0 + 8, x1 + 20, y - 4, y + 4, "copper")); }
		PartDef* p = a.part(Kind::ROOFING, name, description, "Copper", "copper", b);
		p->width = 27;
		p->weight = 2 * half * std::hypot(x1 - x0, under(x0) - under(x1)) * 1e-6 * 20;
		for (double turn : { 0.0, 180.0 }) { a.place(p, at(RIDGE, (y0 + y1) / 2).turned(turn), storey); }
	};
	slope("Copper roof", "pre-weathered copper 0.7 mm with standing seams on a membrane, cedar boards 24 mm, visible from below", 0.5, EAVES, ROOF_Y0, ROOF_Y1, RAFTER_V, rafterAt);
	slope("Copper roof of the veranda", "pre-weathered copper 0.7 mm with standing seams on a membrane, cedar boards 24 mm, leans against the cafe", INNER + 64, LOW_EAVES, LOW_Y0, LOW_Y1, LOW_V, lowAt);
	PartDef* flashing = a.part(Kind::COPING, "Flashing 60", "copper, at the wall above the roof of the veranda", "Copper", "copper", { bx(0, ROOM_Y0 - 60, 0, 3, ROOM_Y1 + 60, 60) });
	flashing->length = ROOM_Y1 - ROOM_Y0 + 120; flashing->width = 3;
	for (double x : { RIDGE - INNER - 64, RIDGE + INNER + 61 }) { a.place(flashing, at(x, 0, lowAt(INNER + 61) + LOW_V + 29), storey); }
	// ridge: a flat cap on the seams
	const double r = rafterAt(0) + RAFTER_V + 28, half = (ROOF_Y1 - ROOF_Y0) / 2, w = 90;
	PartDef* cap = a.part(Kind::COPING, "Ridge cap", "pre-weathered copper, ventilated", "Copper", "copper", { side({ { -w, r - w * SLOPE + 3 }, { 0, r + 3 }, { w, r - w * SLOPE + 3 }, { w, r - w * SLOPE + 28 }, { 0, r + 30 }, { -w, r - w * SLOPE + 28 } }, -half, half) });
	cap->length = 2 * half; cap->width = 2 * w; cap->weight = 14;
	a.place(cap, at(RIDGE, (ROOF_Y0 + ROOF_Y1) / 2), storey);
	// insulation only above the cafe, between the rafters: the eaves stay thin, and the lower part of the rafters is visible inside
	auto infill = [&](double y0, double y1)
	{
		auto layer = [&](double v0, double v1, double x0, double x1, const std::string& style) { return side({ { -x1, rafterAt(x1) + v0 }, { -x0, rafterAt(x0) + v0 }, { -x0, rafterAt(x0) + v1 }, { -x1, rafterAt(x1) + v1 } }, 0, y1 - y0, style); };
		PartDef* p = a.part(Kind::INSULATION, "Insulation between the rafters 105", "rigid foam 93 mm, cedar boards 12 mm below it", "XPS", "cedar", { layer(40, 52, 1, INNER + 58, "cedar"), layer(52, 145, 1, INNER + 58, "insulation"), bx(-INNER - 58, 0, TIE_TOP + 1, -INNER - 30, y1 - y0, rafterAt(INNER + 30) + 39, "cedar") });
		p->width = 105; p->length = y1 - y0;
		a.place(p, at(RIDGE, y0), storey);
		a.place(p, at(RIDGE, y1).turned(180), storey);
	};
	infill(ROOM_Y0 + 32, RAFTER - 27);
	for (int i = 0; i < 19; ++i) { infill(RAFTER + 450.0 * i + 27, RAFTER + 450.0 * (i + 1) - 27); }
	infill(RAFTER + 450.0 * 19 + 27, ROOM_Y1 - 32);
	// the part of the eaves in front of the veranda roofs has a gutter, its spout ends above them
	PartDef* gutter = a.part(Kind::GUTTER, "Half-round gutter 80", "copper, with a spout to the roof of the veranda", "Copper", "copper", [&]
	{
		Polygon ring;
		for (int i = 0; i <= 12; ++i) { const double w = PI + PI * i / 12; ring.push_back({ 40 * std::cos(w), 40 * std::sin(w) }); }
		for (int i = 12; i >= 0; --i) { const double w = PI + PI * i / 12; ring.push_back({ 37 * std::cos(w), 37 * std::sin(w) }); }
		return std::vector<Body>{ side(ring, -600, 600), a.cylinder({ 0, -560, -38 }, { 0, -560, -200 }, 45) };
	}());
	gutter->length = 1200; gutter->weight = 3;
	for (double s : { -1.0, 1.0 }) { a.place(gutter, at(RIDGE + s * (EAVES + 62), ROOF_Y1 - 600, rafterAt(EAVES) + RAFTER_V - 28), storey); }

	// glass roof on the slats, next to the core
	const double inner = CORE_2.x1 + 46 - RIDGE + 30, y0 = CORE_2.y0 - 60, pane = (LOW_Y0 - 5 - y0) / 6;
	PartDef* glass = a.part(Kind::GLASS_PANEL, "Glass roof", "laminated heat strengthened glass 2 x 6 mm on the slats, slope 8 degrees", "Laminated glass", "glass clear", { side({ { -LOW_EAVES - 20, lowAt(LOW_EAVES + 20) + LOW_V + 1 }, { -inner, lowAt(inner) + LOW_V + 1 }, { -inner, lowAt(inner) + LOW_V + 13 }, { -LOW_EAVES - 20, lowAt(LOW_EAVES + 20) + LOW_V + 13 } }, -pane / 2 + 4, pane / 2 - 4) });
	glass->width = 12; glass->length = LOW_EAVES + 20 - inner;
	for (double turn : { 0.0, 180.0 }) { for (int i = 0; i < 6; ++i) { a.place(glass, at(RIDGE, y0 + (i + 0.5) * pane).turned(turn), storey); } }

	// roof of the core: moss within a thin copper edge
	const Rect k = { CORE_2.x0 - 56, CORE_2.y0 - 56, CORE_2.x1 + 56, ROOF_Y0 - 80 };
	PartDef* edge = a.part(Kind::COPING, "Copper edge of the core", "upstand with a drip in front of the cedar boards", "Copper", "copper", { a.extrude(a.polygon(rect(k.x0, k.y0, k.x1, k.y1), { rect(k.x0 + 130, k.y0 + 130, k.x1 - 130, k.y1 - 130) }), frameAt(0, 0, CORE_TOP + 1), 60),
		bx(k.x0, k.y0, CORE_TOP - 60, k.x0 + 8, k.y1, CORE_TOP + 1), bx(k.x1 - 8, k.y0, CORE_TOP - 60, k.x1, k.y1, CORE_TOP + 1), bx(k.x0 + 8, k.y0, CORE_TOP - 60, k.x1 - 8, k.y0 + 8, CORE_TOP + 1) });
	edge->width = 130; edge->weight = 60;
	a.place(edge, at(0, 0), storey);
	PartDef* moss = a.part(Kind::GRASS, "Moss roof 50", "moss mats on a drainage fleece, extensive", "Plants", "moss", { bx(k.x0 + 132, k.y0 + 132, 0, k.x1 - 132, k.y1 - 132, 50) });
	moss->width = 50;
	put(moss, at(0, 0, CORE_TOP + 1));
}

void RoofGarden::bay(const Frame& wall, bool open, int screens)
{
	// between two posts: x along the wall from the middle of the bay, y to the inside
	const double w = BAY / 2 - 60;
	auto member = [&](const std::string& name, double z0, double z1) { PartDef* p = a.part(Kind::TRANSOM, name, "cedar with grooves for the sliding panels", "Wood", "cedar", { bx(-w, -60, 0, w, 60, z1 - z0) }); p->length = 2 * w; a.place(p, wall.at(0, 0, z0), storey); };
	member("Threshold 120 x 160", -130, 0);
	member("Lintel 120 x 60", LINTEL, LINTEL + 60);
	auto frame = [&](double width, double height, double edge, double y0, double y1) { return std::vector<Body>{ bx(0, y0, 0, edge, y1, height), bx(width - edge, y0, 0, width, y1, height), bx(edge, y0, 0, width - edge, y1, edge), bx(edge, y0, height - edge, width - edge, y1, height) }; };
	const double leaf = w + 25, height = LINTEL - 8;
	std::vector<Body> b = frame(leaf, height, 50, 0, 32);
	b.push_back(bx(50, 11, 50, leaf - 50, 21, height - 50, "glass clear"));
	b.push_back(bx(50, 4, 700, leaf - 50, 28, 725));
	PartDef* glass = a.part(Kind::WINDOW, "Sliding glass panel", "cedar frame, laminated safety glass", "Wood", "cedar", b);
	glass->width = leaf; glass->height = height;
	a.place(glass, wall.at(-w, -52, 4), storey);
	a.place(glass, wall.at(open ? -w + 5 : w - leaf, -18, 4), storey);
	b = frame(leaf, height, 30, 0, 28);
	b.push_back(bx(30, 18, 330, leaf - 30, 20, height - 30, "paper"));
	b.push_back(bx(30, 8, 30, leaf - 30, 20, 330));
	for (int i = 1; i < 4; ++i) { const double x = leaf * i / 4; b.push_back(bx(x - 5, 6, 330, x + 5, 18, height - 30)); }
	for (int i = 1; i < 8; ++i) { const double z = 330 + (height - 360) * i / 8; b.push_back(bx(30, 8, z - 5, leaf - 30, 18, z + 5)); }
	PartDef* shoji = a.part(Kind::WINDOW, "Shoji", "sliding screen: cedar lattice with washi paper, on the inside", "Wood", "cedar", b);
	shoji->width = leaf; shoji->height = height;
	if (screens & 1) { a.place(shoji, wall.at(-w, 20, 4), storey); }
	if (screens & 2) { a.place(shoji, wall.at(w - leaf, screens == 3 ? 50 : 20, 4), storey); }
	// above the lintel: lattice below the roof of the veranda, and a band of glass between the two roofs
	member("Transom 120 x 80", BAND, BAND + 80);
	const double z0 = LINTEL + 60, z1 = BAND - 2, band_0 = BAND + 82, band_1 = TIE_TOP - 200 - 2;
	b = frame(2 * w, z1 - z0, 40, 0, 50);
	b.push_back(bx(40, 30, 40, 2 * w - 40, 40, z1 - z0 - 40, "glass clear"));
	for (double x = 100; x < 2 * w - 60; x += 74) { b.push_back(bx(x - 9, 6, 40, x + 9, 26, z1 - z0 - 40)); }
	PartDef* ranma = a.part(Kind::WINDOW, "Fanlight with lattice", "ranma: cedar slats in front of glass", "Wood", "cedar", b);
	ranma->width = 2 * w; ranma->height = z1 - z0;
	a.place(ranma, wall.at(-w, -25, z0), storey);
	b = frame(2 * w, band_1 - band_0, 36, 0, 50);
	b.push_back(bx(36, 14, 36, 2 * w - 36, 38, band_1 - band_0 - 36, "glass clear"));
	PartDef* band = a.part(Kind::WINDOW, "Glass band below the roof", "double glazing in a cedar frame, fixed", "Wood", "cedar", b);
	band->width = 2 * w; band->height = band_1 - band_0;
	a.place(band, wall.at(-w, -25, band_0), storey);
}

void RoofGarden::pavilionWalls()
{
	for (int i = 0; i < 5; ++i)
	{
		const double y = ROOM_Y0 + BAY * (i + 0.5);
		bay(Frame{ at(RIDGE - INNER, y).o, { 0, -1, 0 }, { 1, 0, 0 }, UP }, i == 1, i == 0 ? 3 : i == 2 ? 1 : i == 4 ? 2 : 0);
		bay(Frame{ at(RIDGE + INNER, y).o, { 0, 1, 0 }, { -1, 0, 0 }, UP }, i == 3, i == 0 ? 3 : i == 1 ? 2 : i == 4 ? 1 : 0);
	}
	for (int i = 0; i < 4; ++i) { bay(Frame{ at(RIDGE + BAY * (i - 1.5), ROOM_Y1).o, { -1, 0, 0 }, { 0, -1, 0 }, UP }, i == 1, i == 0 ? 2 : i == 3 ? 1 : 0); }
	// wall to the core, with burnt timber outside and cedar inside, and the gables above the tie beams
	const double plate = TIE_TOP - 200;
	for (int i = 0; i < 4; ++i)
	{
		const double x = RIDGE + BAY * (i - 2) + 62, w = BAY - 124;
		std::vector<Body> b = { bx(0, -30, 0, w, 20, plate + 128, "insulation") };
		for (int k = 0; k < 14; ++k) { b.push_back(bx(w * k / 14 + 2, 20, 0, w * (k + 1) / 14 - 2, 42, plate + 128, "cedar")); }
		PartDef* p = a.part(Kind::WALL_PANEL, "Timber wall 72", "insulated panel, cedar boards on the side of the cafe", "Wood", "cedar", b);
		p->width = 72; p->length = w; p->height = plate + 128;
		a.place(p, at(x, ROOM_Y0, -130), storey);
	}
	const double x0 = -INNER + 65, x1 = -80, top = RAFTER_V - 5;
	const Polygon gable = { { x0, TIE_TOP + 3 }, { x1, TIE_TOP + 3 }, { x1, rafterAt(x1) + top }, { x0, rafterAt(x0) + top } };
	const Polygon pane = offsetPolygon(gable, { 60 });
	PartDef* glass = a.part(Kind::WINDOW, "Gable window", "laminated glass in a cedar frame", "Wood", "cedar", { a.extrude(a.polygon(gable, { pane }), Frame{ { 0, 30, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, 60), side(pane, -8, 8, "glass clear") });
	glass->width = x1 - x0; glass->height = rafterAt(x1) + top - TIE_TOP;
	PartDef* closed = a.part(Kind::WALL_PANEL, "Gable panel", "cedar boards on both sides", "Wood", "cedar", { side(gable, -30, 30) });
	closed->width = 60; closed->length = x1 - x0; closed->height = glass->height;
	for (double turn : { 0.0, 180.0 }) { a.place(glass, at(RIDGE, ROOM_Y1).turned(turn), storey); a.place(closed, at(RIDGE, ROOM_Y0).turned(turn), storey); }
}

void RoofGarden::deck(const Rect& r, bool along_y, const std::vector<Pt>& posts)
{
	std::vector<Rect> holes;
	for (const Pt& p : posts) { holes.push_back({ p.x - 56, p.y - 56, p.x + 56, p.y + 56 }); }
	std::vector<Body> b;
	const double u0 = along_y ? r.x0 : r.y0, width = (along_y ? r.x1 : r.y1) - u0;
	const int boards = static_cast<int>(std::lround(width / 148));
	for (int i = 0; i < boards; ++i)
	{
		const double from = u0 + width * i / boards + 3, to = u0 + width * (i + 1) / boards - 3;
		for (const Region& piece : rectRegion({ along_y ? Rect{ from, r.y0, to, r.y1 } : Rect{ r.x0, from, r.x1, to } }, holes)) { b.push_back(a.extrude(a.polygon(piece.outline, piece.voids), frameAt(0, 0, -40), 40)); }
	}
	const double v0 = along_y ? r.y0 : r.x0, v1 = along_y ? r.y1 : r.x1;
	for (double v = v0 + 450; v < v1 - 40; v += 600) { b.push_back(along_y ? bx(r.x0 + 40, v - 30, -128, r.x1 - 40, v + 30, -40, "timber charred") : bx(v - 30, r.y0 + 40, -128, v + 30, r.y1 - 40, -40, "timber charred")); }
	PartDef* p = a.part(Kind::FLOORING, "Veranda", "engawa: cedar boards 140 x 40 mm on battens", "Wood", "timber warm", b);
	p->width = 40;
	a.place(p, at(0, 0), storey);
}

void RoofGarden::pavilionFloor()
{
	const double in0 = RIDGE - INNER - 64, in1 = RIDGE + INNER + 64, wall0 = CORE_2.x0 - 48, wall1 = CORE_2.x1 + 48, seam = ROOM_Y0 - 64;
	std::vector<Pt> posts;
	for (double s : { -1.0, 1.0 }) { for (double y : VERANDA_POSTS) { posts.push_back({ RIDGE + s * OUTER, y }); } }
	deck({ VERANDA.x0, VERANDA.y0, wall0, seam }, true, posts);
	deck({ VERANDA.x0, seam, in0, VERANDA.y1 }, true, posts);
	deck({ wall1, VERANDA.y0, VERANDA.x1, seam }, true, posts);
	deck({ in1, seam, VERANDA.x1, VERANDA.y1 }, true, posts);
	deck({ in0, ROOM_Y1 + 64, in1, VERANDA.y1 }, false, {});
	deck({ wall0, VERANDA.y0, wall1, CORE_2.y0 - 48 }, false, {});
	// oak boards on insulation inside
	const Rect r = { RIDGE - INNER + 62, ROOM_Y0 + 62, RIDGE + INNER - 62, ROOM_Y1 - 62 };
	const Polygon post = rect(RIDGE - 124, 52500 - 124, RIDGE + 124, 52500 + 124);
	std::vector<Body> b = { a.extrude(a.polygon(rect(r.x0, r.y0, r.x1, r.y1), { post }), frameAt(0, 0, -130), 110, "screed") };
	for (int i = 0; i < 44; ++i)
	{
		const double w = (r.x1 - r.x0) / 44, x = r.x0 + w * i;
		for (const Region& piece : rectRegion({ { x + 1, r.y0, x + w - 1, r.y1 } }, { { RIDGE - 124, 52376, RIDGE + 124, 52624 } })) { b.push_back(a.extrude(a.polygon(piece.outline, piece.voids), frameAt(0, 0, -20), 20)); }
	}
	PartDef* floor = a.part(Kind::FLOORING, "Floor 130", "oak boards 20 mm, heated screed, insulation 60 mm", "Oak", "oak", b);
	floor->width = 130;
	a.place(floor, at(0, 0), room);
	// line of light below the edge of the veranda
	PartDef* line = a.part(Kind::SITE_LIGHT, "Light line 17.4 m", "LED profile below the edge of the veranda, 6 W/m, 2200 K, IP 67", "Aluminium", "led", { bx(-10, -8700, -20, 0, 8700, 0) });
	line->length = 17400;
	light(line, at(VERANDA.x0 - 2, 48900, -45), storey);
	light(line, at(VERANDA.x1 + 2, 48900, -45).turned(180), storey);
}

void RoofGarden::core()
{
	// burnt cedar boards on the walls of core 2, up to its roof
	struct Hole { double x0, x1, top; };
	auto face = [&](const Frame& wall, double length, const std::vector<Hole>& holes)
	{
		std::vector<Body> b;
		const int n = static_cast<int>(std::lround(length / 125));
		for (int i = 0; i < n; ++i)
		{
			const double x0 = length * i / n + 3, x1 = length * (i + 1) / n - 3;
			double z = 4;
			for (const Hole& h : holes) { if (x1 > h.x0 && x0 < h.x1) { z = h.top; } }
			b.push_back(bx(x0, -44, z, x1, i % 2 ? -8 : -2, CORE_TOP - 6));
		}
		PartDef* p = a.part(Kind::CLADDING, "Burnt cedar boards", "yakisugi, 25 mm on battens, non-combustible insulation behind them", "Wood", "timber charred", b);
		p->width = 44;
		a.place(p, wall, storey);
	};
	const double from = CORE_2.y0, to = ROOM_Y0 - 70, length = to - from;
	// x along the wall, y into the wall
	face(Frame{ at(CORE_2.x0, to).o, { 0, -1, 0 }, { 1, 0, 0 }, UP }, length, { { to - 41380 - 560, to - 41380 + 560, 2180 } });
	face(Frame{ at(CORE_2.x1, from).o, { 0, 1, 0 }, { -1, 0, 0 }, UP }, length, { { 41925 - from - 790, 41925 - from + 790, 2290 }, { 44250 - from - 560, 44250 - from + 560, 2180 } });
	face(Frame{ at(CORE_2.x0, from).o, { 1, 0, 0 }, { 0, 1, 0 }, UP }, CORE_2.x1 - CORE_2.x0, {});
}

void RoofGarden::cafe()
{
	auto in = [&](PartDef* part, const Frame& frame) { return a.place(part, frame, room); };
	// kitchen along the wall to the core, counter in front of it
	auto unit = [&](Kind kind, const std::string& name, double w, double height, const std::string& front)
	{
		PartDef* p = a.part(kind, name, fmt("%.0f x 700 x %.0f mm, stainless steel", w, height), "1.4301", "stainless", { bx(-w / 2, -330, 120, w / 2, 350, height, "stainless"), bx(-w / 2 + 20, -335, 160, w / 2 - 20, -330, height - 60, front), bx(-w / 2 + 40, -270, 0, w / 2 - 40, 300, 120, "black") });
		p->weight = w * height * 6e-5;
		return p;
	};
	const double back = ROOM_Y0 + 62 + 352;
	in(unit(Kind::FRIDGE, "Refrigerator", 790, 2050, "equipment light"), at(13450, back).turned(180));
	for (double x : { 14450.0, 15650.0, 16850.0 }) { in(unit(Kind::FURNITURE, "Work table", 1190, 900, "cedar"), at(x, back).turned(180)); }
	in(unit(Kind::KITCHEN_MACHINE, "Dishwasher", 890, 900, "stainless"), at(17900, back).turned(180));
	in(unit(Kind::FRIDGE, "Cake display", 1190, 1350, "glass clear"), at(18950, back).turned(180));
	in(f.coffeeMachine(), at(15400, back, 900).turned(180));
	in(f.coffeeMachine(), at(15900, back, 900).turned(180));
	in(f.counter(4600, 700, 1000, "cedar", "granite polished"), at(15700, 49450).turned(180));
	for (double x : { 14000.0, 14750.0, 15500.0, 16250.0, 17000.0, 17750.0 }) { in(f.stool(740, "leather"), at(x, 50250).turned(random.between(0, 60))); }
	// shelf with cups above the work tables
	PartDef* shelf = a.part(Kind::SHELF, "Shelf with tea bowls", "cedar, 3.6 m", "Wood", "cedar", [&]
	{
		std::vector<Body> b = { bx(-1800, -140, 0, 1800, 140, 30), bx(-1800, -140, 380, 1800, 140, 410) };
		Random r(91);
		const char* styles[] = { "ceramic", "rock dark", "fabric sand", "fabric petrol" };
		for (int row = 0; row < 2; ++row) { for (int i = 0; i < 20; ++i) { Mesh m = turned({ { 0, 0 }, { 28, 0 }, { 48, 30 }, { 54, 75 }, { 50, 75 }, { 42, 32 }, { 0, 12 } }, 14); m.place(frameAt(-1700 + 179.0 * i, r.between(-50, 50), row ? 410 : 30)); b.push_back(a.mesh(m, styles[r.below(4)])); } }
		return b;
	}());
	shelf->length = 3600; shelf->weight = 40;
	in(shelf, at(15650, ROOM_Y0 + 62 + 142, 1500));

	// platform with tatami mats, low table and cushions
	const double px = RIDGE - INNER + 66, py = 53100;
	PartDef* platform = a.part(Kind::FURNITURE, "Tatami platform", "koagari: cedar frame 300 mm high with six rush mats 1800 x 900 mm", "Wood", "cedar", [&]
	{
		std::vector<Body> b = { bx(0, 0, 0, 3300, 2800, 240) };
		b.push_back(a.extrude(a.polygon(rect(0, 0, 3300, 2800), { rect(300, 50, 3000, 2750) }), frameAt(0, 0, 240), 60));
		for (const Rect& r : { Rect{ 0, 0, 1800, 900 }, Rect{ 0, 900, 1800, 1800 }, Rect{ 0, 1800, 1800, 2700 }, Rect{ 1800, 0, 2700, 1800 }, Rect{ 1800, 1800, 2700, 2700 } })
		{
			const bool along_x = r.x1 - r.x0 > r.y1 - r.y0;
			b.push_back(bx(300 + r.x0 + 2, 50 + r.y0 + 2, 240, 300 + r.x1 - 2, 50 + r.y1 - 2, 300, "tatami"));
			if (along_x) { b.push_back(bx(300 + r.x0 + 2, 50 + r.y0 + 2, 300, 300 + r.x1 - 2, 50 + r.y0 + 34, 302, "fabric petrol")); b.push_back(bx(300 + r.x0 + 2, 50 + r.y1 - 34, 300, 300 + r.x1 - 2, 50 + r.y1 - 2, 302, "fabric petrol")); }
			else { b.push_back(bx(300 + r.x0 + 2, 50 + r.y0 + 2, 300, 300 + r.x0 + 34, 50 + r.y1 - 2, 302, "fabric petrol")); b.push_back(bx(300 + r.x1 - 34, 50 + r.y0 + 2, 300, 300 + r.x1 - 2, 50 + r.y1 - 2, 302, "fabric petrol")); }
		}
		return b;
	}());
	platform->length = 3300; platform->width = 2800; platform->height = 300; platform->weight = 260;
	in(platform, at(px, py));
	PartDef* low = a.part(Kind::TABLE, "Low table", "chabudai, cherry wood, 1500 x 800 x 340 mm", "Wood", "oak dark", { a.extrude(a.roundedRectangle(1500, 800, 60), frameAt(0, 0, 305), 35), bx(-650, -320, 0, -580, -250, 305), bx(580, -320, 0, 650, -250, 305), bx(-650, 250, 0, -580, 320, 305), bx(580, 250, 0, 650, 320, 305) });
	low->length = 1500; low->width = 800; low->height = 340; low->weight = 24;
	const Frame table = at(px + 1650, py + 1400, 303);
	in(low, table);
	PartDef* zabuton = a.part(Kind::CHAIR, "Zabuton", "floor cushion 550 x 590 mm", "Fabric", "indigo", { a.mesh([&] { Mesh m = cushion(550, 590, 80, 5, 24, 8); m.place(frameAt(0, 0, 41)); return m; }()) });
	zabuton->weight = 1.5;
	for (double x : { -400.0, 400.0 }) { for (double s : { -1.0, 1.0 }) { in(zabuton, table.at(x, s * 740, 0).turned(random.between(-6, 6))); } }

	// tables, and a chest at the wall
	int n = 0;
	for (const Pt& p : { Pt{ 18700, 51700 }, Pt{ 18700, 53500 }, Pt{ 18000, 55000 }, Pt{ 14300, 51750 } })
	{
		const Frame at_table = at(p.x, p.y);
		in(f.roundTable(800, 740, "oak"), at_table);
		for (int k = 0; k < 3 + n % 2; ++k) { in(f.visitorChair(n % 2 ? "fabric petrol" : "fabric sand"), at_table.turned(30 + 45 * n + 360.0 * k / (3 + n % 2)).at(0, -690, 0).turned(random.between(-10, 10))); }
		++n;
	}

	// paper lanterns below the tie beams
	auto lantern = [&](double diameter, double cable)
	{
		const double h = diameter * 0.93, low = -cable - h;
		auto radius = [&](double s) { return diameter / 2 * std::sqrt(1 - std::pow(1.86 * (s - 0.5), 2)); };
		std::vector<Pt> profile = { { 0, low } };
		for (int i = 0; i <= 12; ++i)
		{
			const double s = i / 12.0;
			profile.push_back({ radius(s), low + h * s });
			if (i < 12) { profile.push_back({ (radius(s) + radius((i + 1) / 12.0)) / 2 - 5, low + h * (s + 1 / 24.0) }); }
		}
		profile.push_back({ 0, -cable });
		PartDef* p = a.part(Kind::LIGHT_POINT, fmt("Paper lantern %.0f", diameter), "washi paper on bamboo rings, LED 9 W, 2700 K", "Fabric", "lantern", { a.mesh(turned(profile, 22), "lantern"), a.cylinder({ 0, 0, -cable }, { 0, 0, 0 }, 5, "black"), a.cylinder({ 0, 0, -cable - 12 }, { 0, 0, -cable + 8 }, diameter * 0.25, "timber charred") });
		p->weight = 0.9;
		return p;
	};
	for (const auto& [x, y] : { std::make_pair(14300.0, 48900.0), std::make_pair(15700.0, 48900.0), std::make_pair(17100.0, 48900.0), std::make_pair(14500.0, 50700.0), std::make_pair(18700.0, 50700.0), std::make_pair(14600.0, 54300.0), std::make_pair(18500.0, 54300.0) }) { light(lantern(450, 500), at(x, y, TIE_TOP - 200), room); }
	// lamps on the verandas, below a slat or a rafter
	for (double s : { -1.0, 1.0 }) { for (double y : { 41700.0, 45300.0, 48675.0, 52275.0, 55875.0 }) { light(lantern(240, 40), at(RIDGE + s * 4560, y, lowAt(4560)), storey); } }

	// benches on the verandas, with a view of the pond and of the dry garden
	PartDef* bench = a.part(Kind::BENCH, "Veranda bench 1.6 m", "cedar 60 mm on two trestles", "Wood", "cedar", { bx(-800, -190, 380, 800, 190, 440), bx(-620, -160, 0, -560, 160, 380), bx(560, -160, 0, 620, 160, 380), bx(-560, -30, 180, 560, 30, 240) });
	bench->length = 1600; bench->weight = 38;
	for (double y : { 48000.0, 51600.0, 55200.0 }) { a.place(bench, at(12350, y).turned(90), storey); a.place(bench, at(20650, y).turned(90), storey); }
	for (double x : { 14300.0, 18700.0 }) { a.place(bench, at(x, 56650), storey); }
}

void RoofGarden::build()
{
	spaces();
	terrace();
	ground();
	pond();
	dryGarden();
	paths();
	plants();
	ornaments();
	pavilionStructure();
	pavilionRoof();
	pavilionWalls();
	pavilionFloor();
	core();
	cafe();
}

void buildRoofGarden(Tower& t)
{
	RoofGarden(t).build();
}
