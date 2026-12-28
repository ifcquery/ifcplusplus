#pragma once

#include "Building.h"

// The building: levels, floor outlines, grid and steel sections, and what the parts of the program share with each other.
// Three wedges of glass split apart like shards. Their sharp edges point to a crossing, their rear sides touch two existing blocks. Glazed bridges cross the
// cracks between them. The core stands in the middle shard and holds all three.
// Coordinates in mm. The tips point to -x, the core and the grid are parallel to the axes. The y axis points to the south-east. MapPosition says where the
// origin is on the map.

enum Level { B2, B1, L1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L12, L13, L14, L15, L16, L17, L18, L19, L20, L21, L22, L23, L24, ROOF, NUM_LEVELS };

constexpr double RAFT_TOP = -8700;		// top of the foundation raft
constexpr double STOREY = 4050;
constexpr double CEILING = 3000;		// underside of the ceiling above the finished floor
constexpr double SPINE = 2700;			// underside of the lower ceiling below the main ducts
constexpr double HIGHEST = 100000;		// upper edge of the glass around the highest roof

inline double floorLevel(int level) { return level > ROOF ? HIGHEST : level == B2 ? -8550 : level == B1 ? -4500 : level == L1 ? 0 : 6000 + STOREY * (level - L2); }
inline double slabTop(int level) { return level == B2 ? RAFT_TOP : floorLevel(level) - BUILD_UP; }
inline double steelTop(int level) { return slabTop(level) - SLAB; }
inline double storeyHeight(int level) { return floorLevel(level + 1) - floorLevel(level); }

// ---- the shards. The first point is the sharp edge. All storeys go up to the flat roof
struct Shard
{
	const char* name;
	Polygon outline;
	int top;				// the floor on its last storey: the terraces of the outer shards, the roof of the middle one
};
inline const Shard NORTH_SHARD = { "North shard", { { -8250, 3960 }, { 31500, -8633 }, { 31500, 3960 } }, L21 };
inline const Shard MIDDLE = { "Middle shard", { { -14500, 18000 }, { 38150, 6000 }, { 38150, 30000 } }, ROOF };
inline const Shard SOUTH_SHARD = { "South shard", { { 0, 31700 }, { 31500, 31700 }, { 31500, 44300 } }, L18 };
constexpr int PLANT = L24;				// the highest storey: sky lounge in front of the core, plant behind it
constexpr double UNIT = 1500;			// width of a facade unit
constexpr double REAR = 31500;			// x of the rear sides of the outer shards and of the rear bridges

// low wings between the outer shards and the existing blocks: outline without the side of the shard, and the level of the roof
constexpr int WING_N_ROOF = L5, WING_S_ROOF = L6;
const Polygon WING_N = { { REAR, -8633 }, { 46036, -8633 - 14536 * 12593 / 39750.0 }, { 49030, -3496 }, { REAR, 600 } };
const Polygon WING_S = { { REAR, 31700 }, { 44500, 31700 }, { 44500, 37600 }, { REAR, 39900 } };

// ---- bridges over the cracks: ranges of x. One girder runs along the middle of each. The hall is between them on the ground floor
constexpr double FRONT_0 = 13500, FRONT_1 = 16500, REAR_0 = 28500, REAR_1 = REAR;
inline double lowerEdge(double x) { return 18000 - (x + 14500) * 12000 / 52650; }		// of the middle shard, at the northern crack
inline double upperEdge(double x) { return 36000 - lowerEdge(x); }

// Floors. The storey above the highest floor of a shard or of a wing is open: its roof is a terrace
inline bool hasNorth(int level) { return level >= L1 && level <= NORTH_SHARD.top; }
inline bool hasSouth(int level) { return level >= L1 && level <= SOUTH_SHARD.top; }
inline bool hasWingN(int level) { return level >= L1 && level < WING_N_ROOF; }
inline bool hasWingS(int level) { return level >= L1 && level < WING_S_ROOF; }

const Core CORE_1 = { 13300, 13100, 31700, 22900, PLANT };
constexpr double LONG_WALL = 600;						// thickness of its walls along x, the others have 400
constexpr double CORE_TOP = 4550, CORE_ROOF = 250;		// height of the walls above their last floor, thickness of the slab on them. It ends below the edge of the roof
const Rect ROOF_HATCH = { 33600, 17200, 34600, 18200 };	// from the plant to the highest roof
const std::vector<Rect> ROOF_DUCTS = { { 33200, 9500, 35200, 11300 }, { 33200, 13850, 35200, 15350 }, { 33200, 24700, 35200, 26500 }, { 33200, 20650, 35200, 22150 } };	// holes in the highest roof: outside and exhaust air of the northern and of the southern unit

// entrances: the hall from the plaza and from the rear, the restaurant from the street, the gallery from the bank of the river. Doors to the terraces
constexpr Pt WING_STAIR = { 43917, -2301.3 };			// doors to the outside stair of the northern wing, on L2 to L4
struct FacadeDoor { int level; Pt at; };
const std::vector<FacadeDoor> FACADE_DOORS = { { L2, WING_STAIR }, { L3, WING_STAIR }, { L4, WING_STAIR }, { L1, { FRONT_0, 9320 } }, { L1, { FRONT_0, 6257 } }, { L1, { FRONT_0, 26578 } }, { L1, { FRONT_0, 29504 } }, { L1, { REAR, 5738 } }, { L1, { REAR, 30092 } }, { L1, { 14950, -3390 } }, { L1, { 42512, -12122 } }, { L1, { 21000, 40100 } },
	{ WING_N_ROOF, { REAR, -2234 } }, { WING_S_ROOF, { REAR, 35234 } }, { NORTH_SHARD.top, { 14900, 11300 } }, { NORTH_SHARD.top, { 29521, 7967 } }, { SOUTH_SHARD.top, { 14900, 24700 } }, { SOUTH_SHARD.top, { 29521, 28033 } } };

// ---- structure. The girders run along y, the secondary beams along x. All beams are 600 mm high, so that the ducts pass all of them at the same height
const PlateGirder GIRDER = { "WB 600x350x12x25", 600, 350, 12, 25 };
const PlateGirder GIRDER_HEAVY = { "WB 600x350x16x25", 600, 350, 16, 25 };
const PlateGirder GIRDER_ROOF = { "WB 600x350x25x40", 600, 350, 25, 40 };		// below the terraces and the plant
const PlateGirder SECONDARY = { "WB 600x200x8x15", 600, 200, 8, 15 };
const PlateGirder COLUMN_BEAM = { "WB 600x200x10x25", 600, 200, 10, 25 };		// the flanges at a column are as thick as its rings
const PlateGirder SECONDARY_HEAVY = { "WB 600x200x12x25", 600, 200, 12, 25 };
const PlateGirder SECONDARY_ROOF = { "WB 600x200x12x40", 600, 200, 12, 40 };
const PlateGirder CANTILEVER = { "WB 600x350x14x25", 600, 350, 14, 25 };
const PlateGirder CANTILEVER_ROOF = { "WB 600x350x20x40", 600, 350, 20, 40 };
// A shard with its wing: the lines of its beams. The secondary beams end at the outline of their shard
struct BeamLine { double y, x0 = -1e6, x1 = 1e6; };		// x0, x1: ends of a line that is only on one side of the core
struct Plate
{
	Polygon outline;
	std::vector<BeamLine> secondaries;
};
std::vector<Plate> plates(int level);
const std::vector<double> GIRDER_LINES = { -7500, 0, 7500, 15000, 22500, 30000, 36000, 37500, 43500, 45000 };
// openings in the webs for the ducts that cross the main ducts: position along the beam
struct DuctOpening { bool along_x; double line, at; };
const std::vector<DuctOpening>& ductOpenings(int level);
const Rect MAIN_STAIR = { 700, 15850, 6800, 20150 };			// opening in the floor of L2

// ---- heights above the finished floor: ceiling, axes of the main ducts and pipes
inline double ceilingHeight(int level) { return level == L1 ? 4500 : CEILING; }
inline double mainHeight(int level) { return level == L1 ? 4800 : level == B1 ? 3450 : level == B2 ? 3050 : 2970; }
inline double trayHeight(int level) { return level == L1 ? 4992 : 3112; }		// of the cable trays from the electrical room, between the main ducts and the beams
constexpr double WEB_OPENING = 350;		// round openings in the webs for the ducts
constexpr double CROSSING = 380;		// of the ducts that cross above the main ducts
constexpr double PLANT_DUCT = 2340;		// axis of the ducts from the air shafts to the air handling units, above the finished floor. One can walk below them
constexpr Pt FIRE_RISER_2 = { 28370, 14000 }, WET_RISER_1 = { 28370, 22050 };		// second riser of the sprinklers in one air shaft, riser of the hose reels in the other one
constexpr double LOBBY_SPRINKLERS = 20600;									// x of their pipe in the lift lobbies
inline double lobbyPipe(int level) { return level == B2 ? 3440 : level == B1 ? 3630 : (level == L1 ? 4500 : SPINE) + 75; }	// its axis above the finished floor
constexpr double PIPE_OUTLET_Y = 18150;										// y of the opening in the wall of the pipe shaft
const std::vector<Vec3> SLAB_HOLES = { { 31800, 15100, 160 }, { 31800, 20900, 160 }, { 32800, 18000, 330 } };	// x, y, diameter: waste water pipes behind the toilets, exhaust air

constexpr double PLANT_X = 23000;			// the plant on the highest floor is behind this line

// ---- plan of the floors for the interior and the building services
// The outer shards are planned with the distance d from their glass wall at the crack, so the southern one is the mirror image of the northern one.
// Between the crack and ZONE lies a lower ceiling with the mains above it, behind it chilled rafts hang up to the slanting glass.
struct Side
{
	bool south;
	double y(double d) const { return south ? 31700 + d : 3960 - d; }
	double d(double y) const { return south ? y - 31700 : 3960 - y; }
	double core(double y) const { return south ? 36000 - y : y; }		// in the middle shard, which is symmetrical
	double out() const { return south ? 1 : -1; }						// direction of y away from the core
	double start() const { return south ? 12750 : 8250; }				// x where the lower ceiling begins behind the sharp edge
	int top() const { return south ? SOUTH_SHARD.top : NORTH_SHARD.top; }			// no storey from here on
	Rect rect(double x0, double x1, double d0, double d1) const { return { x0, std::min(y(d0), y(d1)), x1, std::max(y(d0), y(d1)) }; }
	double supply() const { return south ? 2130 : 710; }				// d of the mains: the ducts come from the core side by side and turn without crossing each other
	double extract() const { return south ? 710 : 2130; }
};
constexpr Side SIDE_N = { false }, SIDE_S = { true };
constexpr double ZONE = 3815, D_TRAY = 1762, D_HEADS = 2072.5, D_CHILLED = 3185, D_RETURN = 3265, D_SPRINKLER = 3410;
constexpr double DUCT_X_1 = 29180, DUCT_X_2 = 30520;		// ducts from the air shafts over the rear bridges, x: the first one goes to d = 710, the second one to d = 2130
constexpr double STAIR_1_DOOR = 17030, STAIR_2_DOOR = 27335, ELECTRICAL_DOOR = 15800;		// middle of the doors in the core: y of the first, x of the others. 3 m between the doors of each vestibule are required
constexpr double STAIR_1_EXIT = 18050;					// wall between the exit of stair 1 and the entrance hall, y
constexpr double HALL_WEST = 11315.5;						// wall between the hall around the core and the office in the sharp end of the middle shard
const Rect VESTIBULE_1 = { HALL_WEST, 13100, 13300, 20800 }, VESTIBULE_2 = { 23650, 22900, 28000, 25100 };		// of the safety stairs
constexpr double WING_AIR = -3920;							// duct in the northern wing, y
constexpr double TIP_AIR = 1600;							// duct in the sharp end of the northern shard, d
constexpr double LOUNGE_AIR = 20250;						// outlet and grille in the sky lounge beside the core, x
constexpr double ROOM_AIR = 9700;							// duct to the room beside the core, y
constexpr double MID_SUPPLY = 17480, MID_EXTRACT = 18700, MID_TRAY = 19130, MID_SPRINKLER = 16880, MID_CHILLED = 17120, MID_RETURN = 17010;	// mains in the sharp end of the middle shard, y
const Rect MID_ZONE = { -3750, 16700, HALL_WEST - 80, 19300 };		// lower ceiling below them
constexpr double HALL_SPRINKLER = 12435, HALL_AIR = 11125, HALL_AIR_S = 25750;		// in the hall beside the core, y (mirrored in the south)
// Air outlets in the ceilings of a storey. line: they hang on the same duct, which runs along y at this x
struct AirOutlet { double x, y; enum Where { SHARD_N, SHARD_S, TIP_N, TIP_S, WING, MIDDLE_LINE, MIDDLE_TIP, HALL_N, HALL_S } where; };
std::vector<AirOutlet> airOutlets(int storey);

// Roofs that are terraces: outline up to the glass of the storeys beside them
struct Terrace { int level; const char* name; Polygon outline; std::vector<bool> glass; };		// glass: at this side of the outline stands a glass wall
const std::vector<Terrace>& terraces();
constexpr double TERRACE_EDGE = 240;		// width of the balustrade with its cover, the pavement is behind it

// ---- basement: one box below the shards and the plaza between them, the sharp edges stand in front of it
const Polygon BASEMENT = { { -1800, 1917 }, { 31500, -8633 }, { 31500, 4500 }, { 38150, 6000 }, { 38150, 30000 }, { 31500, 31700 }, { 31500, 44300 }, { 5400, 33860 }, { 5400, 31700 }, { -9300, 19185 }, { -9300, 16815 }, { -1800, 3960 } };
constexpr double RAFT = 2000, RAFT_DEEP = 2800;		// thickness of the raft, and below the lift pits
constexpr double PILE = 1200, PILE_LENGTH = 18000;	// diameter and length of the bored piles
constexpr double WING_PILE = 900, WING_PILE_LENGTH = 14000;
constexpr double GROUND_SLAB = 300;					// below the wings and the tips, which have no basement
constexpr double BASEMENT_COLUMN = 900;
constexpr double BED = 420;							// height of the beds of the garden
const std::vector<Polygon>& gardenBeds();
constexpr double GARDEN_PATH = 1500;				// garden on the northern shard: width of the paved path along the edge, the beds with deep soil are behind it
constexpr double INSULATION = 120;				// outside of the basement walls
constexpr double GROUND_WATER = -2500;				// assumption: level of the river

// Holes in the slab between the basements for pipes, x, y, diameter: district heating, cold water, sprinklers, waste water from the lifting station
constexpr Vec3 HEATING_STREET = { 16640, 5700, 140 }, HEATING_STREET_RETURN = { 16430, 5700, 140 }, WATER_DOWN = { 33500, 6700, 130 }, SPRINKLERS_UP = { 37150, 23030, 110 }, WASTE_UP = { 37400, 23030, 140 };
const std::vector<Vec3> BASEMENT_HOLES = { HEATING_STREET, HEATING_STREET_RETURN, WATER_DOWN, SPRINKLERS_UP, WASTE_UP };

// ---- map: ETRS89 / UTM zone 33N. The outlines of the neighbours in Site.cpp are given in m from MAP_ORIGIN
struct MapPosition
{
	double easting = 316821.482, northing = 5691358.589, height = 108.0;		// m, of the origin of the building. The height is an assumption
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
// Hole in the roof of the core for the overpressure of a stair or of the fire lift, x and y
const std::vector<Pt> PRESSURE_DUCTS = { { 15075, 17800 }, { 26625, 18200 }, { 20850, 20950 } };		// the third one leads through the wall of the lift
constexpr double PRESSURE_DUCT = 700, LIFT_PRESSURE = 3700;		// width, height of the opening to the lift above the finished floor

struct GlassShards : Building
{
	explicit GlassShards(Author& author);

	std::vector<Pt> piles, wingPiles;
	std::vector<CeilingDevice> devices;
	std::vector<CooledRaft> cooledRafts;
	std::vector<FireWall> fireWalls;
	struct Sprinklers { int level; std::string room; double distance, spacing, area; int heads; Pt at; };		// longest distance of a point of the floor from a sprinkler, and where. Shortest distance between two of them
	std::vector<Sprinklers> sprinklers;						// of each room that needs them
	std::vector<double> daylight = std::vector<double>(NUM_LEVELS, 0);		// m2 of glass between floor and ceiling
	double glass_area = 0, facade_area = 0;					// m2, seen from the outside
	struct { double area = 0, power = 0; int modules = 0; } solar;			// m2, kW
	std::string levelName(int level) const override { return level == B2 ? "B2" : level == B1 ? "B1" : level == ROOF ? "Roof" : "L" + std::to_string(level - L1 + 1); }
	Tube columnSize(const Column& c, int level) const override;
	// storey: outline and holes of the storey above the floor. Points on straight sides are kept: there one facade ends and the next one begins
	std::vector<Polygon> storeyEdges(int level) const;
};

// The longest ways on a floor through its doors, in mm. exits: to a vestibule of a safety stair, on the ground floor to the outside. lift: to the lobby of the fire fighting lift
struct Ways { double exit = 0, lift = 0; Pt exit_from, lift_from; std::vector<std::string> closed; };		// closed: rooms without a way out
Ways longestWays(const GlassShards& t, int level);

void buildStructure(GlassShards& t);
void buildCores(GlassShards& t);
void buildFacade(GlassShards& t);
void buildRoofs(GlassShards& t);
void buildOutsideStair(GlassShards& t);
struct StairGround { Frame base; std::vector<Rect> foundations, stands; };		// what is below the paving, and what goes through it
StairGround outsideStairGround();
class Plants;
void placePlanter(GlassShards& t, Plants& flora, const Frame& at, int variant, bool tree, In where);
void buildSite(GlassShards& t);
void buildFitOut(GlassShards& t);
void buildServices(GlassShards& t);
