#pragma once

#include "Building.h"

// Steel frame with composite floors: girders, secondary beams and column line beams with their connections, edge beams, columns and slabs.
// The lines of a grid are cut with the outline of each floor. Every end of a beam is a cantilever tip or has a support.
class SteelFrame
{
public:
	// fire: resistance of the frame in minutes
	SteelFrame(Building& building, bool girders_along_x, int fire = 90) : t(building), a(building.a), girders_along_x(girders_along_x), fire(fire) {}
	virtual ~SteelFrame() = default;

protected:
	static constexpr double GIRDER_WIDTH = 350;		// of all girders that carry secondary beams
	using End = BeamEnd;
	struct Support { double at0, at1; End type; };		// faces on both sides
	struct Span
	{
		double from, to;
		End start, end;
		double physical0, physical1;
		double skew0 = 0, skew1 = 0;		// slanting cantilever tips: change of the position along the beam for each mm across it
	};
	struct Beam
	{
		Span span;
		bool along_x;
		double line;
		const PlateGirder* section;
		bool secondary = false;
	};
	struct Opening { double at, z, diameter; };		// in the web: position along the beam, height of its axis below the top of the steel

	virtual std::vector<Opening> webOpenings(int level, const Beam& beam) const = 0;
	// Point where a girder passes through the edge beam from p to q: distance from p, 0: none
	virtual double edgeGap(int /*level*/, const Pt& /*p*/, const Pt& /*q*/) const { return 0; }

	static std::vector<Span> cutLine(double line, double from, double to, std::vector<Support> supports, double end_plate_offset);
	const Column* columnAt(int level, double x, double y) const;
	double columnRadius(int level, const Column& c) const { return t.columnSize(c, c.post ? level : level - 1).diameter / 2; }
	void beginFloor() { girder_joints.clear(); }
	void addJoints(const Beam& beam);		// for the stiffeners of the girders that carry this beam
	void placeBeam(int level, const Beam& beam);
	void edgeBeams(int level);
	void columns();
	// slots: rectangular openings besides the cores. holes: x, y, diameter
	void slab(int level, const std::vector<Rect>& cores, const std::vector<Rect>& slots, const std::vector<Vec3>& holes);

	Building& t;
	Author& a;
	bool rings_like_flanges = false;		// the rings of the columns are as thick as the flanges of their beams, otherwise 25 mm

private:
	struct ColumnJoint { size_t column; int level; Vec3 direction; const PlateGirder* section; Element beam, bolts; };
	struct GirderJoint { double at; bool sides[2] = { false, false }; double width = 200, height = 500; };		// sides: negative and positive y of the girder

	bool isGirder(const Beam& beam) const { return beam.along_x == girders_along_x; }
	Element columnConnection(const Frame& node, double r, const PlateGirder& s, const Element& beam);

	void edgeBeams(int level, const Polygon& line);

	const bool girders_along_x;
	const int fire;
	std::vector<ColumnJoint> column_joints;
	std::map<double, std::vector<GirderJoint> > girder_joints;	// of the current floor: line of the girder
};
