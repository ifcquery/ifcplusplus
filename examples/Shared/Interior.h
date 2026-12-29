#pragma once

#include <functional>
#include <set>

#include "Furniture.h"

// Rooms, partitions, finished floors, ceilings and groups of furniture that OfficeTower and GlassShards have in common.
// Rooms are planned first, then what stands in them is placed, so that each piece belongs to its room.
class Interior
{
protected:
	Interior(Building& building, int seed) : t(building), a(building.a), f(building.a), random(seed) {}
	virtual ~Interior() = default;
	virtual double ceilingHeight(int level) const = 0;		// above the finished floor
	virtual double mainHeight(int level) const = 0;			// axis of the main ducts
	virtual int floorNumber(int level) const = 0;			// 1: ground floor, -1: first basement

	// ---- rooms and walls
	int room(int level, const std::string& name, const std::string& use, const Region& region, int persons, double height = 0, bool public_area = false);
	int room(int level, const std::string& name, const std::string& use, const Rect& r, int persons, double height = 0, bool public_area = false) { return room(level, name, use, Region{ rect(r.x0, r.y0, r.x1, r.y1), {} }, persons, height, public_area); }
	struct DoorAt { double at; DoorType type; std::string rating; double width = 1010; };	// distance from the start of the wall
	enum class WallType { GLASS, ACOUSTIC, PLASTER, FIRE, MASONRY, FIRE_120, FIRE_GLASS };
	// end: plane at the end of the wall, where it meets a slanting facade. Returns an invalid element if the wall has already been built
	Element wall(int level, const Pt& from, const Pt& to, WallType type, const std::vector<DoorAt>& doors = {}, double height = 0, const Cut* end = nullptr);
	// ---- floors and ceilings
	void solidFloor(int level, const Region& region, const std::string& material, const std::string& style, double thickness = 20, const std::vector<Polygon>& surface_voids = {});	// other holes in the surface than in the screed
	void plainCeiling(int level, const Rect& r, double height, const std::string& style = "ceiling white", double thickness = 20, const std::vector<Pt>& sprinklers = {});
	void downlight(int level, double x, double y, double height);
	void tubeLight(int level, double x, double y, double z);
	virtual bool toiletsWithPipes(int level) const { return floorNumber(level) > 0; }		// with openings in the walls for them
	virtual std::vector<Pt> lobbySprinklers() const { return {}; }		// in the ceiling of the lift lobby
	void liftLobby(int level, double height);						// ceiling, lamps and sign of the lobby between the lifts of core 1
	// ---- groups of furniture. The frame lies on the floor
	Element put(PartDef* part, int level, const Frame& at) { return a.place(part, at, t.where(level, at.o.x, at.o.y)); }
	void cluster(int level, const Frame& at);						// four desks, in the middle of the group. x: across the desks
	// at: corner, facade side of the room at y = 0. facade_x: 1 or 2 if the side x = 0 or x = width is a facade. shared: another room follows at y = depth
	void meetingRoom(int level, const Frame& at, double width, double depth, char door_side, int persons, const std::string& name, int facade_x = 0, bool shared = false);
	void cellOffice(int level, const Frame& at, double width, double depth);
	void lounge(int level, const Frame& at, int variant);			// 3.6 x 2.6 m around the origin
	void highTable(int level, const Frame& at, bool lamps);
	void hub(int level, const Frame& at, char module, int number, int facade_x = 0);
	void chairs(int level, const Frame& table, double length, double width, const std::string& fabric, bool heads);
	// ---- toilets beside core 1
	void sanitaryRooms(int level);
	Element sanitaryDevice(int level, PartDef* part, const Frame& at, double spread = 0);
	// ---- stairs
	void mainStair(int level, const Frame& base, double height, int n, double going, double landing, double width);
	void balustrade(int level, const Pt& from, const Pt& to);

	std::string fabric() { const char* names[] = { "fabric grey", "fabric petrol", "fabric rust", "fabric mustard", "fabric sand" }; return names[random.below(5)]; }
	double z(int level) const { return t.floors[level]; }

	Building& t;
	Author& a;
	Furniture f;
	Random random;
	std::map<int, std::vector<Rect> > closed;		// closed rooms and shafts of each level
	std::map<int, int> room_number;
	std::set<std::string> built;					// walls
	std::vector<Rect> wall_holes;					// for the next wall: x along the wall and height above the floor
	std::vector<Rect> wall_notches;					// the same for beams that the wall is built around
	std::vector<std::function<void()> > later;		// what is placed when the rooms are known
};
