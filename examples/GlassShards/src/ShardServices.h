#pragma once

#include "../../Shared/Services.h"
#include "GlassShards.h"

// Building services of GlassShards.
//
// All mains start in the core and pass over the rear bridges. In the outer shards they run along the crack above the lower ceiling, in the sharp end of the
// middle shard along its middle. The branches run above the chilled rafts (pipes) or through the web openings of the beams (ducts).
// Pipes that cross a duct pass below it, just above the lower ceiling, or above it between the beams.
//
// The northern air shaft supplies the northern shard with its wing, the middle one and the hall beside it, the southern one the rest.
// The sprinklers have two risers in different shafts. Neighbouring storeys are connected with different ones.
class ShardServices : BuildingServices
{
public:
	explicit ShardServices(GlassShards& shards) : BuildingServices(shards), t(shards) {}
	void build();

private:
	struct Spot : CeilingDevice { bool served = false; };		// z: height of the ceiling in the building
	struct Floor
	{
		int level;
		bool ground;
		double ceiling, low;			// lower ceiling, pipes just above it
		double main, high;				// mains of the pipes in the outer shards, pipes above the toilets
		double duct, over, web, arm;	// main ducts, trays that cross them, branch ducts in the beams and below them
		double branch, cross, row;		// pipes above the rafts, pipes that cross others, pipes above the rafts in the sharp end of the middle shard
		std::vector<Spot> spots;
		std::vector<CooledRaft> rafts;
		std::vector<bool> cooled;
		bool has(const Side& s) const { return level < s.top(); }
		bool wing(const Side& s) const { return level < (s.south ? WING_S_ROOF : WING_N_ROOF); }
	};
	struct CooledLine				// between two rows of rafts, with a flow and a return pipe
	{
		double at = 0, lo = 1e9, hi = -1e9;		// first and last hose
		std::vector<Raft> rafts;		// with the places of the hoses
		bool empty() const { return rafts.empty(); }
	};
	using Path = std::vector<Vec3>;

	// ---- pipes and ducts
	static Path clean(const Path& path);		// without points that are not corners
	Element pipe(const Medium& m, const Floor& f, const Element& from, const Path& path, Size size) { return net.run(m, f.level, from, clean(path), size); }
	// Along the path, then straight on in the direction d with branches at these points. Ends behind the last one, or at 'end' along d. Returns its last part
	Element line(const Medium& m, const Floor& f, const Element& from, Path path, const Vec3& d, Size size, std::vector<Branch>& branches, const Path& at, double end = -1e9);
	void sprinklers(const Floor& f, const Element& from, const Path& path, const Vec3& d, const std::vector<Spot>& spots, std::vector<Branch>* more = nullptr, const Path& more_at = {}, double end = -1e9, Size size = BRANCH_FIRE);
	void head(const Floor& f, const Spot& s, const Element& tee, const Vec3& from);
	Element damper(const Medium& m, const Floor& f, Size size, const Element& from, const Vec3& wall, const Vec3& d, Vec3& end, double before = 300);		// in a fire wall, whose axis is at this point
	void outlet(const Floor& f, const Spot& s, const Element& from, const Path& path, Size size = { 160 });
	void grilles(const Floor& f, const std::vector<Spot>& spots, const std::vector<Branch>& branches);
	// Duct along y in the web openings of the beams, supplied from a main below it
	void rowOfOutlets(const Floor& f, const Branch& up, double x, double y, const std::vector<Spot>& spots, std::vector<Branch>* more = nullptr, const Path& more_at = {});
	Element tray(const Floor& f, const Path& path);		// from the core to a tray in a shard, returns its last part
	template <class Condition> std::vector<Spot> take(Floor& f, InCeiling type, Condition condition)
	{
		std::vector<Spot> list;
		for (Spot& s : f.spots) { if (!s.served && s.type == type && condition(s)) { s.served = true; list.push_back(s); } }
		return list;
	}
	std::vector<Spot> heads(Floor& f, double x0, double x1, double y0, double y1) { return take(f, InCeiling::SPRINKLER, [=](const Spot& s) { return s.x > x0 && s.x < x1 && s.y > y0 && s.y < y1; }); }
	// The rafts on both sides of a line along y that are not cooled yet, as far as hoses between lo and hi can reach them
	template <class Condition> CooledLine cool(Floor& f, double x, double lo, double hi, Condition condition);
	double hosePlace(const CooledRaft& r, double x, double lo, double hi) const;
	void openings();						// in the fire walls
	bool column(int level, double x, double y0, double y1) const;	// a column stands on this line
	bool belowRaft(const Floor& f, const CooledRaft& r, double x, double y, double half_x, double half_y) const;	// space for a lamp or a detector beside the columns and walls

	// ---- floors
	void risers();
	Floor begin(int level) const;			// heights and devices of a storey
	void floor(int level);
	void end(Floor& f);						// electrical installation, and what has no connection
	void feedPipes(Floor& f);				// above the toilets
	void hallAir(Floor& f, const Side& s);
	void hallSprinklers(Floor& f, const Side& s);
	void hallChilled(Floor& f, const Side& s);
	void middleAir(Floor& f, const Element& from, const Vec3& start, bool supply);
	void middleChilled(Floor& f, bool first, const Element& from, Path path);
	static double middleTurn(bool first) { return first ? 12700 : 12520; }		// x of the pipes to the sharp end of the middle shard
	void middleSprinklers(Floor& f, const Branch& from);
	void middleStair(Floor& f, const Branch& from);		// sprinklers around the main stair on the ground floor
	void middleTip(Floor& f, const Branch& from, bool first);
	void shardAir(Floor& f, const Side& s, const Element& from, const Vec3& start, bool supply);
	void shardChilled(Floor& f, const Side& s, const Branch& from, bool first);
	void shardSprinklers(Floor& f, const Side& s, const Branch& from);
	Path toShard(const Floor& f, const Side& s, const Branch& from, double y) const;
	void trays(Floor& f);
	void electrical(Floor& f);
	void doors(int level);
	void hoseReels();
	// ---- ServicesPlant.cpp
	void highestStorey();					// lounge and air handling
	void roof();
	void basementPipes();					// from the shaft to the plant rooms
	void heatingPlant();
	void coolingPlant();
	void waterSupply();
	void sprinklerCentre();
	void electricalPlant();
	void basementSprinklers();
	void checkSprinklers();
	// Pumps side by side below two headers. The branches lead to the plant and to the rooms
	void pumps(const Medium& m, const std::string& name, double weight, double size, double y, const std::vector<Branch>& plant_side, const std::vector<Branch>& room_side);
	std::vector<Spot> headsAlong(int level, const Vec3& from, const Vec3& d, double reach, double height, const Path& blocked) const;		// in each room that the line passes
	void basementLine(Floor& f, const Element& from, const Path& path, const Vec3& d, double reach, std::vector<Branch>* more = nullptr, const Path& more_at = {}, Size size = BRANCH_FIRE);

	GlassShards& t;
	std::map<std::pair<const Medium*, int>, Branch> outlets;				// of the risers: medium and level
	std::map<std::pair<bool, int>, Branch> supplyOutlet, extractOutlet;		// south or north, and level
	std::map<int, Branch> secondRiser;										// of the sprinklers
	std::map<double, CooledLine> cooledLines;								// in the sharp end of the middle shard, on the floor in work
	std::vector<Network::Piece> dampers;
	size_t raftsCooled = 0, raftsPlain = 0, unserved = 0;
};

// Risers in the pipe shaft
struct PipeRiser { const Medium* medium; double x, y, size; int from, to; };
extern const PipeRiser RISER_CHILLED, RISER_RETURN, RISER_FIRE, RISER_WATER, RISER_WATER_HIGH, RISER_HEATING, RISER_HEATING_RETURN;
constexpr double RISER_FIRE_SIZE = 114.3, WET_RISER_SIZE = 88.9;
constexpr double BASEMENT_WATER = 2935;		// axis of the cold water in B2 above the floor
inline const Size SHARD_DUCT = { 400, 250 }, PLANT_MAIN = { 1180, 780 };		// main ducts on the floors, ducts to the air handling units
inline double ductHeight(int level) { return level == L1 ? 4830 : 2950; }	// axis of the main ducts above the finished floor
