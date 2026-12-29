#pragma once

#include <string>
#include <vector>

#include "Design.h"
#include "HallAuthor.h"
#include "Params.h"

// One hall on the site. Each part of the model is built by a function of its own, they share what is listed here
struct Hall
{
	HallAuthor& author;
	const HallParams& p;
	const DesignResult& design;	// the welds of the model are the ones of the structural design
	Frame origin;				// x along the hall, y across, z up, +-0.00 is the finished floor
	std::string name;
	int building = -1;
	int storeyFoundation = -1, storeyGround = -1, storeyRoof = -1;

	// steel that the foundations and the envelope connect to
	struct Column
	{
		Element element;
		int frame = 0, row = 0;
		bool outer = false, braced = false;
	};
	std::vector<Column> columns;
	struct GablePost
	{
		Element element;
		double x = 0, y = 0;	// axis of the post in the coordinates of the hall
	};
	std::vector<GablePost> gablePosts;

	// inner faces of the precast walls around the hall, in the coordinates of the hall
	double wallX0 = 0, wallX1 = 0, wallY0 = 0, wallY1 = 0;

	Hall(HallAuthor& a, const HallParams& params, const DesignResult& d) : author(a), p(params), design(d) {}
};

void buildSteel(Hall& hall);
void buildConcrete(Hall& hall);		// foundations, floor slab, loading dock, yard
void buildEnvelope(Hall& hall);		// walls, doors, loading docks, roof, drainage
void buildOffice(Hall& hall);		// the office building at the gable, a building of its own
