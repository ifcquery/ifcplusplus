#pragma once

#include "Interior.h"
#include "Tower.h"

// The interior of OfficeTower
class FitOut : Interior
{
public:
	explicit FitOut(Tower& tower) : Interior(tower, 11), t(tower) {}
	void build();

private:
	double ceilingHeight(int level) const override { return ::ceilingHeight(level); }
	double mainHeight(int level) const override { return ::mainHeight(level); }
	int floorNumber(int level) const override { return level == B1 ? -1 : level; }

	void openRooms(int level, const std::vector<std::pair<std::string, Rect> >& zones, const std::string& use, int persons, bool public_area = false);	// what is left of the zones after the closed rooms are cut out
	void coreRooms(int level);
	struct Patch { Rect r; std::string style; };
	void raisedFloor(int level, const std::string& style, const std::vector<Patch>& patches);
	void rafts(int level, const std::vector<Rect>& keep_out, const std::string& style = "ceiling white");
	void lowCeiling(int level, const Rect& r, bool along_x, const std::string& style = "ceiling white");
	void ceilings(int level, const std::vector<Rect>& keep_out);
	// ---- storeys
	void officeFloor(int level);
	void toilets(int level);
	void conferenceFloor();
	void groundFloor();
	void basement();
	void roofTerrace();

	Tower& t;										// instead of the Building of the base class
	std::vector<Rect> obstacles;					// walls that go up through the ceiling rafts
};
