#pragma once

#include "../../Shared/Services.h"
#include "GlassTower.h"

// Building services of GlassTower.
//
// The mains of the high prism lie south of core 1 above the lower ceiling and run along x, those of the low prism run along y above its lower ceiling.
// All mains and branches follow the grid, they end in front of the slanting glass. The branches run below the beams (pipes) or through their web openings (ducts).
// Pipes that cross a duct pass above it between two beams, on the ground floor below it.
//
// The air of the high prism comes through the southern air shaft, the air of the low prism and of the hall through the northern one.
// The sprinklers have two risers in different shafts. Neighbouring storeys are connected with different ones.
class TowerServices : BuildingServices
{
public:
	explicit TowerServices(GlassTower& tower) : BuildingServices(tower), t(tower) {}
	void build();

private:
	struct Spot : CeilingDevice { bool served = false; };		// z: height of the ceiling in the building
	struct Floor
	{
		int level;
		double main, high, over;		// ducts and mains, pipes above the toilets and in the low prism, ducts that cross a duct
		double branch, cross, web;		// branch pipes, branch pipes that cross others, branch ducts
		double hall;					// pipes just above the lower ceiling
		double trunk = 0;				// end of the mains in the low prism, y
		bool low = false;				// offices in the low prism
		std::vector<Spot> spots;
		std::vector<CooledRaft> rafts;
		std::vector<bool> cooled;
	};
	struct CooledLine				// between two rows of rafts, with a flow and a return pipe
	{
		double lo = 1e9, hi = -1e9;		// first and last hose
		std::vector<Raft> rafts;		// with the places of the hoses
		bool empty() const { return rafts.empty(); }
	};
	using Path = std::vector<Vec3>;

	// ---- pipes and ducts
	static Path clean(const Path& path);		// without points that are not corners
	Element pipe(const Medium& m, const Floor& f, const Element& from, const Path& path, Size size) { return net.run(m, f.level, from, clean(path), size); }
	// Along the path, then straight on in the direction d with branches at these points. Ends behind the last one, or at 'end' along d
	void line(const Medium& m, const Floor& f, const Element& from, Path path, const Vec3& d, Size size, std::vector<Branch>& branches, const Path& at, double end = -1e9);
	void sprinklers(const Floor& f, const Element& from, const Path& path, const Vec3& d, const std::vector<Spot>& spots, std::vector<Branch>* more = nullptr, const Path& more_at = {}, double end = -1e9, Size size = BRANCH_FIRE);
	void head(const Floor& f, const Spot& s, const Element& tee, const Vec3& from);
	Element damper(const Medium& m, const Floor& f, Size size, const Element& from, const Vec3& wall, const Vec3& d, Vec3& end);		// in a fire wall, whose axis is at this point
	static double damperStart(Size size) { return size.round() ? 210 : 300; }		// distance from the axis of the wall
	void outlet(const Floor& f, const Spot& s, const Element& from, const Path& path, Size size = { 160 });
	template <class Condition> std::vector<Spot> take(Floor& f, InCeiling type, Condition condition)
	{
		std::vector<Spot> list;
		for (Spot& s : f.spots) { if (!s.served && s.type == type && condition(s)) { s.served = true; list.push_back(s); } }
		return list;
	}
	// The rafts on both sides of a line that are not cooled yet, as far as hoses between lo and hi can reach them
	template <class Condition> CooledLine cool(Floor& f, double at, bool along_y, double lo, double hi, Condition condition);
	double hosePlace(const CooledRaft& r, double at, bool along_y, double lo, double hi) const;
	void openings();						// in the fire walls
	bool column(int level, double x, double y0, double y1) const;	// a column stands on this line
	bool belowRaft(const Floor& f, const CooledRaft& r, double x, double y, double half_x, double half_y) const;	// space for a lamp or a detector beside the columns and walls

	// ---- floors
	void risers();
	void floor(int level);
	void feedPipes(Floor& f);
	void southAir(Floor& f);
	void southPipes(Floor& f);
	void loungePipes(Floor& f, const std::vector<Branch>& tees, bool first);		// ground floor, in the east
	void hall(Floor& f);
	void sharedRooms(Floor& f, const Branch& supply, const Branch& extract);
	void northAir(Floor& f);
	void northPipes(Floor& f);
	void trays(Floor& f);
	void electrical(Floor& f);
	void doors(int level);
	void hoseReels();
	// ---- ServicesPlant.cpp
	void winterGarden();
	void basementPipes();					// from the shaft to the plant rooms
	void heatingPlant();
	void coolingPlant();
	void waterSupply();
	void sprinklerCentre();
	void electricalPlant();
	void basementSprinklers();
	void plantFloor();
	void checkSprinklers();
	// Pumps side by side below two headers. The branches lead to the plant and to the rooms
	void pumps(const Medium& m, const std::string& name, double weight, double size, double y, const std::vector<Branch>& plant_side, const std::vector<Branch>& room_side);
	std::vector<Spot> headsAlong(int level, const Vec3& from, const Vec3& d, double reach, double height, const Path& blocked) const;		// in each room that the line passes
	void basementLine(Floor& f, const Element& from, const Path& path, const Vec3& d, double reach, std::vector<Branch>* more = nullptr, const Path& more_at = {}, Size size = BRANCH_FIRE);

	GlassTower& t;
	std::map<std::pair<const Medium*, int>, Branch> outlets;				// of the risers: medium and level
	std::map<std::pair<bool, int>, Branch> supplyOutlet, extractOutlet;		// north or south, and level
	std::map<int, Branch> secondRiser;										// of the sprinklers
	std::vector<Network::Piece> dampers;
	size_t raftsCooled = 0, raftsPlain = 0;
};

// Risers in the pipe shaft of core 1
struct PipeRiser { const Medium* medium; double x, y, size; int from, to; };
extern const PipeRiser RISER_CHILLED, RISER_RETURN, RISER_FIRE, RISER_WATER, RISER_WATER_HIGH, RISER_COOLING, RISER_COOLING_RETURN, RISER_HEATING, RISER_HEATING_RETURN;
constexpr double RISER_FIRE_SIZE = 114.3, WET_RISER_SIZE = 88.9;
constexpr double BASEMENT_WATER = 2935;		// axis of the cold water in B2 above the floor
constexpr double GARDEN_FEED = 3380;			// axis of the heating pipes to the winter garden in B1
