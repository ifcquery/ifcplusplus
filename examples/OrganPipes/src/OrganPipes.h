#pragma once

#include "Building.h"

// The building: levels, pipes, floor outlines, cores and columns, and what the parts of the program share with each other.
// Seventeen round pipes of glass stand close together like the pipes of an organ. They form a court that opens to a crossing, and step down to two existing blocks.
// The highest pipe holds the main core, two others hold a smaller core each. The floors are flat slabs on round columns.
// Coordinates in mm. The crossing is at -x, the y axis points to the south-east. MapPosition says where the origin is on the map.

enum Level { B1, L1, L2, L3, L4, L5, L6, L20 = L1 + 19, L21, L22, L23, L24, ROOF, NUM_LEVELS };

constexpr double STOREY = 4050;
constexpr double PLATE = 280;			// thickness of the flat slabs
constexpr double GROUND_PLATE = 400;	// of the slab above the basement and below the ground floor
constexpr double HIGHEST = 100000;		// upper edge of the glass around the highest roof
constexpr double RAFT_TOP = -5250;		// top of the foundation raft
constexpr int PLANT = L24;				// the highest storey, only for machines
constexpr int LOUNGE = L23;

inline double floorLevel(int level) { return level > ROOF ? HIGHEST : level == B1 ? -5100 : level == L1 ? 0 : 6000 + STOREY * (level - L2); }
inline double slabTop(int level) { return floorLevel(level) - BUILD_UP; }
inline double storeyHeight(int level) { return floorLevel(level + 1) - floorLevel(level); }
inline double plateBelow(int level) { return level == L1 ? GROUND_PLATE : PLATE; }		// thickness of the slab that carries this floor
inline double clearHeight(int level) { return storeyHeight(level) - BUILD_UP - plateBelow(level + 1); }		// from the finished floor to the slab above

// ---- the pipes: centre and radius in mm, number of storeys
struct Pipe { const char* name; double x, y, r; int storeys; int roof() const { return L1 + storeys; } };
enum PipeName { P0, P1, P2, P3, P4, N1, N2, N3, S1, S2, S3, E1, E2, E3, F1, F2, F3, NUM_PIPES };
const Pipe PIPES[NUM_PIPES] = {
	{ "P0", 32800, 17000, 7600, 24 }, { "P1", 27400, 25200, 5200, 23 }, { "P2", 27400, 8800, 5200, 21 }, { "P3", 38000, 11400, 5000, 22 }, { "P4", 37600, 20800, 4600, 19 },		// back of the court
	{ "N1", 22500, 2800, 6200, 20 }, { "N2", 13600, 800, 4900, 16 }, { "N3", 5400, 4000, 4800, 10 },			// northern arm
	{ "S1", 22500, 31200, 6200, 18 }, { "S2", 13600, 33200, 4900, 13 }, { "S3", 5400, 30000, 4800, 8 },		// southern arm
	{ "E1", 30600, 0, 5200, 14 }, { "E2", 37200, -4200, 4900, 8 }, { "E3", 43000, -7400, 5800, 4 },			// down to the block at the Ranstaedter Steinweg
	{ "F1", 30200, 34800, 5000, 12 }, { "F2", 36200, 34400, 4800, 8 }, { "F3", 40300, 33000, 5600, 5 } };		// down to the block at the Goerdelerring
inline bool exists(int pipe, int level) { return level >= L1 && level <= PIPES[pipe].storeys; }
constexpr double UNIT = 1500;			// width of a facade unit
constexpr double FILLET = 600;			// radius of the curve between two pipes

// End walls of the existing blocks. The pipes beside them end flat, with a joint of 70 mm
struct Neighbour { Pt street, yard; double height; int pipe; };
const Neighbour NEIGHBOURS_AT[2] = { { { 46098.8, -13257.5 }, { 49087.9, -3513.5 }, 17000, E3 }, { { 44736, 37707 }, { 44331, 22946 }, 22000, F3 } };
constexpr double NEIGHBOUR_JOINT = 70;
bool atNeighbour(const Pt& a, const Pt& b);		// side of an outline that stands against one of them

// Distance from the outline of a storey in mm, negative inside
double distanceTo(int level, double x, double y);
// Distance of a point from the sides of a polygon in mm, negative outside
double behind(const Polygon& p, double x, double y);
// Outline of a storey, counter clockwise: the corners are the facade posts. They have the same places on all storeys
const Polygon& outline(int level);
// Corners of the outline where two pipes meet: the outline goes around the pipe b from the first one to the second one
std::pair<size_t, size_t> neck(int level, int a, int b);

// Roof of the pipes that end at this level. The first points belong to its free edge, the others to the glass of the storey beside it
struct Terrace { int level; std::vector<int> pipes; Polygon outline; size_t free_edges; };
const std::vector<Terrace>& terraces();

// ---- cores
struct CoreBlock { std::vector<Rect> rects; int top; };		// top: its last storey
const Rect MAIN_WINGS = { 27075, 13600, 38925, 20400 }, MAIN_MIDDLE = { 30075, 11850, 35925, 13600 };
const Rect NORTH_CORE = { 18365, -900, 26635, 5300 }, SOUTH_CORE = { 18365, 28700, 26635, 34900 };
const std::vector<CoreBlock> CORES = { { { MAIN_WINGS, MAIN_MIDDLE }, L24 }, { { NORTH_CORE }, L20 }, { { SOUTH_CORE }, L1 + 17 } };
std::vector<Rect> coresAt(int level);			// that pass through this storey and the slab below it
constexpr int LOW_LIFTS = L20;					// the lifts at the northern lobby of the main core end here
const Rect VESTIBULE_1 = { 27075, 20400, 31200, 22000 }, VESTIBULE_2 = { 33700, 20400, 37700, 22000 };		// of the safety stairs in the main core, middle of the walls
const Rect NORTH_LOBBY = { 30075, 9600, 35925, 11850 };			// in front of the lower lifts
const Rect TOILETS = { 35925, 8700, 41200, 13600 };				// in the pipe P3
constexpr int TOILETS_TOP = L22;
const Rect ROOF_HATCH = { 33000, 21800, 34000, 22800 };			// from the plant to the highest roof
inline double mirroredY(bool south, double y) { return south ? 34000 - y : y; }		// the southern arm mirrors the northern one

// ---- basement, below the inner pipes
const Polygon BASEMENT = { { 17400, -880 }, { 19400, -2200 }, { 26400, -2300 }, { 30600, -4600 }, { 35000, -2400 }, { 31500, 5200 }, { 32000, 9900 }, { 33300, 10000 }, { 34300, 9000 }, { 37600, 7000 }, { 39500, 7200 }, { 42200, 9800 }, { 42200, 13000 }, { 39900, 16800 }, { 41600, 20100 },
	{ 40000, 23900 }, { 37000, 24800 }, { 36200, 24000 }, { 33200, 24000 }, { 32100, 24600 }, { 31200, 28200 }, { 29300, 29600 }, { 34600, 32400 }, { 34600, 37200 }, { 30200, 39400 }, { 26600, 37600 }, { 25600, 36350 }, { 19400, 36200 }, { 17400, 34880 }, { 17400, 28500 }, { 22600, 25100 }, { 26000, 19800 }, { 26000, 14200 }, { 22600, 8900 }, { 17400, 5400 } };
constexpr double BASEMENT_WALL = 500, INSULATION = 120;
constexpr double RAFT = 2000, RAFT_DEEP = 2800;		// thickness of the raft, and below the lift pits
constexpr double PILE = 1200, PILE_LENGTH = 20000, OUTER_PILE = 1200, OUTER_PILE_LENGTH = 20000;
constexpr double GROUND_WATER = -2500;				// assumption: level of the river

// ---- court
constexpr Pt COURT_BED = { 16200, 17000 };
constexpr double COURT_BED_RADIUS = 3400;

// ---- map: ETRS89 / UTM zone 33N. The outlines of the neighbours in Riverside.cpp are given in m from MAP_ORIGIN
struct MapPosition
{
	double easting = 316821.482, northing = 5691358.589, height = 108.0;		// m, of the origin of the building. The height is an assumption
	double angle = 213;														// degrees, from the east to the x axis
};
const MapPosition MAP_POSITION;
const Pt MAP_ORIGIN = { 316764.8, 5691322.0 };
Pt fromMap(double east, double north);		// m from MAP_ORIGIN to the coordinates of the building

struct FacadeDoor { int level; Pt at; };		// a point near the middle of a facade unit

struct OrganPipes : Building
{
	explicit OrganPipes(Author& author);

	std::vector<int> column_pipe;		// of each column: the pipe it belongs to
	std::vector<FacadeDoor> facade_doors;
	std::vector<Pt> piles, outer_piles;
	double glass_area = 0, facade_area = 0;		// m2
	std::vector<double> daylight = std::vector<double>(NUM_LEVELS, 0);		// m2 of glass between floor and ceiling
	std::string levelName(int level) const override { return level == B1 ? "B1" : level == ROOF ? "Roof" : "L" + std::to_string(level); }
	Tube columnSize(const Column& c, int level) const override;
	bool isDoor(int level, const Pt& p, const Pt& q) const;		// is there a door in this facade unit?
};

struct Ways { double exit = 0, lift = 0; Pt exit_from, lift_from; std::vector<std::string> closed; };		// longest ways in mm. closed: rooms without a way out
Ways longestWays(const OrganPipes& t, int level);

void buildStructure(OrganPipes& t);
void buildCores(OrganPipes& t);
void buildFacade(OrganPipes& t);
void buildRoofs(OrganPipes& t);
void buildFitOut(OrganPipes& t);
void buildSite(OrganPipes& t);
