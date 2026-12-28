#pragma once

#include "Facade.h"
#include "Interior.h"

// ---- plan of the floors, used by FitOut.cpp and PublicFloors.cpp
const double INF = 1e5, MIDDLE = (GAP_0 + GAP_1) / 2;		// the high prism ends before the middle of the gap
const double HALL_WEST = 11250, UNITS = 24750;		// x of the walls between hall and unit A, and between the units A and B
const double HALL_LOW = 28200;						// y of the wall between the hall and unit C
const double EAST = 37500, EAST_DOOR = 15038.1, EAST_MIDDLE = 18596.6, EAST_END = 22388.9;	// walls of the shared rooms. They meet the mullions of the slanting glass
const double LOW_ZONE_WEST = 6960, LOW_ZONE_EAST = 37950;			// ends of the lower ceiling below the main ducts in the south
const Rect VESTIBULE_1 = { HALL_WEST, 13300, 13300, 18375 }, VESTIBULE_2 = { 23000, 22700, 30750, GAP_0 - 330 };
const Rect TOILETS = WC_BLOCK;
const double EDGE_BEAM = 315;						// height of the edge beams with some space
const double BRIDGE_END = 197;						// end of the walls at the corner posts of the bridge
const double TRUNK_0 = 23250, TRUNK_1 = 25950;		// lower ceiling in the low prism
const char* const FIRE_DOOR = "EI2 30-C5-S200";

inline Polygon clipRect(Polygon p, const Rect& r)
{
	p = clip(p, { r.x0, 0 }, { r.x0, -1000 }, true);
	p = clip(p, { r.x1, 0 }, { r.x1, 1000 }, true);
	p = clip(p, { 0, r.y0 }, { 1000, r.y0 }, true);
	return clip(p, { 0, r.y1 }, { -1000, r.y1 }, true);
}
inline bool free(const Polygon& p, double x, double y, double half)
{
	return contains(p, x - half, y - half) && contains(p, x + half, y - half) && contains(p, x + half, y + half) && contains(p, x - half, y + half);
}
inline Polygon moved(Polygon p, double x, double y)
{
	for (Pt& q : p) { q = { std::round((q.x - x) * 10) / 10, std::round((q.y - y) * 10) / 10 }; }
	return p;
}

// The interior of GlassTower. All rooms and mains follow the grid, only what stands at the glass follows its angles.
//
// An office floor has three units of less than 400 m2: A in the west and south-west, B in the south-east, C in the low prism. They open to a hall between
// the prisms with the lifts, the toilets and two shared rooms. From the hall, each safety stair is reached through its own vestibule.
class FitOut : Interior
{
public:
	explicit FitOut(GlassTower& tower) : Interior(tower, 17), t(tower), high(facadeEdges(HIGH_PRISM)), low(facadeEdges(LOW_PRISM)) {}
	void build();

private:
	double ceilingHeight(int level) const override { return ::ceilingHeight(level); }
	double mainHeight(int level) const override { return ::mainHeight(level); }
	bool toiletsWithPipes(int) const override { return true; }
	std::vector<Pt> lobbySprinklers() const override { return { { LOBBY_SPRINKLERS, 14900 }, { LOBBY_SPRINKLERS, 18000 }, { LOBBY_SPRINKLERS, 21100 } }; }
	int floorNumber(int level) const override { return level < L1 ? level - L1 : level - L1 + 1; }

	// ---- rooms and walls
	// Union of the first rectangles without the second ones, as far as they are 'distance' behind the glass. lines: only what is on their left side
	using Lines = std::vector<std::pair<Pt, Pt> >;
	std::vector<Region> inside(int level, const std::vector<Rect>& rects, const std::vector<Rect>& voids, double distance, const Lines& lines = {}) const;
	void openRoom(int level, const std::string& name, const std::string& use, int persons, const std::vector<Rect>& rects, const Lines& lines = {}, double height = 0, bool public_area = false);	// without the closed rooms
	void coreRooms(int level);
	// Wall up to the floor above, built around the beams. facade: the wall ends at this glass wall
	void fireWall(int level, const Pt& from, Pt to, WallType type, const std::vector<DoorAt>& doors = {}, const FacadeEdge* facade = nullptr);
	void wallToGlass(int level, const Pt& from, const Vec3& direction, WallType type, const FacadeEdge& facade, const std::vector<DoorAt>& doors = {});
	static constexpr double WALL_END = 340;		// walls end here behind the glass. A narrow panel between the blinds connects them with the mullion
	Pt meet(const FacadeEdge& facade, const Pt& from, const Vec3& direction, double distance = WALL_END) const;		// where a line reaches this distance from the glass
	void connection(int level, const FacadeEdge& facade, const Pt& end, double height);
	static double joint(const FacadeEdge& facade, int k, bool y = true) { const Vec3 p = facade.f.point({ facade.mullion(k), WALL_END, 0 }); return y ? p.y : p.x; }		// of a wall that ends at a mullion
	void vestibule(int level, const Rect& outer);
	// ---- floors and ceilings
	void raisedFloor(int level, const std::vector<Rect>& rects, const std::string& style, const Lines& lines = {});
	struct Grid { double x0, dx, y0, dy; };
	Polygon area(int level, const Rect& r, double distance) const;		// part of a prism behind the glass
	void add(int level, InCeiling type, double x, double y, double z) { planned.push_back({ level, type, x, y, z }); }		// for the next ceiling
	void panels(int level, const Polygon& area, const Grid& grid, double height, bool metal);		// with the planned devices
	void rafts(int level, const Polygon& area, bool low_prism);
	// Ceiling panel of a small room at a slanting glass wall, parallel to it. room: at the glass, x along it. Between x0 and x1, with the places of the sprinklers and of the outlet
	void roomPanel(int level, const Frame& room, double x0, double x1, const std::vector<Pt>& sprinklers, const Pt& outlet);
	void strip(int level, const FacadeEdge& before, const FacadeEdge& e, const FacadeEdge& after, const Rect& limit, double width = STRIP);
	void strips(int level, bool high_prism, const std::vector<int>& edges, const Rect& limit, double width = STRIP);
	void bulkhead(int level, const Pt& from, const Pt& to);
	static constexpr double FACADE_GAP = 330, STRIP = 370;			// ceilings end in front of the blinds, a closed strip follows, then the grid begins
	// ---- storeys
	void officeFloor(int level);
	void hall(int level);
	void unitA(int level, bool cells);
	void unitB(int level, bool board);
	void unitC(int level, int plan);
	void sharedRooms(int level);
	void ceilingA(int level, double x1);
	void ceilingB(int level, double x0);
	void ceilingC(int level, int rows, double depth, double end = 0);
	void floorC(int level, const std::string& carpet);
	// ---- PublicFloors.cpp
	void groundFloor();
	void conferenceFloor();
	void winterGarden();
	void basement(int level);
	void plantFloor();
	void stoneFloor(int level, const std::vector<Rect>& rects, const std::string& material, const std::string& style, const std::vector<Rect>& voids = {});
	void checkRooms() const;
	void place() { for (const std::function<void()>& p : later) { p(); } later.clear(); }

	Frame at(int level, double x, double y, double angle = 0) const { return frameAt(x, y, z(level)).turned(angle); }
	Frame along(int level, const FacadeEdge& e, double s, double distance) const { return e.f.at(s, distance, z(level)); }		// beside a glass wall
	void table(int level, const Frame& at, const std::string& top, int seats);
	void plants(int level, const std::vector<Pt>& points) { for (const Pt& p : points) { put(f.plant(random.below(3)), level, at(level, p.x, p.y)); } }

	struct Piece { Polygon outline; std::vector<Vec3> columns; };
	std::vector<Piece> aroundColumns(int level, const Polygon& p, double gap) const;

	GlassTower& t;										// instead of the Building of the base class
	std::vector<FacadeEdge> high, low;
	std::vector<CeilingDevice> planned;
};
