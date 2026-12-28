#pragma once

#include "../../Shared/Interior.h"
#include "Facade.h"

// ---- plan of the floors, used by FitOut.cpp and PublicFloors.cpp
const double INF = 1e5;
const double ROOM_SOUTH = 10500;					// wall of the shared rooms in both corners at the rear, y (mirrored in the south)
inline double roomWest(int level, const Side& s) { return level < s.top() ? 31605 : 31790.4; }		// their other wall ends at the corner of the bridge, or at a mullion
const double EDGE_BEAM = 315;						// height of the edge beams with some space
const double BRIDGE_END = 197;						// ends of the walls at the corner posts of the bridges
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

// The interior of GlassShards. All rooms and mains follow the grid, only what stands at the slanting glass follows its angle.
//
// An office floor has three units of less than 400 m2, one in each shard. The bridges connect them with a hall around the core, which has the lifts, the
// toilets and two shared rooms. From the hall, each safety stair is reached through its own vestibule.
class FitOut : Interior
{
public:
	explicit FitOut(GlassShards& shards) : Interior(shards, 23), t(shards) {}
	void build();

private:
	double ceilingHeight(int level) const override { return ::ceilingHeight(level); }
	double mainHeight(int level) const override { return ::mainHeight(level); }
	double lowerHeight(int level) const { return level == L1 ? ceilingHeight(level) : SPINE; }		// of the ceiling below the mains
	bool toiletsWithPipes(int) const override { return true; }
	std::vector<Pt> lobbySprinklers() const override { return { { LOBBY_SPRINKLERS, 14900 }, { LOBBY_SPRINKLERS, 18000 }, { LOBBY_SPRINKLERS, 21100 } }; }
	int floorNumber(int level) const override { return level < L1 ? level - L1 : level - L1 + 1; }

	// ---- rooms and walls
	enum Part { NORTHERN, MIDDLE_PART, SOUTHERN, WING_NORTH, WING_SOUTH };
	static Polygon limit(Part part, double distance);		// convex: a part of the floor, 'distance' behind its glass. The wings begin at the glass of the rear side of their shard
	std::vector<Polygon> parts(int level, double distance) const;
	static Polygon between(const Side& s, double x0, double x1, double distance, double d0);		// from the distance d0 in the outer shard to this distance behind the edge of the middle shard
	static Polygon bridge(const Side& s, bool rear, double distance, double d0) { return between(s, (rear ? REAR_0 : FRONT_0) + distance, (rear ? REAR_1 : FRONT_1) - distance, distance, d0); }
	using Lines = std::vector<std::pair<Pt, Pt> >;
	std::vector<Region> inside(const Polygon& limit, const std::vector<Rect>& rects, const std::vector<Rect>& voids) const;		// union of the first rectangles without the second ones
	void openRoom(int level, Part part, const std::string& name, const std::string& use, int persons, const std::vector<Rect>& rects, double height = 0, bool public_area = false);	// without the closed rooms
	void coreRooms(int level);
	// Wall up to the floor above, built around the beams. facade: goes on in its direction to the glass
	// edges: ranges of the wall below an edge beam
	void fireWall(int level, const Pt& from, Pt to, WallType type, const std::vector<DoorAt>& doors = {}, bool facade = false, const std::vector<std::pair<double, double> >& edges = {});
	void wallToGlass(int level, const Pt& from, const Vec3& direction, WallType type, const std::vector<DoorAt>& doors = {}, double height = 0);
	static constexpr double WALL_END = 340;		// walls end here behind the glass. A narrow panel between the blinds connects them with the mullion
	const std::vector<FacadeEdge>& edges(int level);
	const FacadeEdge& facadeAt(int level, const Pt& from, const Vec3& direction);		// the glass wall that this line reaches first
	static Pt meet(const FacadeEdge& facade, const Pt& from, const Vec3& direction, double distance = WALL_END);		// where a line reaches this distance from the glass
	static double jointNear(const FacadeEdge& facade, double x, int more = 0);			// x of a wall along y that ends at the next mullion
	void connection(int level, const FacadeEdge& facade, const Pt& end, double height);
	void vestibule(int level, const Rect& outer);
	void aroundEdgePlates(int level, Polygon& floor, double distance);		// notch at the sharp edge, where a steel plate carries the edge post
	// ---- floors and ceilings
	void raisedFloor(int level, const Polygon& limit, const std::vector<Rect>& rects, const std::string& style, const std::vector<Rect>& more_voids = {});
	struct Grid { double x0, dx, y0, dy; };
	static Grid whole() { return { 0, INF, 0, INF }; }
	void add(int level, InCeiling type, double x, double y) { planned.push_back({ level, type, x, y, 0 }); }		// for the next ceiling
	void panels(int level, const Polygon& area, const Grid& grid, double height, bool metal);		// with the planned devices. The area is convex
	void rafts(int level, const Polygon& area, double y0, const Rect& reach = { -INF, -INF, INF, INF });		// y0: a joint between two rows. reach: other sprinklers follow outside of it
	void board(int level, const Polygon& p, double height);			// plasterboard
	void bulkhead(int level, const Pt& from, const Pt& to);			// the lower ceiling is on the left side
	static constexpr double FACADE_GAP = 330, STRIP = 370;			// ceilings end in front of the blinds, a closed strip follows, then the grid begins
	void edgeStrip(int level, const Polygon& outline, size_t edge, const Rect& limit);	// closed strip along one side
	void shardCeiling(int level, const Side& s);
	void wingCeiling(int level);
	void middleCeiling(int level);
	void hallCeiling(int level, const Side& s, bool rooms);
	// ---- storeys
	void core(int level);
	void bridges(int level, const Side& s);
	void officeFloor(int level);
	void sharedRooms(int level);
	void hall(int level);
	void shard(int level, const Side& s, int plan);
	void sharpEnd(int level, const char* name = "Office west", const char* use = "Open office", int persons = 12);
	// ---- furniture. Groups are placed where they fit
	void beginFurniture(int level, const std::vector<Polygon>& areas);		// the doors, walls and columns must be known
	bool fits(const Frame& at, double x0, double y0, double x1, double y1);	// and marks the place as occupied
	void block(const Polygon& p) { occupied.push_back(p); }
	void block(const Rect& r) { occupied.push_back(rect(r.x0, r.y0, r.x1, r.y1)); }
	int desks(int level, const FacadeEdge& e, double s0, double s1, double distance);		// in a row parallel to the glass
	void seats(int level, const FacadeEdge& e, double s0, double s1, int variant);			// lounges, small tables and plants beside the glass
	bool tryPut(PartDef* part, int level, const Frame& at, double x0, double y0, double x1, double y1) { if (!fits(at, x0, y0, x1, y1)) { return false; } put(part, level, at); return true; }
	// ---- PublicFloors.cpp
	void groundFloor();
	void conferenceFloor();
	void cafeteria();
	void skyLounge();
	void basement(int level);
	void terraceFurniture();
	void tables(int level, const Rect& r, double step, const std::string& top, bool south = false);		// where they fit
	void foldedStair(int level);
	static std::vector<Polygon> basementParts(double distance);		// convex: below the northern shard, west and around the core, behind it, below the southern shard
	void stoneFloor(int level, const Polygon& limit, const std::vector<Rect>& rects, const std::string& material, const std::string& style, const std::vector<Rect>& voids = {});
	void checkRooms() const;
	void place() { for (size_t i = 0; i < later.size(); ++i) { later[i](); } later.clear(); }

	Frame at(int level, double x, double y, double angle = 0) const { return frameAt(x, y, z(level)).turned(angle); }
	Frame along(int level, const FacadeEdge& e, double s, double distance) const { return e.f.at(s, distance, z(level)); }		// beside a glass wall
	void table(int level, const Frame& at, const std::string& top, int seats);

	struct Piece { Polygon outline; std::vector<Vec3> columns; };
	std::vector<Piece> aroundColumns(int level, const Polygon& p, double gap) const;

	GlassShards& t;										// instead of the Building of the base class
	std::map<int, std::vector<FacadeEdge> > facades;
	std::vector<CeilingDevice> planned;
	std::vector<Polygon> room_areas, occupied;
};
