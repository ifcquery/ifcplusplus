#pragma once

#include <array>
#include <vector>

#include <ifcpp/authoring/Geometry.h>
#include <ifcpp/authoring/Sections.h>

using namespace ifcpp;

// Weld beads as closed meshes. A bead has a triangular cross section: its root lies in the corner between two parts, its two legs lie on their surfaces.

// One cross section of a bead: the root, the end of the leg on the first part, the end of the leg on the second part
using BeadSection = std::array<Vec3, 3>;

// Closed mesh through the cross sections. loop: the last section is joined to the first one. Else both ends are flat
Mesh sweepBead(const std::vector<BeadSection>& sections, bool loop = false);

// Line of the root of a bead on a plane
struct BeadPath
{
	std::vector<Pt> points;
	bool loop = false;
	// Where another bead goes on at an end, the two meet in the plane that halves their corner. 'before' and 'after' are the next points of the other bead
	bool has_before = false, has_after = false;
	Pt before, after;

	double length() const;
};

// Bead in the corner between a plane and a part that stands on it. The path lies in the xy plane of 'plane', the bead lies on its right side when one looks
// against the z axis. The surface of the part rises from the path along 'up', a direction of the length 1 in the coordinates of the plane
Mesh bead(const Frame& plane, const BeadPath& path, double leg_on_plane, double leg_up, const Vec3& up = { 0, 0, 1 });

// Two beads along the edge of a plate that stands on a plane: the edge runs along x from x0 to x1, the plate is 'thickness' thick around y = 0.
// gap: between the edge of the plate and the plane, the beads bridge it. up: the direction of the plate, if it does not stand square on the plane
std::vector<Mesh> edgeBeads(const Frame& plane, double x0, double x1, double thickness, double leg, double gap = 0, const Vec3& up = { 0, 0, 1 });

// Outline of a rolled I section where it meets a plate, counter clockwise, with the root radii. x across the flanges, y along the web.
// stretch: 1 / cos of the angle, if the plate is not square to the member: the outline is longer in this direction
class SectionContour
{
public:
	explicit SectionContour(const SteelSection& section, double stretch_y = 1, double stretch_x = 1, int arc_segments = 6);

	BeadPath around() const;
	// side +1: the side of +x. From root radius to root radius, with the radii
	BeadPath web(int side) const;
	// flange +1: the flange at +y. Around the flange, from root radius to root radius
	BeadPath flange(int flange) const;
	// The same, but the outer face is left free between x0 and x1: two beads
	std::vector<BeadPath> flangeWithGap(int flange, double x0, double x1) const;
	// inner faces of a flange, on both sides of the web
	std::vector<BeadPath> flangeInside(int flange) const;
	// between the flanges on one side of the web: for a plate that is as large as the section
	BeadPath between(int side) const;
	// the same with the tips of the flanges: for a plate that ends at the outer faces of the flanges
	BeadPath side(int side) const;

	double yOuter(int flange) const { return flange * h / 2 * ky; }
	double yInner(int flange) const { return flange * (h / 2 - tf) * ky; }

private:
	// from the corner 'from' to the corner 'to', the corners are counted along the outline
	BeadPath part(int from, int to, bool mitre_start, bool mitre_end) const;

	double h, b, tw, tf, r, kx, ky;
	std::vector<Pt> points;
	int corner[16];
};

// circle around the origin, counter clockwise: the outline of a tube. The corners lie outside of the circle, so the bead does not cut into the tube
BeadPath circlePath(double radius, int segments = 32);

// A flange on a plate, with a single bevel butt weld. In the coordinates of the plate (z into the member): the flange reaches from x0 to x1,
// its inner face is at y_inner and its outer face at y_outer on the plate, its surfaces rise from the plate along 'up'
struct BevelJoint
{
	double x0 = 0, x1 = 0, y_inner = 0, y_outer = 0;
	Vec3 up = { 0, 0, 1 };
	double angle = 45;		// degrees, between the bevel and the plate
	double root_face = 2;	// part of the flange that stays, measured from the inner face
	double cap = 5;			// leg on the plate of the fillet weld that covers the butt weld

	// where the bevel begins on the plate, and where it ends on the outer face of the flange
	Vec3 root(double x) const;
	Vec3 edge(double x) const;
	// plane that cuts the bevel off the flange: a point and the normal to the side that is removed
	Vec3 cutPoint() const;
	Vec3 cutNormal() const;
	// the weld that fills the bevel, with its cap
	Mesh groove() const;
};
