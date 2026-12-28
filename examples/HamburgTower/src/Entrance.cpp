// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

// Entrance in the south and the two lifts: a dark portal with glass at both sides that passes through the hull, the glass around the lift shaft, landing doors, cars, guide rails and drives

namespace
{
	constexpr double CAR_X = 730;				// axis of the lifts
	constexpr double DOOR_WIDTH = 1000, DOOR_HEIGHT = 2100;

	class Entrance
	{
	public:
		explicit Entrance(Tower& tower) : t(tower), a(tower.a) {}
		void build()
		{
			box();
			shaftGlass();
			lifts();
			equipment();
		}

	private:
		void box();
		void shaftGlass();
		void lifts();
		void equipment();

		Tower& t;
		Author& a;
	};

	void Entrance::box()
	{
		// 3.30 m wide and 2.70 m high, from the terrace to the lift shaft. One column and two diagonals of the lattice pass through it
		const double half = 1650, front = -5040, depth = 200, back = -1165, height = 2700, clear = height - 200;
		const int storey = t.level[0];
		PartDef* portal = a.part(Kind::WALL_PANEL, "Portal of the entrance", "Steel frame with sheet metal", "S235", "anthracite", { a.box(-half, 0, 0, -half + 120, depth, height), a.box(half - 120, 0, 0, half, depth, height), a.box(-half + 120, 0, clear, half - 120, depth, height) });
		portal->length = 2 * half;
		portal->height = height;
		portal->weight = 480;
		a.place(portal, frameAt(0, front, 0), storey);

		const Vec3 south = onCircle(270, COLUMN_RADIUS);
		std::vector<Polygon> slots;
		for (int c : { 5, 7 })
		{
			// the diagonal rises from the lowest node of this column to the lowest node of the one in the south
			const Vec3 low = onCircle(45 * c, COLUMN_RADIUS), d = normalized(south - low), side = cross(d, { 0, 0, 1 });
			const double run = length(south - low), slope = (STOREY / 2) / run, tube = 50 * std::hypot(1, 1 / slope) + 15;
			const double from = (clear - nodeLevel(1)) / slope - tube, to = (height - nodeLevel(1)) / slope + tube;
			Polygon slot;
			for (const Pt& p : { Pt{ from, -70 }, Pt{ to, -70 }, Pt{ to, 70 }, Pt{ from, 70 } })
			{
				const Vec3 q = low + d * p.x + side * p.y;
				slot.push_back({ q.x, q.y });
			}
			slots.push_back(slot);

			// glass at the side, with a hole for the diagonal
			const double x = c == 5 ? -half + 75 : half - 75, at = (std::abs(low.x) - std::abs(x)) / std::abs(d.x), y = low.y + d.y * at, z = nodeLevel(1) + slope * at;
			const std::vector<double> joints = { front + depth, -3640, -2600, -1395 };
			for (size_t i = 0; i + 1 < joints.size(); ++i)
			{
				std::vector<Vec3> hole;
				if (i == 2) { hole.push_back({ y - joints[i], z, 260 }); }
				PartDef* pane = a.part(Kind::GLASS_PANEL, "Side pane of the entrance", "Insulating glass", "Insulating glass unit", "glass door", { a.extrude(a.polygon(rect(3, 5, joints[i + 1] - joints[i] - 3, clear - 2), {}, hole), Frame{ { -14, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, 28) });
				pane->width = 28;
				a.place(pane, frameAt(x, joints[i], 0), storey);
			}
			// beside the lift shaft there is a panel with a gap for the horizontal tube of the lattice
			PartDef* panel = a.part(Kind::WALL_PANEL, "Side panel of the entrance", "Sheet metal on insulation", "Aluminium", "anthracite", { a.box(-25, 3, 5, 25, back - joints.back(), nodeLevel(1) - 65), a.box(-25, 3, nodeLevel(1) + 65, 25, back - joints.back(), clear - 2) });
			panel->length = back - joints.back() - 3;
			panel->height = clear - 7;
			panel->width = 50;
			panel->weight = 18;
			a.place(panel, frameAt(x, joints.back(), 0), storey);
		}
		PartDef* roof = a.part(Kind::ROOFING, "Roof of the entrance", "Sheet metal on insulation, with openings for a column and two diagonals", "Aluminium", "anthracite", { a.extrude(a.polygon(rect(-half, front + depth, half, back), slots, { { south.x, south.y, 340 } }), Frame(), height - clear) });
		roof->width = height - clear;
		roof->weight = 620;
		a.place(roof, frameAt(0, 0, clear), storey);

		// front with a sliding door between two fixed panes
		const double pane_width = half - 120 - 703;
		PartDef* pane = a.part(Kind::GLASS_PANEL, "Side pane of the entrance", "Laminated glass", "Laminated glass", "glass door", { a.box(0, -8, 5, pane_width, 8, clear - 2) });
		pane->width = 16;
		a.place(pane, frameAt(-half + 120, front + 100, 0), storey);
		a.place(pane, frameAt(703, front + 100, 0), storey);
		PartDef* door = a.part(Kind::ENTRANCE_DOOR, "Sliding door of the entrance", "Automatic, two leaves of glass", "Laminated glass", "glass door", { a.box(-698, -10, 5, -3, 10, 2250), a.box(3, -10, 5, 698, 10, 2250), a.box(-698, -60, 2255, 698, 60, clear - 2, "anthracite") });
		door->width = 1400;
		door->height = clear;
		door->operation = "DOUBLE_DOOR_SLIDING";
		a.place(door, frameAt(0, front + 100, 0), storey);
		PartDef* light = a.part(Kind::LIGHT, "Ceiling light", "Linear LED light", "Aluminium", "anthracite", { a.box(-600, -30, -60, 600, 30, 0), a.box(-590, -25, -64, 590, 25, -60, "led") });
		light->with({ "Pset_LightFixtureTypeCommon", "TotalWattage", Property::POWER, 28 });
		for (double y : { -4300.0, -3650.0 })
		{
			a.assign(t.lighting, a.place(light, frameAt(0, y, clear), storey));
		}
		SpaceInfo info = { "0.01", "Entrance", "Entrance" };
		info.publicArea = true;
		info.persons = 20;
		a.addSpace(storey, info, { rect(-half + 90, front + depth, half - 90, back), {} }, 0, clear);
	}

	void Entrance::shaftGlass()
	{
		// panes of white translucent glass between the columns, from beam to beam
		auto pane = [&](double width, double height)
		{
			PartDef* part = a.part(Kind::GLASS_PANEL, "Pane of the lift shaft", "Laminated glass, translucent, in an aluminium frame", "Laminated glass", "shaft glass", { a.box(25, -6, 25, width - 25, 6, height - 25),
				a.box(0, -15, 0, 25, 15, height, "steel light"), a.box(width - 25, -15, 0, width, 15, height, "steel light"), a.box(25, -15, 0, width - 25, 15, 25, "steel light"), a.box(25, -15, height - 25, width - 25, 15, height, "steel light") });
			part->width = 12;
			part->length = height;
			part->weight = (width - 50) * (height - 50) * 1e-6 * 30 + (width + height) * 2e-3 * 1.8;
			return part;
		};
		const double beside_beam = 90, wide = CORE_X - 160 - 12, narrow = 1760;
		for (int level = 0; level < QUARTERS; ++level)
		{
			const double low = level == 0 ? 6 : nodeLevel(2 * level) + beside_beam, height = nodeLevel(2 * level + 2) - beside_beam - low;
			for (double side : { -1.0, 1.0 })
			{
				for (double x : { -CORE_X + 86, 86.0 })
				{
					if (side > 0 || level > 0)
					{
						a.place(pane(wide, height), frameAt(x, side * (CORE_Y + 60), low), t.level[level]);
					}
				}
				a.place(pane(narrow, height), Frame{ { side * (CORE_X + 60), -narrow / 2, low }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, t.level[level]);
			}
		}
	}

	void Entrance::lifts()
	{
		PartDef* landing_door = a.part(Kind::LIFT_DOOR, "Lift door", "Two leaves, stainless steel", "1.4401", "kitchen steel", { a.box(-DOOR_WIDTH / 2, -20, 8, -2, 15, DOOR_HEIGHT), a.box(2, -20, 8, DOOR_WIDTH / 2, 15, DOOR_HEIGHT),
			a.box(-DOOR_WIDTH / 2 - 36, -30, 0, -DOOR_WIDTH / 2, 30, DOOR_HEIGHT + 200, "anthracite"), a.box(DOOR_WIDTH / 2, -30, 0, DOOR_WIDTH / 2 + 36, 30, DOOR_HEIGHT + 200, "anthracite"), a.box(-DOOR_WIDTH / 2, -30, DOOR_HEIGHT, DOOR_WIDTH / 2, 30, DOOR_HEIGHT + 200, "anthracite"),
			a.box(-DOOR_WIDTH / 2, -30, 0, DOOR_WIDTH / 2, 30, 8, "steel plate") });
		landing_door->width = DOOR_WIDTH;
		landing_door->height = DOOR_HEIGHT;
		landing_door->weight = 130;
		landing_door->operation = "DOUBLE_DOOR_SLIDING";
		const double depth = 1700, width = 1100, car = 2160, y0 = -950, rail_y = y0 + depth / 2;		// y0: front of the car
		PartDef* cabin = a.part(Kind::LIFT, "Lift for 13 persons", "Car of 1.0 x 1.6 m with glass at the back, 1000 kg, 1.6 m/s", "Equipment", "lift car", {
			a.box(-width / 2, 0, 0, width / 2, depth, 60, "floor tower"), a.box(-width / 2, 0, car, width / 2, depth, car + 60), a.box(-width / 2, 0, 60, -width / 2 + 40, depth, car), a.box(width / 2 - 40, 0, 60, width / 2, depth, car),
			a.box(-width / 2 + 40, depth - 16, 60, width / 2 - 40, depth, car, "glass door"), a.box(-width / 2 + 40, 0, 60, -2, 25, 2060, "kitchen steel"), a.box(2, 0, 60, width / 2 - 40, 25, 2060, "kitchen steel"),
			a.box(-width / 2 + 40, 0, 2060, width / 2 - 40, 25, car), a.box(-width / 2 + 100, 100, car - 20, width / 2 - 100, depth - 100, car - 12, "led"), a.box(-width / 2 - 18, depth / 2 - 60, -76, width / 2 + 18, depth / 2 + 60, 0, "steel plate"),
			a.box(-width / 2 - 18, depth / 2 - 60, car + 60, width / 2 + 18, depth / 2 + 60, car + 130, "steel plate"), a.box(-width / 2 - 18, depth / 2 - 50, 0, -width / 2, depth / 2 + 50, car + 60, "steel plate"), a.box(width / 2, depth / 2 - 50, 0, width / 2 + 18, depth / 2 + 50, car + 60, "steel plate"),
			a.tube({ { -width / 2 + 100, 300, 950 }, { -width / 2 + 100, depth - 300, 950 } }, 18, "stainless") });
		cabin->weight = 1100;
		cabin->with({ "Pset_TransportElementElevator", "ClearWidth", Property::LENGTH, width - 80 })->with({ "Pset_TransportElementElevator", "ClearDepth", Property::LENGTH, depth - 41 })->with({ "Pset_TransportElementElevator", "ClearHeight", Property::LENGTH, car - 80 });
		PartDef* counterweight = a.part(Kind::GUIDE_RAIL, "Counterweight", "Steel plates in a frame", "S235", "anthracite", { a.box(-380, -50, 0, 380, 50, 2400) });
		PartDef* pulley = a.part(Kind::GUIDE_RAIL, "Pulleys of the lift", "Below the roof of the lift head", "Equipment", "anthracite", { a.cylinder({ -300, 0, 0 }, { 300, 0, 0 }, 60, "steel plate"), a.cylinder({ -150, 0, 0 }, { -90, 0, 0 }, 160), a.cylinder({ 90, 0, 0 }, { 150, 0, 0 }, 160) });
		pulley->weight = 45;
		PartDef* drive = a.part(Kind::GUIDE_RAIL, "Drive of the lift", "Gearless machine at the foot of the shaft", "Equipment", "anthracite", { a.box(-250, -200, 0, 250, 200, 60, "steel plate"), a.cylinder({ -170, 0, 260 }, { 170, 0, 260 }, 380), a.cylinder({ 170, 0, 260 }, { 240, 0, 260 }, 300, "steel plate") });
		drive->weight = 280;
		PartDef* buffer = a.part(Kind::GUIDE_RAIL, "Buffer", "Below the car", "Equipment", "hydraulic", { a.cylinder({ 0, 0, 0 }, { 0, 0, 25 }, 220, "steel plate"), a.cylinder({ 0, 0, 25 }, { 0, 0, 700 }, 120) });
		buffer->weight = 45;
		const Polygon tee = { { -45, 0 }, { 45, 0 }, { 45, 10 }, { 8, 10 }, { 8, 62 }, { -8, 62 }, { -8, 10 }, { -45, 10 } };		// guide rail T89
		for (int i = 0; i < 2; ++i)
		{
			const double x = i == 0 ? -CAR_X : CAR_X, level = i == 0 ? DECK : 0;
			const std::string name = i == 0 ? "Lift A" : "Lift B";
			for (int stop : { 0, QUARTERS })
			{
				const double z = STOREY * stop;
				a.place(landing_door, frameAt(x, -CORE_Y - 5, z), t.level[stop], name + ", " + (stop == 0 ? "door at the entrance" : "door on the platform"));
				const double front = stop == 0 ? -SHAFT_Y - 32 : -SHAFT_Y + 3;
				PartDef* sill = a.part(Kind::PLATE, "Sill of the lift door", "Chequer plate on a frame", "S235", "floor tower", { a.box(-605, front, -8, 605, -965, 0), a.box(-605, front, -60, -565, -965, -8, "steel plate"), a.box(565, front, -60, 605, -965, -8, "steel plate") });
				sill->width = 1210;
				sill->length = -965 - front;
				a.place(sill, frameAt(x, 0, z), t.level[stop]);
			}
			a.assign(t.lifts, a.place(cabin, frameAt(x, y0, level), t.storeyAt(level), name));
			// rails at both sides in pieces of 5 m, they stand on the base frame
			for (double side : { -1.0, 1.0 })
			{
				const bool middle = side * x < 0;
				const double base = middle ? (x > 0 ? 50 : -50) : (x > 0 ? 1370 : -1370), towards = base < x ? 1 : -1;
				for (double z = -78; z < LIFT_HEAD - 700; z += 5000)
				{
					const double l = std::min(5000.0, LIFT_HEAD - 260 - z);
					PartDef* rail = a.part(Kind::GUIDE_RAIL, "Guide rail T89", "Of the car", "S235", "steel plate", { a.extrude(a.polygon(tee), Frame(), l - 1) });
					rail->length = l;
					a.place(rail, Frame{ { base, rail_y, z }, { 0, -towards, 0 }, { towards, 0, 0 }, { 0, 0, 1 } }, t.storeyAt(z));
				}
			}
			a.place(counterweight, frameAt(x, 850, level > 0 ? 100 : DECK - 400), t.storeyAt(DECK - level), "Counterweight of " + name);
			a.place(pulley, frameAt(x, 850, DECK + 2390), t.level[QUARTERS], "Pulleys of " + name);
			a.place(drive, frameAt(x * 1.1, 1700, 0), t.level[0], "Drive of " + name);
			a.place(buffer, frameAt(x, rail_y, FOUNDATION_TOP), t.foundation);
		}
	}

	void Entrance::equipment()
	{
		PartDef* board = a.part(Kind::BOARD, "Distribution board", "Lifts, lighting and hydraulic pump", "Equipment", "anthracite", { a.box(-100, -300, 0, 100, 300, 1900) });
		board->weight = 120;
		a.place(board, frameAt(-2050, -750, 0), t.level[0]);
		PartDef* pump = a.part(Kind::PUMP, "Hydraulic pump", "Supplies the 12 jacks", "Equipment", "hydraulic", { a.box(-250, -350, 60, 250, 350, 500), a.cylinder({ 0, -150, 500 }, { 0, -150, 850 }, 220, "anthracite"), a.box(-250, -350, 0, 250, 350, 60, "steel plate"), a.cylinder({ 0, 150, 500 }, { 0, 150, 620 }, 180, "steel plate") });
		pump->weight = 260;
		a.place(pump, frameAt(-2050, 700, 0), t.level[0]);
	}
}

void buildEntrance(Tower& t) { Entrance(t).build(); }
