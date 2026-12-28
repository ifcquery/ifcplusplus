#pragma once

#include <map>
#include <ostream>
#include <set>
#include <vector>

#include "Building.h"

// Ducts, pipes and cable trays: straight segments, bends and tees that are connected with ports

struct Size
{
	double w = 0, h = 0;		// h = 0: round, w is the outer diameter. Vertical rectangular ducts: w along x, h along y
	bool round() const { return h == 0; }
	double across(const Vec3& flow, const Vec3& direction) const;	// dimension of the cross section in this direction
};

struct Medium
{
	Flow flow;
	const char* name;
	const char* material;
	const char* style;
	enum { DUCT, PIPE, TRAY } type = PIPE;
	bool returns = false;		// flows from the ends to the plant
};

// Tee in a main
struct Branch
{
	double at = 0;				// distance from the start of the main
	Vec3 direction;
	Size size;
	bool both = false;			// a second branch on the opposite side
	// filled by main()
	Element tee;
	Vec3 end, end2;
};

class Network
{
public:
	explicit Network(Building& building) : t(building), a(building.a) {}

	// A run with bends at the corners of the path. Returns its last element, which is connected with 'from' at the first point
	Element run(const Medium& m, int level, const Element& from, const std::vector<Vec3>& path, Size size);
	// Straight main with tees. 'feed': distance of the point where the main is supplied. Returns its last element
	Element main(const Medium& m, int level, const Vec3& from, const Vec3& to, Size size, std::vector<Branch>& branches, double feed);
	// Ports in the direction of the flow, from the side of the plant to the side of the rooms
	void join(const Medium& m, int level, const Element& plant_side, const Element& room_side, const Vec3& point);
	Element device(const Medium& m, int level, PartDef* part, const Frame& at, const Element& from, const Vec3& point);
	// Connects an element with the side of a pipe or tray, at a point on its axis. An invalid element: the one with an end at 'other'
	void attach(const Medium& m, int level, const Vec3& on, const Element& element, const Vec3& other = {}, bool plant_side = false);
	// The network is supplied from here
	void plant(const Medium& m, const Element& e) { plants[&m].insert(e.id); }
	// Connects all ends that meet, with the direction of the flow as seen from the plant, and closes the ends of the mains with caps.
	// Throws an error if a part of a network has no connection with a plant
	void finish(std::ostream& log, bool dampers = false);

	static double stub(const Medium& m) { return m.type == Medium::DUCT ? 20 : 15; }
	// All straight pieces, to find where they pass through walls
	struct Piece { int level; Vec3 from, to; Size size; };
	const std::vector<Piece>& straightPieces() const { return pieces; }
	double branchEnd(const Medium& m, const Vec3& main_direction, const Vec3& branch, Size main) const { return main.across(main_direction, branch) / 2 + stub(m); }

private:
	Element segment(const Medium& m, int level, const Vec3& from, const Vec3& to, Size size);
	Element bend(const Medium& m, int level, const Vec3& corner, const Vec3& from, const Vec3& to, Size size, double leg);
	Element flatBend(const Medium& m, int level, const Vec3& corner, const Vec3& from, const Vec3& to, Size size, double leg, double turn);
	Element tee(const Medium& m, int level, const Vec3& centre, const Vec3& along, Size size, double half, const Branch& branch);
	std::string sizeName(const Medium& m, Size s) const;

	struct End
	{
		const Medium* medium;
		Element element;
		int level;
		Vec3 point, direction;		// out of the element
		Size size;
		bool used = false;
	};
	struct Attachment
	{
		const Medium* medium;
		int level;
		Vec3 on;
		Element element;
		Vec3 other;
		bool plant_side;
	};
	void addEnd(const Medium& m, int level, const Element& e, const Vec3& point, const Vec3& direction, Size size);
	void use(const Medium& m, const Element& e, const Vec3& point);
	Building& t;
	Author& a;
	std::vector<Piece> pieces;
	std::vector<End> ends;
	std::vector<Attachment> attachments;
	std::map<int, std::vector<size_t> > ends_of;				// element, its ends
	std::map<const Medium*, std::vector<std::pair<int, int> > > links;	// plant side, room side
	std::map<const Medium*, std::set<int> > plants;			// machines on the side of the plant
};
