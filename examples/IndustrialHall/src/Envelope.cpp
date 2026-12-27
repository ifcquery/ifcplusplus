#include "Hall.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

// Walls, doors, loading docks, roof and drainage.
// Precast concrete walls stand around the hall up to the height of the doors, all openings are in these walls.
// Above them sandwich panels span from column to column. The roof is trapezoidal steel sheeting on the purlins with insulation and a membrane.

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

	enum Side { SIDE_A, SIDE_D, GABLE_0, GABLE_L };

	class Envelope
	{
	public:
		explicit Envelope(Hall& h) : hall(h), author(h.author), p(h.p), oc(steelSection(h.p.outerColumn)), raf(steelSection(h.p.rafter)), pur(steelSection(h.p.purlin))
		{
			L = p.length();
			W = p.width();
			bs = p.baySpacing;
			slope = p.roofSlope;
			ca = std::cos(std::atan(slope));
			sa = std::sin(std::atan(slope));
			roof = raf.h / 2 + pur.h;		// top of the purlins, above the axis of the rafters
		}

		void build()
		{
			precastWalls();
			sidePanels();
			gablePanels();
			roofCovering();
			verges();
			rooflights();
			drainage();
		}

	private:
		Hall& hall;
		HallAuthor& author;
		const HallParams& p;
		const SteelSection& oc;
		const SteelSection& raf;
		const SteelSection& pur;
		double L = 0, W = 0, bs = 0, slope = 0, ca = 1, sa = 0, roof = 0;

		// ---- walls ----------------------------------------------------------------------------------------------------
		// A box in a wall: t along the wall in the coordinates of the hall, d outwards from the face of the columns, z up
		struct Range
		{
			double x0, y0, x1, y1;
		};
		Range range(Side side, double t0, double t1, double d0, double d1) const
		{
			const double fy = oc.h / 2, fx = oc.b / 2;
			switch (side)
			{
			case SIDE_A: return { t0, -fy - d1, t1, -fy - d0 };
			case SIDE_D: return { t0, W + fy + d0, t1, W + fy + d1 };
			case GABLE_0: return { -fx - d1, t0, -fx - d0, t1 };
			default: return { L + fx + d0, t0, L + fx + d1, t1 };
			}
		}
		static bool isGable(Side side) { return side == GABLE_0 || side == GABLE_L; }
		// the part has its length along x, its thickness along y and its height along z
		Frame wallFrame(Side side, const Range& r, double z) const
		{
			return isGable(side) ? Frame{ { r.x1, r.y0, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } } : frameAt(r.x0, r.y0, z);
		}
		Element wallBox(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, Side side,
			double t0, double t1, double d0, double d1, double z0, double z1, int storey)
		{
			PartDef* part = author.box(kind, name, description, material, style, t1 - t0, d1 - d0, z1 - z0);
			if (kind == Kind::WINDOW)
			{
				part->width = t1 - t0;
				part->height = z1 - z0;
			}
			return author.place(part, hall.origin * wallFrame(side, range(side, t0, t1, d0, d1), z0), storey);
		}
		Element wallOpening(const Element& wall, Side side, double t0, double t1, double z0, double z1)
		{
			const Range r = range(side, t0, t1, p.wallGap - 10, p.wallGap + p.plinthWallThickness + 10);
			return author.opening(wall, hall.origin * frameAt(r.x0, r.y0, z0), r.x1 - r.x0, r.y1 - r.y0, z1 - z0);
		}

		struct Door
		{
			enum Type { ESCAPE, FIRE, DOCK, GATE } type;
			double centre;
		};
		std::vector<Door> doors(Side side) const
		{
			std::vector<Door> list;
			if (side == SIDE_A)
			{
				for (int bay : p.dockBays) list.push_back({ Door::DOCK, (bay + 0.5) * bs });
				for (int bay : p.doorBaysDock) list.push_back({ Door::ESCAPE, (bay + 0.5) * bs });
				list.push_back({ Door::GATE, (p.gateBay + 0.5) * bs });
			}
			else if (side == SIDE_D)
			{
				for (int bay : p.doorBays) list.push_back({ Door::ESCAPE, (bay + 0.5) * bs });
			}
			else
			{
				for (double y : p.doorsGable) list.push_back({ Door::ESCAPE, y });
				if (side == GABLE_0)
				{
					for (double y : p.doorsOffice) list.push_back({ Door::FIRE, y });
				}
			}
			return list;
		}

		// supports of the walls along a side: the frames, or the columns and posts of a gable
		std::vector<double> supports(Side side) const
		{
			std::vector<double> t;
			if (isGable(side))
			{
				for (int row = 0; row < p.numRows(); ++row) t.push_back(row * p.span);
				for (double station : p.gablePostPositions)
				{
					t.push_back(station);
					t.push_back(W - station);
				}
				std::sort(t.begin(), t.end());
			}
			else
			{
				for (int frame = 0; frame <= p.numBays; ++frame) t.push_back(frame * bs);
			}
			return t;
		}

		void precastWalls()
		{
			const double d0 = p.wallGap, d1 = p.wallGap + p.plinthWallThickness;
			const std::string material = "C35/45";
			for (Side side : { SIDE_A, SIDE_D, GABLE_0, GABLE_L })
			{
				const double bottom = side == SIDE_A ? 0 : p.footingTop, top = side == SIDE_A ? p.dockWallTop : p.plinthWallTop;
				std::vector<double> t = supports(side);
				// the walls of the long sides run through to the corners, the walls of the gables stand between them
				const double corner = isGable(side) ? oc.h / 2 + d0 : oc.b / 2 + d1;
				t.front() -= corner;
				t.back() += corner;
				const std::vector<Door> list = doors(side);
				for (size_t i = 0; i + 1 < t.size(); ++i)
				{
					const Element wall = wallBox(author.wall, fmt("Precast wall %.0fx%.0fx%.0f", p.plinthWallThickness, top - bottom, t[i + 1] - t[i]),
						"Precast sandwich wall: 140 mm concrete, 100 mm insulation, 80 mm facing", material, "concrete precast", side, t[i], t[i + 1], d0, d1, bottom, top, hall.storeyGround);
					for (const Door& door : list)
					{
						if (door.centre > t[i] && door.centre < t[i + 1])
						{
							addDoor(wall, side, door);
						}
					}
				}
			}
		}

		void addDoor(const Element& wall, Side side, const Door& door)
		{
			const double c = door.centre, leaf = p.wallGap + 100;
			if (door.type == Door::ESCAPE || door.type == Door::FIRE)
			{
				const double w = p.doorWidth, h = p.doorHeight;
				const Element opening = wallOpening(wall, side, c - w / 2, c + w / 2, 0, h);
				PartDef* part = door.type == Door::FIRE
					? author.box(Kind::DOOR, fmt("Fire door %.0fx%.0f", w, h), "Fire door between the hall and the offices, steel, 30 minutes, smoke-tight and self-closing", "Sheet steel", "red", w, 60, h)
					: author.box(author.externalDoor, fmt("Steel door %.0fx%.0f", w, h), "Escape door, steel, with panic lock, opening outwards", "Sheet steel", "door", w, 60, h);
				part->width = w;
				part->height = h;
				part->operation = "SINGLE_SWING_RIGHT";
				author.fill(opening, author.place(part, hall.origin * wallFrame(side, range(side, c - w / 2, c + w / 2, leaf, leaf + 60), 0), hall.storeyGround));
				if (side == SIDE_A)
				{
					outsideStair(c);
				}
				return;
			}
			const bool dock = door.type == Door::DOCK;
			const double w = dock ? p.dockDoorWidth : p.gateWidth, h = dock ? p.dockDoorHeight : p.gateHeight;
			const Element opening = wallOpening(wall, side, c - w / 2, c + w / 2, 0, h);
			// sectional door: the leaf runs up behind the wall, on the inside
			PartDef* part = author.box(Kind::GATE, fmt("Sectional door %.0fx%.0f", w, h), dock ? "Sectional door of the loading dock, insulated, with electric drive" : "Sectional door for vehicles, insulated, with electric drive",
				"Sandwich panel", "gate", w + 200, 45, h + 150);
			part->width = w;
			part->height = h;
			part->operation = "Sectional door, opens upwards";
			author.fill(opening, author.place(part, hall.origin * wallFrame(side, range(side, c - w / 2 - 100, c + w / 2 + 100, p.wallGap - 55, p.wallGap - 10), 0), hall.storeyGround));
			if (dock)
			{
				dockEquipment(c);
			}
		}

		// dock leveller in its pit, shelter around the door on the outside, two bumpers on the wall of the dock
		void dockEquipment(double c)
		{
			const double y_in = hall.wallY0, y_out = hall.wallY0 - p.plinthWallThickness;
			Body platform, frame;
			platform.profile = author.rectangle(p.dockPitWidth - 200, p.dockPitLength - 50);
			platform.position = frameAt(0, 0, -60);
			platform.depth = 60;
			frame.profile = author.rectangle(p.dockPitWidth - 400, p.dockPitLength - 250);
			frame.position = frameAt(0, 0, -p.dockPitDepth + 50);
			frame.depth = p.dockPitDepth - 150;
			PartDef* leveller = author.part(author.dockLeveller, fmt("Dock leveller %.0fx%.0f", p.dockPitWidth - 200, p.dockPitLength), "Hydraulic dock leveller with hinged lip, 60 kN", "Galvanised steel", "galvanised", { platform, frame });
			author.place(leveller, hall.origin * frameAt(c, y_in + p.dockPitLength / 2, 0), hall.storeyGround);

			// shelter: two side curtains and a top curtain in a frame
			const double depth = 600, w = p.dockDoorWidth + 500, top = p.dockDoorHeight + 600, side_width = 600;
			Body left, right, head;
			left.profile = author.polygon(rect(-w / 2, -depth, -w / 2 + side_width, 0));
			left.position = frameAt(0, 0, -400);
			left.depth = top + 400;
			right.profile = author.polygon(rect(w / 2 - side_width, -depth, w / 2, 0));
			right.position = left.position;
			right.depth = left.depth;
			head.profile = author.polygon(rect(-w / 2 + side_width, -depth, w / 2 - side_width, 0));
			head.position = frameAt(0, 0, top - 900);
			head.depth = 900;
			PartDef* shelter = author.part(author.dockShelter, fmt("Dock shelter %.0fx%.0f", w, top + 400), "Dock shelter with side and top curtains", "Rubber", "rubber", { left, right, head });
			author.place(shelter, hall.origin * frameAt(c, y_out, 0), hall.storeyGround);

			PartDef* bumper = author.box(author.bumper, "Bumper 250x100x500", "Rubber bumper, bolted to the wall of the dock", "Rubber", "rubber", 250, 100, 500);
			const double face = hall.wallY0 - p.dockWallThickness;
			for (int side : { -1, 1 })
			{
				author.place(bumper, hall.origin * frameAt(c + side * 1000.0 - 125, face - 100, -550), hall.storeyGround);
			}
		}

		// stair from an escape door down to the yard: landing and flight in one precast piece, with a railing
		void outsideStair(double c)
		{
			const double fall = -p.dockLevel, landing = 1500, width = 1300, tread = 280;
			const int risers = static_cast<int>(std::ceil(fall / 175));
			const double riser = fall / risers;
			Polygon profile = { { -landing / 2, -fall }, { landing / 2 + (risers - 1) * tread, -fall } };
			for (int i = risers - 1; i >= 1; --i)
			{
				profile.push_back({ landing / 2 + i * tread, -fall + (risers - i) * riser });
				profile.push_back({ landing / 2 + (i - 1) * tread, -fall + (risers - i) * riser });
			}
			profile.push_back({ landing / 2, 0 });
			profile.push_back({ -landing / 2, 0 });
			PartDef* stair = author.prism(Kind::STAIR_FLIGHT, fmt("Outside stair, %d risers %.0f/%.0f", risers, riser, tread), "Precast stair with landing in front of the escape door", "C35/45", "concrete precast", profile, width);
			stair->risers = risers;
			stair->riser = riser;
			stair->tread = tread;
			// in the coordinates of the prism x runs along the wall, y up, z away from the hall
			const double face = hall.wallY0 - p.plinthWallThickness;
			author.place(stair, hall.origin * Frame{ { c, face, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, hall.storeyGround);

			// railing on the side away from the wall and at the end of the landing
			std::vector<Body> solids;
			auto bar = [&](double x0, double y0, double z0, double x1, double y1, double z1)
			{
				Body s;
				s.profile = author.polygon(rect(x0, y0, x1, y1));
				s.position = frameAt(0, 0, z0);
				s.depth = z1 - z0;
				solids.push_back(s);
			};
			const double post = 40, height = 1100, y0 = -width, end = landing / 2 + (risers - 1) * tread;
			bar(-landing / 2, y0, 0, -landing / 2 + post, y0 + post, height);
			bar(landing / 2 - post, y0, 0, landing / 2, y0 + post, height);
			bar(-landing / 2, -post, 0, -landing / 2 + post, 0, height);
			bar(-landing / 2, y0, height, landing / 2, y0 + post, height + post);
			bar(-landing / 2, y0 + post, height, -landing / 2 + post, 0, height + post);
			bar(end - post, y0, -fall + riser, end, y0 + post, -fall + height);		// stands on the lowest step
			PartDef* railing = author.part(author.railing, "Railing of the outside stair", "Railing, galvanised steel tubes 40x40, 1100 mm high", "Galvanised steel", "galvanised", solids);
			author.place(railing, hall.origin * frameAt(c, face, 0), hall.storeyGround);
		}

		// ---- sandwich panels ------------------------------------------------------------------------------------------
		void sidePanels()
		{
			const double t = p.wallPanelThickness, h = p.wallPanelHeight;
			for (Side side : { SIDE_A, SIDE_D })
			{
				const double bottom = (side == SIDE_A ? p.dockWallTop : p.plinthWallTop) + 10;
				const int rows = static_cast<int>((p.eavesHeight + roof - bottom) / h);
				for (int bay = 0; bay < p.numBays; ++bay)
				{
					// the panels of the gables cover the ends of these panels
					const double t0 = bay == 0 ? -oc.b / 2 : bay * bs + 10, t1 = bay + 1 == p.numBays ? L + oc.b / 2 : (bay + 1) * bs - 10;
					for (int row = 0; row < rows; ++row)
					{
						const double z = bottom + row * h;
						if (side == SIDE_D && row == p.windowRow)
						{
							wallBox(Kind::WINDOW, fmt("Window band %.0fx%.0f", t1 - t0, h), "Band of windows, aluminium frames with double glazing, fixed", "Glass", "glass", side, t0, t1, 30, 90, z, z + h, hall.storeyGround);
						}
						else
						{
							wallBox(Kind::WALL_PANEL, fmt("Sandwich panel %.0fx%.0fx%.0f", t, h, t1 - t0), "Sandwich wall panel, steel faces 0.6 / 0.5 mm, core of rigid foam, horizontal", "Sandwich panel", "wall panel", side, t0, t1, 0, t, z, z + h, hall.storeyGround);
						}
					}
				}
			}
		}

		// level below which the panels of a gable end: below the angle along the verge
		double vergeLevel(double y) const { return p.eavesHeight + slope * std::min(y, W - y) + (roof - 20) / ca; }

		void gablePanels()
		{
			const double t = p.wallPanelThickness, h = p.wallPanelHeight, bottom = p.plinthWallTop + 10, ridge = W / 2;
			for (Side side : { GABLE_0, GABLE_L })
			{
				std::vector<double> s = supports(side);
				s.front() -= oc.h / 2 + t;
				s.back() += oc.h / 2 + t;
				for (size_t i = 0; i + 1 < s.size(); ++i)
				{
					const double y1 = s[i + 1] - (i + 2 < s.size() ? 10 : 0);
					for (double z = bottom; z < vergeLevel(ridge); z += h)
					{
						// the precast wall of the dock side is higher and runs through to the corner
						const double y0 = i > 0 ? s[i] + 10 : z < p.dockWallTop ? hall.wallY0 : s[i];
						if (z + h <= std::min(vergeLevel(y0), vergeLevel(y1)))
						{
							wallBox(Kind::WALL_PANEL, fmt("Sandwich panel %.0fx%.0fx%.0f", t, h, y1 - y0), "Sandwich wall panel, steel faces 0.6 / 0.5 mm, core of rigid foam, horizontal", "Sandwich panel", "wall panel", side, y0, y1, 0, t, z, z + h, hall.storeyGround);
							continue;
						}
						// the panel is cut along the verge: its upper edge is the lower of the roof line and the top of the row
						std::vector<double> ys = { y0, y1 };
						if (ridge > y0 && ridge < y1)
						{
							ys.push_back(ridge);
						}
						for (double level : { z, z + h })
						{
							// where the roof line crosses the level
							const double station = (level - p.eavesHeight - (roof - 20) / ca) / slope;
							for (double y : { station, W - station })
							{
								if (y > y0 && y < y1) ys.push_back(y);
							}
						}
						std::sort(ys.begin(), ys.end());
						std::vector<double> valid;
						double highest = 0;
						for (double y : ys)
						{
							if (vergeLevel(y) >= z - 1e-6)
							{
								valid.push_back(y);
								highest = std::max(highest, vergeLevel(y) - z);
							}
						}
						if (valid.size() < 2 || highest < 50)
						{
							continue;
						}
						Polygon outline = { { valid.front() - y0, 0 }, { valid.back() - y0, 0 } };
						for (auto it = valid.rbegin(); it != valid.rend(); ++it)
						{
							const double top = std::min(vergeLevel(*it), z + h) - z;
							if (top > 1e-6)
							{
								outline.push_back({ *it - y0, top });
							}
						}
						PartDef* part = author.prism(Kind::WALL_PANEL, fmt("Sandwich panel %.0f, cut along the verge", t), "Sandwich wall panel, cut to the slope of the roof", "Sandwich panel", "wall panel", outline, t);
						const Range r = range(side, y0, y1, 0, t);
						// in the coordinates of the prism x runs across the hall, y up, z along the hall
						author.place(part, hall.origin * Frame{ { r.x0, y0, z }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, hall.storeyGround);
					}
				}
			}
		}

		// ---- roof -----------------------------------------------------------------------------------------------------
		Vec3 roofU(int half) const { return half == 0 ? Vec3{ 0, ca, sa } : Vec3{ 0, -ca, sa }; }
		Vec3 roofN(int half) const { return half == 0 ? Vec3{ 0, -sa, ca } : Vec3{ 0, sa, ca }; }
		Vec3 roofPoint(int half, double x, double station, double above) const
		{
			return Vec3{ x, half == 0 ? station : W - station, p.eavesHeight + slope * station } + roofN(half) * above;
		}
		// x along the hall, y up the slope, z square to the roof: for boxes on the roof between x_lo and x_hi
		Frame roofFrame(int half, double x_lo, double x_hi, double station, double above) const
		{
			const Vec3 x = half == 0 ? Vec3{ 1, 0, 0 } : Vec3{ -1, 0, 0 };
			return Frame{ roofPoint(half, half == 0 ? x_lo : x_hi, station, above), x, roofU(half), roofN(half) };
		}

		// cross section of the trapezoidal sheeting, 'width' wide: narrow flanges on the purlins
		Polygon deckProfile(double width) const
		{
			const double pitch = p.deckPitch, d = p.deckDepth, t = p.deckThickness, bottom = 40, web = 60.5;
			std::vector<Pt> line;
			for (double x = 0; x < width; x += pitch)
			{
				for (const Pt& point : { Pt{ 0, 0 }, Pt{ bottom, 0 }, Pt{ bottom + web, d }, Pt{ pitch - web, d } })
				{
					if (x + point.x < width)
					{
						line.push_back({ x + point.x, point.y });
					}
				}
			}
			// the sheet ends on a lower flange where it can
			const Pt last = line.back();
			line.push_back({ width, last.y > 0 && width - last.x < web + 1e-6 ? d - (width - last.x) / web * d : last.y });
			Polygon outline = line;
			for (auto it = line.rbegin(); it != line.rend(); ++it)
			{
				outline.push_back({ it->x, it->y + t });
			}
			return outline;
		}

		// the sheets end at these stations, measured from the outer column row
		std::vector<double> roofZones() const
		{
			return { -oc.h / 2 - p.wallPanelThickness - p.roofOverhang, 4 * p.purlinSpacing, p.span + p.innerPurlinOffset, W / 2 };
		}
		static constexpr double KERB_WALL = 60;		// thickness of the kerb of the rooflights
		struct Rooflight
		{
			int half;
			double x0, x1, s0, s1;
		};
		std::vector<Rooflight> rooflightList() const
		{
			std::vector<Rooflight> list;
			for (int bay = 0; bay < p.numBays; ++bay)
			{
				if (p.hasRooflights(bay))
				{
					for (int half = 0; half < 2; ++half)
					{
						for (double station : p.rooflightStations)
						{
							// between the flanges of the two purlins
							list.push_back({ half, (bay + 0.5) * bs - p.rooflightWidth / 2, (bay + 0.5) * bs + p.rooflightWidth / 2, station + pur.b / 2 / ca, station + p.purlinSpacing - pur.b / 2 / ca });
						}
					}
				}
			}
			return list;
		}
		// Cuts the element where a rooflight is. The kerb stands on the sheeting, the layers above are cut around it
		void cutRooflights(const Element& element, int half, double x0, double x1, double s0, double s1, const std::vector<Rooflight>& lights, double kerb)
		{
			for (const Rooflight& light : lights)
			{
				const double lx0 = light.x0 - kerb, lx1 = light.x1 + kerb, ls0 = light.s0 - kerb * ca, ls1 = light.s1 + kerb * ca;
				if (light.half == half && lx0 < x1 && lx1 > x0 && ls0 < s1 && ls1 > s0)
				{
					author.opening(element, hall.origin * roofFrame(half, lx0, lx1, ls0, roof - 50), lx1 - lx0, (ls1 - ls0) / ca, 500);
				}
			}
		}

		// A layer of the roof covering between two stations. At the ridge the vertical plane through the ridge cuts it, so the two halves of the roof meet
		Element roofLayer(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, int half,
			double x0, double x1, double s0, double s1, double above, double t, bool ridge)
		{
			const Frame frame = hall.origin * roofFrame(half, x0, x1, s0, above);
			if (!ridge)
			{
				return author.place(author.box(kind, fmt("%s %.0fx%.0f", name.c_str(), x1 - x0, (s1 - s0) / ca), description, material, style, x1 - x0, (s1 - s0) / ca, t), frame, hall.storeyRoof);
			}
			// length up the slope at the bottom and at the top of the layer
			const double y0 = (s1 - s0 + above * sa) / ca, y1 = (s1 - s0 + (above + t) * sa) / ca;
			Body solid;
			solid.profile = author.polygon(rect(0, -t, x1 - x0, 0));
			solid.position = Frame{ { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } };	// extruded up the slope
			solid.depth = y1;
			solid.cuts.push_back({ { 0, y0, 0 }, { 0, ca, -sa } });
			PartDef* part = author.part(kind, fmt("%s %.0fx%.0f", name.c_str(), x1 - x0, y1), description, material, style, { solid });
			part->width = t;
			return author.place(part, frame, hall.storeyRoof);
		}

		// Flashing along the verges: an angle of sheet steel over the edge of the roof covering and the top of the gable panels
		void verges()
		{
			const std::vector<double> zones = roofZones();
			const double top = p.deckDepth + p.deckThickness + p.roofInsulation + 2.25, edge = oc.b / 2 + p.wallPanelThickness;
			for (int gable = 0; gable < 2; ++gable)
			{
				for (int half = 0; half < 2; ++half)
				{
					// x of the cross section points away from the hall or into it, as the frame of the part turns out
					const double out = (gable == 0) == (half == 0) ? 1 : -1;
					const Polygon profile = { { out * 2, -150 }, { out * 2, top + 2 }, { -out * 250, top + 2 }, { -out * 250, top }, { 0, top }, { 0, -150 } };
					for (size_t zone = 0; zone + 1 < zones.size(); ++zone)
					{
						// the two pieces at the ridge end a little before it, a ridge cap closes the joint
						const double length = (zones[zone + 1] - zones[zone]) / ca - (zone + 2 == zones.size() ? 10 : 0);
						PartDef* part = author.prism(Kind::FLASHING, fmt("Verge flashing, L = %.0f", length), "Verge flashing, coated sheet steel 2 mm, over the edge of the roof and the top of the gable panels", "Sheet steel", "wall panel dark", profile, length);
						author.place(part, hall.origin * frameZY(roofPoint(half, gable == 0 ? -edge : L + edge, zones[zone], roof), roofU(half), roofN(half)), hall.storeyRoof);
					}
				}
			}
		}

		void roofCovering()
		{
			const double sheet = 4 * p.deckPitch, edge = oc.b / 2 + p.wallPanelThickness, insulation = p.roofInsulation, membrane = 2;
			const double x_start = -edge, x_end = L + edge;
			const std::vector<double> zones = roofZones();
			const std::vector<Rooflight> lights = rooflightList();
			for (int half = 0; half < 2; ++half)
			{
				for (size_t zone = 0; zone + 1 < zones.size(); ++zone)
				{
					const double s0 = zones[zone], s1 = zones[zone + 1], length = (s1 - s0) / ca;
					for (double x = x_start; x < x_end - 1; x += sheet)
					{
						const double width = std::min(sheet, x_end - x);
						Body solid;
						solid.profile = author.polygon(deckProfile(width));
						solid.depth = length;
						PartDef* part = author.part(Kind::ROOF_SHEET, fmt("Trapezoidal sheet %.0f/%.0f/%.2f, %.0fx%.0f", p.deckDepth, p.deckPitch, p.deckThickness, width, length),
							"Trapezoidal steel sheeting, S320GD, galvanised and coated, fixed to every purlin", "Sheet steel", "roof sheet", { solid });
						part->length = length;
						part->width = p.deckThickness;
						// the cross section lies in the plane across the slope: x along the hall, y square to the roof
						const Element element = author.place(part, hall.origin * frameZY(roofPoint(half, half == 0 ? x + width : x, s0, roof), roofU(half), roofN(half)), hall.storeyRoof);
						cutRooflights(element, half, x, x + width, s0, s1, lights, 0);
					}
					for (int bay = 0; bay < p.numBays; ++bay)
					{
						const double x0 = bay == 0 ? x_start : bay * bs, x1 = bay + 1 == p.numBays ? x_end : (bay + 1) * bs;
						const bool ridge = zone + 2 == zones.size();
						const double above = roof + p.deckDepth + p.deckThickness;
						cutRooflights(roofLayer(Kind::INSULATION, fmt("Mineral wool %.0f mm", insulation), "Roof insulation of mineral wool on a vapour barrier, walkable", "Mineral wool", "insulation", half, x0, x1, s0, s1, above, insulation, ridge),
							half, x0, x1, s0, s1, lights, KERB_WALL);
						cutRooflights(roofLayer(Kind::MEMBRANE, "Roof membrane", "Roof membrane, PVC-P 1.8 mm, mechanically fixed", "PVC membrane", "membrane", half, x0, x1, s0, s1, above + insulation, membrane, ridge),
							half, x0, x1, s0, s1, lights, KERB_WALL);
					}
				}
			}
		}

		// Rooflight: an insulated kerb of sheet steel from purlin to purlin, and a dome that opens as a smoke vent
		void rooflights()
		{
			const double wall = KERB_WALL, kerb = 500, w = p.rooflightWidth;
			for (const Rooflight& light : rooflightList())
			{
				const double length = (light.s1 - light.s0) / ca;
				PartDef* kerb_part = author.prism(author.proxy, fmt("Rooflight kerb %.0fx%.0fx%.0f", w, length, kerb), "Kerb of the rooflight, sheet steel 2 mm, insulated, on the sheeting from purlin to purlin. The edges of the sheeting are reinforced as its approval requires",
					"Galvanised steel", "galvanised", rect(-wall, -wall, w + wall, length + wall), kerb, { rect(0, 0, w, length) });
				const double base = p.deckDepth + p.deckThickness;
				const Frame frame = hall.origin * roofFrame(light.half, light.x0, light.x1, light.s0, roof);
				author.place(kerb_part, frame * frameAt(0, 0, base), hall.storeyRoof, "Rooflight kerb");
				// The dome: its cross section is extruded down the slope.
				// x of the frame runs along the hall, y up the slope, z square to the roof: the cross section stands in the x-z plane
				const Polygon section_outline = { { 0, 0 }, { w, 0 }, { w - 250, 300 }, { 250, 300 } };
				PartDef* dome = author.prism(Kind::SKYLIGHT, fmt("Rooflight %.0fx%.0f", w, length), "Rooflight, polycarbonate, opens as a smoke and heat vent", "Polycarbonate", "rooflight", section_outline, length);
				dome->width = w;
				dome->height = length;
				author.place(dome, frame * Frame{ { 0, length, base + kerb }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, hall.storeyRoof);
			}
		}

		// ---- drainage -------------------------------------------------------------------------------------------------
		void drainage()
		{
			const double w = p.gutterWidth, d = p.gutterDepth, t = 3;
			const Polygon profile = { { 0, 0 }, { w, 0 }, { w, d }, { w - t, d }, { w - t, t }, { t, t }, { t, d }, { 0, d } };
			// below the edge of the sheeting at the eaves
			const double top = p.eavesHeight + slope * roofZones().front() + roof / ca - 15;
			for (Side side : { SIDE_A, SIDE_D })
			{
				for (int bay = 0; bay < p.numBays; ++bay)
				{
					PartDef* gutter = author.prism(Kind::GUTTER, fmt("Gutter %.0fx%.0f, L = %.0f", w, d, bs), "Box gutter, galvanised steel 3 mm, on brackets at the eaves", "Galvanised steel", "gutter", profile, bs);
					// the cross section stands across the hall: x outwards, y up, z along the hall
					const Range r = range(side, bay * bs, (bay + 1) * bs, p.wallPanelThickness, p.wallPanelThickness + w);
					const Frame frame = side == SIDE_A ? Frame{ { r.x1, r.y1, top - d }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } } : Frame{ { r.x0, r.y0, top - d }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
					author.place(gutter, hall.origin * frame, hall.storeyRoof);
				}
				// downpipes: down the panels, out around the precast wall, down to the ground
				const double wall_top = side == SIDE_A ? p.dockWallTop : p.plinthWallTop, ground = side == SIDE_A ? p.dockLevel : p.terrainLevel;
				const double out = p.wallGap + p.plinthWallThickness - p.wallPanelThickness - w / 2 + p.downpipe / 2 + 20;
				const double z0 = top - d, z1 = wall_top + 600, z2 = wall_top + 300, z3 = ground + 100;
				const Body pipe = author.tube({ { 0, 0, 0 }, { 0, 0, z1 - z0 }, { 0, out, z2 - z0 }, { 0, out, z3 - z0 } }, p.downpipe / 2);
				PartDef* part = author.part(Kind::PIPE, fmt("Downpipe DN%.0f", p.downpipe), "Rainwater downpipe, galvanised steel", "Galvanised steel", "gutter", { pipe });
				part->length = z0 - z3;
				for (int frame = 0; frame <= p.numBays; frame += 2)
				{
					const Range r = range(side, frame * bs, frame * bs, p.wallPanelThickness + w / 2, p.wallPanelThickness + w / 2);
					// y of the part points outwards
					author.place(part, hall.origin * (side == SIDE_A ? Frame{ { r.x0, r.y0, z0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } } : frameAt(r.x0, r.y0, z0)), hall.storeyRoof);
				}
			}
		}
	};
}

void buildEnvelope(Hall& hall)
{
	Envelope envelope(hall);
	envelope.build();
}
