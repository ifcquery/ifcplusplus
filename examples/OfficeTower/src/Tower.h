#pragma once

#include <array>

#include "Building.h"

// The building: levels, floor outlines, grid and steel sections, and what the parts of the program share with each other.
// Coordinates in mm: x along the entrance facade (south), y along the west facade, the south-west corner of the tower is the origin.

enum Level { B1, L1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L12, ROOF, NUM_LEVELS };

constexpr double RAFT_TOP = -4650;		// top of the foundation raft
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

// end plates of the diagonals of the truss
constexpr int TRUSS_BOLTS = 4;
constexpr double TRUSS_BOLT = 36, TRUSS_PLATE = 450;		// height of the plate, the bolts are above and below the tube

const Core CORE_1 = { 13300, 13300, 31700, 22700, ROOF };
const Core CORE_2 = { 13350, 40350, 19650, 46950, L8 };

// Photovoltaics in the facades
struct SolarFacade
{
	double area = 0, facade = 0, power = 0, window_area = 0;		// m2 of modules, m2 of the facades in the south, east and west, kW, m2 of the modules in place of windows
	int modules = 0, windows = 0;
};
struct Tower : Building
{
	explicit Tower(Author& author);

	SolarFacade solar;
	std::array<double, NUM_LEVELS> daylight{};	// m2 of the windows of each storey

	bool hasWing(int level) const { return level <= L7; }
	bool setBack(int level) const { return level == L8 || level == L9; }
	std::string levelName(int level) const override { return level == ROOF ? "roof" : level == B1 ? "B1" : "L" + std::to_string(level); }
	Tube columnSize(const Column& c, int level) const override;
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
constexpr double CROSSING = 380;
constexpr double DUCT_OUTLET_SUPPLY = 29200, DUCT_OUTLET_EXTRACT = 30500;	// x of the openings in the walls of the air shafts
constexpr double PIPE_OUTLET_Y = 18150;										// y of the opening in the wall of the pipe shaft
const std::vector<Vec3> SLAB_HOLES = { { 31800, 15100, 160 }, { 31800, 20900, 160 }, { 32800, 18000, 330 } };	// x, y, diameter: waste water pipes behind the toilets, exhaust air
std::vector<Rect> trussSlots(int level);		// where the gusset plates of the trusses go through the floor

const Rect ROOF_SCREEN = { 10500, 7000, 40500, 29000 };		// solar modules around the plant on the roof. The posts stand above the beams
constexpr double SCREEN_HEIGHT = 3600;
std::vector<Pt> screenPosts();

// ---- the building --------------------------------------------------------------------------------------------------
void buildStructure(Tower& t);
void buildCores(Tower& t);
void buildFacade(Tower& t);
void buildServices(Tower& t);
void buildFitOut(Tower& t);
void buildSite(Tower& t);
void buildRoofGarden(Tower& t);
constexpr double GARDEN_LOAD = 5.5;		// kN/m2: insulation, 190 mm of light substrate and plants, or the pavilion with its slab, or the pond
