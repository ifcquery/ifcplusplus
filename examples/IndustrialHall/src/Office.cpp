#include "Hall.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

// The office building at the gable of axis 1: two storeys of reinforced concrete on a raft, separated from the hall by a joint.
// Concrete walls along the facades and along the corridor carry the slabs, light partitions divide the rooms.
//
// Coordinates of this file: u along the gable, v away from the hall, z up. v = 0 is the face of the building at the hall,
// z = 0 the finished floor of the ground floor, which is the level of the floor of the hall.
// The rooms are laid out for a building of 30 m x 12 m.

namespace
{
	std::string fmt(const char* format, ...)
	{
		char buffer[256];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		return buffer;
	}

	struct Room
	{
		std::string name;
		double u0, u1;
	};

	class Office
	{
	public:
		explicit Office(Hall& h) : hall(h), author(h.author), p(h.p), concrete(h.p.concreteOffice)
		{
			Lu = p.officeLength;
			Dv = p.officeDepth;
			w = p.officeWall;
			ins = p.officeInsulation;
			H = p.officeStoreyHeight;
			uA = ins + w;
			uB = Lu - ins - w;
			vC1 = w + p.officeHallStrip;
			vC2 = vC1 + w + p.officeCorridor;
			vF = Dv - ins - w;
			zRaft = -p.officeFloorFinish;
			zParapet = slabTop(2) + p.officeParapet;
			stairU = 5600;
			stairWidth = 2500;
			risers = static_cast<int>(std::lround(H / 2 / 175));
			riser = H / 2 / risers;
			vFlight = vC2 + w + 1300;
			run = (risers - 1) * tread;

			// the face of the building at the hall: a joint away from the precast wall of the gable
			const double face = hall.wallX0 - p.plinthWallThickness - p.officeJoint;
			frame = hall.origin * Frame{ { face, p.officeStart, 0 }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
			building = author.addBuilding("Offices", "Office building", frame);
			storeyFoundation = author.addStorey("Foundations", "Underside of the raft", zRaft - p.officeRaft, building);
			storey[0] = author.addStorey("Ground floor", "Finished floor", 0, building);
			storey[1] = author.addStorey("First floor", "Finished floor", H, building);
			storey[2] = author.addStorey("Roof", "Top of the roof slab", slabTop(2), building);

			hallRooms[0] = { { "Changing room 1", uA, 3600 }, { "Changing room 2", 3600, 6800 }, { "WC 1", 6800, 9200 }, { "Passage to the hall 1", 9200, 11200 }, { "Storage", 11200, 14400 },
				{ "Plant room", 14400, 18800 }, { "Passage to the hall 2", 18800, 20800 }, { "WC 2", 20800, 24000 }, { "Archive", 24000, uB } };
			hallRooms[1] = { { "Archive", uA, 4000 }, { "Server room", 4000, 7000 }, { "WC 3", 7000, 10000 }, { "WC 4", 10000, 13000 }, { "Kitchen", 13000, 17000 },
				{ "Copy room", 17000, 20000 }, { "Storage", 20000, 24000 }, { "Building services", 24000, uB } };
			const double s0 = stairU - w, s1 = stairU + stairWidth + w;
			facadeRooms[0] = { { "Lobby", uA, s0 }, { "Dispatch office", s1, 13300 }, { "Shift office", 13300, 18300 }, { "Break room", 18300, 24300 }, { "Meeting room 1", 24300, uB } };
			facadeRooms[1] = { { "Office 1", uA, s0 }, { "Office 2", s1, 12300 }, { "Office 3", 12300, 16300 }, { "Office 4", 16300, 20300 }, { "Office 5", 20300, 24300 }, { "Meeting room 2", 24300, uB } };
		}

		void build()
		{
			foundation();
			for (int s = 0; s < 2; ++s)
			{
				walls(s);
			}
			slabs();
			insulation();
			for (int s = 0; s < 2; ++s)
			{
				windowsAndDoors(s);
				partitions(s);
				flooring(s);
				spaces(s);
			}
			stair();
			roof();
			entrance();
		}

	private:
		Hall& hall;
		HallAuthor& author;
		const HallParams& p;
		const std::string concrete;
		Frame frame;
		int building = -1, storeyFoundation = -1, storey[3] = { -1, -1, -1 };
		double Lu = 0, Dv = 0, w = 0, ins = 0, H = 0;
		double uA = 0, uB = 0;			// inner faces of the end walls
		double vC1 = 0, vC2 = 0;		// the two walls of the corridor begin here
		double vF = 0;					// inner face of the facade wall
		double zRaft = 0, zParapet = 0;
		double stairU = 0, stairWidth = 0, riser = 0, vFlight = 0, run = 0;
		const double tread = 280, flightWidth = 1200;
		int risers = 0;
		std::vector<Room> hallRooms[2], facadeRooms[2];
		Element hallWall[2], facade[2], endWall[2][2], corridor[2][2];
		Element etics[3];				// facade, end at u = 0, other end
		Element parapet, slab1;

		double level(int s) const { return s * H; }							// finished floor
		double slabTop(int s) const { return s * H - p.officeFloorFinish; }	// of the slab above storey s - 1
		double slabBottom(int s) const { return slabTop(s) - p.officeSlab; }

		Element box(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style,
			double u0, double v0, double z0, double u1, double v1, double z1, int storey_index)
		{
			PartDef* part = author.box(kind, name, description, material, style, u1 - u0, v1 - v0, z1 - z0);
			return author.place(part, frame * frameAt(u0, v0, z0), storey_index);
		}
		Element cut(const Element& host, double u0, double v0, double z0, double u1, double v1, double z1)
		{
			return author.opening(host, frame * frameAt(u0, v0, z0), u1 - u0, v1 - v0, z1 - z0);
		}
		Element wall(double u0, double v0, double u1, double v1, double z0, double z1, int s)
		{
			const double length = std::max(u1 - u0, v1 - v0);
			return box(author.wall, fmt("Wall %.0fx%.0fx%.0f", w, z1 - z0, length), "Reinforced concrete wall, cast in place", concrete, "concrete", u0, v0, z0, u1, v1, z1, storey[s]);
		}

		// ---- structure ------------------------------------------------------------------------------------------------
		void foundation()
		{
			const double bottom = zRaft - p.officeRaft, apron = 300, deep = p.terrainLevel - 850;
			box(Kind::SLAB, fmt("Raft %.0f mm, %.0fx%.0f", p.officeRaft, Lu - 2 * ins, Dv - ins), "Raft foundation of the offices on insulation and blinding, a soft layer separates it from the foundations of the hall below",
				concrete, "concrete", ins, 0, bottom, Lu - ins, Dv - ins, zRaft, storeyFoundation);
			// frost aprons below the free edges of the raft
			const std::string name = fmt("Frost apron %.0fx%.0f", apron, bottom - deep), description = "Frost apron below the edge of the raft, 0.85 m into the ground";
			box(Kind::STRIP_FOOTING, name, description, concrete, "concrete", ins, Dv - ins - apron, deep, Lu - ins, Dv - ins, bottom, storeyFoundation);
			box(Kind::STRIP_FOOTING, name, description, concrete, "concrete", ins, 100, deep, ins + apron, Dv - ins - apron, bottom, storeyFoundation);
			box(Kind::STRIP_FOOTING, name, description, concrete, "concrete", Lu - ins - apron, 100, deep, Lu - ins, Dv - ins - apron, bottom, storeyFoundation);
		}

		void walls(int s)
		{
			const double z0 = s == 0 ? zRaft : slabTop(s), z1 = slabBottom(s + 1);
			// the walls along the building run through, the others stand between them
			hallWall[s] = wall(ins, 0, Lu - ins, w, z0, z1, s);
			facade[s] = wall(ins, vF, Lu - ins, vF + w, z0, z1, s);
			endWall[s][0] = wall(ins, w, uA, vF, z0, z1, s);
			endWall[s][1] = wall(uB, w, Lu - ins, vF, z0, z1, s);
			corridor[s][0] = wall(uA, vC1, uB, vC1 + w, z0, z1, s);
			corridor[s][1] = wall(uA, vC2, uB, vC2 + w, z0, z1, s);
			wall(stairU - w, vC2 + w, stairU, vF, z0, z1, s);
			wall(stairU + stairWidth, vC2 + w, stairU + stairWidth + w, vF, z0, z1, s);
		}

		void slabs()
		{
			const double t = p.officeSlab, u0 = ins, u1 = Lu - ins, v1 = vF + w;
			// the slab above the ground floor leaves the stair open
			const Polygon outline = { { u0, 0 }, { u1, 0 }, { u1, v1 }, { stairU + stairWidth, v1 }, { stairU + stairWidth, vFlight }, { stairU, vFlight }, { stairU, v1 }, { u0, v1 } };
			PartDef* part = author.prism(Kind::SLAB, fmt("Slab %.0f mm, %.0fx%.0f", t, u1 - u0, v1), "Reinforced concrete slab above the ground floor, spanning across the building from wall to wall", concrete, "concrete", outline, t);
			slab1 = author.place(part, frame * frameAt(0, 0, slabBottom(1)), storey[1]);
			box(Kind::CONCRETE_BEAM, fmt("Wall strip %.0fx%.0fx%.0f", w, t, stairWidth), "Strip of the facade wall at the stair, cast with the slab", concrete, "concrete", stairU, vF, slabBottom(1), stairU + stairWidth, v1, slabTop(1), storey[1]);
			box(Kind::SLAB, fmt("Roof slab %.0f mm, %.0fx%.0f", t, u1 - u0, v1), "Reinforced concrete slab of the roof, spanning across the building from wall to wall", concrete, "concrete", u0, 0, slabBottom(2), u1, v1, slabTop(2), storey[2]);
			// parapets on the roof slab
			const double z0 = slabTop(2);
			const std::string name = fmt("Parapet %.0fx%.0f", w, p.officeParapet), description = "Parapet of reinforced concrete";
			parapet = box(author.wall, name, description, concrete, "concrete", u0, vF, z0, u1, v1, zParapet, storey[2]);
			box(author.wall, name, description, concrete, "concrete", u0, 0, z0, u1, w, zParapet, storey[2]);
			box(author.wall, name, description, concrete, "concrete", u0, w, z0, uA, vF, zParapet, storey[2]);
			box(author.wall, name, description, concrete, "concrete", uB, w, z0, u1, vF, zParapet, storey[2]);
		}

		// external insulation with render on the three free sides, from the underside of the raft to the top of the parapet
		void insulation()
		{
			const double z0 = zRaft - p.officeRaft;
			const std::string name = fmt("External insulation %.0f mm", ins), description = "External thermal insulation composite system: mineral wool with render, perimeter insulation below the ground";
			etics[0] = box(Kind::INSULATION, name, description, "Mineral wool", "white", 0, Dv - ins, z0, Lu, Dv, zParapet, storey[0]);
			etics[1] = box(Kind::INSULATION, name, description, "Mineral wool", "white", 0, 0, z0, ins, Dv - ins, zParapet, storey[0]);
			etics[2] = box(Kind::INSULATION, name, description, "Mineral wool", "white", Lu - ins, 0, z0, Lu, Dv - ins, zParapet, storey[0]);
		}

		// ---- openings -------------------------------------------------------------------------------------------------
		PartDef* leaf(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double du, double dv, double dz, double width, double height)
		{
			PartDef* part = author.box(kind, name, description, material, style, du, dv, dz);
			part->width = width;
			part->height = height;
			part->operation = width > 1500 ? "DOUBLE_DOOR_SINGLE_SWING" : "SINGLE_SWING_LEFT";
			return part;
		}
		// window or door in the facade wall, through the wall and its insulation
		void facadeOpening(int s, double centre, double width, double z0, double height, bool door)
		{
			const double u0 = centre - width / 2, u1 = centre + width / 2, z = level(s) + z0;
			const Element opening = cut(facade[s], u0, vF - 10, z, u1, vF + w + 10, z + height);
			cut(etics[0], u0, Dv - ins - 10, z, u1, Dv + 10, z + height);
			PartDef* part = door
				? leaf(author.externalDoor, fmt("Entrance door %.0fx%.0f", width, height), "Entrance door with two leaves, aluminium frame with safety glass", "Aluminium", "glass", width, 80, height, width, height)
				: leaf(Kind::WINDOW, fmt("Window %.0fx%.0f", width, height), "Window, aluminium frame with triple glazing, tilt and turn", "Glass", "glass", width, 80, height, width, height);
			author.fill(opening, author.place(part, frame * frameAt(u0, vF + w - 80, z), storey[s]));
		}
		// window at the end of the corridor
		void endWindow(int s, int end)
		{
			const double width = 1250, height = 1500, v0 = vC1 + w + (p.officeCorridor - width) / 2, z = level(s) + 900;
			const double u_wall = end == 0 ? ins : uB, u_ins = end == 0 ? 0 : Lu - ins;
			const Element opening = cut(endWall[s][end], u_wall - 10, v0, z, u_wall + w + 10, v0 + width, z + height);
			cut(etics[1 + end], u_ins - 10, v0, z, u_ins + ins + 10, v0 + width, z + height);
			PartDef* part = leaf(Kind::WINDOW, fmt("Window %.0fx%.0f", width, height), "Window, aluminium frame with triple glazing, tilt and turn", "Glass", "glass", 80, width, height, width, height);
			author.fill(opening, author.place(part, frame * frameAt(end == 0 ? ins : Lu - ins - 80, v0, z), storey[s]));
		}
		// door in a wall of the corridor
		void corridorDoor(int s, int side, double centre, double width)
		{
			const double height = 2135, v0 = side == 0 ? vC1 : vC2, z = level(s);
			const Element opening = cut(corridor[s][side], centre - width / 2, v0 - 10, z, centre + width / 2, v0 + w + 10, z + height);
			PartDef* part = leaf(Kind::DOOR, fmt("Door %.0fx%.0f", width, height), width > 1500 ? "Internal door with two leaves, glazed, in a steel frame" : "Internal door, timber leaf in a steel frame", "Timber", "timber", width, 50, height, width, height);
			author.fill(opening, author.place(part, frame * frameAt(centre - width / 2, v0 + (w - 50) / 2, z), storey[s]));
		}

		void windowsAndDoors(int s)
		{
			const double sill = 900, height = 1500, width = 2000;
			for (const Room& room : facadeRooms[s])
			{
				if (s == 0 && room.name == "Lobby")
				{
					facadeOpening(s, 1900, 2000, 0, 2250, true);
					facadeOpening(s, 4150, width, sill, height, false);
					corridorDoor(s, 1, (room.u0 + room.u1) / 2, 2000);
					continue;
				}
				const int count = std::max(1, static_cast<int>((room.u1 - room.u0) / 2500));
				for (int i = 0; i < count; ++i)
				{
					facadeOpening(s, room.u0 + (i + 0.5) * (room.u1 - room.u0) / count, width, sill, height, false);
				}
				corridorDoor(s, 1, room.u0 + 800, 1010);
			}
			// the stair: a window above the half landing, and a door to the corridor
			if (s == 0)
			{
				facadeOpening(s, stairU + stairWidth / 2, width, H / 2 + 100, 1000, false);
			}
			else
			{
				facadeOpening(s, stairU + stairWidth / 2, width, sill, height, false);
			}
			corridorDoor(s, 1, stairU + stairWidth / 2, 1010);
			for (const Room& room : hallRooms[s])
			{
				corridorDoor(s, 0, (room.u0 + room.u1) / 2, 1010);
			}
			endWindow(s, 0);
			endWindow(s, 1);
			if (s == 0)
			{
				// the passages to the hall: the fire doors hang in the wall of the hall
				for (double y : p.doorsOffice)
				{
					const double centre = y - p.officeStart;
					cut(hallWall[0], centre - p.doorWidth / 2, -10, 0, centre + p.doorWidth / 2, w + 10, p.doorHeight);
				}
			}
		}

		// ---- fit-out --------------------------------------------------------------------------------------------------
		void partitions(int s)
		{
			const double t = 125, z0 = level(s), z1 = slabBottom(s + 1);
			auto strip = [&](const std::vector<Room>& rooms, double v0, double v1)
			{
				for (size_t i = 0; i + 1 < rooms.size(); ++i)
				{
					if (rooms[i].u1 == rooms[i + 1].u0)
					{
						box(Kind::PARTITION, fmt("Partition %.0fx%.0fx%.0f", t, z1 - z0, v1 - v0), "Partition, gypsum boards on steel studs with mineral wool", "Gypsum board", "plaster", rooms[i].u1 - t / 2, v0, z0, rooms[i].u1 + t / 2, v1, z1, storey[s]);
					}
				}
			};
			strip(hallRooms[s], w, vC1);
			strip(facadeRooms[s], vC2 + w, vF);
		}

		void flooring(int s)
		{
			const double z0 = level(s) - p.officeFloorFinish, z1 = level(s);
			auto field = [&](double u0, double v0, double u1, double v1)
			{
				box(Kind::FLOORING, fmt("Floor finish %.0f mm, %.0fx%.0f", z1 - z0, u1 - u0, v1 - v0), "Floor finish: insulation 70 mm, floating screed 70 mm, covering 10 mm", "Screed", "screed", u0, v0, z0, u1, v1, z1, storey[s]);
			};
			field(uA, w, uB, vC1);
			field(uA, vC1 + w, uB, vC2);
			field(uA, vC2 + w, stairU - w, vF);
			field(stairU + stairWidth + w, vC2 + w, uB, vF);
			// in front of the stair, and on the ground floor beside the first flight
			field(stairU, vC2 + w, stairU + stairWidth, vFlight);
			if (s == 0)
			{
				field(stairU + flightWidth, vFlight, stairU + stairWidth, vF);
			}
		}

		void spaces(int s)
		{
			int number = 0;
			auto space = [&](const std::string& name, double u0, double v0, double u1, double v1)
			{
				Polygon outline;
				for (const Pt& corner : rect(u0, v0, u1, v1))
				{
					const Vec3 point = frame.point({ corner.x, corner.y, 0 });
					outline.push_back({ point.x, point.y });
				}
				author.addSpace(storey[s], { fmt("%d.%02d", s, ++number), name, name }, { outline, {} }, frame.o.z + level(s), slabBottom(s + 1) - level(s));
			};
			for (const Room& room : hallRooms[s])
			{
				space(room.name, room.u0, w, room.u1, vC1);
			}
			space("Corridor", uA, vC1 + w, uB, vC2);
			for (const Room& room : facadeRooms[s])
			{
				space(room.name, room.u0, vC2 + w, room.u1, vF);
			}
			space("Stair", stairU, vC2 + w, stairU + stairWidth, vF);
		}

		// ---- stair ----------------------------------------------------------------------------------------------------
		// Cross section of a flight: x along the run, y up, the first step begins at the origin.
		// 'base' is how far the lower end reaches below the origin
		Polygon flightProfile(double base, double waist) const
		{
			const double pitch = riser / tread;
			Polygon outline = { { 0, -base } };
			for (int i = 1; i < risers; ++i)
			{
				outline.push_back({ (i - 1) * tread, i * riser });
				outline.push_back({ i * tread, i * riser });
			}
			outline.push_back({ run, run * pitch - waist });
			if (waist - base > 1)
			{
				outline.push_back({ (waist - base) / pitch, -base });
			}
			return outline;
		}

		void stair()
		{
			const double pitch = riser / tread, waist = 180 * std::sqrt(1 + pitch * pitch), landing = 200;
			const std::string description = "Precast flight, connected to the landings with stair connectors that carry the load and stop the footfall sound";
			// the first flight stands on the raft, the second on the half landing
			PartDef* first = author.prism(Kind::STAIR_FLIGHT, fmt("Flight, %d risers %.0f/%.0f, on the raft", risers, riser, tread), description, concrete, "concrete precast", flightProfile(p.officeFloorFinish, waist), flightWidth);
			PartDef* second = author.prism(Kind::STAIR_FLIGHT, fmt("Flight, %d risers %.0f/%.0f", risers, riser, tread), description, concrete, "concrete precast", flightProfile(waist, waist), flightWidth);
			for (PartDef* flight : { first, second })
			{
				flight->risers = risers;
				flight->riser = riser;
				flight->tread = tread;
			}
			// the cross section stands in the plane of the run: x along the run, y up
			const Frame up = frame * Frame{ { stairU, vFlight, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
			const Frame back = frame * Frame{ { stairU + stairWidth, vFlight + run, H / 2 }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } };
			author.place(first, up, storey[0]);
			author.place(second, back, storey[0]);
			box(author.landing, fmt("Half landing %.0fx%.0fx%.0f", stairWidth, vF - vFlight - run, landing), "Half landing of reinforced concrete, on the walls of the stair", concrete, "concrete",
				stairU, vFlight + run, H / 2 - landing, stairU + stairWidth, vF, H / 2, storey[0]);

			// handrail on the inner side of each flight: a tube above the line of the nosings, on two posts
			const double height = 1000, inner = flightWidth - 50, r = 21.2;
			auto tube = [&](const Vec3& a, const Vec3& b) { return author.tube({ a, b }, r); };
			auto rail = [&](double x) { return x * pitch + riser + height; };
			const double x0 = tread / 2, x1 = run - tread / 2;
			const std::vector<Body> solids = { tube({ 0, rail(0), inner }, { run, rail(run), inner }), tube({ x0, riser, inner }, { x0, rail(x0), inner }), tube({ x1, risers * riser - riser, inner }, { x1, rail(x1), inner }) };
			PartDef* handrail = author.part(author.railing, "Handrail of the stair", "Handrail, steel tube 42.4 x 2.6 on posts, 1.00 m above the nosings", "Galvanised steel", "galvanised", solids);
			author.place(handrail, up, storey[0]);
			author.place(handrail, back, storey[0]);
		}

		// ---- roof -----------------------------------------------------------------------------------------------------
		void roof()
		{
			const double z0 = slabTop(2), t = 200, membrane = 2, top = z0 + t + membrane;
			box(Kind::INSULATION, fmt("Roof insulation %.0f mm, %.0fx%.0f", t, uB - uA, vF - w), "Roof insulation of rigid foam, laid to falls towards the outlets, 200 mm on average", "Mineral wool", "insulation", uA, w, z0, uB, vF, z0 + t, storey[2]);
			box(Kind::MEMBRANE, fmt("Roof membrane %.0fx%.0f", uB - uA, vF - w), "Roof membrane, PVC-P 1.8 mm, turned up at the parapets", "PVC membrane", "membrane", uA, w, z0 + t, uB, vF, top, storey[2]);

			// copings on the parapets. The one at the hall also covers the joint between the two buildings
			const double joint = p.officeJoint + p.plinthWallThickness + p.wallGap - p.wallPanelThickness;	// from the office to the panels of the hall
			auto coping = [&](double u0, double v0, double u1, double v1)
			{
				box(Kind::FLASHING, fmt("Coping %.0fx%.0f", std::min(u1 - u0, v1 - v0), std::max(u1 - u0, v1 - v0)), "Coping of the parapet, coated sheet steel 2 mm", "Sheet steel", "wall panel dark", u0, v0, zParapet, u1, v1, zParapet + 2, storey[2]);
			};
			coping(-20, vF - 20, Lu + 20, Dv + 20);
			coping(-20, -joint, Lu + 20, w + 20);
			coping(-20, w + 20, uA + 20, vF - 20);
			coping(uB - 20, w + 20, Lu + 20, vF - 20);

			// two outlets through the parapet with downpipes at the facade, and two emergency overflows above them
			auto through = [&](double centre, double width, double z, double height, const std::string& name, const std::string& description)
			{
				cut(parapet, centre - width / 2, vF - 10, z, centre + width / 2, vF + w + 10, z + height);
				cut(etics[0], centre - width / 2, Dv - ins - 10, z, centre + width / 2, Dv + 10, z + height);
				box(Kind::ROOF_DRAIN, name, description, "Galvanised steel", "gutter", centre - width / 2, vF, z, centre + width / 2, Dv + 150, z + height, storey[2]);
			};
			const double pipe = 100, ground = p.terrainLevel + 100;
			PartDef* downpipe = author.part(Kind::PIPE, fmt("Downpipe DN%.0f", pipe), "Rainwater downpipe, galvanised steel", "Galvanised steel", "gutter", { author.tube({ { 0, 0, 0 }, { 0, 0, ground - top } }, pipe / 2) });
			downpipe->length = top - ground;
			for (double u : { stairU - w / 2, 24300.0 })
			{
				through(u, 200, top, 150, "Parapet outlet 200x150", "Roof outlet through the parapet with a hopper head");
				author.place(downpipe, frame * frameAt(u, Dv + 90, top), storey[2]);
			}
			for (double u : { stairU + stairWidth + w / 2, 21050.0 })
			{
				through(u, 300, top + 50, 100, "Emergency overflow 300x100", "Emergency overflow through the parapet, 50 mm above the membrane");
			}
		}

		// ramp from the ground up to the entrance door
		void entrance()
		{
			const double rise = -p.terrainLevel, length = rise / 0.06, width = 2400;
			PartDef* ramp = author.prism(author.paving, fmt("Entrance ramp %.0fx%.0f, 6 %%", width, length), "Ramp of concrete paving to the entrance, 6 %", concrete, "paving", { { 0, -rise }, { length, -rise }, { 0, 0 } }, width);
			author.place(ramp, frame * Frame{ { 1900 - width / 2, Dv, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, storey[0]);
		}
	};
}

void buildOffice(Hall& hall)
{
	Office office(hall);
	office.build();
}
