// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include <array>
#include <set>
#include <string>
#include <vector>
#include "Design.h"
#include "Shapes.h"

// Observation tower with a restaurant for the IBA 2013 in Hamburg, a prize winning student draft of 2005 by Johannes Oelschlaeger, Jan Voswinckel and
// Fabian Gerold. See https://www.hamburgtower.com/. The dimensions are taken from the drawings 1:200, 1:50 and 1:10, the structural analysis and the 3D model of the authors.
//
// The model has its origin on the axis of the tower at the level of the terrace. x points to the east, along the boards of the terrace, and y to the north. All lengths are in mm.
// The axes are turned by 7.77 degrees against the map, see addMapPosition() in main.cpp.
//
// Positions on the tower are given as the angle that a visitor has walked: 0 is in the west where the stair begins, the stair goes up clockwise,
// 90 is in the north, and each turn of 360 degrees leads 12.96 m higher.

constexpr double STOREY = 3240;					// each quarter of a turn
constexpr int QUARTERS = 16;
constexpr double TURN = 360 * QUARTERS / 4;		// angle at the end of the stair
constexpr double DECK = STOREY * QUARTERS;		// level of the platform, 51.84 m
constexpr double FACET = 11.25;					// the hull and the stringers are polygons with 32 corners
constexpr double LANDING = 11.25;				// half of a landing
constexpr int RISERS = 18;						// of a flight
constexpr double RISER = STOREY / RISERS;

constexpr double COLUMN_RADIUS = 3000;			// of the circle with the 8 columns
constexpr double COLUMN_DIAMETER = 200;
constexpr double INNER_WEB = 3288;				// inner stringer, face towards the treads
constexpr double OUTER_EDGE = 5284;				// outer stringer, tips of the flanges
constexpr double STRINGER_HEIGHT = 300, STRINGER_WIDTH = 100;
constexpr double HULL_FOOT = 3205;				// radius of the hull at the inner stringer
constexpr double RING_HULL_FOOT = 3240;			// and on the levelling ring
const std::vector<double> STRINGER_BOLTS = { -103, -39, 25 };	// at the brackets of the columns: level above the axis of the inner stringer
constexpr double RIM_HEIGHT = 570;				// axis of the rim above the stringer in the middle of a landing and of a flight. Between them the rim goes up evenly
constexpr double RIM_OFFSET = 460;				// and outside of the stringer, so that the hull passes the stringer at the end of a landing, where the rim is 975 mm above it
constexpr double PLATFORM_END = TURN + 348.75;	// here the edge of the platform has reached the inner stringer of the stair
constexpr double RAILING = 1100;
constexpr double ENTRANCE_TOP = 2720;			// the hull is open where the entrance passes through

constexpr double FOUNDATION_TOP = -1000, FOUNDATION_THICKNESS = 700, FOUNDATION_RADIUS = 8000;
constexpr double RING_HEIGHT = 300;				// levelling ring below the columns, its upper side is at 0

constexpr double CORE_X = 1420, CORE_Y = 1025;	// axes of the columns of the lift shaft
constexpr double SHAFT_X = 1520, SHAFT_Y = 1120;	// opening in the floors
constexpr double LIFT_HEAD = DECK + 2500;
constexpr double FRAME_X = SHAFT_X + STRINGER_WIDTH, FRAME_Y = SHAFT_Y + STRINGER_WIDTH;	// web of the channel around the lift shaft at the platform

constexpr double GROUND = -600;					// landscape at the tower and the restaurant
constexpr double BASEMENT = -2730;				// floor below the restaurant

// Nodes of the lattice, in the middle of the stringers. Those with even numbers are on the columns in the west, north, east and south
constexpr double nodeLevel(int number) { return STOREY / 2 * number - STRINGER_HEIGHT / 2; }

double walkLevel(double angle);					// level of the stair, linear in the flights
double stringerLevel(double angle);				// upper edge of the stringers. In the flights it runs through the middle of the treads
double stairEdge(double angle);					// radius of the outer stringer: 14.24 m at the first step, 5.28 m from the first half turn on
double platformEdge(double angle);				// radius of the platform, it follows the stair for a half turn and then turns inwards. From TURN to PLATFORM_END
double helixLevel(double angle);				// even helix without landings, for the hull. It meets the stringers in the middle of the landings and of the flights
double rimLevel(double angle);					// upper edge of the hull, one continuous curve. From TURN on it is the hull of the platform
double rimRadius(double angle);
Pt hullFoot(double angle);						// radius and level of the lower edge of the hull: on the ground, or on the inner stringer one turn below
double hullRadius(double angle, double z);
// The hull is held in its shape by rods at the level of the nodes of the lattice, which are 1, 2 and 3 storeys below the stringer
double rodLevel(double angle, int storeys);
bool hasRod(double angle, int storeys);
double rodRadius(double angle, int storeys);	// of its axis
double spacerLength(int number, int storeys);	// from the column at 45 degrees * number to the axis of the rod, 0 if there is none
Vec3 onCircle(double angle, double radius, double z = 0);
inline Vec3 outwards(double angle) { return onCircle(angle, 1); }
inline Vec3 forwards(double angle) { return { std::sin(angle * PI / 180), std::cos(angle * PI / 180), 0 }; }	// horizontal, in the direction of the stair
double walkedAngle(const Vec3& p);				// 0 to 360

// Lattice: column 0 is in the west, column 2 in the north
inline Vec3 columnAxis(int column, double z) { return onCircle(45 * column, COLUMN_RADIUS, z); }
constexpr bool lower(int node) { return node < QUARTERS; }		// the lower half of the tower has thicker tubes

// Inclined struts that carry the outer stringer and the edge of the platform. They start at the node one storey below. The first flight and its landing stand on the ground
constexpr int FIRST_STRUT = 3, LAST_STRUT = 2 * QUARTERS + 5;
struct StrutData
{
	double angle, level, run, rise, slope;
	int column, node;
};
StrutData strutAt(int number);

// Beams of the platform: in the direction d from an axis of the lift shaft over the column to the edge
constexpr double PLATFORM_BEAM_TOP = DECK - 140, PLATFORM_BEAM_AXIS = PLATFORM_BEAM_TOP - 80;		// below the boards and the joists
struct PlatformBeam
{
	Vec3 target, d;
	double to_column, to_edge;		// from the target to the axis of the column and to the web of the edge channel
};
PlatformBeam platformBeam(int column);
constexpr bool fixedBeam(int column) { return column > 5; }		// there are no struts here, the beam is welded to the head of the column
constexpr double FIXED_BEAM_JOINT = 250;						// it has a joint at this distance from the web of the edge channel
double toPlatformEdge(const Vec3& from, const Vec3& d);		// distance to the web of the edge channel
double outerEdge(double angle);					// radius of the outer stringer or, further up, of the edge channel of the platform

using Radius = std::function<double(double)>;
// Point on the polygon with the corners at each 11.25 degrees
Vec3 onFacet(double angle, const Radius& radius, double z);
double facetRadius(double angle, const Radius& radius);		// distance of this polygon from the axis
std::vector<double> facetAngles(double from, double to);	// both ends and the corners between them
// Section that is swept along the facets. Its coordinates are the distance from 'radius' and the height above 'level'
Mesh sweepFacets(const Polygon& section, double from, double to, const Radius& radius, const Radius& level);
Polygon channel(bool outer);								// U300, the web on the side of the treads
double pathLength(const std::vector<Vec3>& path);

namespace IFC4X3 { class IfcBlobTexture; }

struct Tower
{
	Author& a;
	int building = -1, pavilion = -1;
	int foundation = -1, basement = -1, ground = -1;		// storeys
	std::vector<int> level;									// storeys of the tower: 0 is the ground floor, QUARTERS is the platform
	int lighting = -1, lifts = -1;							// systems
	Kind spiral_stair, jack, shell, ramp, rim, hull, weld;
	TowerDesign design;										// loads, checks, and the throats of the welds
	std::shared_ptr<IFC4X3::IfcBlobTexture> texture;		// of the wire mesh
	std::set<PartDef*> textured;

	explicit Tower(Author& author);
	int storeyAt(double z) const { return level[std::clamp(static_cast<int>(std::floor((z + 400) / STOREY)), 0, QUARTERS)]; }
	void bolts(int diameter, const std::string& grade, double grip, const Frame& frame, const std::vector<Pt>& positions, In where);
	PartDef* stairLight();
};

// height of the wires and axis of the handrail
const std::vector<double> RAILING_WIRES = { 207, 455, 676, 924 };
constexpr double HANDRAIL_RADIUS = 25, HANDRAIL_INSIDE = 139;		// from the edge of the stringer

void addStylesAndMaterials(Author& a);
void addMeshTexture(Tower& t, PartDef* part, const std::vector<std::vector<Vec3> >& grid);		// for the sheet through this grid, the first body of the part
void useMeshTexture(Tower& t);		// joins it with the style, when all parts are placed
void buildStructure(Tower& t);
void buildStair(Tower& t);
void buildRailing(Tower& t);
// The same railing on concrete. The posts stand on this line that goes up, the outside is on its left. Returns the positions of the anchors
std::vector<Vec3> railingOnConcrete(Tower& t, const std::vector<Vec3>& corners, double embedment, In where);
void buildHull(Tower& t);
void buildPlatform(Tower& t);
void buildEntrance(Tower& t);
void buildPavilion(Tower& t);
void buildFitOut(Tower& t);
void buildSite(Tower& t);
