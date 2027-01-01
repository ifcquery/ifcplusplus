#pragma once

#include "OrganPipes.h"

// The glass skin: one flat pane between two posts. No profile is in front of the glass, the panes are bonded to the frames behind them.

constexpr double FRAME_0 = 45, FRAME_1 = 195;		// position of the frames behind the outer face of the glass
constexpr double POST = 40;							// width of the posts at a straight wall
constexpr double BAND = 50;			// the white line at each floor stands in front of the glass by this
constexpr double PANE = 40, JOINT = 8;				// thickness of the insulating glass, half of the width of a joint
constexpr double SPANDREL = 560;					// height of the sheet behind the glass in front of a floor
constexpr double WALL_0 = 20, WALL_1 = 220;			// fire wall against an existing block: distance from the outline

extern const char* const ALUMINIUM;

// One side of an outline. The frame: x along the wall (counter clockwise around the building), y inwards, z up from 0
struct FacadeEdge
{
	Pt p, q;
	Frame f;
	double length;
	double turn0, turn1;			// change of the direction at both corners, positive: convex
	bool fire_wall, fire0, fire1;	// stands against an existing block, or the side before or after it does
	double k0() const { return std::tan(turn0 / 2); }
	double k1() const { return std::tan(turn1 / 2); }
	// ends of a part of the wall at a distance behind the glass, away from the mitre by 'space'
	double start(double depth, double space) const { return fire0 ? besideWall(turn0) + space : std::max(0.0, depth * k0()) + space; }
	double end(double depth, double space) const { return length - (fire1 ? besideWall(turn1) + space : std::max(0.0, depth * k1()) + space); }
	static double besideWall(double turn) { return (WALL_1 + 10 + FRAME_1 * std::abs(std::cos(turn))) / std::sin(turn); }
	Pt bisector(double depth) const { return { depth * k0(), depth }; }		// behind the first corner
	Pt mirrored(double x, double y) const { return { -std::cos(turn0) * x + std::sin(turn0) * y, std::sin(turn0) * x + std::cos(turn0) * y }; }		// on the wall before this one
	// with mitres at both ends
	Polygon strip(double d0, double d1, double space = 0) const { return { { d0 * k0() + space, d0 }, { length - d0 * k1() - space, d0 }, { length - d1 * k1() - space, d1 }, { d1 * k0() + space, d1 } }; }
};
std::vector<FacadeEdge> facadeEdges(const Polygon& outline);
