// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>

#include <ifcpp/IFC4X3/Entities.h>

#include "Tower.h"

// Writes the model of the Hamburg Tower: an observation tower with a spiral stair around a steel lattice and a hull of wire mesh, and a restaurant below a shell.
//
// HamburgTower [HamburgTower.ifc]
//
// Beside the model it writes the list of quantities (_quantities.csv) and the structural design (_design.md). The return value is 2 if elements clash.

namespace
{
	// The position on the map. It is measured in the site plan 1:4000 of the authors, which fits to the city map 1:5000 with a mean deviation of 0.5 m.
	// The coordinates were converted from the old map grid (EPSG:31467) with EPSG:1780, the accuracy is about 1 m
	void addMapPosition(Author& author, IFC4X3::IfcSite& site)
	{
		using namespace IFC4X3;
		constexpr double EASTING = 568300.8, NORTHING = 5929532.0, HEIGHT = 35.5;	// of the origin of the model [m]
		constexpr double ANGLE = -7.77 * PI / 180;			// from the east of the map to the x axis of the model
		constexpr double CONVERGENCE = 0.83 * PI / 180;		// here the north of the map is so far in the east of the geographic north
		const auto context = std::dynamic_pointer_cast<IfcGeometricRepresentationContext>(author.ifcProject()->m_RepresentationContexts[0]);
		const auto metre = std::make_shared<IfcSIUnit>();
		metre->m_UnitType = std::make_shared<IfcUnitEnum>(IfcUnitEnum::ENUM_LENGTHUNIT);
		metre->m_Name = std::make_shared<IfcSIUnitName>(IfcSIUnitName::ENUM_METRE);
		const auto crs = std::make_shared<IfcProjectedCRS>();
		crs->m_Name = std::make_shared<IfcLabel>("EPSG:25832");
		crs->m_Description = std::make_shared<IfcText>("ETRS89 / UTM zone 32N");
		crs->m_GeodeticDatum = std::make_shared<IfcIdentifier>("ETRS89");
		crs->m_VerticalDatum = std::make_shared<IfcIdentifier>("DHHN12");	// the drawings give the height above NN
		crs->m_MapProjection = std::make_shared<IfcIdentifier>("UTM");
		crs->m_MapZone = std::make_shared<IfcIdentifier>("32N");
		crs->m_MapUnit = metre;
		const auto conversion = std::make_shared<IfcMapConversion>();
		conversion->m_SourceCRS = context;
		conversion->m_TargetCRS = crs;
		conversion->m_Eastings = std::make_shared<IfcLengthMeasure>(EASTING);
		conversion->m_Northings = std::make_shared<IfcLengthMeasure>(NORTHING);
		conversion->m_OrthogonalHeight = std::make_shared<IfcLengthMeasure>(HEIGHT);
		conversion->m_XAxisAbscissa = std::make_shared<IfcReal>(std::cos(ANGLE));
		conversion->m_XAxisOrdinate = std::make_shared<IfcReal>(std::sin(ANGLE));
		conversion->m_Scale = std::make_shared<IfcReal>(0.001);		// from mm to m
		const auto north = std::make_shared<IfcDirection>();
		north->m_DirectionRatios[0] = std::sin(ANGLE - CONVERGENCE);
		north->m_DirectionRatios[1] = std::cos(ANGLE - CONVERGENCE);
		context->m_TrueNorth = north;
		for (const std::shared_ptr<BuildingEntity>& entity : { std::shared_ptr<BuildingEntity>(metre), std::shared_ptr<BuildingEntity>(crs), std::shared_ptr<BuildingEntity>(conversion), std::shared_ptr<BuildingEntity>(north) })
		{
			author.add(entity);
		}
		// the same position in degrees, minutes, seconds and millionths of a second
		site.m_RefLatitude = std::make_shared<IfcCompoundPlaneAngleMeasure>();
		site.m_RefLatitude->m_vec = { 53, 30, 37, 41000 };
		site.m_RefLongitude = std::make_shared<IfcCompoundPlaneAngleMeasure>();
		site.m_RefLongitude->m_vec = { 10, 1, 47, 780000 };
		site.m_RefElevation = std::make_shared<IfcLengthMeasure>(HEIGHT * 1000);
	}

	int run(const std::string& path)
	{
		Author author("IFC++ HamburgTower example", "Hamburg Tower", "Observation tower with restaurant in Hamburg-Georgswerder, student draft of 2005 by Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold, generated with IFC++. Copyright 2005-2026 by the three authors, all rights reserved");
		Owner owner;
		owner.person = "HamburgTower example";
		owner.organization = "IFC++";
		owner.applicationId = "HamburgTower";
		owner.date = 1767225600;	// 2026-01-01
		author.setOwner(owner);
		author.useCostGroups();
		addStylesAndMaterials(author);
		Tower t(author);
		const std::string base = path.substr(0, path.rfind('.'));
		std::ofstream(base + "_design.md", std::ios::binary) << t.design.report;
		if (t.design.maxUtilisation > 1)
		{
			std::cout << "The structural design fails, the model is not written. See " << base << "_design.md" << std::endl;
			return 1;
		}
		author.setSite("Landfill hill Georgswerder", rect(-70000, -38000, 46000, 50000));
		addMapPosition(author, *std::dynamic_pointer_cast<IFC4X3::IfcSite>(author.ifc(author.siteContainer())));
		t.building = author.addBuilding("Observation tower", "Observation tower with a platform 51.84 m above the terrace", Frame(), {
			{ "Pset_BuildingCommon", "NumberOfStoreys", Property::INTEGER, QUARTERS + 1 },
			{ "Pset_BuildingCommon", "OccupancyType", "Observation tower" },
			{ "Pset_BuildingCommon", "ConstructionMethod", "Steel lattice with a hull of stainless steel wire mesh" } });
		t.pavilion = author.addBuilding("Restaurant pavilion", "Restaurant and bar below a shell", Frame(), {
			{ "Pset_BuildingCommon", "NumberOfStoreys", Property::INTEGER, 2 },
			{ "Pset_BuildingCommon", "OccupancyType", "Restaurant" },
			{ "Pset_BuildingCommon", "ConstructionMethod", "Shell on steel columns, basement of reinforced concrete" } });
		t.foundation = author.addStorey("Foundation", "Foundation with the levelling ring", FOUNDATION_TOP, t.building);
		for (int i = 0; i <= QUARTERS; ++i)
		{
			t.level.push_back(author.addStorey(i == 0 ? "Terrace" : i == QUARTERS ? "Platform" : "Landing " + std::to_string(i), i == 0 ? "Entrance and start of the spiral stair" : i == QUARTERS ? "Viewing platform" : "Landing of the spiral stair", STOREY * i, t.building));
		}
		t.basement = author.addStorey("Basement", "Storage, technical rooms and sanitary rooms", BASEMENT, t.pavilion);
		t.ground = author.addStorey("Restaurant", "Restaurant, bar and kitchen", 0, t.pavilion);
		t.lighting = author.addSystem(Flow::ELECTRICAL, "Lighting", "Lighting of the tower and the restaurant");
		t.lifts = author.addSystem(Flow::ELECTRICAL, "Lifts", "Two lifts to the platform");

		buildStructure(t);
		buildStair(t);
		buildRailing(t);
		buildHull(t);
		buildPlatform(t);
		buildEntrance(t);
		buildPavilion(t);
		buildFitOut(t);
		buildSite(t);

		std::map<std::string, std::vector<int> > zones;
		for (const auto& [space, record] : author.spaces())
		{
			zones[record.info.publicArea ? "Rooms for visitors" : "Rooms for the staff"].push_back(space);
		}
		for (const auto& [name, spaces] : zones)
		{
			author.addZone(name, name, spaces);
		}

		const size_t clashes = author.checkClashes(std::cout, 2);
		useMeshTexture(t);
		author.writeQuantities(base + "_quantities.csv");
		if (!author.write(path, std::cout))
		{
			return 1;
		}
		AuthorStatistics s = author.statistics();
		std::printf("%zu products, %zu different parts, %zu spaces, %zu entities. Steel %.0f t, concrete %.0f m3\n", s.products, s.partDefinitions, s.spaces, s.entities, s.structure["steel"].weight / 1000, s.structure["concrete"].volume);
		for (const ProductCount& c : s.byClass)
		{
			std::printf("  %-32s %zu\n", c.name.c_str(), c.number);
		}
		return clashes == 0 ? 0 : 2;
	}
}

int main(int argc, char** argv)
{
	try
	{
		return run(argc > 1 ? argv[1] : "HamburgTower.ifc");
	}
	catch (const std::exception& e)
	{
		std::cout << "Error: " << e.what() << std::endl;
		return 1;
	}
}
