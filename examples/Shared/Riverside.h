#pragma once

#include "Outdoor.h"

// The surroundings of both glass towers: the corner of Goerdelerring and Ranstaedter Steinweg in Leipzig with two open rivers, a stepped bank, a bridge,
// roads and the neighbouring buildings as simple blocks.
// Outlines of the buildings and of the Elstermuehlgraben from the parcel map of Saxony. Source: GeoSN, dl-de/by-2-0.
// Heights, levels, kerbs and lanes are assumptions.

constexpr double WATER = -2500, RIVER_BED = -3500, QUAY_FOOT = -4000, QUAY = 500, COPING = 150;		// levels and thickness of the river walls
constexpr double BANK_DEPTH = 5600;						// of the stepped bank
constexpr double BRIDGE_WIDTH = 4500, BRIDGE_DECK = 430;		// of the bridge, thickness of its deck

class Riverside : protected Outdoor
{
protected:
	// shift: of the outlines of the streets, in m. from_map: m from MAP_ORIGIN to the coordinates of the building.
	// plaza_end, ring_end, ihk_south: the paving with stone slabs ends here: x beside the neighbour, x at the Goerdelerring, y below the neighbour
	Riverside(Building& building, int ground_floor, const Pt& shift, Pt (*from_map)(double, double), double plaza_end, double ring_end, double ihk_south);

	void rivers();											// with the stepped bank and the bridge
	void railing(const Frame& edge, double from, double to);
	void treesAtTheRing();										// the row in the pavement along the Goerdelerring
	std::vector<Polygon> plazaPieces() const;					// the area with stone slabs, up to the kerbs, in convex pieces
	void outlinesOfNeighbours();								// no paving there
	void underPaving();											// the layers below the slabs
	void streets(const std::vector<Pt>& lawn);					// lawn: in the yard behind the slabs, in m
	void neighbours();
	PartDef* solid(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Region>& regions, double z0, double z1);
	Polygon mapped(const std::vector<Pt>& p) const;

	Obstacles stone, ground;		// without paving, and without the layers below it
	Polygon river, elster;			// their edges are numbered like the points in the lists, the water is on the left
	Frame bank_frame;				// wall of the new channel beside the bridge. x: upstream from the bend, y: towards the Goerdelerring
	const double plaza_end, ring_end, ihk_south;

private:
	// one edge of a channel. x: along the edge, y: towards the water
	struct QuayPart { double from, to, top; bool coping; };
	void channel(const std::string& name, const Polygon& water, const std::vector<size_t>& portals, const std::vector<std::pair<size_t, std::vector<QuayPart> > >& special);
	void bank(const Frame& edge, double first, double last);		// between two walls
	void bridge(const Frame& edge, double x);
	void culvert(const Frame& edge, double width, double corner_0, double corner_1, const std::string& name);
	std::vector<Pt> shifted(std::vector<Pt> p) const { for (Pt& q : p) { q = { q.x + shift.x, q.y + shift.y }; } return p; }

	const Pt shift;
	Pt (*const from_map)(double, double);
	std::vector<Pt> kerb_north, kerb_east, kerb_south, other_side;		// in m
	Kind quay, water, neighbour, deck;
};

Polygon metres(const std::vector<Pt>& p);		// to mm, counter clockwise
Frame edgeFrame(const Polygon& p, size_t i);
double edgeLength(const Polygon& p, size_t i);
Polygon inPlan(const Frame& f, const Rect& r);
double heightAt(const Pt& p, const Pt& q, double x);		// y of the line through p and q
