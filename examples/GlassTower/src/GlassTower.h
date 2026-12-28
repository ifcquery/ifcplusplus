#pragma once

#include <array>

#include "Building.h"

// The building: levels, floor outlines, grid and steel sections, and what the parts of the program share with each other.
// Two glass prisms with folded facades stand on both sides of a narrow gap, a glazed bridge connects them on every floor.
// Coordinates in mm. The x axis runs parallel to the gap. The high prism stands at y < 25100, the low one at y > 28100.
// The y axis points to the south-east. MapPosition says where the origin is on the map.

enum Level { B2, B1, L1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L12, L13, L14, L15, L16, L17, L18, L19, L20, PLANT, NUM_LEVELS };

constexpr double RAFT_TOP = -8700;		// top of the foundation raft
constexpr double STOREY = 4050;
constexpr double CEILING = 3000;		// underside of the ceiling above the finished floor
constexpr double SPINE = 2700;			// underside of the lower ceiling below the main ducts

inline double floorLevel(int level) { return level == B2 ? -8550 : level == B1 ? -4500 : level == L1 ? 0 : 6000 + STOREY * (level - L2); }
inline double slabTop(int level) { return level == B2 ? RAFT_TOP : floorLevel(level) - BUILD_UP; }
inline double steelTop(int level) { return slabTop(level) - SLAB; }
inline double storeyHeight(int level) { return floorLevel(level + 1) - floorLevel(level); }

// ---- outlines. The edges are multiples of the facade unit of 1500 mm
constexpr double UNIT = 1500;
constexpr double GAP_0 = 25100, GAP_1 = 28100;			// y of the glass on both sides of the gap
constexpr double BRIDGE_0 = 12750, BRIDGE_1 = 32250;	// x of the glass of the bridge
const Polygon HIGH_PRISM = { { 43095.3, 17515.6 }, { 38250, GAP_0 }, { 6750, GAP_0 }, { 5761.3, 10132.6 }, { 11250, 3000 }, { 35250, 3000 } };
const Polygon LOW_PRISM = { { 36750, GAP_1 }, { 38041.1, 41538.1 }, { 32941.2, 48953.8 }, { 8855.1, 33718.6 }, { 6750, GAP_1 } };

// ---- crowns: planes of the outer glass
constexpr double TOP = 100000;			// highest point of the building
inline double highRoof(double x) { return TOP - 0.40 * (x - HIGH_PRISM[3].x); }
inline double lowRoof(double y) { return 75400 + 0.65 * (y - GAP_1); }

const Core CORE_1 = { 13300, 13300, 31700, 22700, PLANT };
const Core CORE_2 = { 25950, 29700, 32250, 36300, L18 };		// the two lifts to the winter garden
constexpr double CORE_TOP = 4500, CORE_TOP_2 = 4750;			// height of the walls above their last floor
constexpr double CORE_ROOF = 250, CORE_ROOF_2 = 200;				// thickness of the slabs on them

// ---- structure. The girders run along y, the secondary beams along x. All beams are 600 mm high, so that the ducts pass all of them at the same height
const PlateGirder GIRDER = { "WB 600x350x12x25", 600, 350, 12, 25 };
const PlateGirder GIRDER_HEAVY = { "WB 600x350x16x25", 600, 350, 16, 25 };
const PlateGirder GIRDER_CROWN = { "WB 600x350x25x40", 600, 350, 25, 40 };		// below the winter garden and the plant
const PlateGirder SECONDARY = { "WB 600x200x8x15", 600, 200, 8, 15 };
const PlateGirder COLUMN_BEAM = { "WB 600x200x10x25", 600, 200, 10, 25 };		// the flanges at a column are as thick as its rings
const PlateGirder SECONDARY_HEAVY = { "WB 600x200x12x25", 600, 200, 12, 25 };
const PlateGirder SECONDARY_CROWN = { "WB 600x200x12x40", 600, 200, 12, 40 };
const PlateGirder CANTILEVER = { "WB 600x350x14x25", 600, 350, 14, 25 };
const PlateGirder CANTILEVER_CROWN = { "WB 600x350x20x40", 600, 350, 20, 40 };
const std::vector<double> GIRDER_LINES = { 9000, 13500, 22500, 31500, 36000, 37500 };
const std::vector<double> CROWN_BRACKETS = { 18000, 27000 };		// between the girders, from the core to the edge of the floor PLANT, below the facade of the crown
const std::vector<double> SECONDARY_LINES = { 4500, 7500, 10500, 13500, 16500, 19500, 22500, 24000, 26550, 29100, 32100, 35100, 38100, 41100, 44100, 47100 };
const Rect MAIN_STAIR = { 13900, 4600, 22100, 7400 };		// opening in the floor of L2, between two columns and two secondary beams

// round openings in the webs for the ducts: x of those in the high prism that run along y, y of those in the low prism that run along x
constexpr double WEB_OPENING = 350;
const std::vector<double> DUCT_LINES = { 7500, 10500, 16500, 19500, 25500, 28500, 34500 };
const std::vector<double> LOW_DUCT_LINES = { 30600, 33600, 36600, 39600, 42600 };
constexpr double EAST_ROW = 37700;		// east of x = 26000 instead of 36600: there core 2 is too close for an opening in the girder
// heights above the finished floor: ceiling, axes of the main ducts and pipes
inline double ceilingHeight(int level) { return level == L1 ? 4500 : CEILING; }
inline double mainHeight(int level) { return level == L1 ? 4800 : level == B1 ? 3450 : level == B2 ? 3050 : 2970; }
constexpr double CROSSING = 380;		// of the ducts that cross above the main ducts
// The lower ceiling south of core 1 begins at y = LOW_ZONE. Axes of the mains above it, y. They pass beside the columns of the axis 2
constexpr double LOW_ZONE = 9800;
constexpr double Y_TRAY = 9975, Y_SPRINKLER = 10940, Y_CHILLED = 11070, Y_CHILLED_RETURN = 11180, Y_SUPPLY = 11500;
inline double extractLine(int level) { return level == L1 ? 12200 : 12260; }
constexpr double STAIR_SPRINKLERS = 3900;		// y of the sprinklers between the main stair and the glass
inline double headLine(int level) { return level == L1 ? 11850 : 11880; }		// sprinkler heads between the main ducts
// Axes of the mains in the low prism, x
constexpr double X_TRUNK_SUPPLY = 23550, X_TRUNK_EXTRACT = 24150, X_TRUNK_CHILLED = 24520, X_TRUNK_RETURN = 24640, X_TRUNK_SPRINKLER = 24950, X_TRUNK_TRAY = 25500;
constexpr double EAST_DUCT = 34500;		// duct along y east of core 2, x
// Ducts to the shared rooms beside the hall, x
constexpr double ROOM_SUPPLY = 38600, ROOM_EXTRACT = 37150;
constexpr double DUCT_OUTLET_SUPPLY = 29200, DUCT_OUTLET_EXTRACT = 30500;	// x of the openings in the walls of the air shafts
constexpr double PLANT_SUPPLY[] = { 900, 2980 }, PLANT_EXTRACT[] = { 2100, 3870 };		// axes of the ducts from the southern and from the northern air shaft to the air handling units, above the floor PLANT
constexpr Pt FIRE_RISER_2 = { 28370, 14000 }, WET_RISER_1 = { 28370, 22050 }, WET_RISER_2 = { 31720, 33420 };		// second riser of the sprinklers in the southern air shaft, risers of the hose reels in the northern air shaft and in core 2
constexpr double LOBBY_SPRINKLERS = 20600;									// x of their pipe in the lift lobbies
inline double lobbyPipe(int level) { return level == B2 ? 3430 : level == B1 ? 3630 : (level == L1 ? 4500 : SPINE) + 75; }	// its axis above the finished floor
constexpr double PIPE_OUTLET_Y = 18150;										// y of the opening in the wall of the pipe shaft
const std::vector<Vec3> SLAB_HOLES = { { 31800, 15100, 160 }, { 31800, 20900, 160 }, { 32800, 18000, 330 } };	// x, y, diameter: waste water pipes behind the toilets, exhaust air

// ---- facade
const Pt FACADE_DOORS[] = { { 28500, 3000 }, { 20898, 41336 }, { 34500, 28100 }, { 6008, 13875 } };		// middle of the doors besides those at both ends of the hall: cafe at the street, gallery at the river, deliveries, exit of stair 1
// steel of the crowns
struct CrownPost { const char* name; double depth, width, thickness; };
const CrownPost CROWN_POSTS[] = { { "Facade post RHS 200x100x8", 200, 100, 8 }, { "Facade post RHS 300x150x10", 300, 150, 10 }, { "Facade post RHS 400x200x12.5", 400, 200, 12.5 } };		// up to 6 m, up to 11 m, higher
constexpr double CROWN_TUBE = 323.9, CROWN_TUBE_WALL = 12.5;		// columns
constexpr double CROWN_CORNER = 406.4, CROWN_CORNER_WALL = 16;		// posts behind the corners
const PlateGirder CROWN_PRIMARY = { "HEB 300", 300, 300, 11, 19 };
const PlateGirder CROWN_PURLIN = { "IPE 300", 300, 150, 7.1, 10.7 };

// ---- basement
constexpr double RAFT = 2000, RAFT_DEEP = 2800;		// thickness of the raft, and below the lift pits
constexpr double PILE = 1200, PILE_LENGTH = 18000;	// diameter and length of the bored piles
constexpr double BASEMENT_COLUMN = 900;
constexpr double INSULATION = 120;				// outside of the basement walls
constexpr double GROUND_WATER = -2500;				// assumption: level of the river

// Holes in the slab between the basements for pipes, x, y, diameter: heating from the street, cold water, sprinklers, waste water from the lifting station
constexpr Vec3 HEATING_STREET = { 12930, 5700, 140 }, HEATING_STREET_RETURN = { 12720, 5700, 140 }, WATER_DOWN = { 33500, 6500, 130 }, SPRINKLERS_UP = { 37150, 23030, 110 }, WASTE_UP = { 37400, 23030, 140 };
const std::vector<Vec3> BASEMENT_HOLES = { HEATING_STREET, HEATING_STREET_RETURN, WATER_DOWN, SPRINKLERS_UP, WASTE_UP };

// ---- winter garden
constexpr Pt GARDEN_DUCT = { 30500, 35400 };								// duct in the shaft of core 2
constexpr double GARDEN_OUTLET = 3100;								// height of its outlet
constexpr double GARDEN_PIPES[] = { 35020, 34900 };						// flow and return, y
constexpr double GARDEN_PATH = 2500;	// width of the paved path along the glass, the beds with deep soil are behind it

// ---- map: ETRS89 / UTM zone 33N. The outlines of the neighbours in Site.cpp are given in m from MAP_ORIGIN
struct MapPosition
{
	double easting = 316829.775, northing = 5691370.055, height = 108.0;		// m, of the origin of the building. The height is an assumption
	double angle = 213;														// degrees, from the east to the x axis
};
const MapPosition MAP_POSITION;
const Pt MAP_ORIGIN = { 316764.8, 5691322.0 };
Pt fromMap(double east, double north);		// m from MAP_ORIGIN to the coordinates of the building
Pt toMap(double x, double y);				// to m from MAP_ORIGIN

// ---- what the interior and the building services share
// Outlet, grille, sprinkler or lamp in a ceiling, z: height of the ceiling above the finished floor
enum class InCeiling { SPRINKLER, SUPPLY, EXTRACT, LIGHT };		// LIGHT: panel below a raft
struct CeilingDevice { int level; InCeiling type; double x, y, z, angle = 0; };
// Chilled ceiling raft: pieces around the columns, in the coordinates of the building
struct CooledRaft { int level; double x, y; std::vector<Polygon> pieces; };
// Wall that goes up to the floor above. Where ducts and pipes go through, it gets openings. frame: at the start of the wall on the finished floor
struct FireWall { int level; Element element; Frame frame; double length, thickness, bottom; };
// Hole in the core below the crown for the overpressure of a stair or of the fire lift, x and y
const std::vector<Pt> PRESSURE_DUCTS = { { 15075, 17800 }, { 26625, 18200 }, { 17900, 21000 } };
constexpr double PRESSURE_DUCT = 700;

// Spans of a crown, for its design. In mm and m2
struct CrownData
{
	std::string name;
	double slope = 0, glass = 0, pane = 0, purlin = 0, primary = 0, strip = 0, column = 0, area = 0;		// degrees, thickness, longest pane, spans, width carried by a primary beam, longest column, largest area on a column
	double post[3] = { 0, 0, 0 }, corner = 0;		// longest facade post of each size, longest corner post
};

struct GlassTower : Building
{
	explicit GlassTower(Author& author);

	bool twin(int level) const { return level <= L18; }		// both prisms
	std::vector<Pt> piles;
	std::vector<CrownData> crowns;
	std::vector<CeilingDevice> devices;
	std::vector<CooledRaft> cooledRafts;
	std::vector<FireWall> fireWalls;
	struct Heater { Element element; size_t edge; double from, to; };
	struct Sprinklers { int level; std::string room; double distance, spacing, area; int heads; Pt at; };		// longest distance of a point of the floor from a sprinkler, and where. Shortest distance between two of them
	std::vector<Sprinklers> sprinklers;						// of each room that needs them
	std::vector<Heater> heaters;							// at the glass of the winter garden, along the edges of the low prism
	std::vector<double> daylight = std::vector<double>(NUM_LEVELS, 0);		// m2 of glass between floor and ceiling
	struct { double area = 0, power = 0; int modules = 0; } solar;			// m2, kW
	std::string levelName(int level) const override { return level == B2 ? "B2" : level == B1 ? "B1" : "L" + std::to_string(level - L1 + 1); }
	Tube columnSize(const Column& c, int level) const override;
};

// The longest ways on a floor through its doors, in mm. exits: to a vestibule of a safety stair, on the ground floor to the outside. lift: to the lobby of the fire fighting lift
struct Ways { double exit = 0, lift = 0; Pt exit_from, lift_from; std::vector<std::string> closed; };		// closed: rooms without a way out
Ways longestWays(const GlassTower& t, int level);

void buildStructure(GlassTower& t);
void buildCores(GlassTower& t);
void buildFacade(GlassTower& t);
void buildCrowns(GlassTower& t);
void buildSite(GlassTower& t);
void buildFitOut(GlassTower& t);
void buildServices(GlassTower& t);
