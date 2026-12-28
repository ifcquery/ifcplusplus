// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Pavilion.h"

// Furniture of the restaurant, the bar, the lounge and the terrace at the places of the ground plan 1:200, the kitchen, and the rooms in the basement

namespace
{
	struct TablePlace
	{
		double x, y, degrees;		// direction of the long side
		int seats;					// on each side
	};

	class FitOut
	{
	public:
		explicit FitOut(Tower& tower) : t(tower), a(tower.a) {}
		void build()
		{
			restaurant();
			bar();
			lounge();
			terrace();
			kitchen();
			basement();
		}

	private:
		void restaurant();
		void bar();
		void lounge();
		void terrace();
		void kitchen();
		void basement();
		PartDef* chair(bool outside);
		PartDef* roundTable(double height, bool outside);
		void roundGroup(const Pt& p, double degrees, bool outside, int storey);
		void pendant(const Pt& p, double height);
		// box with a base, a front and a top that projects by 20 mm
		void counter(const std::string& name, const Polygon& outline, double height, const std::string& front, const std::string& top, const std::string& top_material);
		std::vector<Pt> parallel(const std::vector<Pt>& line, double from_y, double to_y, double distance) const;

		Tower& t;
		Author& a;
	};

	PartDef* FitOut::chair(bool outside)
	{
		// the back is at +y
		const std::string frame = outside ? "stainless" : "oak furniture", cover = outside ? "larch" : "fabric green";
		std::vector<Body> bodies = { a.extrude(a.roundedRectangle(390, 380, 60), frameAt(0, 0, 430), 30, cover) };
		for (int x : { -1, 1 })
		{
			bodies.push_back(a.cylinder({ x * 160.0, -150, 0 }, { x * 150.0, -140, 430 }, 24));
			bodies.push_back(a.cylinder({ x * 165.0, 170, 0 }, { x * 150.0, 140, 430 }, 24));
			bodies.push_back(a.cylinder({ x * 150.0, 165, 460 }, { x * 150.0, 200, 800 }, 20));
		}
		bodies.push_back(a.extrude(a.roundedRectangle(370, 20, 8), frameAt(0, 183, 620), 190, cover));
		return a.part(Kind::CHAIR, outside ? "Terrace chair" : "Chair", outside ? "Stainless steel and larch" : "Oak with green cover", outside ? "1.4401" : "Oak", frame, bodies);
	}

	PartDef* FitOut::roundTable(double height, bool outside)
	{
		return a.part(Kind::TABLE, height > 1000 ? "Standing table" : outside ? "Terrace table" : "Lounge table", "Round, 0.60 m", "Oak", outside ? "larch" : "oak furniture", {
			a.cylinder({ 0, 0, height - 28 }, { 0, 0, height }, 600), a.cylinder({ 0, 0, 12 }, { 0, 0, height - 28 }, 60, outside ? "stainless" : "anthracite"), a.cylinder({ 0, 0, 0 }, { 0, 0, 12 }, 380, outside ? "stainless" : "anthracite") });
	}

	void FitOut::roundGroup(const Pt& p, double degrees, bool outside, int storey)
	{
		const Frame f = frameAt(p.x, p.y, 0).turned(degrees);
		a.place(roundTable(740, outside), f, storey);
		for (int i = 0; i < 4; ++i)
		{
			a.place(chair(outside), f.turned(90 * i).at(0, outside ? 405 : 370, 0), storey);
		}
	}

	void FitOut::pendant(const Pt& p, double height)
	{
		const double cable = std::floor((shellLevel(p, 1) - height - 230) / 20) * 20;
		PartDef* light = a.part(Kind::LIGHT_POINT, "Pendant light", "White shade with an LED lamp", "Aluminium", "shell white", { a.revolve({ { 0, 200 }, { 35, 200 }, { 150, 0 }, { 142, 0 }, { 30, 188 }, { 0, 188 } }, {}), a.cylinder({ 0, 0, 60 }, { 0, 0, 130 }, 70, "led"), a.cylinder({ 0, 0, 200 }, { 0, 0, 200 + cable }, 8, "anthracite") });
		if (light->count == 0)
		{
			light->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 9 });
		}
		a.assign(t.lighting, a.place(light, frameAt(p.x, p.y, height), t.ground));
	}

	void FitOut::restaurant()
	{
		const std::vector<TablePlace> tables = { { -27450, 2550, -9, 3 }, { -24250, 1750, -10, 3 }, { -21950, 1620, -10, 3 }, { -18930, 1530, -13, 3 }, { -26400, 4350, -15, 3 }, { -25150, 5900, -22, 3 }, { -24100, 7350, -27, 3 }, { -22650, 8550, -36, 3 }, { -21200, 9550, -43, 3 },
			{ -21150, 5700, -28, 3 }, { -18380, 3500, -25, 3 }, { -17600, 5400, -38, 3 }, { -16880, 7050, -48, 3 }, { -19850, 10600, -50, 2 }, { -18350, 8800, -50, 2 }, { -19800, 7350, -43, 2 }, { -23050, 4150, -19, 2 }, { -21600, 3700, -19, 2 }, { -16700, 9950, -60, 5 } };
		for (const TablePlace& p : tables)
		{
			const double l = 620 * p.seats, half = l / 2;
			PartDef* table = a.part(Kind::TABLE, "Table for " + std::to_string(2 * p.seats), "Oak, legs of steel", "Oak", "oak furniture", { a.box(-half + 5, -400, 710, half - 5, 400, 740), a.box(-half + 80, -330, 660, half - 80, -300, 710, "anthracite"), a.box(-half + 80, 300, 660, half - 80, 330, 710, "anthracite"),
				a.box(-half + 80, -330, 0, -half + 130, -280, 660, "anthracite"), a.box(half - 130, -330, 0, half - 80, -280, 660, "anthracite"), a.box(-half + 80, 280, 0, -half + 130, 330, 660, "anthracite"), a.box(half - 130, 280, 0, half - 80, 330, 660, "anthracite") });
			const Frame f = frameAt(p.x, p.y, 0).turned(p.degrees);
			a.place(table, f, t.ground);
			for (int i = 0; i < p.seats; ++i)
			{
				const double x = (i - (p.seats - 1) / 2.0) * 620;
				a.place(chair(false), f.at(x, 560, 0), t.ground);
				a.place(chair(false), f.at(x, -560, 0).turned(180), t.ground);
			}
			for (double x : p.seats > 2 ? std::vector<double>{ -half / 2, half / 2 } : std::vector<double>{ 0 })
			{
				const Vec3 q = f.point({ x, 0, 0 });
				pendant({ q.x, q.y }, 1500);
			}
		}
		// buffet at the wall of the kitchen
		counter("Buffet", rect(-28950, -285, -24350, 300), 900, "oak furniture", "bar top", "Solid surface");
	}

	void FitOut::counter(const std::string& name, const Polygon& outline, double height, const std::string& front, const std::string& top, const std::string& top_material)
	{
		const double sign = signedArea(outline) > 0 ? 1 : -1;
		auto inset = [&](double distance)
		{
			Polygon p;
			const size_t n = outline.size();
			for (size_t i = 0; i < n; ++i)
			{
				const Pt &before = outline[(i + n - 1) % n], &at = outline[i], &after = outline[(i + 1) % n];
				const Vec3 u = normalized(Vec3{ at.x - before.x, at.y - before.y, 0 }), v = normalized(Vec3{ after.x - at.x, after.y - at.y, 0 });
				const Vec3 normal = { -(u.y + v.y) * sign, (u.x + v.x) * sign, 0 };
				const double scale = distance * 2 / dot(normal, normal);
				p.push_back({ at.x + normal.x * scale, at.y + normal.y * scale });
			}
			return a.polygon(p);
		};
		a.place(a.part(Kind::FURNITURE, name, "Body with a top of " + top_material, "Wood", front, { a.extrude(inset(70), Frame(), 100, "anthracite"), a.extrude(inset(20), frameAt(0, 0, 100), height - 140), a.extrude(inset(0), frameAt(0, 0, height - 40), 40, top) }), Frame(), t.ground);
	}

	void FitOut::bar()
	{
		// two parts with a passage between them
		const Polygon north = { { -19710, -480 }, { -20470, -480 }, { -20650, -2300 }, { -20730, -4100 }, { -20700, -5200 }, { -20570, -6120 }, { -19880, -5750 }, { -20000, -4900 }, { -20000, -4000 }, { -19900, -2300 } };
		const Polygon south = { { -19350, -7850 }, { -19980, -8380 }, { -19500, -9800 }, { -18900, -11200 }, { -18200, -12700 }, { -18100, -13350 }, { -18450, -13600 }, { -19200, -13500 }, { -20200, -13100 }, { -21200, -12500 }, { -22100, -11800 }, { -22970, -10960 }, { -23480, -11430 },
			{ -22300, -12600 }, { -21200, -13400 }, { -20000, -13980 }, { -18900, -14300 }, { -17900, -14380 }, { -17250, -14250 }, { -17030, -13850 }, { -17250, -13100 }, { -17600, -12300 }, { -18150, -11300 }, { -18600, -10200 }, { -19100, -8700 } };
		counter("Bar, northern part", north, 1100, "oak furniture", "bar top", "Solid surface");
		counter("Bar, southern part", south, 1100, "oak furniture", "bar top", "Solid surface");
		// back bar with shelves at the wall of the kitchen, and a sideboard beside the door
		const std::vector<Pt> face = parallel(kitchenWall(3), -700, -9000, 82), edge = parallel(kitchenWall(3), -700, -9000, 520), shelf = parallel(kitchenWall(3), -700, -9000, 330);
		auto strip = [](const std::vector<Pt>& p, const std::vector<Pt>& q) { Polygon r = p; r.insert(r.end(), q.rbegin(), q.rend()); return r; };
		counter("Back bar", strip(face, edge), 900, "oak furniture", "bar top", "Solid surface");
		std::vector<Body> shelves;
		for (double z : { 1300.0, 1650.0, 2000.0 })
		{
			shelves.push_back(a.extrude(a.polygon(strip(face, shelf)), frameAt(0, 0, z), 25));
		}
		// bottles on the shelves
		for (double z : { 1325.0, 1675.0 })
		{
			const std::vector<Pt> places = divided(parallel(kitchenWall(3), -900, -8800, 220), 60);
			for (size_t i = 0; i < places.size(); ++i)
			{
				if (i % 7 != 3)
				{
					const double h = i % 3 == 0 ? 190 : 210;
					shelves.push_back(a.revolve({ { 0, 0 }, { 38, 0 }, { 38, h }, { 14, h + 45 }, { 14, h + 90 }, { 0, h + 90 } }, { places[i].x, places[i].y, z }, i % 2 == 0 ? "glass green" : "oak furniture"));
				}
			}
		}
		a.place(a.part(Kind::SHELF, "Shelves of the bar", "Oak, with bottles", "Oak", "oak furniture", shelves), Frame(), t.ground);
		counter("Sideboard", { { -21660, -10070 }, { -20300, -11600 }, { -19850, -11400 }, { -20890, -9290 }, { -21110, -9440 } }, 900, "oak furniture", "bar top", "Solid surface");
		PartDef* machine = a.part(Kind::KITCHEN_MACHINE, "Coffee machine", "Three groups", "Equipment", "kitchen steel", { a.box(-400, -200, 0, 400, 200, 120), a.box(-400, 0, 120, 400, 200, 480), a.box(-400, -160, 380, 400, 0, 480), a.cylinder({ -240, -90, 330 }, { -240, -90, 380 }, 70, "anthracite"), a.cylinder({ 0, -90, 330 }, { 0, -90, 380 }, 70, "anthracite"), a.cylinder({ 240, -90, 330 }, { 240, -90, 380 }, 70, "anthracite") });
		a.place(machine, frameAt(-20650, -10680, 900).turned(-50), t.ground);
		// stools
		PartDef* stool = a.part(Kind::CHAIR, "Bar stool", "Seat with green cover on a column of steel", "Upholstery", "fabric green", { a.cylinder({ 0, 0, 740 }, { 0, 0, 800 }, 360), a.cylinder({ 0, 0, 15 }, { 0, 0, 740 }, 50, "stainless"), a.cylinder({ 0, 0, 0 }, { 0, 0, 15 }, 380, "stainless") });
		stool->weight = 9;
		for (const Pt& p : { Pt{ -19360, -1080 }, Pt{ -19420, -1730 }, Pt{ -19480, -2370 }, Pt{ -19520, -3020 }, Pt{ -19560, -3670 }, Pt{ -19570, -4320 }, Pt{ -19540, -4970 }, Pt{ -18830, -8140 }, Pt{ -18640, -8760 }, Pt{ -18440, -9370 }, Pt{ -18220, -9990 }, Pt{ -17990, -10590 }, Pt{ -17730, -11190 },
			Pt{ -17420, -11770 }, Pt{ -17120, -12340 }, Pt{ -16860, -12940 }, Pt{ -16680, -13570 }, Pt{ -16680, -14200 }, Pt{ -17100, -14660 }, Pt{ -17730, -14810 }, Pt{ -18380, -14780 }, Pt{ -19020, -14690 }, Pt{ -19650, -14510 }, Pt{ -20260, -14280 }, Pt{ -20830, -13980 }, Pt{ -21400, -13650 }, Pt{ -21930, -13280 } })
		{
			a.place(stool, frameAt(p.x, p.y, 0), t.ground);
		}
		for (const Pt& p : { Pt{ -20200, -1200 }, Pt{ -20320, -2700 }, Pt{ -20350, -4200 }, Pt{ -19400, -9000 }, Pt{ -18800, -10500 }, Pt{ -18150, -11900 }, Pt{ -17650, -13300 }, Pt{ -18600, -13950 }, Pt{ -20100, -13550 }, Pt{ -21500, -12750 } })
		{
			pendant(p, 1750);
		}
	}

	void FitOut::lounge()
	{
		// low wall between the bar and the row of tables below the shell
		const std::vector<Pt> line = smoothLine({ { -22470, -14270 }, { -21200, -15180 }, { -19830, -16110 }, { -18400, -16910 }, { -17000, -17530 }, { -15400, -18000 }, { -13800, -18250 }, { -12300, -18400 }, { -11560, -18440 } }, 3);
		Polygon wall = offsetLine(line, 450);
		const std::vector<Pt> other = offsetLine(line, 270);
		wall.insert(wall.end(), other.rbegin(), other.rend());
		counter("Low wall of the lounge", wall, 900, "partition", "oak furniture", "oak");
		const std::vector<Pt> tables = { { -22290, -15240 }, { -21350, -15920 }, { -20390, -16560 }, { -19390, -17120 }, { -18350, -17620 }, { -17280, -18060 }, { -16190, -18440 }, { -15070, -18740 }, { -13940, -18990 }, { -12810, -19160 }, { -11650, -19250 } };
		for (size_t i = 0; i < tables.size(); ++i)
		{
			const Pt &p = tables[i > 0 ? i - 1 : 0], &q = tables[std::min(i + 1, tables.size() - 1)];
			const double azimuth = shellAzimuth(tables[i]);
			roundGroup(shellPoint(azimuth, shellDepth(tables[i]) + 360), std::atan2(q.y - p.y, q.x - p.x) * 180 / PI + 45, false, t.ground);
		}
		for (const Pt& p : { Pt{ -16120, -16000 }, Pt{ -15660, -17030 }, Pt{ -15940, -14950 }, Pt{ -14100, -16580 }, Pt{ -17420, -16180 }, Pt{ -14640, -17280 }, Pt{ -14940, -15500 }, Pt{ -13200, -17500 } })
		{
			a.place(roundTable(1100, false), frameAt(p.x, p.y, 0), t.ground);
			pendant(p, 1800);
		}
	}

	void FitOut::terrace()
	{
		for (const Pt& p : { Pt{ -9640, -10400 }, Pt{ -11580, -9630 }, Pt{ -8950, -14610 }, Pt{ -9430, -17750 }, Pt{ -10610, -11730 }, Pt{ -14730, -10480 }, Pt{ -7090, -16040 }, Pt{ -10610, -16380 }, Pt{ -10230, -13430 }, Pt{ -10630, -14830 }, Pt{ -13430, -13540 }, Pt{ -12390, -10990 },
			Pt{ -13440, -9560 }, Pt{ -11830, -12680 }, Pt{ -12280, -15130 }, Pt{ -8830, -12730 }, Pt{ -15490, -6630 }, Pt{ -13780, -11780 }, Pt{ -13220, -7530 }, Pt{ -14750, -8380 }, Pt{ -7580, -17760 }, Pt{ -8830, -16190 }, Pt{ -6980, -13790 } })
		{
			roundGroup(p, 22, true, t.level[0]);
		}
	}

	std::vector<Pt> FitOut::parallel(const std::vector<Pt>& line, double from_y, double to_y, double distance) const
	{
		std::vector<Pt> part;
		for (const Pt& p : divided(line, 40))
		{
			if (p.y <= from_y && p.y >= to_y) { part.push_back(p); }
		}
		return offsetLine(part, distance);
	}

	void FitOut::kitchen()
	{
		auto strip = [](const std::vector<Pt>& p, const std::vector<Pt>& q) { Polygon r = p; r.insert(r.end(), q.rbegin(), q.rend()); return r; };
		counter("Worktop at the western wall", strip(parallel(kitchenWall(1), -1250, -9300, 82), parallel(kitchenWall(1), -1250, -9300, 780)), 900, "kitchen steel", "kitchen steel", "stainless steel");
		counter("Worktop at the eastern wall", strip(parallel(kitchenWall(3), -1500, -8900, -82), parallel(kitchenWall(3), -1500, -8900, -730)), 900, "kitchen steel", "kitchen steel", "stainless steel");
		counter("Pass", rect(-28150, -1050, -24350, -460), 900, "kitchen steel", "kitchen steel", "stainless steel");
		const Polygon island = { { -25600, -2700 }, { -25650, -4300 }, { -25600, -5600 }, { -25350, -7200 }, { -25000, -8650 }, { -23900, -8100 }, { -24150, -7000 }, { -24350, -5700 }, { -24430, -4200 }, { -24400, -2550 } };
		counter("Cooking island", island, 900, "kitchen steel", "kitchen steel", "stainless steel");
		// appliances on the island and a hood above it
		PartDef* cooker = a.part(Kind::COOKER, "Induction hob", "Four plates", "Equipment", "anthracite", { a.box(-380, -330, 0, 380, 330, 12), a.cylinder({ -190, -160, 12 }, { -190, -160, 15 }, 240, "graphite"), a.cylinder({ 190, -160, 12 }, { 190, -160, 15 }, 240, "graphite"), a.cylinder({ -190, 160, 12 }, { -190, 160, 15 }, 240, "graphite"), a.cylinder({ 190, 160, 12 }, { 190, 160, 15 }, 240, "graphite") });
		PartDef* pot = a.part(Kind::FURNITURE, "Pot", "Stainless steel", "1.4401", "kitchen steel", { a.revolve({ { 0, 0 }, { 110, 0 }, { 110, 180 }, { 106, 180 }, { 106, 4 }, { 0, 4 } }, {}), a.cylinder({ -140, 0, 150 }, { -110, 0, 150 }, 14), a.cylinder({ 110, 0, 150 }, { 140, 0, 150 }, 14) });
		std::vector<Pt> middle = { { -25000, -3200 }, { -25040, -4250 }, { -24990, -5300 }, { -24800, -6350 }, { -24570, -7400 } };
		for (size_t i = 0; i < middle.size(); ++i)
		{
			const Pt &p = middle[i > 0 ? i - 1 : 0], &q = middle[std::min(i + 1, middle.size() - 1)];
			const Frame f = frameAt(middle[i].x, middle[i].y, 900).turned(std::atan2(q.y - p.y, q.x - p.x) * 180 / PI);
			a.place(cooker, f, t.ground);
			a.place(pot, f.at(-190, i % 2 == 0 ? -160 : 160, 15), t.ground);
			PartDef* hood = a.part(Kind::KITCHEN_MACHINE, "Extraction hood", "Above the island", "Equipment", "kitchen steel", { a.box(-470, -550, 0, 470, 550, 60), a.box(-450, -400, 60, 450, 400, 300), a.box(-440, -300, -4, 440, 300, 0, "led") });
			a.place(hood, f.at(0, 0, 1200), t.ground);
		}
		// sinks in front of the western wall, ovens at the eastern one
		for (double azimuth : { 187.0, 190.5 })
		{
			const Pt p = shellPoint(azimuth, SHELL_RADIUS - 18060);
			PartDef* sink = a.part(Kind::SINK, "Double sink", "Stainless steel, with a tap", "1.4401", "kitchen steel", { a.box(-450, -250, 0, 450, -230, 14), a.box(-450, 230, 0, 450, 250, 14), a.box(-450, -230, 0, -430, 230, 14), a.box(430, -230, 0, 450, 230, 14), a.box(-20, -230, 0, 20, 230, 14), a.box(-430, -230, 0, 430, 230, 3, "graphite"),
				a.tube({ { 0, 240, 14 }, { 0, 240, 300 }, { 0, 180, 340 }, { 0, 80, 330 }, { 0, 60, 290 } }, 11, "chrome") });
			a.place(sink, frameAt(p.x, p.y, 900).turned(azimuth - 270), t.ground);
		}
		PartDef* fridge = a.part(Kind::FRIDGE, "Refrigerator", "700 l, stainless steel", "Equipment", "kitchen steel", { a.box(-345, -390, 0, 345, 350, 100, "anthracite"), a.box(-345, -350, 100, 345, 350, 2000), a.box(-342, -390, 104, 342, -352, 1996), a.cylinder({ 300, -420, 900 }, { 300, -420, 1500 }, 20, "stainless") });
		a.place(fridge, frameAt(-22780, -820, 0), t.ground);
		PartDef* oven = a.part(Kind::COOKER, "Combi oven", "Ten trays", "Equipment", "kitchen steel", { a.box(-420, -300, 0, 420, 300, 750), a.box(-380, -312, 60, 380, -300, 690, "graphite"), a.cylinder({ -340, -340, 150 }, { -340, -340, 600 }, 22, "stainless") });
		for (double y : { -3000.0, -4200.0 })
		{
			a.place(oven, frameAt(-22790, y, 900).turned(-90), t.ground);
		}
		PartDef* light = a.part(Kind::LIGHT, "Kitchen light", "Linear LED light, suspended", "Aluminium", "white", { a.box(-700, -60, 0, 700, 60, 70), a.box(-690, -50, -3, 690, 50, 0, "led"), a.cylinder({ -600, 0, 70 }, { -600, 0, 200 }, 5, "anthracite"), a.cylinder({ 600, 0, 70 }, { 600, 0, 200 }, 5, "anthracite") });
		for (const Pt& p : { Pt{ -26700, -2600 }, Pt{ -26600, -4800 }, Pt{ -26000, -7200 }, Pt{ -23650, -2200 }, Pt{ -23700, -4600 }, Pt{ -23300, -7200 } })
		{
			a.assign(t.lighting, a.place(light, frameAt(p.x, p.y, std::floor((shellLevel({ p.x - 60, p.y }, 1) - 260) / 10) * 10).turned(90), t.ground));
		}
	}

	void FitOut::basement()
	{
		const double z = BASEMENT;
		PartDef* pan = a.part(Kind::WC_PAN, "WC", "Wall hung, with a seat", "Ceramic", "white", { a.box(-180, -20, 100, 180, 0, 400), a.extrude(a.roundedRectangle(360, 500, 150), frameAt(0, -270, 120), 280), a.extrude(a.roundedRectangle(370, 470, 150), frameAt(0, -280, 402), 25, "white"), a.box(-120, -14, 950, 120, 0, 1110, "stainless") });
		PartDef* basin = a.part(Kind::BASIN, "Washbasin", "Ceramic, with a tap", "Ceramic", "white", { a.box(-275, -450, 760, 275, 0, 850), a.box(-200, -390, 850, 200, -120, 853, "graphite"), a.cylinder({ 0, -60, 850 }, { 0, -60, 970 }, 36, "chrome"), a.cylinder({ 0, -60, 955 }, { 0, -190, 940 }, 24, "chrome") });
		PartDef* mirror = a.part(Kind::MIRROR, "Mirror", "0.55 x 0.80 m", "Glass", "chrome", { a.box(-275, -8, 1100, 275, 0, 1900) });
		PartDef* urinal = a.part(Kind::URINAL, "Urinal", "Ceramic", "Ceramic", "white", { a.box(-165, -300, 520, 165, 0, 640), a.box(-165, -120, 640, 165, 0, 1120), a.box(-165, -300, 640, -130, -120, 760), a.box(130, -300, 640, 165, -120, 760) });
		// cubicles, with the door open to the aisle in the west
		PartDef* side = a.part(Kind::CUBICLE, "Wall of a cubicle", "Laminate, 13 mm", "Wood", "fabric green", { a.box(-1290, -6.5, 150, 0, 6.5, 2100), a.cylinder({ -1250, 0, 0 }, { -1250, 0, 150 }, 20, "stainless") });
		PartDef* front = a.part(Kind::CUBICLE, "Front of a cubicle", "Laminate, 13 mm, with a door", "Wood", "fabric green", { a.box(-6.5, -430, 150, 6.5, -330, 2100), a.box(-6.5, -325, 160, 6.5, 325, 2090), a.box(-6.5, 330, 150, 6.5, 430, 2100), a.cylinder({ -40, 260, 1050 }, { -6.5, 260, 1050 }, 40, "stainless") });
		for (const auto& [x, y] : std::vector<Pt>{ { -25952, -3110 }, { -25952, -3990 }, { -23802, -3110 } })
		{
			a.place(pan, frameAt(x, y, z).turned(-90), t.basement);
			a.place(front, frameAt(x - 1290, y, z), t.basement);
			a.place(side, frameAt(x - 1, y - 440, z), t.basement);
		}
		auto wash = [&](const Frame& f) { a.place(basin, f, t.basement); a.place(mirror, f, t.basement); };
		wash(frameAt(-25952, -4900, z).turned(-90));
		wash(frameAt(-25952, -5600, z).turned(-90));
		wash(frameAt(-25848, -4400, z).turned(90));
		wash(frameAt(-25848, -5150, z).turned(90));
		for (double y : { -4050.0, -4750.0, -5450.0 })
		{
			a.place(urinal, frameAt(-23802, y, z).turned(-90), t.basement);
		}
		// technical room
		a.place(a.part(Kind::AIR_HANDLER, "Ventilation unit", "Kitchen and restaurant, 6000 m3/h", "Equipment", "galvanised", { a.box(-1400, -450, 80, 1400, 450, 1500), a.box(-1400, -450, 0, 1400, 450, 80, "anthracite"), a.cylinder({ -900, 0, 1500 }, { -900, 0, 2100 }, 400), a.cylinder({ 900, 0, 1500 }, { 900, 0, 2100 }, 400) }), frameAt(-26900, -950, z), t.basement);
		a.place(a.part(Kind::VESSEL, "Hot water tank", "500 l", "Equipment", "white", { a.cylinder({ 0, 0, 60 }, { 0, 0, 1900 }, 700), a.cylinder({ 0, 0, 0 }, { 0, 0, 60 }, 600, "anthracite") }), frameAt(-24700, -900, z), t.basement);
		a.place(a.part(Kind::HEAT_EXCHANGER, "District heating station", "80 kW, uses the heat of the landfill gas plant", "Equipment", "anthracite", { a.box(-400, -250, 0, 400, 250, 1500), a.cylinder({ -200, 0, 1500 }, { -200, 0, 2300 }, 60, "galvanised"), a.cylinder({ 200, 0, 1500 }, { 200, 0, 2300 }, 60, "galvanised") }), frameAt(-23700, -760, z), t.basement);
		a.place(a.part(Kind::SWITCHBOARD, "Main distribution board", "Restaurant", "Equipment", "partition", { a.box(-500, -200, 0, 500, 200, 2000), a.box(-3, -203, 100, 3, -200, 1950, "anthracite") }), frameAt(-27300, -2330, z).turned(180), t.basement);
		// storage
		std::vector<Body> bodies;
		for (int level = 0; level < 5; ++level)
		{
			bodies.push_back(a.box(-900, -250, 150 + 450 * level, 900, 250, 175 + 450 * level));
			for (int i = 0; i < 4 && level < 4; ++i)
			{
				if ((i + level) % 5 != 4) { bodies.push_back(a.box(-870 + 440 * i, -200, 175 + 450 * level, -470 + 440 * i, 200, 445 + 450 * level, (i + level) % 2 ? "oak furniture" : "white")); }
			}
		}
		for (double x : { -900.0, 870.0 }) { for (double y : { -250.0, 220.0 }) { bodies.push_back(a.box(x, y - (y > 0 ? -30 : 32), 0, x + 30, y - (y > 0 ? -60 : 2), 2000, "steel plate")); } }
		PartDef* shelf = a.part(Kind::SHELF, "Storage rack", "Steel with boxes", "Equipment", "galvanised", bodies);
		shelf->weight = 160;
		for (const Pt& p : { Pt{ -23150, -7850 }, Pt{ -23600, -9150 } })
		{
			a.place(shelf, frameAt(p.x, p.y, z), t.basement);
		}
		PartDef* fridge = a.part(Kind::FRIDGE, "Freezer", "600 l", "Equipment", "white", { a.box(-345, -350, 0, 345, 350, 2000), a.box(-342, -390, 104, 342, -352, 1996), a.cylinder({ 300, -420, 900 }, { 300, -420, 1500 }, 20, "stainless") });
		a.place(fridge, frameAt(-25850, -8900, z).turned(90), t.basement);
		a.place(fridge, frameAt(-25620, -7950, z), t.basement);
		PartDef* light = a.part(Kind::LIGHT, "Ceiling light of the basement", "LED, 0.60 x 0.60 m", "Aluminium", "white", { a.box(-300, -300, -50, 300, 300, 0), a.box(-285, -285, -53, 285, 285, -50, "led") });
		for (const Pt& p : { Pt{ -27050, -4400 }, Pt{ -24800, -4700 }, Pt{ -24800, -6800 }, Pt{ -26600, -6800 }, Pt{ -23100, -5000 }, Pt{ -27600, -1700 }, Pt{ -24600, -1700 }, Pt{ -24800, -8500 }, Pt{ -22600, -8900 } })
		{
			a.assign(t.lighting, a.place(light, frameAt(p.x, p.y, -302), t.basement));
		}
		for (double azimuth : { 189.0, 201.0, 213.0 })
		{
			const Pt p = shellPoint(azimuth, SHELL_RADIUS - WEST_WALL - WALL / 2 - 1);
			PartDef* wall_light = a.part(Kind::LIGHT_POINT, "Wall light", "LED", "Aluminium", "anthracite", { a.cylinder({ 0, 0, 0 }, { 0, 0, 30 }, 160), a.cylinder({ 0, 0, 30 }, { 0, 0, 34 }, 140, "led") });
			a.assign(t.lighting, a.place(wall_light, frameZX({ p.x, p.y, z + (azimuth == 201.0 ? 2280 : 2300) }, { std::cos(azimuth * PI / 180), std::sin(azimuth * PI / 180), 0 }, { 0, 0, 1 }), t.basement));
		}
	}
}

void buildFitOut(Tower& t) { FitOut(t).build(); }
