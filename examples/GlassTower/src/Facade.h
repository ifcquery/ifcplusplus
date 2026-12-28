#pragma once

#include "GlassTower.h"

// Glass walls that meet at any angle, used by the storeys and by the crowns

constexpr double MULLION = 60, FRAME_0 = 45, FRAME_1 = 195;		// width of the mullions, and their position behind the outer face of the glass
constexpr double BAND = 200;									// height of the bands in front of the floors, their middle is 0 mm above the finished floor

extern const char* const ALUMINIUM;
extern const char* const GLASS_UNIT;

// One side of an outline. The frame: x along the wall (counter clockwise around the building), y inwards, z up from 0
struct FacadeEdge
{
	Frame f;
	double length;
	double turn0, turn1;		// change of the direction at both corners, positive: convex
	int units;
	double glass0, glass1;		// ends of the glass
	double frame0, frame1;		// ends of the frames behind it
	double module() const { return length / units; }
	double mullion(int k) const { return k == 0 && turn0 < 0 ? MULLION / 2 : k == units && turn1 < 0 ? length - MULLION / 2 : k * module(); }		// axis
	bool post(int k) const { return (k == 0 && turn0 > 0) || (k == units && turn1 > 0); }		// here is a corner post and no mullion
};
std::vector<FacadeEdge> facadeEdges(const Polygon& outline);

// Post at the beginning of an edge. cuts: at the upper end, in its own coordinates
void placeCornerPost(GlassTower& t, const FacadeEdge& edge, double z, double height, In where, const std::vector<Cut>& cuts = {});

// Polygon in the plane of a wall (x along the wall, y up), extruded from y0 to y1 behind the outer face of the glass. The polygon is moved to its lower left corner:
// panes with the same shape are the same part. Returns the frame for placing it
struct WallBody { Body body; double x, z; };
WallBody wallPolygon(Author& a, Polygon p, double y0, double y1, const std::string& style = "");
