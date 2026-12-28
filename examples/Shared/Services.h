#pragma once

#include "Network.h"

// Building services that are the same in the example buildings: media, devices, machines, and the pipes of the toilets beside the main core

// in one array: the network treats them in this order
inline const Medium MEDIA[] = {
	{ Flow::CHILLED_WATER, "chilled water, flow, insulated", "P235GH", "pipe chilled" },
	{ Flow::CHILLED_WATER, "chilled water, return, insulated", "P235GH", "pipe chilled return", Medium::PIPE, true },
	{ Flow::HEATING, "heating, flow, insulated", "P235GH", "pipe heating" },
	{ Flow::HEATING, "heating, return, insulated", "P235GH", "pipe heating return", Medium::PIPE, true },
	{ Flow::CHILLED_WATER, "recooling water, flow", "P235GH", "pipe water" },
	{ Flow::CHILLED_WATER, "recooling water, return", "P235GH", "galvanised", Medium::PIPE, true },
	{ Flow::SPRINKLER, "sprinkler water", "P235GH", "pipe sprinkler" },
	{ Flow::COLD_WATER, "cold water", "1.4401", "pipe water" },
	{ Flow::SUPPLY_AIR, "supply air", "S250GD", "duct", Medium::DUCT },
	{ Flow::EXTRACT_AIR, "extract air", "S250GD", "duct extract", Medium::DUCT, true },
	{ Flow::WASTE_WATER, "waste water, cast iron", "EN-GJL-150", "pipe waste", Medium::PIPE, true },
	{ Flow::ELECTRICAL, "power and data cables", "S250GD", "tray", Medium::TRAY },
	{ Flow::SPRINKLER, "fire fighting water, wet riser", "1.4401", "pipe sprinkler" },
};
inline const Medium &CHILLED = MEDIA[0], &CHILLED_RETURN = MEDIA[1], &HEATING = MEDIA[2], &HEATING_RETURN = MEDIA[3], &COOLING = MEDIA[4], &COOLING_RETURN = MEDIA[5], &FIRE_WATER = MEDIA[6], &COLD_WATER = MEDIA[7], &SUPPLY = MEDIA[8], &EXTRACT = MEDIA[9], &WASTE = MEDIA[10], &CABLES = MEDIA[11], &HYDRANTS = MEDIA[12];
inline const Vec3 UP = { 0, 0, 1 }, DOWN = { 0, 0, -1 }, EAST = { 1, 0, 0 }, WEST = { -1, 0, 0 }, NORTH = { 0, 1, 0 }, SOUTH = { 0, -1, 0 };
inline const Size MAIN_DUCT = { 500, 300 }, TRAY = { 300, 60 };
inline const Size MAIN_CHILLED = { 76.1 }, BRANCH_CHILLED = { 35 }, MAIN_FIRE = { 88.9 }, BRANCH_FIRE = { 42.4 }, HEAD = { 21.3 };

class BuildingServices
{
public:
	explicit BuildingServices(Building& building) : t(building), a(building.a), net(building) {}

protected:
	double z(int level) const { return t.floors[level]; }
	Element device(int level, Flow flow, PartDef* part, const Frame& at)
	{
		const Element e = a.place(part, at, t.where(level, at.o.x, at.o.y));
		a.assign(t.system(flow, level), e);
		return e;
	}
	Element machine(Kind kind, int level, Flow flow, const std::string& name, const std::string& description, double weight, const std::vector<Body>& bodies, const Frame& at, const std::vector<Property>& properties = {});

	// ---- devices
	PartDef* sprinkler();
	PartDef* diffuser();						// 245 mm high, connected from above
	PartDef* extractGrille(double height);		// up to the duct
	PartDef* fireDamper(Size size);				// 500 mm long, along y
	PartDef* ledPanel();
	PartDef* smokeDetector();
	PartDef* loudspeaker();
	PartDef* accessPoint();
	PartDef* exitSign();
	PartDef* callPoint();
	PartDef* hoseReel();
	// Hoses from a pair of chilled water pipes to the ceiling rafts on both sides, 40 mm on both sides of the line. 'return_first': the return pipe has the lower coordinate. 'above': height of the pipes above the rafts
	void hoses(int level, double height, double x0, double y0, bool along_y, const std::vector<Raft>& rafts, bool return_first = false, double above = 53);
	void distributionRooms(int level, double wall = 22300);			// boards and data racks in the two rooms of the main core
	Element switchboard(int level, const std::string& name, const std::string& description, int fields, double weight, const Frame& at);

	// ---- toilets
	void sanitary(int level, const Branch& cold_water);
	void toiletExhaust(int first, int last, double fan);		// levels, and the height of the fan
	// Stacks behind the toilets. path: from the end of the collector to the sewer. Returns its last pipe
	Element wasteWater(int first, int last, double collector, double top, const std::vector<Vec3>& path);

	// ---- machines
	std::vector<Body> chillerBody();
	std::vector<Body> exchangerBody();
	std::vector<Body> pumpBody();
	std::vector<Body> vesselBody();
	std::vector<Body> transformerBody();
	std::vector<Body> generatorBody();
	std::vector<Body> waterMeterBody();
	std::vector<Body> airHandlerBody(double length);	// the ducts are connected at x = 0
	std::vector<Body> coolerBody();

	Building& t;
	Author& a;
	Network net;

private:
	const SanitaryDevice& sanitaryAt(int level, double x, double y) const;
	std::vector<std::pair<double, Element> > basins(const SanitaryDevice& table) const;
	std::vector<std::pair<double, Element> > urinals(int level) const;
};
