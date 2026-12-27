#pragma once

#include <functional>
#include <set>

#include "Furniture.h"
#include "Tower.h"

// Rooms, partitions, floors, ceilings and furniture. Rooms are planned first, then what stands in them is placed, so that each piece belongs to its room.
class FitOut
{
public:
	explicit FitOut(Tower& tower) : t(tower), a(tower.a), f(tower.a), random(11) {}
	void build();

private:
	// ---- rooms and walls
	int room(int level, const std::string& name, const std::string& use, const Region& region, int persons, double height = 0, bool public_area = false);
	int room(int level, const std::string& name, const std::string& use, const Rect& r, int persons, double height = 0, bool public_area = false) { return room(level, name, use, Region{ rect(r.x0, r.y0, r.x1, r.y1), {} }, persons, height, public_area); }
	void openRooms(int level, const std::vector<std::pair<std::string, Rect> >& zones, const std::string& use, int persons, bool public_area = false);	// what is left of the zones after the closed rooms are cut out
	void coreRooms(int level);
	struct DoorAt { double at; DoorType type; std::string rating; double width = 1010; };	// distance from the start of the wall
	enum class WallType { GLASS, ACOUSTIC, PLASTER, FIRE, MASONRY };
	void wall(int level, const Pt& from, const Pt& to, WallType type, const std::vector<DoorAt>& doors = {}, double height = 0);
	// ---- floors and ceilings
	struct Patch { Rect r; std::string style; };
	void raisedFloor(int level, const std::string& style, const std::vector<Patch>& patches);
	void solidFloor(int level, const Region& region, const std::string& material, const std::string& style, double thickness = 20, const std::vector<Polygon>& surface_voids = {});	// other holes in the surface than in the screed
	void rafts(int level, const std::vector<Rect>& keep_out, const std::string& style = "ceiling white");
	void lowCeiling(int level, const Rect& r, bool along_x, const std::string& style = "ceiling white");
	void plainCeiling(int level, const Rect& r, double height, const std::string& style = "ceiling white", double thickness = 20);
	void downlight(int level, double x, double y, double height);
	void ceilings(int level, const std::vector<Rect>& keep_out);
	// ---- groups of furniture. The frame lies on the floor
	Element put(PartDef* part, int level, const Frame& at) { return a.place(part, at, t.where(level, at.o.x, at.o.y)); }
	void cluster(int level, const Frame& at);						// four desks, in the middle of the group. x: across the desks
	// at: corner, facade side of the room at y = 0. facade_x: 1 or 2 if the side x = 0 or x = width is a facade. shared: another room follows at y = depth
	void meetingRoom(int level, const Frame& at, double width, double depth, char door_side, int persons, const std::string& name, int facade_x = 0, bool shared = false);
	std::vector<Rect> wall_holes;					// for the next wall: x along the wall and height above the floor
	void cellOffice(int level, const Frame& at, double width, double depth);
	void lounge(int level, const Frame& at, int variant);			// 3.6 x 2.6 m around the origin
	void highTable(int level, const Frame& at, bool lamps);
	void hub(int level, const Frame& at, char module, int number);
	void chairs(int level, const Frame& table, double length, double width, const std::string& fabric, bool heads);
	// ---- storeys
	void officeFloor(int level);
	void sanitaryRooms(int level);
	void conferenceFloor();
	void groundFloor();
	void mainStair();
	void basement();
	void roofTerrace();

	std::string fabric() { const char* names[] = { "fabric grey", "fabric petrol", "fabric rust", "fabric mustard", "fabric sand" }; return names[random.below(5)]; }
	double z(int level) const { return floorLevel(level); }

	Tower& t;
	Author& a;
	Furniture f;
	Random random;
	std::map<int, std::vector<Rect> > closed;		// closed rooms and shafts of each level
	std::map<int, int> room_number;
	std::set<std::string> built;					// walls
	std::vector<Rect> obstacles;					// walls that go up through the ceiling rafts
	std::vector<std::function<void()> > later;		// what is placed when the rooms are known
};
