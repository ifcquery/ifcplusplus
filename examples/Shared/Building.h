#pragma once

#include <map>
#include <string>
#include <vector>

#include <ifcpp/authoring/Author.h>

// What the example buildings OfficeTower and GlassShards have in common. Coordinates in mm.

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

constexpr double BUILD_UP = 150;		// raised floor: from the structural slab to the finished floor
constexpr double SLAB = 150;			// composite slab: 60 mm steel deck and 90 mm concrete above it
constexpr double DECK = 60;
constexpr double SLAB_EDGE = 240;		// distance of the slab edge from the plane of the glass
constexpr double BEAM_TIP = 350;		// distance of the cantilever tips from the plane of the glass, the edge beam is in between

// Welded I section
struct PlateGirder
{
	const char* name;
	double h, b, tw, tf;
	double area() const { return 2 * b * tf + (h - 2 * tf) * tw; }
	double Iy() const { return (b * h * h * h - (b - tw) * std::pow(h - 2 * tf, 3)) / 12; }
	double Wply() const { return b * tf * (h - tf) + tw * std::pow(h - 2 * tf, 2) / 4; }
};

struct Column
{
	std::string axis;
	double x, y;
	int from, to;		// stands on the floor 'from' and carries the floor 'to'
	bool wing = false;
	bool post = false;	// begins at the beams of the floor 'from', without a base plate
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

struct Core
{
	double x0, y0, x1, y1;
	int top;
};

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
struct RoomArea
{
	int level, space;
	Region region;
};

// The levels and outlines of a building, and what the parts of the program share with each other
struct Building
{
	// floors: heights of the finished floors, slabs: of the top of the structure. The last level is the roof
	Building(Author& author, const std::vector<double>& floors, const std::vector<double>& slabs);
	virtual ~Building() = default;

	Author& a;
	std::vector<double> floors, slabs;
	std::vector<int> storey;
	std::vector<Polygon> glass;		// outline of the storey, plane of the glass, counter clockwise
	std::vector<Polygon> slab;		// outline of the floor: covers this storey and the one below
	std::vector<std::vector<Polygon> > voids;	// holes in the floor, clockwise: the building is on the left of all edges
	std::vector<Column> columns;
	std::vector<FrameBeam> beams;
	std::vector<RoomArea> rooms;
	std::vector<Raft> rafts;
	std::vector<CeilingHole> ceilingHoles;
	std::vector<SanitaryDevice> sanitary;
	struct Partition { int level; Pt from, to; double top; };
	std::vector<Partition> partitions;		// inner walls, for the lamps above them
	struct DoorPlace { int level; double x, y, width; };
	std::vector<DoorPlace> doors;
	std::vector<int> workplaces, toilets;
	std::map<std::pair<Flow, int>, int> systems;

	int top() const { return static_cast<int>(floors.size()) - 1; }
	double steel(int level) const { return slabs[level] - SLAB; }				// top of the steel
	double height(int level) const { return floors[level + 1] - floors[level]; }
	int where(int level, double x, double y) const;		// the room at this point, or the storey if there is none
	int levelAt(int level, double z) const;				// 'level' if the height belongs to it, otherwise the level at this height
	int system(Flow flow, int level);					// the services of one floor. The roof: the central part with the vertical mains
	Polygon interior(int level, double distance) const;	// outline of the storey, 'distance' behind the glass
	std::vector<Polygon> floorEdges(int level) const;	// the outline of the floor and its holes
	std::vector<std::pair<double, double> > floorLine(int level, bool along_x, double at, double distance = 0) const;	// parts of a line on the floor, 'distance' away from its edges
	bool onFloor(int level, double x, double y) const;
	double floorArea(int level) const;					// mm2
	virtual std::string levelName(int level) const = 0;	// B1, L1, .. roof
	virtual Tube columnSize(const Column& c, int level) const = 0;	// of the storey that begins at 'level'
};

// ---- toilets. They stand beside the main core, which has the same place and size in all buildings --------------------
inline double mirrored(bool north, double y) { return north ? 36000 - y : y; }		// the core and the toilets are symmetrical
const Rect WC_BLOCK = { 31700, 13300, 36100, 22700 };
constexpr double X_CHILLED = 32100, X_CHILLED_RETURN = 32250, X_SPRINKLER = 32450, X_EXHAUST = 32800, X_COLD_WATER = 31722;	// pipes above the toilets
constexpr double PIPE_CAVITY = 100, INSTALLATION_WALL = 140;				// low walls in front of the pipes for the wash tables and urinals: cavity, and the front of the wall
constexpr double Y_PIPES_WOMEN = 13480, Y_PIPES_MEN = 19300, Y_PIPES_URINALS = 22525;	// in these walls
const std::vector<double> EXHAUST_VALVES = { 14300, 15600, 20900, 22100 };	// y, in the ceilings of the toilets

// ---- plane geometry -----------------------------------------------------------------------------------------------
Polygon withoutStraightCorners(Polygon p);
Rect bounds(const Polygon& p);
// the part of a convex polygon on one side of the line from a to b
Polygon clip(const Polygon& p, const Pt& a, const Pt& b, bool left);
// closed curve through the points, which are given in m
Polygon smooth(const std::vector<Pt>& p, int steps = 5);
using Intervals = std::vector<std::pair<double, double> >;
Intervals intersect(const Intervals& a, const Intervals& b);
void subtract(Intervals& a, double from, double to);

// ---- parts that are used in several places -------------------------------------------------------------------------
enum class DoorType { STEEL, TIMBER, TIMBER_DOUBLE, GLASS, GLASS_DOUBLE };
// Door in a solid wall, with its opening. 'at': on the floor in the middle of the door, x along the wall, y through the wall
Element placeDoor(Author& a, const Element& wall, double wall_thickness, const Frame& at, DoorType type, double width, double height, In where, const std::string& fire_rating = "");
// Glass door with two leaves, in the middle of a facade unit of 1500 mm. y points into the building
PartDef* entranceDoor(Author& a);
// Stair with an even number of flights in a shaft: 'corner' is the corner of the shaft next to the entrance, x across the flights, y along them
void placeStair(Author& a, int storey, const Frame& corner, double shaft_width, double shaft_length, int flights, int risers_per_flight, const std::string& name, double height);
// One lift: car, counterweight and rails. 'pit': on the pit floor in the corner of the shaft, x along the door side, y away from the door.
// rails: their length, car and counterweight: heights above the pit
struct LiftData
{
	std::string name;
	bool fire_lift;
	double rails, car, counterweight;
	int storey;			// of the car
	const char* speed = "2.5 m/s";
};
void placeLift(Building& t, const Frame& pit, double width, double depth, const LiftData& lift);
// Door of the shaft. y points into the shaft
void placeLiftDoor(Author& a, const Element& wall, double thickness, const Frame& at, double width, int storey);
constexpr double SOLAR_POWER = 205;		// W/m2 of module
// Solar module of glass with its cells: width, height and the frame in its lower left corner, z is the outer side
std::vector<Body> solarModule(Author& a, const Frame& corner, double width, double height, double thickness);
Body hexagon(Author& a, const Vec3& from, const Vec3& axis, double across_flats, const std::string& style = "bolt");

// ---- styles, materials and common properties ----------------------------------------------------------------------
void addStylesAndMaterials(Author& a);
const std::vector<Property> CURTAIN_WALL_PROPERTIES = { { "Pset_CurtainWallCommon", "ThermalTransmittance", Property::U_VALUE, 0.9 }, { "Pset_CurtainWallCommon", "FireRating", "Fire stop at every slab, EI 90" } };
const std::vector<Property> STEEL_FABRICATION = { { "Fabrication", "ExecutionClass", "EXC3 (EN 1090-2)" }, { "Fabrication", "FireProtection", "Intumescent coating, R 90" } };
