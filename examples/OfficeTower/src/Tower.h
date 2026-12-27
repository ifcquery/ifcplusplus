#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include <ifcpp/authoring/Author.h>

using namespace ifcpp;

std::string fmt(const char* format, ...);

// Random numbers that are the same on all platforms
struct Random
{
	unsigned long long state;
	explicit Random(unsigned long long seed) : state(seed * 2654435761ULL + 88172645463325252ULL) {}
	double next()	// 0 .. 1
	{
		state ^= state << 13;
		state ^= state >> 7;
		state ^= state << 17;
		return static_cast<double>(state % 1000003ULL) / 1000003.0;
	}
	double between(double a, double b) { return a + (b - a) * next(); }
	int below(int n) { return static_cast<int>(next() * n) % n; }
};

// The building: levels, floor outlines, grid and steel sections, and what the parts of the program share with each other.
// Coordinates in mm: x along the entrance facade (south), y along the west facade, the south-west corner of the tower is the origin.

enum Level { B1, L1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L12, ROOF, NUM_LEVELS };

constexpr double RAFT_TOP = -4650;		// top of the foundation raft
constexpr double BUILD_UP = 150;		// raised floor: from the structural slab to the finished floor
constexpr double SLAB = 150;			// composite slab: 60 mm steel deck and 90 mm concrete above it
constexpr double DECK = 60;
constexpr double SLAB_EDGE = 240;		// distance of the slab edge from the plane of the glass
constexpr double BEAM_TIP = 350;		// distance of the cantilever tips from the plane of the glass, the edge beam is in between
constexpr double CEILING = 3000;		// underside of the ceiling above the finished floor
constexpr double SPINE = 2700;			// underside of the lower ceiling below the main ducts
constexpr double SOFFIT_DEPTH = 1000;	// underside of the cantilevering storeys below their finished floor
constexpr double SETBACK_X = 24000, SETBACK_Y = 28500;	// L8 and L9 stand back behind this corner. The roof garden goes on below the storeys above them
constexpr double GARDEN = 300;			// surface of the roof garden above the finished floor of L8
constexpr double GARDEN_CORE = 3400;	// height of the walls of core 2 above the roof garden

inline double floorLevel(int level)
{
	static const double table[NUM_LEVELS] = { -4500, 0, 5600, 10400, 14450, 18500, 22550, 26600, 30650, 34700, 38750, 42800, 46850, 50900 };
	return table[level];
}
inline double slabTop(int level) { return level == B1 ? RAFT_TOP : floorLevel(level) - BUILD_UP; }
inline double steelTop(int level) { return slabTop(level) - SLAB; }
inline double storeyHeight(int level) { return floorLevel(level + 1) - floorLevel(level); }

// Welded I section
struct PlateGirder
{
	const char* name;
	double h, b, tw, tf;
	double area() const { return 2 * b * tf + (h - 2 * tf) * tw; }
	double Iy() const { return (b * h * h * h - (b - tw) * std::pow(h - 2 * tf, 3)) / 12; }
	double Wply() const { return b * tf * (h - tf) + tw * std::pow(h - 2 * tf, 2) / 4; }
};
const PlateGirder GIRDER = { "WB 600x350x12x25", 600, 350, 12, 25 };				// on the y axes, between the columns
const PlateGirder GIRDER_HEAVY = { "WB 600x350x16x25", 600, 350, 16, 25 };		// cantilevers on the y axes, the first axis that carries the boxes, and the floor of the conference centre
const PlateGirder GIRDER_GARDEN = { "WB 600x350x25x40", 600, 350, 25, 40 };	// below the roof garden, and behind the overhang
const PlateGirder COLUMN_BEAM = { "WB 600x200x10x25", 600, 200, 10, 25 };		// on the x axes of the columns
const PlateGirder COLUMN_BEAM_HEAVY = { "WB 600x350x14x25", 600, 350, 14, 25 };	// carries the boxes that stand out, and the trusses
const PlateGirder SECONDARY = { "WB 500x200x10x16", 500, 200, 10, 16 };
const PlateGirder SECONDARY_HEAVY = { "WB 500x300x14x30", 500, 300, 14, 30 };
const PlateGirder COLUMN_BEAM_GARDEN = { "WB 600x200x14x40", 600, 200, 14, 40 };		// below the roof garden, narrow enough for the corners of core 2
const PlateGirder SECONDARY_GARDEN = { "WB 500x200x14x35", 500, 200, 14, 35 };
constexpr double TIE_RODS[] = { 6000, 12000, 18000 };		// x of the tie rods of the canopy
constexpr double WEB_OPENING = 350, WEB_OPENING_SECONDARY = 280;	// round openings for the ducts

struct Column
{
	std::string axis;
	double x, y;
	int from, to;		// stands on the floor 'from' and carries the floor 'to'
	bool wing = false;
	bool post = false;	// the post at the tip of the trusses
};
struct Tube { double diameter, thickness; };

// Beams of the floors, for the structural design
enum class BeamEnd { TIP, COLUMN, GIRDER, WALL };
struct FrameBeam
{
	int level;
	bool along_x;
	double line, from, to;		// from and to: faces of the supports
	BeamEnd start, end;
	const PlateGirder* section;
};
// end plates of the diagonals of the truss
constexpr int TRUSS_BOLTS = 4;
constexpr double TRUSS_BOLT = 36, TRUSS_PLATE = 450;		// height of the plate, the bolts are above and below the tube

struct Core
{
	double x0, y0, x1, y1;
	int top;
};
const Core CORE_1 = { 13300, 13300, 31700, 22700, ROOF };
const Core CORE_2 = { 13350, 40350, 19650, 46950, L8 };

// Floating ceiling panel. Every second one in a row carries the sprinkler and the air outlet, the others the light
struct Raft
{
	int level;
	double x, y;
	bool devices;
	double air;			// distance of the air outlet from the centre along y, 0: none
	double half = 1425;	// half of its length along y
};
// Hole in a ceiling panel below the main ducts
struct CeilingHole
{
	int level;
	double x, y;
	bool grille;		// for the extract air, otherwise for a sprinkler
};
struct SanitaryDevice
{
	int level;
	double x, y;
	Element element;
	double spread = 0;	// wash table with two basins: their distance from the middle
};
// Photovoltaics in the facades
struct SolarFacade
{
	double area = 0, facade = 0, power = 0, window_area = 0;		// m2 of modules, m2 of the facades in the south, east and west, kW, m2 of the modules in place of windows
	int modules = 0, windows = 0;
};
struct RoomArea
{
	int level, space;
	Region region;
};

struct Tower
{
	explicit Tower(Author& author);

	Author& a;
	std::array<int, NUM_LEVELS> storey{};
	std::array<Polygon, NUM_LEVELS> glass;		// outline of the storey, plane of the glass, counter clockwise
	std::array<Polygon, NUM_LEVELS> slab;		// outline of the floor: covers this storey and the one below
	std::vector<Column> columns;
	std::vector<FrameBeam> beams;
	std::vector<RoomArea> rooms;
	std::vector<Raft> rafts;
	std::vector<CeilingHole> ceilingHoles;
	std::vector<SanitaryDevice> sanitary;
	SolarFacade solar;
	std::array<double, NUM_LEVELS> daylight{};	// m2 of the windows of each storey
	std::array<int, NUM_LEVELS> workplaces{}, toilets{};
	std::map<std::pair<Flow, int>, int> systems;

	int where(int level, double x, double y) const;		// the room at this point, or the storey if there is none
	int levelAt(int level, double z) const;				// 'level' if the height belongs to it, otherwise the level at this height
	int system(Flow flow, int level);					// the services of one floor. ROOF: the central part with the vertical mains
	Polygon interior(int level, double distance) const;	// outline of the storey, 'distance' behind the glass
	bool hasWing(int level) const { return level <= L7; }
	bool setBack(int level) const { return level == L8 || level == L9; }
	Tube columnSize(const Column& c, int level) const;	// of the storey that begins at 'level'
	// y of the south facade at x
	double southEdge(int level, double x) const;
};

// Openings for the ducts in the webs of the beams: x positions of the ducts that run from south to north, y positions of those in the wing
const std::vector<double> DUCT_LINES = { 750, 6750, 9750, 15750, 18750, 24750, 27750, 33750, 36750, 42750 };
const std::vector<double> WING_DUCT_LINES = { 39000, 42000, 45000, 48000, 51000, 54000, 57000 };

// Heights above the finished floor: ceiling, axes of the main ducts and pipes, and of the ducts that cross above the main ducts
inline double ceilingHeight(int level) { return level == L1 ? 4200 : CEILING; }
inline double mainHeight(int level) { return level == L1 ? 4450 : level == B1 ? 3300 : 2970; }
// Lines of the mains south of the core, y. The mains north of it are mirrored
constexpr double Y_TRAY = 10150, Y_SPRINKLER = 10620, Y_CHILLED = 10900, Y_CHILLED_RETURN = 11050, Y_SUPPLY = 11450, Y_EXTRACT = 12260;
inline double mirrored(bool north, double y) { return north ? 36000 - y : y; }
constexpr double X_CHILLED = 32100, X_CHILLED_RETURN = 32250, X_SPRINKLER = 32450, X_EXHAUST = 32800, X_COLD_WATER = 31722;	// pipes above the toilets
constexpr double CROSSING = 380;
constexpr double DUCT_OUTLET_SUPPLY = 29200, DUCT_OUTLET_EXTRACT = 30500;	// x of the openings in the walls of the air shafts
constexpr double PIPE_OUTLET_Y = 18150;										// y of the opening in the wall of the pipe shaft
const std::vector<Vec3> SLAB_HOLES = { { 31800, 15100, 160 }, { 31800, 20900, 160 }, { 32800, 18000, 330 } };	// x, y, diameter: waste water pipes behind the toilets, exhaust air
constexpr double PIPE_CAVITY = 100, INSTALLATION_WALL = 140;				// low walls in front of the pipes for the wash tables and urinals: cavity, and the front of the wall
constexpr double Y_PIPES_WOMEN = 13480, Y_PIPES_MEN = 19300, Y_PIPES_URINALS = 22525;	// in these walls
const std::vector<double> EXHAUST_VALVES = { 14300, 15600, 20900, 22100 };	// y, in the ceilings of the toilets
std::vector<Rect> trussSlots(int level);		// where the gusset plates of the trusses go through the floor

// ---- parts that are used in several places -------------------------------------------------------------------------
enum class DoorType { STEEL, TIMBER, TIMBER_DOUBLE, GLASS, GLASS_DOUBLE };
// Door in a solid wall, with its opening. 'at': on the floor in the middle of the door, x along the wall, y through the wall
Element placeDoor(Tower& t, const Element& wall, double wall_thickness, const Frame& at, DoorType type, double width, double height, In where, const std::string& fire_rating = "");
// Stair with an even number of flights in a shaft: 'corner' is the corner of the shaft next to the entrance, x across the flights, y along them
// height: 0 is the height of the storey
void placeStair(Tower& t, int level, const Frame& corner, double shaft_width, double shaft_length, int flights, int risers_per_flight, const std::string& name, double height = 0);
constexpr double SOLAR_POWER = 205;		// W/m2 of module
const Rect ROOF_SCREEN = { 10500, 7000, 40500, 29000 };		// solar modules around the plant on the roof. The posts stand above the beams
constexpr double SCREEN_HEIGHT = 3600;
std::vector<Pt> screenPosts();
// Solar module of glass with its cells: width, height and the frame in its lower left corner, z is the outer side
std::vector<Body> solarModule(Author& a, const Frame& corner, double width, double height, double thickness);
Body hexagon(Author& a, const Vec3& from, const Vec3& axis, double across_flats, const std::string& style = "bolt");

// ---- styles, materials and common properties ----------------------------------------------------------------------
void addStylesAndMaterials(Author& a);
const std::vector<Property> CURTAIN_WALL_PROPERTIES = { { "Pset_CurtainWallCommon", "ThermalTransmittance", Property::U_VALUE, 0.9 }, { "Pset_CurtainWallCommon", "FireRating", "Fire stop at every slab, EI 90" } };
const std::vector<Property> STEEL_FABRICATION = { { "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" }, { "Fabrication", "FireProtection", "Intumescent coating, R 90" } };

// ---- the building --------------------------------------------------------------------------------------------------
void buildStructure(Tower& t);
void buildCores(Tower& t);
void buildFacade(Tower& t);
void buildServices(Tower& t);
void buildFitOut(Tower& t);
void buildSite(Tower& t);
void buildRoofGarden(Tower& t);
constexpr double GARDEN_LOAD = 5.5;		// kN/m2: insulation, 190 mm of light substrate and plants, or the pavilion with its slab, or the pond
