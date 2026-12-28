#pragma once

#include "GlassShards.h"

// Glass walls that meet at any angle.
// The outer pane of the insulating glass goes up to the corner. No profile is in front of the glass: the panes are bonded to the frames behind them.

constexpr double MULLION = 60, FRAME_0 = 45, FRAME_1 = 195;		// width of the mullions, and their position behind the outer face of the glass
constexpr double PANE = 40, LITE = 12;							// thickness of the insulating glass, and of its outer pane beside a corner
constexpr double JOINT = 8;										// half of the width of a joint
constexpr double SPANDREL = 600;								// height of the sheet behind the glass in front of a floor and its beams
constexpr double EDGE_TUBE = 101.6, EDGE_TUBE_DEPTH = 99;		// post behind a sharp edge, distance of its axis from the faces of the glass

extern const char* const ALUMINIUM;
extern const char* const GLASS_UNIT;

// One side of an outline. The frame: x along the wall (counter clockwise around the building), y inwards, z up from 0
struct FacadeEdge
{
	enum Corner { CONVEX, SHARP, STRAIGHT, CONCAVE, FIRE_WALL };
	Frame f;
	double length;
	double turn0, turn1;			// change of the direction at both corners, positive: convex
	Corner corner0, corner1;
	bool fire_wall = false;			// stands against an existing block, without glass
	std::vector<double> joints;		// of the units, with both ends
	double glass0, glass1;			// ends of the insulating glass
	double frame0, frame1;			// ends of the frames behind it
	int units() const { return static_cast<int>(joints.size()) - 1; }
	bool post(int k) const { const Corner c = k == 0 ? corner0 : corner1; return (k == 0 || k == units()) && (c == CONVEX || c == SHARP); }		// here is a corner post and no mullion
	double mullion(int k) const;	// axis
	double from(int unit) const { return unit == 0 ? glass0 : joints[unit] + JOINT; }		// ends of the pane
	double to(int unit) const { return unit == units() - 1 ? glass1 : joints[unit + 1] - JOINT; }
	Pt bisector(double depth) const { return { depth * std::tan(turn0 / 2), depth }; }		// point behind the first corner, x and y of the frame
	Pt mirrored(double x, double y) const { return { -std::cos(turn0) * x + std::sin(turn0) * y, std::sin(turn0) * x + std::cos(turn0) * y }; }		// at this line: on the wall before this one
};
std::vector<FacadeEdge> facadeEdges(const Polygon& outline);

// Outer pane between the insulating glass and the corner. x: position of the part on the wall
Body cornerLite(Author& a, const FacadeEdge& edge, bool end, double x, double height);
// The parts behind and between the panes at the beginning of an edge
void placeCorner(GlassShards& t, const FacadeEdge& edge, double z, double height, In where);
// Sharp edge: outline of the plates between the glass and the floor, and the post on them
Polygon edgePlate(const FacadeEdge& edge, double front, double back);
void placeEdgePlate(GlassShards& t, const FacadeEdge& edge, int level);
void placeEdgeTube(GlassShards& t, const FacadeEdge& edge, double z, double height, In where);
// Mineral wool between the edge of a floor and the glass. ranges: along the wall, empty: the whole length
void placeFireStop(GlassShards& t, const FacadeEdge& edge, int level, const std::vector<std::pair<double, double> >& ranges = {});
