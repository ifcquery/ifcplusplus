#pragma once

#include "Plants.h"

// Paving, planted beds and equipment of the open spaces around the buildings

constexpr double MODULE = 450;				// half a paving slab. All beds follow this grid
constexpr double FIELD = 6 * MODULE;		// paving slabs are placed in fields of 2.7 x 2.7 m
constexpr double SURFACE = -15, STONE = 60, BEDDING = 45, SUBBASE = 350;	// top of the paving, thickness of the layers
constexpr double UNDER_STONE = SURFACE - STONE, UNDER_BEDDING = UNDER_STONE - BEDDING;

enum class Edge { KERB, CORTEN, CONCRETE, STONE_WALL };
struct Bed
{
	Rect r;
	Edge edge;
	bool planted;		// with grasses and shrubs, otherwise lawn
};

// Convex areas without paving
class Obstacles
{
public:
	void add(const Polygon& convex) { polygons.push_back(convex); boxes.push_back(bounds(convex)); }
	std::vector<Polygon> rest(const Polygon& convex) const;		// what is left of a convex polygon, in convex pieces without splinters

private:
	std::vector<Polygon> polygons;
	std::vector<Rect> boxes;
};

class Outdoor
{
public:
	Outdoor(Building& building, int ground_floor, int seed) : a(building.a), flora(building.a), site(building.a.siteContainer()), random(seed), lighting(building), ground(ground_floor) {}

protected:
	Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "") { return a.box(x0, y0, z0, x1, y1, z1, style); }
	Element light(PartDef* part, const Frame& at) { const Element e = a.place(part, at, site); a.assign(lighting.system(Flow::LIGHTING, ground), e); return e; }
	// slabs 900 x 450 in running bond, with a joint of 5 mm. inside: convex pieces of the paved area, empty: everywhere
	void pavingField(double x0, double y0, bool dark, int variant, const Obstacles& obstacles, const std::vector<Polygon>& inside = {});
	void bed(const Bed& b);
	PartDef* uplight();
	PartDef* bench();
	PartDef* lampPost();
	PartDef* bollard();
	PartDef* litterBin();

	Author& a;
	Plants flora;
	int site;
	Random random;

private:
	Building& lighting;
	int ground;
};
