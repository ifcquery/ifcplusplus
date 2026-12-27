#include "FitOut.h"

#include <algorithm>

// Ground floor with the lobby, conference centre on the second floor, basement and terrace

namespace
{
	const Rect LOBBY_VOID = { 3000, 3000, 21000, 13250 };		// two storeys high
	const double GROUND_CEILING = 4198;
}

// ---- conference centre --------------------------------------------------------------------------------------------
void FitOut::conferenceFloor()
{
	const int level = L2;
	const double zf = z(level);
	coreRooms(level);
	sanitaryRooms(level);
	auto closedRoom = [&](const std::string& name, const Rect& r, int persons)
	{
		room(level, name, "Conference", r, persons, 0, true);
		closed[level].push_back({ r.x0 - 50, r.y0 - 50, r.x1 + 50, r.y1 + 50 });
	};
	closed[level].push_back({ 3000, 3000, 18300, 12000 });
	closed[level].push_back({ 18000, 3000, 21200, 9300 });
	closedRoom("Conference room 1", { 21200, -1200, 26950, 8975 }, 16);
	closedRoom("Conference room 2", { 27050, -1200, 35950, 8975 }, 18);
	closedRoom("Conference room 3", { 36050, -1200, 44700, 8975 }, 22);
	closedRoom("Seminar room 1", { 27050, 27225, 35950, 35700 }, 18);
	closedRoom("Seminar room 2", { 36050, 27225, 44700, 35700 }, 18);
	closedRoom("Auditorium", { 3050, 48050, 23700, 59700 }, 120);
	openRooms(level, { { "Foyer", { -1e5, -1e5, 1e5, 36000 } }, { "Foyer with catering", { -1e5, 36000, 1e5, 1e5 } } }, "Foyer", 40, true);
	for (const std::function<void()>& place : later) { place(); }
	later.clear();

	raisedFloor(level, "carpet blue", { { { 21500, 9900, 43500, 13100 }, "carpet sand" }, { { 1500, 22900, 43500, 26100 }, "carpet sand" }, { { 9150, 26100, 12950, 47800 }, "carpet sand" } });
	obstacles = { { 21000, 3300, 21175, 9260 } };
	ceilings(level, { LOBBY_VOID });
	obstacles.clear();
	plainCeiling(level, { 21330, -1170, 44670, 720 }, CEILING);
	plainCeiling(level, { 12080, 13120, 13280, 22880 }, CEILING);
	plainCeiling(level, { 36120, 13120, 37400, 22880 }, CEILING);
	plainCeiling(level, { 24330, 35280, 44670, 35670 }, CEILING);

	// walls: mobile partition walls between the conference rooms, glass towards the foyer
	for (double x : { 27000.0, 36000.0 })
	{
		wall(level, { x, -1200 }, { x, 8975 }, WallType::ACOUSTIC);
		wall(level, { x, 27225 }, { x, 35700 }, WallType::ACOUSTIC);
	}
	wall(level, { 21165, 9000 }, { 26950, 9000 }, WallType::GLASS, { { 4300, DoorType::GLASS_DOUBLE, "", 1810 } });
	wall(level, { 27050, 9000 }, { 35950, 9000 }, WallType::GLASS, { { 1500, DoorType::GLASS_DOUBLE, "", 1810 }, { 7400, DoorType::GLASS_DOUBLE, "", 1810 } });
	wall(level, { 36050, 9000 }, { 44690, 9000 }, WallType::GLASS, { { 1500, DoorType::GLASS_DOUBLE, "", 1810 } });
	wall(level, { 27000, 27200 }, { 35950, 27200 }, WallType::GLASS, { { 1500, DoorType::GLASS_DOUBLE, "", 1810 } });
	wall(level, { 36050, 27200 }, { 44690, 27200 }, WallType::GLASS, { { 1500, DoorType::GLASS_DOUBLE, "", 1810 } });
	wall(level, { 3050, 48000 }, { 23690, 48000 }, WallType::ACOUSTIC, { { 3300, DoorType::TIMBER_DOUBLE, "", 1810 }, { 18000, DoorType::TIMBER_DOUBLE, "", 1810 } });
	wall(level, { 3000, 47950 }, { 3000, 59690 }, WallType::ACOUSTIC);
	wall(level, { 21100, 3330 }, { 21100, 9240 }, WallType::PLASTER, {}, 3780);

	// ---- furniture
	const Frame board = frameAt(24500, 4300, zf).turned(90);
	put(f.table(6000, 1400, 740, "oak", true), level, board);
	chairs(level, board, 5400, 1400, "leather", true);
	put(f.display(2200, 1500), level, frameAt(26945, 4300, zf).turned(-90));
	put(f.cabinet(3, 760, "oak", false), level, frameAt(24000, -700, zf).turned(180));
	auto seminar = [&](double x0, double y0, double y1, double y2, double wall_x)
	{
		for (double x : { x0, x0 + 1700, x0 + 4900 })
		{
			for (double y : { y0, y1, y2 })
			{
				const Frame table = frameAt(x, y, zf).turned(-90);		// view to the east
				put(f.table(1800, 700, 740, "white", false), level, table);
				for (double u : { -430.0, 430.0 }) { put(f.visitorChair("fabric petrol"), level, table.at(u, -560 - random.between(0, 60), 0).turned(random.between(-6, 6))); }
			}
		}
		put(f.display(2200, 1500), level, frameAt(wall_x, (y0 + y2) / 2, zf).turned(-90));
		put(f.lectern(), level, frameAt(wall_x - 700, y2 + 900, zf).turned(90));
	};
	seminar(28700, 400, 2700, 6600, 35945);
	seminar(28700, 28700, 31000, 34300, 35945);
	const Frame large = frameAt(38500, 4000, zf).turned(90);
	put(f.table(7200, 1400, 740, "oak", true), level, large);
	chairs(level, large, 6600, 1400, "fabric grey", true);
	put(f.display(2200, 1500), level, frameAt(36055, 4000, zf).turned(90));
	lounge(level, frameAt(42900, 1200, zf).turned(-90), 1);
	const Frame second = frameAt(38600, 31500, zf).turned(90);
	put(f.table(5400, 1300, 740, "white", false), level, second);
	chairs(level, second, 5000, 1300, "fabric mustard", false);
	put(f.display(2200, 1500), level, frameAt(36055, 31500, zf).turned(90));
	lounge(level, frameAt(42800, 33800, zf).turned(-90), 2);

	// auditorium: 12 rows, view to the west
	for (int row = 0; row < 12; ++row)
	{
		for (double y0 : { 50500.0, 54850.0 })
		{
			for (int i = 0; i < 5; ++i) { put(f.visitorChair("fabric petrol"), level, frameAt(8500 + 1000.0 * row, y0 + 620.0 * i, zf).turned(90)); }
		}
	}
	put(f.display(4600, 1480), level, frameAt(3050, 54000, zf).turned(90));
	put(f.lectern(), level, frameAt(4700, 51200, zf).turned(-90));
	put(f.plant(0), level, frameAt(3700, 50700, zf));
	put(f.plant(0), level, frameAt(3700, 57200, zf));

	// foyer
	put(f.counter(5200, 700, 1100, "oak", "granite polished"), level, frameAt(16500, 38700, zf));
	put(f.pantry(4200), level, frameAt(16400, 40000 - 10, zf));
	put(f.coffeeMachine(), level, frameAt(16700, 39990 + 60, zf + 890));
	for (const Pt& p : { Pt{ 6400, 29300 }, Pt{ 6400, 32250 }, Pt{ 16400, 29300 }, Pt{ 16400, 32250 }, Pt{ 6400, 43500 }, Pt{ 8300, 15400 } }) { highTable(level, frameAt(p.x, p.y, zf), true); }
	for (const Pt& p : { Pt{ -400, 28000 }, Pt{ -400, 35500 }, Pt{ -400, 45000 } }) { lounge(level, frameAt(p.x + 200, p.y, zf).turned(-90), static_cast<int>(p.y / 1000)); }
	lounge(level, frameAt(5900, 18900, zf), 3);
	lounge(level, frameAt(10700, 18900, zf), 4);
	put(f.printer(), level, Frame{ { 36440, 14200, zf }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } });
	cluster(level, frameAt(42440, 15750, zf).turned(90));
	cluster(level, frameAt(42440, 20250, zf).turned(90));
	put(f.cabinet(3, 1100, "white", true), level, frameAt(39000, 18000, zf).turned(90));
	put(f.locker(10), level, frameAt(16100, CORE_1.y1 + 255, zf).turned(180));
	put(f.locker(7), level, frameAt(29900, CORE_1.y1 + 255, zf).turned(180));
	for (const Pt& p : { Pt{ 21900, 10200 }, Pt{ 12500, 13900 }, Pt{ 5700, 14100 }, Pt{ 25200, 28000 }, Pt{ 25200, 34800 }, Pt{ 21500, 37300 }, Pt{ 21500, 39600 }, Pt{ 1800, 23900 } }) { put(f.plant(random.below(2)), level, frameAt(p.x, p.y, zf)); }

	// balustrades at the opening above the lobby
	auto balustrade = [&](const Pt& from, const Pt& to)
	{
		const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
		const Frame w = { { from.x, from.y, zf }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } };
		const double l = std::hypot(to.x - from.x, to.y - from.y);
		const int n = static_cast<int>(std::lround(l / 1500));
		std::vector<Body> b = { a.box(0, 0, -BUILD_UP, l, 60, 60, "bronze"), a.tube({ { 0, 30, 1120 }, { l, 30, 1120 } }, 21, "bronze") };
		for (int i = 0; i < n; ++i) { b.push_back(a.box(i * l / n + 4, 21, 60, (i + 1) * l / n - 4, 39, 1100, "glass balustrade")); }
		PartDef* part = a.part(Kind::RAILING, "Glass balustrade", "laminated glass 2 x 8 mm, clamped at the base, handrail 42 mm", "Laminated glass", "glass balustrade", b);
		part->length = l;
		part->height = 1140;
		a.place(part, w, t.storey[level]);
	};
	balustrade({ 3420, 12005 }, { 18290, 12005 });
	balustrade({ 18305, 9305 }, { 21030, 9305 });
}

// ---- ground floor -------------------------------------------------------------------------------------------------
void FitOut::mainStair()
{
	const int n = 16;
	const double going = 290, riser = z(L2) / (2 * n), run = (n - 1) * going, landing = 1500, width = 2600, x1 = 18300, x0 = x1 - 2 * run - landing, y0 = 9350, plate = 380;
	const Frame base = frameAt(x0, y0, 0);
	const Element stair = a.group(Kind::MAIN_STAIR, "Main stair", fmt("two flights with %d risers %.1f mm, going %.0f mm, clear width 2.4 m", n, riser, going), base, t.storey[L1]);
	// treads of oak on folded steel, between two stringers
	std::vector<Body> steps;
	for (int i = 0; i < n - 1; ++i)
	{
		steps.push_back(a.box(i * going - 20, 40, (i + 1) * riser - 50, (i + 1) * going, width - 40, (i + 1) * riser, "oak"));
		steps.push_back(a.box(i * going, 40, (i + 1) * riser - 62, (i + 1) * going, width - 40, (i + 1) * riser - 50, "dark frame"));
		steps.push_back(a.box(i * going, 40, i * riser, i * going + 8, width - 40, (i + 1) * riser - 62, "dark frame"));
		steps.push_back(a.box(i * going + 30, 100, (i + 1) * riser - 68, i * going + 45, width - 100, (i + 1) * riser - 62, "led"));
	}
	PartDef* flight = a.part(Kind::STAIR_FLIGHT, "Flight of the main stair", "oak treads 50 mm on folded steel plates, light below each tread", "Oak", "oak", steps);
	flight->risers = n; flight->riser = riser; flight->tread = going; flight->length = run;
	const double slope = riser / going;
	auto side = [&](double from, double to)		// stringer in the xz plane, along the slope
	{
		const double z_from = from * slope + riser, z_to = to * slope + riser;
		// it stands on the floor
		return Polygon{ { from, 0 }, { from + (plate - riser) / slope, 0 }, { to, z_to - plate }, { to, z_to + 60 }, { from, z_from + 60 } };
	};
	const Frame xz = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	PartDef* stringer = a.part(Kind::STRINGER, "Stringer 380 x 40", "flat steel, welded", "S355J2", "dark frame", { a.extrude(a.polygon(side(0, run)), xz, 40) });
	stringer->length = run / std::cos(std::atan(slope));
	std::vector<Body> glass;
	const int panes = 4;
	for (int i = 0; i < panes; ++i)
	{
		const double u0 = i * run / panes + 5, u1 = (i + 1) * run / panes - 5;
		glass.push_back(a.extrude(a.polygon({ { u0, u0 * slope + riser + 60 }, { u1, u1 * slope + riser + 60 }, { u1, u1 * slope + riser + 1000 }, { u0, u0 * slope + riser + 1000 } }), xz, 16, "glass balustrade"));
	}
	glass.push_back(a.tube({ { 20, -8, 20 * slope + riser + 1010 }, { run - 30, -8, (run - 30) * slope + riser + 1010 } }, 21, "bronze"));
	PartDef* railing = a.part(Kind::RAILING, "Glass balustrade of the stair", "laminated glass 2 x 8 mm, handrail 42 mm", "Laminated glass", "glass balustrade", glass);
	railing->length = run; railing->height = 1000;
	for (int i = 0; i < 2; ++i)
	{
		const Frame at = base.at(i * (run + landing), 0, i * n * riser);
		a.place(flight, at, stair);
		a.place(stringer, at.at(0, 40, 0), stair);
		a.place(stringer, at.at(0, width, 0), stair);
		a.place(railing, at.at(0, 28, 0), stair);
		a.place(railing, at.at(0, width - 12, 0), stair);
	}
	PartDef* deck = a.part(Kind::LANDING, "Landing of the main stair", "steel frame with oak floor", "S355J2", "oak", { a.box(2, 0, -50, landing - 2, width, 0, "oak"), a.box(2, 0, -320, landing - 2, width, -50, "dark frame") });
	deck->width = 320;
	const Frame middle = base.at(run, 0, n * riser);
	a.place(deck, middle, stair);
	PartDef* level_rail = a.part(Kind::RAILING, "Glass balustrade", "laminated glass 2 x 8 mm, clamped at the side, handrail 42 mm", "Laminated glass", "glass balustrade", { a.box(8, 0, 2, landing - 8, 16, 1000, "glass balustrade"), a.tube({ { 2, 8, 1010 }, { landing - 2, 8, 1010 } }, 21, "bronze") });
	level_rail->length = landing;
	a.place(level_rail, middle.at(0, 12, 0), stair);
	a.place(level_rail, middle.at(0, width - 28, 0), stair);
	PartDef* post = a.part(Kind::COLUMN, "Post CHS 168.3x10", "below the landing of the main stair", "S355J2", "dark frame", { a.extrude(a.ring(168.3, 148.3), Frame{}, n * riser - 320), a.box(-160, -160, 0, 160, 160, 20) });
	post->length = n * riser - 320;
	for (double y : { 500.0, width - 500 })
	{
		a.place(post, base.at(run + landing / 2, y, 0), stair);
	}
}

void FitOut::groundFloor()
{
	const int level = L1;
	coreRooms(level);
	sanitaryRooms(level);
	auto closedRoom = [&](const std::string& name, const std::string& use, const Rect& r, int persons, bool open)
	{
		room(level, name, use, r, persons, 0, open);
		closed[level].push_back({ r.x0 - 65, r.y0 - 65, r.x1 + 65, r.y1 + 65 });
	};
	closedRoom("Showroom", "Shop", { 27425, 1900, 43200, 11935 }, 30, true);
	closedRoom("Post and deliveries", "Service", { 24500, 26265, 29935, 34200 }, 2, false);
	closedRoom("Building management", "Office", { 30065, 26265, 43200, 34200 }, 8, false);
	closedRoom("Kitchen", "Kitchen", { 14065, 48065, 23100, 59100 }, 5, false);
	openRooms(level, { { "Lobby", { -1e5, -1e5, 27400, 26000 } }, { "Corridor", { 27400, -1e5, 1e5, 26265 } }, { "Café", { -1e5, 26000, 24435, 1e5 } } }, "Public area", 150, true);
	for (const std::function<void()>& place : later) { place(); }
	later.clear();

	// ---- floors, with holes around the columns
	auto floor = [&](Region region, const std::string& material, const std::string& style)
	{
		std::vector<Polygon> surface = region.voids;		// the screed ends at the base plates
		for (const Column& c : t.columns)
		{
			if (c.from == L1 && contains(region.outline, c.x, c.y))
			{
				Polygon hole;
				const double radius = t.columnSize(c, L1).diameter / 2, plate = radius + 145;
				for (const Pt& p : regularPolygon(radius + 14, 32)) { hole.push_back({ c.x + p.x, c.y + p.y }); }
				surface.push_back(hole);
				region.voids.push_back(rect(c.x - plate, c.y - plate, c.x + plate, c.y + plate));
			}
		}
		solidFloor(level, region, material, style, 25, surface);
	};
	for (const Region& r : rectRegion({ { 3330, 3330, 27160, 13298 }, { 3330, 13298, 13298, 26000 } }, {})) { floor(r, "Granite", "granite mid"); }
	for (const Region& r : rectRegion({ { 13298, 22702, 43200, 26000 }, { 36102, 12062, 43200, 26000 }, { 27400, 12062, 36102, 13298 } }, {})) { floor(r, "Terrazzo", "terrazzo"); }
	floor({ rect(27395, 1900, 43200, 11938), {} }, "Oak", "oak");
	floor({ rect(24500, 26002, 43200, 34200), {} }, "Screed", "screed");
	{
		const Polygon inner = t.interior(level, 310);		// corners 7 and 8 are the slanting edge
		floor({ { { inner[8].x, 26002 }, { 23090, 26002 }, { 23090, 59090 }, { inner[7].x, 59090 }, inner[8] }, { rect(CORE_2.x0 - 3, CORE_2.y0 - 3, CORE_2.x1 + 3, CORE_2.y1 + 3) } }, "Terrazzo", "granite light");
	}
	{
		// ceiling: nothing in the lobby, it has its own ceiling two storeys above
		ceilings(level, { LOBBY_VOID });
		const double h = floorLevel(L3) - SOFFIT_DEPTH - 10;
		std::vector<Rect> around;
		for (const Column& c : t.columns) { if (c.x < 21000 && c.y < 14000) { around.push_back({ c.x - 470, c.y - 470, c.x + 470, c.y + 470 }); } }
		for (int i = 0; i < 12; ++i)
		{
			for (int j = 0; j < 7; ++j)
			{
				const double x0 = 3350 + i * 1467.0, y0 = 3350 + j * 1410.0;
				for (Region& r : rectRegion({ { x0 + 6, y0 + 6, x0 + 1461, y0 + 1404 } }, around))
				{
					for (Pt& p : r.outline) { p = { p.x - x0, p.y - y0 }; }
					PartDef* panel = a.part(Kind::CEILING, "Lobby ceiling", "oak veneer with micro perforation, 25 mm", "Oak veneer", "oak", { a.extrude(a.polygon(r.outline), Frame{}, 25) });
					panel->width = 25;
					a.place(panel, frameAt(x0, y0, h), t.storey[L2]);
				}
				if ((i + j) % 2 == 0 && std::none_of(around.begin(), around.end(), [&](const Rect& r) { return r.contains(x0 + 733, y0 + 705); })) { downlight(level, x0 + 733, y0 + 705, h); }
			}
		}
		struct Ring { double x, y, d, drop; };
		for (const Ring& r : { Ring{ 8600, 7000, 3000, 2900 }, Ring{ 10900, 6400, 1800, 2200 }, Ring{ 16800, 7300, 2400, 2500 }, Ring{ 18600, 6000, 1500, 1700 } })
		{
			a.assign(t.system(Flow::LIGHTING, level), put(f.ringLight(r.d, r.drop), level, frameAt(r.x, r.y, h)));
		}
	}
	mainStair();

	// ---- walls
	const double h = GROUND_CEILING;
	wall(level, { 27325, 3000 }, { 27325, 11937 }, WallType::FIRE, { { 4500, DoorType::GLASS_DOUBLE, "", 1810 } }, h);
	wall(level, { 27262, 12000 }, { 43230, 12000 }, WallType::FIRE, { { 11500, DoorType::STEEL, "EI2 30-C5" } }, h);
	wall(level, { 24437, 26200 }, { 43230, 26200 }, WallType::FIRE, { { 1400, DoorType::STEEL, "EI2 30-C5", 1510 }, { 9000, DoorType::TIMBER, "" } }, h);
	wall(level, { 30000, 26265 }, { 30000, 34230 }, WallType::FIRE, {}, h);
	wall(level, { 24435, 26265 }, { 24435, 34230 }, WallType::FIRE, {}, h);
	wall(level, { 330, 26000 }, { 24370, 26000 }, WallType::GLASS, { { 5000, DoorType::GLASS_DOUBLE, "", 1810 }, { 11200, DoorType::GLASS_DOUBLE, "", 1810 } }, h);
	wall(level, { 14000, 48000 }, { 23130, 48000 }, WallType::FIRE, { { 7600, DoorType::STEEL, "EI2 30-C5" } }, h);
	wall(level, { 14000, 48065 }, { 14000, 57900 }, WallType::FIRE, { { 1400, DoorType::STEEL, "EI2 30-C5" } }, h);
	wall(level, { 27325, 22700 + 65 }, { 27325, 26137 }, WallType::FIRE, { { 1700, DoorType::GLASS_DOUBLE, "EI2 30-C5-S200", 1810 } }, h);
	wall(level, { 36100 + 65, 12065 }, { 36100 + 65, 13290 }, WallType::FIRE, {}, h);

	// ---- lobby
	// natural stone on the core
	for (const auto& [from, to] : { std::make_pair(13300.0, 19390.0), std::make_pair(22310.0, 25950.0) })
	{
		const int columns = static_cast<int>(std::lround((to - from) / 1220));
		for (int i = 0; i < columns; ++i)
		{
			for (int j = 0; j < 4; ++j)
			{
				const double w = (to - from) / columns, hs = (h - 10) / 4;
				PartDef* stone = a.part(Kind::WALL_LINING, "Limestone panel", "30 mm, honed, on anchors", "Limestone", "limestone", { a.box(2, 0, 2, w - 2, 30, hs - 2) });
				stone->width = 30;
				a.place(stone, frameAt(from + i * w, CORE_1.y0 - 50, j * hs), t.where(level, from + 500, 12500));
			}
		}
	}
	PartDef* logo = a.part(Kind::SIGN, "House sign", "bronze, illuminated from behind", "Aluminium, anodised bronze", "bronze", { a.box(-900, -30, 0, -620, -10, 900, "bronze"), a.box(-560, -30, 0, -280, -10, 1250, "bronze"), a.box(-220, -30, 0, 60, -10, 700, "bronze"), a.box(-930, -10, -20, 90, -4, -5, "led"), a.box(-930, -30, -60, 90, -10, -20, "bronze") });
	a.place(logo, frameAt(16700, CORE_1.y0 - 52, 1900), t.where(level, 16700, 12500));
	// columns: round cladding
	for (const Column& c : t.columns)
	{
		if (c.from != L1 || !(LOBBY_VOID.contains(c.x, c.y) || (c.x == 22500 && c.y == 4500)))
		{
			continue;
		}
		const double top = (LOBBY_VOID.contains(c.x, c.y) ? floorLevel(L3) - SOFFIT_DEPTH - 15 : h);
		PartDef* cover = a.part(Kind::WALL_LINING, "Column cladding", "plaster shell 860 mm, base of bronze", "Gypsum board", "white", { a.extrude(a.ring(860, 790), frameAt(0, 0, 150), top - 150, "white"), a.extrude(a.ring(880, 790), Frame{}, 150, "bronze") });
		cover->width = 35;
		a.place(cover, frameAt(c.x, c.y, 0), t.where(level, c.x, c.y));
	}
	put(f.receptionDesk(), level, frameAt(8300, 7100, 0));
	for (double x : { 6600.0, 8000.0 }) { put(f.taskChair(), level, frameAt(x, 8000, 0).turned(170 + random.between(-20, 20))); }
	for (double y : { 12350.0, 23650.0 })
	{
		for (int i = 0; i < 4; ++i) { put(f.turnstile(i == 3), level, frameAt(19230 + 1080.0 * i, y, 0)); }
	}
	lounge(level, frameAt(6300, 15400, 0), 0);
	lounge(level, frameAt(10800, 17900, 0), 1);
	lounge(level, frameAt(6300, 20100, 0), 2);
	put(f.bench(2200), level, frameAt(23900, 11900, 0));
	put(f.bench(2200), level, frameAt(25000, 6000, 0).turned(90));
	put(f.bench(2200), level, frameAt(17000, 8300, 0));
	for (const Pt& p : { Pt{ 4100, 6300 }, Pt{ 4100, 8300 }, Pt{ 4100, 12200 }, Pt{ 12400, 13900 }, Pt{ 24600, 8000 }, Pt{ 24600, 4200 }, Pt{ 12600, 8500 }, Pt{ 4100, 24800 }, Pt{ 4000, 17800 } }) { put(f.plant(random.below(2)), level, frameAt(p.x, p.y, 0)); }

	// ---- showroom
	for (double x : { 30000.0, 34500.0, 38000.0 })
	{
		put(f.table(2400, 900, 740, "oak", false), level, frameAt(x, 6750, 0));
		put(f.deskSet(random.below(2) * 3), level, frameAt(x - 140, 6735, 0));		// beside the socket in the table
	}
	put(f.bookShelf(3600, 901), level, frameAt(31000, 11700, 0));
	put(f.bookShelf(3600, 902), level, frameAt(35200, 11700, 0));
	lounge(level, frameAt(41500, 8600, 0).turned(-90), 4);
	put(f.counter(3000, 700, 1000, "oak", "granite polished"), level, frameAt(36300, 9300, 0));
	for (double x : { 30000.0, 34500.0, 38000.0 }) { for (double s : { -700.0, 700.0 }) { a.assign(t.system(Flow::LIGHTING, level), put(f.pendant(1700), level, frameAt(x + s, 6750, ceilingHeight(level)))); } }

	// ---- café
	put(f.counter(6400, 800, 1100, "oak", "granite polished"), level, frameAt(17000, 38200, 0).turned(0));
	put(f.pantry(4800), level, frameAt(16700, 39985, 0));
	for (double x : { 15200.0, 16100.0 }) { put(f.coffeeMachine(), level, frameAt(x, 38250, 1100).turned(180)); }
	for (double x : { 14700.0, 15900.0, 17100.0, 18300.0, 19500.0 })
	{
		put(f.stool(740, "leather"), level, frameAt(x, 37500, 0));
		a.assign(t.system(Flow::LIGHTING, level), put(f.pendant(1900), level, frameAt(x, 37900, ceilingHeight(level))));
	}
	for (int i = 0; i < 4; ++i)
	{
		for (int j = 0; j < 9; ++j)
		{
			const double x = 2000 + i * 2350.0, y = 28300 + j * 2700.0;
			const bool hall = x > 8700;
			if (hall && j % 2) { continue; }
			const Frame table = frameAt(x + (j % 2 ? 250 : 0), y, 0);
			if (std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - table.o.x, c.y - table.o.y) < 1350; })) { continue; }
			put(f.roundTable(800, 740, "oak"), level, table);
			const std::string colour = fabric();
			const int seats = 2 + 2 * random.below(2), first = random.below(90);
			for (int k = 0; k < seats; ++k) { put(f.visitorChair(colour), level, table.turned(first + 360.0 * k / seats).at(0, -690, 0).turned(random.between(-12, 12))); }
		}
	}
	for (double y : { 28550.0, 31550.0, 34550.0 }) { highTable(level, frameAt(18000, y, 0), true); }
	for (const Pt& p : { Pt{ 1000, 26700 }, Pt{ 14300, 27000 }, Pt{ 23000, 27000 }, Pt{ 21500, 47200 }, Pt{ 13200, 47600 + 700 }, Pt{ 800, 45900 }, Pt{ 6300, 57800 } }) { put(f.plant(random.below(2)), level, frameAt(p.x, p.y, 0)); }
	// kitchen: stainless steel furniture
	auto unit = [&](Kind kind, const std::string& name, double w, double height, const std::string& front)
	{
		PartDef* p = a.part(kind, name, fmt("%.0f x 700 x %.0f mm, stainless steel", w, height), "1.4301", "stainless", { a.box(-w / 2, -330, 120, w / 2, 350, height, "stainless"), a.box(-w / 2 + 20, -335, 160, w / 2 - 20, -330, height - 60, front), a.box(-w / 2 + 40, -270, 0, w / 2 - 40, 300, 120, "black") });
		p->weight = w * height * 6e-5;
		return p;
	};
	for (double x : { 15600.0, 16800.0, 18000.0, 19200.0 }) { put(unit(Kind::FURNITURE, "Work table", 1190, 900, "stainless"), level, frameAt(x, 52500, 0)); }
	for (double x : { 15600.0, 16500.0 }) { put(unit(Kind::COOKER, "Cooker", 890, 900, "black"), level, frameAt(x, 54600, 0)); }
	put(unit(Kind::KITCHEN_MACHINE, "Combi steamer", 890, 1850, "glass dark"), level, frameAt(17400, 54600, 0));
	put(unit(Kind::KITCHEN_MACHINE, "Dishwasher", 890, 1500, "stainless"), level, frameAt(18300, 54600, 0));
	for (double x : { 16000.0, 16900.0, 17800.0 }) { put(unit(Kind::FRIDGE, "Refrigerator", 790, 2050, "equipment light"), level, frameAt(x, 50000 - 550, 0).turned(180)); }
	PartDef* hood = a.part(Kind::GRILLE, "Extraction hood", "3.8 x 1.4 m, recirculating: grease filters, electrostatic filter and activated carbon", "1.4301", "stainless", { a.mesh(loft({ { { -1900, -700, 0 }, { 1900, -700, 0 }, { 1900, 700, 0 }, { -1900, 700, 0 } }, { { -1900, -700, 250 }, { 1900, -700, 250 }, { 1900, 700, 250 }, { -1900, 700, 250 } }, { { -900, -200, 500 }, { 900, -200, 500 }, { 900, 200, 500 }, { -900, 200, 500 } } }), "stainless"), a.box(-1700, -500, -6, 1700, 500, 0, "light white") });
	a.assign(t.system(Flow::EXTRACT_AIR, level), put(hood, level, frameAt(17000, 54500, 2150)));

	// ---- building management and deliveries
	for (double x : { 34400.0, 38200.0 }) { cluster(level, frameAt(x, 31000, 0)); }
	put(f.bookShelf(2700, 903), level, frameAt(33000, 26470, 0).turned(180));
	put(f.printer(), level, frameAt(42500, 26700, 0).turned(180));
	put(f.locker(7), level, frameAt(26300, 33700, 0));
	put(f.cabinet(2, 2000, "white", false), level, frameAt(28900, 33800, 0));
}

// ---- basement -----------------------------------------------------------------------------------------------------
void FitOut::basement()
{
	const int level = B1;
	const double zf = z(level), h = -550 - zf - 2;		// below the flat slab
	coreRooms(level);
	sanitaryRooms(level);
	struct Part { const char* name; const char* use; Rect r; };
	const std::vector<Part> parts = {
		{ "Cooling plant", "Technical room", { 360, 360, 17910, 8910 } }, { "Heating plant", "Technical room", { 18090, 360, 30910, 8910 } }, { "Main electrical room", "Technical room", { 31090, 360, 38910, 8910 } }, { "Emergency power", "Technical room", { 39090, 360, 44640, 8910 } },
		{ "Sprinkler centre", "Technical room", { 37090, 26090, 44640, 35640 } }, { "Water and data connection", "Technical room", { 24360, 26090, 36910, 35640 } }, { "Changing room", "Changing room", { 24360 - 10000, 26090, 24180, 32910 } },
		{ "Archive", "Storage", { 360, 48090, 23640, 59640 } }, { "Waste collection", "Storage", { 37090, 14190, 44640, 21810 } } };
	for (const Part& p : parts)
	{
		if (std::string(p.name) == "Archive")
		{
			// beside the slanting corner
			room(level, p.name, p.use, Region{ { { p.r.x0, p.r.y0 }, { p.r.x1, p.r.y0 }, { p.r.x1, p.r.y1 }, { 1720, p.r.y1 }, { p.r.x0, 56900 } }, {} }, 0, h);
		}
		else
		{
			room(level, p.name, p.use, p.r, 0, h);
		}
		closed[level].push_back({ p.r.x0 - 90, p.r.y0 - 90, p.r.x1 + 90, p.r.y1 + 90 });
	}
	openRooms(level, { { "Basement corridor", { -1e5, 8000, 1e5, 26000 } }, { "Bicycle parking", { -1e5, 26000, 1e5, 1e5 } } }, "Circulation", 0);
	for (const std::function<void()>& place : later) { place(); }
	later.clear();

	Region region = { t.interior(level, 356), { rect(CORE_1.x0 - 3, CORE_1.y0 - 3, 36103, CORE_1.y1 + 3), rect(CORE_2.x0 - 3, CORE_2.y0 - 3, CORE_2.x1 + 3, CORE_2.y1 + 3) } };
	for (const Column& c : t.columns) { if (!c.post) { region.voids.push_back(rect(c.x - 410, c.y - 410, c.x + 410, c.y + 410)); } }
	solidFloor(level, region, "Screed", "screed", 10);

	const std::vector<DoorAt> none;
	const std::string fire = "EI2 90-C5";
	auto masonry = [&](const Pt& p, const Pt& q, const std::vector<DoorAt>& doors) { wall(level, p, q, WallType::MASONRY, doors, h); };
	const double pipes = mainHeight(level);
	wall_holes = { { 11950 - 355, pipes - 130, 12950 - 355, pipes + 130 }, { 23580 - 355, pipes - 100, 24020 - 355, pipes + 100 } };
	masonry({ 355, 9000 }, { 44645, 9000 }, { { 9000, DoorType::STEEL, fire, 2010 }, { 24600, DoorType::STEEL, fire, 1510 }, { 34600, DoorType::STEEL, fire, 1510 }, { 41600, DoorType::STEEL, fire, 1510 } });
	for (double x : { 18000.0, 31000.0, 39000.0 }) { masonry({ x, 355 }, { x, 8912 }, none); }
	wall_holes = { { 32000 - 14277, 3650, 32200 - 14277, 3850 }, { 32400 - 14277, pipes - 60, 32500 - 14277, pipes + 60 }, { 37920 - 14277, pipes - 80, 38080 - 14277, pipes + 80 } };
	masonry({ 14300 - 23, 26000 }, { 44645, 26000 }, { { 3000, DoorType::STEEL, "EI2 30-C5" }, { 12000, DoorType::STEEL, fire, 1510 }, { 25500, DoorType::STEEL, fire, 1510 } });
	masonry({ 37000, 26088 }, { 37000, 35645 }, none);
	masonry({ 24270, 26088 }, { 24270, 35645 }, none);
	masonry({ 14270, 26088 }, { 14270, 32912 }, none);
	masonry({ 14183, 33000 }, { 24182, 33000 }, { { 8300, DoorType::STEEL, "EI2 30-C5" } });
	masonry({ 355, 48000 }, { 23645, 48000 }, { { 9500, DoorType::STEEL, "EI2 90-C5", 1510 } });
	masonry({ 37000, 14013 }, { 37000, 21987 }, { { 2000, DoorType::STEEL, "EI2 90-C5", 1510 } });
	masonry({ 37088, 21900 }, { 44645, 21900 }, none);
	masonry({ 37088, 14100 }, { 44645, 14100 }, none);

	// bicycles, showers and lockers
	for (int row = 0; row < 3; ++row)
	{
		for (int i = 0; i < 14; ++i)
		{
			const double x = 800 + row * 3900.0, y = 27200 + 900.0 * i;
			const Frame at = frameAt(x + 900, y, zf).turned(90);
			if (std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - at.o.x) < 1400 && std::abs(c.y - y) < 950; })) { continue; }
			put(f.bicycleStand(), level, at);
		}
	}
	for (double y : { 28900.0, 30000.0, 31100.0 }) { const Element e = put(f.shower(), level, frameAt(23700, y, zf)); a.assign(t.system(Flow::HOT_WATER, level), e); a.assign(t.system(Flow::WASTE_WATER, level), e); }
	put(f.locker(12), level, frameAt(18400, 32640, zf));
	put(f.locker(8), level, frameAt(20000, 26360, zf).turned(180));
	put(f.bench(2200), level, frameAt(17000, 29500, zf));
	put(f.bench(2200), level, frameAt(20000, 29500, zf));
	for (int i = 0; i < 6; ++i)
	{
		for (int j = 0; j < 3; ++j)
		{
			const double x = 3500 + 3900.0 * i, y = 50700 + 2600.0 * j;
			if (std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::abs(c.x - x) < 2350 && std::abs(c.y - y) < 700; }) || x > 22000) { continue; }
			put(f.bookShelf(3600, 950 + (i + j) % 3), level, frameAt(x, y - 175, zf));
			put(f.bookShelf(3600, 950 + (i + j + 1) % 3), level, frameAt(x, y + 175, zf).turned(180));
		}
	}
	PartDef* bin = a.part(Kind::FURNITURE, "Waste container 1100 l", "plastic, on wheels", "Plastic", "graphite", { a.box(-660, -500, 180, 660, 500, 1150, "graphite"), a.mesh([] { Mesh m = cushion(1400, 1080, 300, 5); m.place(frameAt(0, 0, 1220)); return m; }(), "fabric petrol"), a.cylinder({ -560, -400, 90 }, { -500, -400, 90 }, 180, "black"), a.cylinder({ 500, -400, 90 }, { 560, -400, 90 }, 180, "black"), a.cylinder({ -560, 400, 90 }, { -500, 400, 90 }, 180, "black"), a.cylinder({ 500, 400, 90 }, { 560, 400, 90 }, 180, "black") });
	bin->weight = 65;
	for (double x : { 38700.0, 40300.0, 41900.0, 43500.0 }) { put(bin, level, frameAt(x, 21200, zf)); }
	const Frame light_at = frameAt(0, 0, -550);
	PartDef* tube = a.part(Kind::LIGHT, "Linear luminaire 1500", "LED 40 W, IP 65, 4000 K", "Plastic", "white", { a.box(-750, -40, -60, 750, 40, 0, "white"), a.box(-735, -32, -64, 735, 32, -60, "light white") });
	for (double x = 2300; x < 44000; x += 4500)
	{
		for (double y : { 2600.0, 6600.0, 11200.0, 24300.0, 29500.0, 34400.0, 38500.0, 43500.0, 50700.0, 54600.0, 58600.0 })
		{
			if ((y > 35500 && x > 23000) || (x > 12500 && x < 20500 && y > 39000 && y < 47500)) { continue; }
			double at = x;		// not in the walls
			for (double wall_x : y < 9000 ? std::vector<double>{ 18000, 31000, 39000 } : y > 26000 && y < 36000 ? std::vector<double>{ 14270, 24270, 37000 } : std::vector<double>{}) { if (std::abs(at - wall_x) < 900) { at = wall_x + (at < wall_x ? -900 : 900); } }
			a.assign(t.system(Flow::LIGHTING, level), a.place(tube, light_at.at(at, y, 0), t.where(level, at, y)));
		}
	}
	for (double x : { 2000.0, 6800.0, 11500.0, 38500.0, 42500.0 }) { for (double y : { 15800.0, 20200.0 }) { a.assign(t.system(Flow::LIGHTING, level), a.place(tube, light_at.at(x, y, 0), t.where(level, x, y))); } }
}

// ---- terrace on the wing, sixth floor -----------------------------------------------------------------------------
void FitOut::roofTerrace()
{
	const int level = L6;
	const double zf = z(level) + 10;
	SpaceInfo info;
	info.number = "6.90";
	info.name = "Terrace";
	info.occupancy = "Terrace";
	info.external = true;
	const Region region = { rect(-2750, 21250, -60, 28440), {} };
	t.rooms.push_back({ level, a.addSpace(t.storey[level], info, region, zf, 2600), region });
	auto rail = [&](const Pt& from, const Pt& to)
	{
		const double l = std::hypot(to.x - from.x, to.y - from.y);
		const Vec3 d = normalized({ to.x - from.x, to.y - from.y, 0 });
		std::vector<Body> b = { a.box(0, -35, 0, l, 35, 90, "bronze"), a.tube({ { 0, 0, 1110 }, { l, 0, 1110 } }, 21, "bronze") };
		const int n = static_cast<int>(std::lround(l / 1500));
		for (int i = 0; i < n; ++i) { b.push_back(a.box(i * l / n + 4, -9, 90, (i + 1) * l / n - 4, 9, 1095, "glass balustrade")); }
		PartDef* p = a.part(Kind::RAILING, "Terrace balustrade", "laminated glass 2 x 8 mm, clamped at the base", "Laminated glass", "glass balustrade", b);
		p->length = l;
		p->height = 1130;
		a.place(p, { { from.x, from.y, zf }, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, t.storey[level]);
	};
	rail({ -2510, 28430 }, { -2510, 21480 });
	rail({ -2470, 21480 }, { -40, 21480 });
	PartDef* box = a.part(Kind::PLANTER, "Plant box 1800", "weathering steel, with irrigation", "Weathering steel", "corten", { a.extrude(a.polygon(rect(-900, -250, 900, 250), { rect(-892, -242, 892, 242) }), Frame{}, 550, "corten"), a.box(-892, -242, 0, 892, 242, 500, "soil") });
	for (double y : { 26900.0, 22700.0 })
	{
		put(box, level, frameAt(-2150, y, zf).turned(90));
		for (double u : { -550.0, 50.0, 600.0 }) { put(f.plant(3), level, frameAt(-2150, y + u, zf + 500).turned(90)); }
	}
	put(f.bench(2200), level, frameAt(-900, 26900, zf).turned(90));
	put(f.roundTable(450, 520, "oak"), level, frameAt(-1500, 24800, zf));
}
