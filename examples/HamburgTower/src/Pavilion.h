// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include "Tower.h"

// Restaurant pavilion. Its shell is a profile that is turned around a vertical axis: in the west it curves down to the floor as a nose, towards the terrace it is open.
// A place in the shell is given by its direction from this axis and its depth, which is the distance from the outermost line of the nose

const Pt SHELL_CENTRE = { -10380, 110 };
constexpr double SHELL_RADIUS = 20640;
constexpr double NOSE = 1500;						// up to this depth the shell curves back to the floor
constexpr double LIP = 1010;						// depth where the shell ends at the floor
constexpr double TIP = 1600;						// the southern tip of the shell is made in one piece up to this depth
constexpr double FACADE = 925;						// depth of the outer face of the glass of the basement
constexpr double SLAB_TOP = -100, SLAB_LOW = -300;	// floor of the restaurant
constexpr double FOOTING = -1400;
constexpr double STAIR_OPENING = 18585;				// openings of the floor for both stairs to the basement: distance from the axis to the edge at the wall
struct StairOpening
{
	double top, bottom;								// azimuth. The stairs meet below the middle
};
const std::vector<StairOpening> STAIR_OPENINGS = { { 186.2, 198.55 }, { 216.06, 203.71 } };
constexpr double POST_TOP = SLAB_LOW - 26;			// of the posts behind the glass of the basement

double shellDepth(const Pt& p);
double shellAzimuth(const Pt& p);					// degrees, counter clockwise from the east, 0 to 360
Pt shellPoint(double azimuth, double depth);
double shellLevel(double depth, double layer);		// of the roof. Layer 0 is the outer side and 1 the inner side
inline double shellLevel(const Pt& p, double layer) { return shellLevel(shellDepth(p), layer); }
Pt shellRoom(double depth);							// lowest and highest level of the room inside of the shell
const std::vector<std::pair<Pt, Pt> >& shellNose();	// depth and level of the outer and the inner side, from the floor around the nose to the depth NOSE
std::vector<Pt> shellProfile();						// depth and level of the outer side, from the floor around the nose to the highest point
std::vector<Mesh> shellSkin(double thickness);		// its segments, see Skin.cpp

const std::vector<Pt>& shellOutline();				// from the southern tip along the terrace, around the end in the north, and along the west side to the nose. The restaurant is on the left side
std::vector<Pt> deeper(const std::vector<Pt>& line, double limit_first, double limit_last);		// the part of a line where the depth is larger than a limit
const std::vector<Pt>& glassLine();					// outer face of the glass, in the same direction
const std::vector<Pt>& terraceEdge();				// of the floor towards the terrace, from the south to the north

// Walls of the kitchen, also in the basement. Centre lines
constexpr double WALL = 150;
constexpr double WEST_WALL = 18505;					// radius around the axis of the shell
std::vector<Vec3> buildBasementStairs(Tower& t);	// returns the positions of anchors in the floor
const std::vector<Pt>& kitchenWall(int side);		// 0: north, from the west to the east, 1: west, from the north to the south, 2: south east, 3: east, from the north to the south
