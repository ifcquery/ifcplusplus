// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include "Pavilion.h"

// Steel structure of the restaurant: 10 ribs that begin at the floor, go around the nose and end at the edge beam, three straight beams in the north, the edge beam along the terrace, purlins and 11 columns.
// Ribs and beams are I sections that are welded from plates. They come in pieces of up to 8 m with bolted end plates. The design and the model use the same axes

constexpr double FIRST_RIB = 183.78, RIB_STEP = 9.46;		// directions in the shell
constexpr int RIBS = 10;

// Axis of a welded I section that follows the shell. A place on it is its distance along the axis in the plan. On a rib it is the depth in the shell, the nose is counted from 0 at the floor to NOSE
struct RoofLine
{
	enum Type { RIB, BEAM, EDGE };
	Type type = RIB;
	Frame frame;								// RIB and BEAM: x leads along the axis, the web is in the xz plane
	double begin = 0, end = 0;					// the axis meets the edge beam or the floor here
	double width = 150, flange = 12, web = 10;	// of the section
	double top = 0.385, low = 0.875;				// outer faces of the flanges, as parts of the thickness of the shell
	std::vector<double> kinks;					// the flanges are straight between them
	std::vector<double> joints;

	// Point in the coordinates of the frame. layer: part of the thickness of the shell, inwards: distance from this layer at a right angle to the axis, aside: to the left of the axis
	Vec3 at(double s, double layer, double aside = 0, double inwards = 0) const;
	Vec3 world(double s, double layer = MIDDLE) const { return frame.point(at(s, layer)); }
	double height(double s) const;				// of the section
	Frame section(double s) const;				// x to the left, y upwards, z along the axis

	static constexpr double MIDDLE = 0.62;		// layer of the axis

	std::function<std::pair<Vec3, Vec3>(int, double)> sides;		// outer and inner side of the shell at a kink
	std::vector<double> stretch;				// of the thickness at a kink, because it is not measured at a right angle to the axis
};

struct RoofSteel
{
	struct Purlin
	{
		int from, to;							// lines
		double at_from, at_to;
		Vec3 up;
		std::string section;
	};
	struct Column
	{
		Pt p;
		int line;
		double at;
	};
	struct End
	{
		int line;
		double at, edge;						// places on this line and on the edge beam
	};
	std::vector<RoofLine> lines;				// the ribs, three beams, and the edge beam
	std::vector<Purlin> purlins;
	std::vector<Column> columns;
	std::vector<End> ends;
	const RoofLine& edge() const { return lines.back(); }
};
const RoofSteel& roofSteel();

// The first four ribs stand on the posts of the glass wall in the basement, the others on the floor
constexpr int POSTS = 12;						// spaces between them
inline double postAzimuth(int i) { return 182 + (220 - 182) * i / static_cast<double>(POSTS); }
constexpr bool onPosts(int rib) { return FIRST_RIB + rib * RIB_STEP < 220; }

// End plates with two columns of bolts
struct RoofJoint
{
	int bolt;
	std::string grade;
	int rows;
	double x, plate;							// of the bolts from the web, thickness
	static constexpr double ROW = 40;			// from the inner side of a flange to the first bolts
};
RoofJoint roofJoint(const RoofLine& line, double s);

constexpr double COLUMN_SLEEVE = 240;			// hole in the floor around a column, filled with grout
// Plate at the end of a purlin with the height h: half of its height, and the distance of both bolts from the axis
inline double purlinPlate(double h) { return h / 2 - (h < 100 ? 12 : 15); }
inline double purlinBolt(double h) { return h / 2 - (h < 100 ? 30 : 35); }
constexpr double FIN_BOLT = 40;					// from the end of a rib to the first bolts of the plate that joins it to the edge beam, the second ones follow after 60 mm
constexpr double RIB_END = 70;					// from the axis of the edge beam to the ends of the ribs
double ribToEdge(const RoofSteel::End& end);	// distance along the rib

void buildRoofSteel(Tower& t);
