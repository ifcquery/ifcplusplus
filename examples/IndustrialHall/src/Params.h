#pragma once

#include <cmath>
#include <string>
#include <vector>

// All dimensions of the hall in one place. Lengths are in mm, levels are relative to the finished floor of the hall (+-0.00).
// The model (Steel.cpp, Concrete.cpp ...) and the structural design (Design.cpp) both read these values,
// so the design report always belongs to the model that is written.
//
// Axes:  x along the hall, frames stand on the axes 1, 2 ... at x = 0, 6000 ...
//        y across the hall, column rows A, B, C, D at y = 0, 24000 ...
//        z up
struct HallParams
{
	// ---- grid ---------------------------------------------------------------------------------------------------
	int numBays = 20;					// number of frames = numBays + 1
	double baySpacing = 6000;
	int numSpans = 3;					// the model is detailed for three spans, the ridge is in the middle of the centre span
	double span = 24000;
	double eavesHeight = 10000;			// system point of the frame corner: column axis / rafter axis
	double roofSlope = 0.05;			// 5 %, duopitch roof, ridge in the middle of the hall
	double columnBaseLevel = -400;		// underside of the base plates = top of the grout

	double length() const { return numBays * baySpacing; }
	double width() const { return numSpans * span; }
	int numFrames() const { return numBays + 1; }
	int numRows() const { return numSpans + 1; }
	// level of the rafter axis
	double roofLevel(double y) const { return eavesHeight + roofSlope * (y < width() / 2 ? y : width() - y); }

	// ---- main frame ---------------------------------------------------------------------------------------------
	std::string rafter = "IPE600";
	std::string outerColumn = "HEA500";
	std::string innerColumn = "HEA450";
	std::string steelGrade = "S355J2";		// frames, bracing, struts, gable posts
	std::string plateGrade = "S355J2";		// plates of the frame connections
	std::string secondaryGrade = "S235JR";	// purlins, trimmers, door frames

	// The rafters are bolted to the flanges of all columns with end plates. A haunch below the rafter, cut from the rafter section,
	// gives the connection its lever arm. The inner columns have such a connection on both sides
	double haunchLength = 2500;			// along the rafter, from the face of the column
	double haunchDepth = 500;			// additional depth at the end plate
	double haunchNose = 6;				// the flange of a haunch ends on the rafter with a face of this depth, for a fillet weld
	int kneeBolt = 27;					// M27 10.9 HV
	double kneePlateThickness = 30;
	double kneePlateWidth = 250;
	double kneeGauge = 120;				// horizontal distance of the two bolts of a row
	double kneeRowAboveFlange = 55;		// bolt row in the extension of the end plate, above the top flange of the rafter
	std::vector<double> kneeRowsBelowFlange = { 70, 160 };	// tension rows, measured from the underside of the top flange
	std::vector<double> kneeRowsAboveHaunchFlange = { 70, 160 };	// rows at the compression flange, for shear and load reversal
	double columnStiffenerThickness = 20;

	// site splices of the rafters in the outer spans, measured from the inner column row: near the point of zero moment
	double spliceDistance = 7000;
	int spliceBolt = 24;				// M24 10.9 HV
	double splicePlateThickness = 25;
	double splicePlateWidth = 240;
	double spliceGauge = 120;
	double spliceRowDistance = 70;		// distance of the bolt rows from the faces of the flanges

	// apex joint at the ridge, in the middle of the centre span: end plates with a small haunch below
	double apexHaunchDepth = 250;
	double apexHaunchLength = 1200;

	// column bases: base plate on grout, four anchor bolts between the flanges, shear key in a pocket of the foundation
	int anchorBolt = 30;				// M30, S355J2 threaded rod with anchor plate
	double basePlateThickness = 30;
	double groutThickness = 50;
	double anchorEmbedment = 600;
	double basePlateProjection = 50;	// the base plate is larger than the section by this value on each side
	double anchorGaugeX = 170;			// distance of the anchors across the web
	double anchorGaugeY = 220;			// distance of the anchors along the web
	std::string shearKey = "HEB100";	// web in the plane of the frame at the outer columns, along the hall at the inner columns
	double shearKeyLength = 200;

	// ---- roof ---------------------------------------------------------------------------------------------------
	std::string purlin = "IPE200";
	double purlinSpacing = 3000;		// in plan
	double eavesPurlinOffset = 400;		// first purlin, measured from the column row
	double ridgePurlinOffset = 300;		// last purlins, measured from the ridge
	double innerPurlinOffset = 450;		// there is no purlin above the inner columns, but one on each side of them
	int purlinBolt = 12;				// two M12 8.8 through the flanges of purlin and rafter
	std::string eavesStrut = "HEA160";	// compression member along the eaves, on the heads of the outer columns
	std::string innerStrut = "CHS168.3x6.3";	// compression member between the heads of the inner columns
	std::string roofBracing = "L90x9";	// crossed diagonals of the wind girders, tension only
	std::string wallBracing = "L100x10";	// crossed diagonals of the vertical bracing, tension only
	std::string wallBracingStrut = "CHS139.7x5";	// horizontal member at half height of the braced bays
	std::string roofBracingStrut = "CHS139.7x5";	// compression tubes of the wind girders, between the rafters
	// Nodes of the wind girders, measured from the outer column row along one half of the roof. The girders lie in the plane of the rafter axes.
	// The nodes beside the columns use the struts between the column heads as posts, the others have a tube between the rafters.
	// One more panel reaches across the ridge, from the last node of one half to the last node of the other half
	std::vector<double> roofBracingNodes = { 400, 6000, 12000, 18000, 23600, 24400, 28800, 33600 };
	int bracingBolt = 20;				// M20 10.9
	int bracingBoltCount = 3;
	double bracingGusset = 12;			// thickness of the gusset plates
	double gussetEdge = 40;				// distance of the first and last bolt from the ends of gusset and angle
	double gussetPitch = 80;			// distance of the bolts
	double gussetHalfWidth = 55;		// of the gusset, on both sides of the bolt line
	double gussetWeld = 260;			// length of the weld of a gusset plate to the web of a rafter or column
	double gussetClear = 20;			// the weld begins this far from the node of the bracing
	double gussetClearPost = 110;		// the same at a node with a tube: the weld begins beside the end plate of the tube
	double wallBracingBottom = 300;		// level of the lowest nodes of the vertical bracing
	double wallBracingTop = 150;		// the highest nodes are this far below the struts between the heads of the columns
	// The axis of a diagonal goes through the middle of the weld of its gusset, so the weld carries the force of the diagonal without a moment.
	// This point lies beside the node of the bracing, the rafter or column carries the moment of this distance
	double gussetOffset(bool at_post) const { return (at_post ? gussetClearPost : gussetClear) + gussetWeld / 2; }
	// Distances along the diagonal, from the middle of the weld. 'along' and 'across' are the parts of the direction of the diagonal along the weld and away from the web
	struct Gusset
	{
		double angleStart = 0;			// where the angle begins
		double farEnd = 0;				// end of the gusset
	};
	Gusset gusset(double along, double across, double web) const
	{
		Gusset g;
		// the corner of the angle is 20 mm clear of the web
		g.angleStart = std::ceil(((web / 2 + 20 + gussetHalfWidth * along) / across + 10) / 10 - 1e-9) * 10;
		g.farEnd = g.angleStart + gussetEdge + gussetPitch * (bracingBoltCount - 1) + gussetEdge;
		return g;
	}
	std::vector<int> roofBracingBays = { 0, 6, 13, 19 };	// index of the bay, 0 = between axis 1 and 2
	std::vector<int> wallBracingBays = { 6, 13 };
	std::string flyBrace = "L50x5";		// restraint of the bottom flange of the rafter
	std::string gablePost = "HEA280";
	// The gable posts stand below the nodes of the wind girder. They are bolted to the rafter of the gable frame and carry it
	std::vector<double> gablePostPositions = { 6000, 12000, 18000, 28800, 33600 };	// in each half of the gable, measured from the outer column row
	double gablePostSpacing = 6000;		// largest distance of the posts, for the loads
	double gablePostCapPlate = 20;
	double gablePostBasePlate = 20;
	int strutBolt = 20;					// four M20 10.9 through the end plates of the struts and the web of the column
	// thickness of the smaller plates
	double columnCapPlate = 15;
	double rafterStiffener = 15;		// above the gable posts
	double strutEndPlate = 15;
	double tubeEndPlate = 12;			// tubes of the bracing
	double purlinEndPlate = 8;
	double lugThickness = 8;			// lugs of the fly braces

	// ---- loads (characteristic values, kN/m2) -------------------------------------------------------------------
	double loadRoofCovering = 0.40;		// trapezoidal sheeting 0.10, vapour barrier 0.01, mineral wool 180 mm 0.27, membrane 0.02
	double loadServices = 0.25;			// sprinklers, lighting, cable trays hung from the purlins
	double loadPhotovoltaics = 0.15;
	double loadWallCladding = 0.25;		// sandwich panels with fixings
	double snowGround = 0.85;			// sk: snow load zone 2, site up to 285 m above sea level (DIN EN 1991-1-3/NA)
	double snowShape = 0.8;				// mu1 for a roof pitch below 30 degrees
	double windPressure = 0.80;			// qp: wind zone 2, inland, building height 10 to 18 m (DIN EN 1991-1-4/NA, simplified method)
	double purlinContinuity = 1.13;		// share of the roof on the most loaded frame: purlins over two bays with staggered joints

	// ---- foundations --------------------------------------------------------------------------------------------
	double soilResistance = 350;		// kN/m2, design value of the bearing resistance. To be confirmed by a geotechnical report
	double soilFriction = 30;			// degrees, friction angle in the base of the foundations
	std::string concreteFoundation = "C30/37";
	double outerFootingLength = 2400;	// in the plane of the frame
	double outerFootingWidth = 2000;
	double innerFootingLength = 2400;
	double innerFootingWidth = 2400;
	double bracedFootingLength = 3000;	// inner columns of the braced bays: weight against the uplift of the bracing
	double bracedFootingWidth = 3000;
	double footingThickness = 800;
	double footingTop = -450;			// = columnBaseLevel - groutThickness
	double gableFootingSize = 1600;
	double gableFootingThickness = 600;
	double floorSlabThickness = 220;
	double dockLevel = -1200;			// level of the truck yard in front of the loading docks
	double terrainLevel = -150;			// level of the ground at the other sides
	// The loading docks are on the side of row A. There the foundations go down below the yard, the columns stand on pedestals,
	// and a wall between the pedestals holds the fill below the floor
	double dockFootingLength = 3000;	// in the plane of the frame
	double dockFootingWidth = 2400;
	double dockFootingOffset = -300;	// centre of the foundation, measured from the column towards the yard
	double dockFootingTop = -2000;
	double dockWallThickness = 320;		// flush with the precast wall that stands on it
	double pedestalWidth = 700;			// along the hall
	double stripFootingWidth = 500;
	double stripFootingDepth = 500;
	// The wall of the dock is a cantilever retaining wall. Its base lies between the deep foundations of the columns, the heel below the fill
	double dockBaseToe = 280;			// towards the yard
	double dockBaseHeel = 1300;			// below the floor of the hall
	double dockBaseThickness = 400;
	double floorLoad = 20;				// kN/m2 on the floor behind the docks: fork lift trucks of class FL4 (EN 1991-1-1, table 6.6)

	// ---- envelope -----------------------------------------------------------------------------------------------
	// Precast concrete walls stand around the hall up to the height of the doors, sandwich panels span from column to column above them
	double wallGap = 70;				// between the flanges of the columns and the precast walls
	double plinthWallThickness = 320;	// 140 mm concrete, 100 mm insulation, 80 mm facing
	double plinthWallTop = 2450;
	double dockWallTop = 4450;			// on the side of the loading docks
	double wallPanelThickness = 120;	// sandwich panels with a core of rigid foam, 1000 mm high, horizontal
	double wallPanelHeight = 1000;
	int windowRow = 3;					// row of the panels that is a band of windows on the side of row D
	std::vector<int> dockBays = { 1, 2, 3, 4, 5, 7, 8, 10, 11, 12, 14, 15, 16, 17 };
	std::vector<int> doorBaysDock = { 0, 9, 19 };	// escape doors on the side of the docks, with stairs down to the yard
	std::vector<int> doorBays = { 2, 9, 16 };		// escape doors on the side of row D
	std::vector<double> doorsGable = { 9000, 63000 };	// escape doors in the gables, measured across the hall
	std::vector<double> doorsOffice = { 31200, 40800 };	// fire doors between the hall and the offices, in the gable of axis 1
	double doorWidth = 1000;
	double doorHeight = 2125;

	// roof: trapezoidal steel sheeting on the purlins, vapour barrier, mineral wool, membrane
	double deckDepth = 85;				// profile 85/280, sheets 1120 mm wide
	double deckPitch = 280;
	double deckThickness = 0.75;
	double roofInsulation = 180;
	double roofOverhang = 60;			// of the sheeting over the wall panels at the eaves, into the gutter
	// rooflights reach from purlin to purlin, so the sheeting needs no trimmers
	std::vector<double> rooflightStations = { 6000, 15000, 27000 };	// lower purlin of each rooflight
	double rooflightWidth = 1500;
	double gutterWidth = 250;
	double gutterDepth = 150;
	double downpipe = 150;				// one at every second frame
	double rainfall = 300;				// l/(s ha), rain of five minutes that is exceeded once in five years
	bool hasRooflights(int bay) const { return bay % 2 == 0 && bay > 0 && !isRoofBracedBay(bay); }
	double dockDoorWidth = 3000;
	double dockDoorHeight = 3000;
	double dockPitWidth = 2200;			// pit of the dock leveller
	double dockPitLength = 2500;
	double dockPitDepth = 600;
	int gateBay = 18;					// gate for vehicles at floor level, with a ramp from the yard
	double gateWidth = 3500;
	double gateHeight = 4000;
	double rampLength = 12000;			// 10 %
	double yardDepth = 20000;
	bool isDockBay(int bay) const { for (int b : dockBays) { if (b == bay) return true; } return false; }

	// ---- offices ------------------------------------------------------------------------------------------------
	// Two storeys of reinforced concrete at the gable of axis 1, separated from the hall by a joint.
	// Concrete walls on a raft, a corridor in the middle, the slabs span from wall to wall across the building
	double officeStart = 21000;			// where the building begins, measured across the hall
	double officeLength = 30000;		// along the gable
	double officeDepth = 12000;			// away from the hall
	double officeJoint = 20;			// between the wall of the hall and the office
	double officeStoreyHeight = 3500;	// floor to floor
	double officeWall = 200;			// all concrete walls
	double officeInsulation = 160;		// external insulation with render
	double officeSlab = 220;
	double officeRaft = 250;
	double officeFloorFinish = 150;		// insulation, floating screed and covering
	double officeHallStrip = 3600;		// clear depth of the rooms beside the hall: rooms that need no daylight
	double officeCorridor = 2000;
	double officeParapet = 750;			// above the roof slab
	double officeFloorLoad = 3.8;		// kN/m2: offices and corridors 3.0, light partitions 0.8
	double officeFinishLoad = 1.8;		// kN/m2: screed, insulation, covering, suspended ceiling
	std::string concreteOffice = "C30/37";

	// ---- derived ------------------------------------------------------------------------------------------------
	// purlins of one half of the roof, measured from the outer column row
	std::vector<double> purlinStations() const
	{
		std::vector<double> stations = { eavesPurlinOffset };
		for (double y = purlinSpacing; y < width() / 2 - ridgePurlinOffset - purlinSpacing / 2; y += purlinSpacing)
		{
			const double to_column = y - span * static_cast<int>(y / span + 0.5);
			if (to_column > -1 && to_column < 1)
			{
				stations.push_back(y - innerPurlinOffset);
				stations.push_back(y + innerPurlinOffset);
			}
			else
			{
				stations.push_back(y);
			}
		}
		stations.push_back(width() / 2 - ridgePurlinOffset);
		return stations;
	}
	// purlins with fly braces to the bottom flange of the rafter: the first two regular purlins on both sides of each column row
	bool hasFlyBrace(double station) const
	{
		for (int row = 0; row * span < width() / 2; ++row)
		{
			for (int k = 1; k <= 2; ++k)
			{
				if (station == row * span + k * purlinSpacing || station == row * span - k * purlinSpacing)
				{
					return true;
				}
			}
		}
		return false;
	}
	double spliceStation() const { return span - spliceDistance; }
	bool isRoofBracedBay(int bay) const { for (int b : roofBracingBays) { if (b == bay) return true; } return false; }
	bool isWallBracedBay(int bay) const { for (int b : wallBracingBays) { if (b == bay) return true; } return false; }
};
