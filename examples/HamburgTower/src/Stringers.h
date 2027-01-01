// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include "Fabrication.h"

// The stringers of the stair and the edge channel of the platform. They are divided into segments of an eighth of a turn: that is 4.1 m of the outer stringer,
// with the cross beams and the brackets of the hull 2.9 m wide. The joints are in the middle of a facet, where the channel is straight.

// On the flange of a stringer: x leads up the stair in the direction of the facet, z points away from the stringer. 'inside' is the distance from the tips.
// While the stair gets narrower the flanges are also inclined to the side, because the cross sections of the stringer are radial
Frame flangeFrame(bool outer, double angle, double inside, bool top);

// Joints of the outer stringer and the edge channel, and of the inner stringer. The first flight is wider, so it has more of them
const std::vector<double>& stringerJoints(bool outer);

class StringerSegment : public Workpiece
{
public:
	enum Type { OUTER, INNER, EDGE };
	// 'local' is the coordinate system of the piece
	StringerSegment(Tower& tower, Type type, double from, double to, const Frame& local);
	bool contains(double angle) const { return angle > start && angle < end; }
	int channelAt(double angle) const;				// number of the channel in the piece
	// part and weld in the coordinates of the tower. The beads are made for their own coordinate system, so that equal ones are shared
	int put(PartDef* part, const Frame& world) { return add(part, inverse * world); }
	void addCrossBeam(double angle, const Vec3& from, const Vec3& start_normal, int& number, Frame& beam);
	void join(const std::string& design, int a, int b, const Frame& own, std::vector<Mesh> beads, double length);

	void rimBracket(double angle);					// at a corner, with a stiffener behind it
	void crossBeam(double angle, double from);		// from this radius to the web of the outer stringer
	void crossBeam(double angle, const Frame& end_plate);	// from a plate in the xy plane of this frame, z points to the beam
	void crossBeamFin(double angle);				// at the inner stringer
	// to the web of the edge channel, which is at the distance 'end' from the point 'from'. 'joint': with the end plate of a fixed beam
	void platformBeam(const std::string& section, const Vec3& from, const Vec3& d, double begin, double end, const std::string& design, bool joint = false);

private:
	double radius(double angle) const { return inner ? INNER_WEB : outerEdge(angle); }

	Frame inverse;
	bool inner;
	double start, end;
	std::vector<double> angles;
	std::vector<int> channels;
};

constexpr double crossBeamAxis(double angle) { return angle < 75 ? -196 : -238; }	// from the upper edge of the stringers. In the first flight they are above the stringers on the ground
double crossBeamAngle(int corner);					// the cross beams are beside the corners, where they are clear of the treads
void crossBeamBolts(Tower& t, double angle, In where);
const std::vector<Pt> CROSS_BEAM_END = { { -30, 0 }, { 30, 0 } };		// bolts M12 in the end plate 10 mm of the cross beams of the first flight
void rimBolts(Tower& t, double angle, In where);	// between a bracket and the rim

// Joint with plates on the web and, at the outer stringer, on both flanges. x is horizontal and leads up the stair, y points outwards, z is vertical
constexpr double SPLICE_LENGTH = 270, SPLICE_HEIGHT = 184;
const std::vector<Pt> SPLICE_BOLTS = { { -95, -60 }, { -35, -60 }, { 35, -60 }, { 95, -60 }, { -95, 60 }, { -35, 60 }, { 35, 60 }, { 95, 60 } };
// more_holes: for studs of the treads that pass through the plate on the web. x leads up the stair, y upwards from the axis of the stringer
void spliceStringer(Tower& t, bool outer, double angle, In where, const std::vector<Pt>& more_holes = {});
