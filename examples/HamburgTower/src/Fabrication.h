// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include "Tower.h"
#include "../../IndustrialHall/src/Welds.h"

// Steel work of the workshop: pieces that can be transported, their welds as parts with the throat of the design, and round tubes with prepared ends

// What leaves the workshop in one piece: an assembly together with the welds between its parts
class Workpiece
{
public:
	Workpiece(Tower& tower, const std::string& name, const std::string& mark_prefix, bool stainless = false);
	int add(PartDef* part, const Frame& frame = Frame(), const std::string& name = "") { return assembly.add(part, frame, name); }
	// Weld between the parts a and b. The beads are given in the coordinates of 'frame', and 'frame' in those of the piece. 'design' is the name in TowerDesign::welds
	void weld(const std::string& design, int a, int b, const Frame& frame, const std::vector<Body>& beads, double length);
	void weld(const std::string& design, int a, int b, const Frame& frame, const std::vector<Mesh>& beads, double length);
	double leg(const std::string& design) const { return t.design.weld(design).leg(); }
	Element place(const Frame& world, In where) { return t.a.place(assembly, world, where); }

	Tower& t;
	Assembly assembly;
};

// ---- round tubes, turned around the z axis
enum class TubeEnd
{
	SQUARE,
	BUTT,		// for a V weld to another tube in the plane of the end
	ON_PLATE,	// for a single bevel butt weld to a plate in the plane of the end
	PLUG		// chamfer on the inner side, for the weld of a plug in the tube
};
struct TubeEnds
{
	TubeEnd start = TubeEnd::SQUARE, end = TubeEnd::SQUARE;
	double plug = 0;		// depth of the chamfer
};
Body tubeBody(Author& a, double outer, double inner, double z0, double z1, const TubeEnds& ends);			// radii
PartDef* preparedTube(Author& a, Kind kind, const std::string& description, const std::string& section, double length, const TubeEnds& ends, const std::string& style = "steel light");
// The welds for these ends, in the plane z = 0
Body buttRing(Author& a, double outer, double inner);
Body plateRing(Author& a, double outer, double inner, double cap);			// the tube stands on the plate in the direction of z
Body plugRing(Author& a, double plug_radius, double inner, double depth);	// the end of the tube is at z = 0, the tube reaches down
Body filletRing(Author& a, double radius, double leg, bool outside = true);	// around a cylinder that stands on a plate
constexpr double CHAMFER = 0.6;		// width of the chamfer for a plug / its depth

// ---- beads
// Plate that stands on a round tube, in the plane of its axis z, x is the direction of the plate. It reaches from y0 to y1
std::vector<Mesh> plateOnTube(double radius, double y0, double y1, double z0, double z1, double leg);
inline std::vector<Mesh> plateOnTube(double radius, double thickness, double z0, double z1, double leg) { return plateOnTube(radius, -thickness / 2, thickness / 2, z0, z1, leg); }
// Bead along a line: 'on_first' and 'on_second' are the directions of the legs, perpendicular to the line
Mesh lineBead(const Vec3& from, const Vec3& to, const Vec3& on_first, const Vec3& on_second);
// Plate that stands on a plane. p and q are the ends of its edge in the middle of its thickness
std::vector<Mesh> plateBeads(const Vec3& p, const Vec3& q, const Vec3& plate_normal, double thickness, const Vec3& plane_normal, double leg);
// Around a member with the outline 'outline' in the xy plane of 'member' that ends at the xy plane of 'plate'. z of the plate points to the side of the member
Mesh prismBead(const Polygon& outline, const Frame& member, const Frame& plate, double leg);
Mesh prismBead(BeadPath outline, const Frame& member, const Frame& plate, double leg);		// counter clockwise, seen against z of the member. It can be a part of the outline
// Around a rectangular tube, y is the direction of h
BeadPath hollowPath(double h, double b, double r);
// Around the end of an I section that stands on a plate. y is the direction of the web, up is the direction of the member
Mesh contourBead(const std::string& section, const Frame& plate, double leg, const Vec3& up = { 0, 0, 1 });
double contourLength(const std::string& section);
// The same without the tips of the flanges, for a plate that is as wide as the section
std::vector<Mesh> contourBeads(const std::string& section, const Frame& plate, double leg);
// I section with one end that is cut to fit on a round tube. x points along the member, z along the tube, the origin is on the axis of the tube
Mesh sectionOnTube(const std::string& section, double radius, double end);
Mesh contourOnTube(const std::string& section, double radius, double leg);

// Fin plate, 10 mm thick, for the web of a beam that is bolted to it. x points along the beam, y upwards, the plate lies beside the web
struct Fin
{
	double from = 0;			// where the plate begins
	double beam = 0;			// where the beam begins
	int columns = 1;			// of two bolts M16 each
	double height = 120, row = 70, half_web = 2.5;
	PartDef* plate(Author& a) const;
	double end() const { return beam + 70 * columns; }
	std::vector<Mesh> onPlane(double leg) const;					// welds to a plane at the beginning of the plate
	std::vector<Mesh> onTube(double radius, double leg) const;		// welds to a round tube with a vertical axis in the origin
	void bolts(Tower& t, const Frame& f, In where) const;
};

// End plate of the joint in the fixed beams HEB160 of the platform. x across the flanges, y along the web
PartDef* jointPlate(Author& a);
const std::vector<Pt> JOINT_BOLTS = { { -45, -38 }, { 45, -38 }, { 45, 38 }, { -45, 38 } };

// ---- tubes that are bolted to gusset plates
constexpr double GUSSET_THICKNESS = 15;
constexpr double END_PIECE = 240;				// of the tubes: solid, with the slot
// The tubes of the lattice and the struts have a solid piece with a slot at both ends and are pushed on the gusset plates. Distances from the node
struct Slot
{
	double start;		// of the tube
	static constexpr double DEPTH = 205;
	double plate() const { return start + 190; }
	double bolt(int i) const { return start + 60 + 80 * i; }
	Vec3 hole(double angle, int i, double diameter = 22) const { return { bolt(i) * std::cos(angle), bolt(i) * std::sin(angle), diameter }; }
};
struct TubeType
{
	Kind kind;
	std::string name, mark, section, design;
	int bolt = 20;
	std::string grade = "10.9";
};
// Corners of the gusset plate at the end of a tube that starts at the node with the slope 'angle'
std::pair<Pt, Pt> plateEnd(double angle, double at);
// 'from' and 'to' are the nodes, 'normal' is the direction of the bolts
void slottedTube(Tower& t, const TubeType& type, const Vec3& from, const Vec3& to, const Vec3& normal, const Slot& slot_from, const Slot& slot_to, In where);
// Head of a strut with a plate that is bolted to the lower flange of the outer stringer. 'to' is the end of its axis, 55 mm below the flange. The strut leads in the direction 'out' with this slope.
// along: direction of the stringer, up: normal of its flange
void strutHead(Tower& t, const Vec3& to, const Vec3& out, double slope, const Slot& slot, const Vec3& along, const Vec3& up, In where);

// ---- sections that are cut to a mitre at the corners of the facets
Mesh sweepHollow(const std::vector<std::vector<Vec3> >& outer, const std::vector<std::vector<Vec3> >& inner);		// both have the same number of points
struct MitredSection
{
	std::vector<Mesh> pieces, welds;			// a weld between each two pieces
	std::vector<double> lengths;
};
// 'rings' are the sections at the ends and in the corners, 'setback' is the distance of each point of the section from the plane of the mitre: small at the root of the weld, larger at the outer side.
// loop: the last ring is joined with the first one
MitredSection mitred(const Polygon& section, const std::vector<double>& setback, const std::vector<std::vector<Vec3> >& rings, bool loop = false);
// The same for a tube, with the thickness of its wall
MitredSection mitredTube(double wall, const std::vector<std::vector<Vec3> >& outer, const std::vector<std::vector<Vec3> >& inner);

// Plate with edges that are cut to other planes
PartDef* cutPlate(Author& a, Kind kind, const std::string& description, Polygon outline, double thickness, const std::string& style, const std::vector<Vec3>& holes, const std::vector<Cut>& cuts);
// Rolled section with skew ends, along z. The normals point away from the member
PartDef* cutMember(Author& a, Kind kind, const std::string& description, const std::string& section, double length, const Vec3& start_normal, const Vec3& end_normal);
