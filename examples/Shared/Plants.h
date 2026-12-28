#pragma once

#include "Furniture.h"

// Trees, shrubs, rocks and seats. Each variant is modelled once and then placed again
class Plants
{
public:
	explicit Plants(Author& author) : a(author) {}
	PartDef* rock(int variant);			// 0-3: 0.4 m, 4-7: 0.6 m, 8-11: 1 m
	PartDef* clump(int variant);		// 0, 1: iris, 2: fern, 3: sedge
	PartDef* azalea(int variant);		// clipped shrub
	PartDef* maple(int variant);
	PartDef* pine(bool small);
	PartDef* bamboo(int variant);
	PartDef* planting(int variant);		// 9 plants on 1.35 x 1.35 m
	PartDef* tree(int variant);			// 0-3: several stems, 10-12: large tree
	PartDef* seat(double length);

private:
	Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "") { return a.box(x0, y0, z0, x1, y1, z1, style); }
	Author& a;
	std::map<std::string, PartDef*> made;
	std::map<int, PartDef*> plantings, tree_parts;
};
