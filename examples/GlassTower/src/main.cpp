#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>

#include <ifcpp/IFC4X3/Entities.h>

#include "Design.h"
#include "GlassTower.h"

// Writes the model of a glass tower with two folded prisms, 100 m high, for a real plot in Leipzig: composite steel frame, concrete cores,
// unitised glass facade with any angle in plan, sloping glass crowns, interior with furniture, building services, and the site with its position on the map.
// It is a design study for IFC++, not a project of the city.
//
// GlassTower [GlassTower.ifc]
//
// The model is written only if the preliminary design in Design.cpp is fulfilled. The return value is 2 if elements clash.

namespace
{
	// The position on the map. It is not a part of the authoring layer, so the entities are created here
	void addMapPosition(Author& author)
	{
		using namespace IFC4X3;
		const shared_ptr<IfcGeometricRepresentationContext> context = std::dynamic_pointer_cast<IfcGeometricRepresentationContext>(author.ifcProject()->m_RepresentationContexts[0]);
		const double angle = MAP_POSITION.angle * PI / 180;
		const auto metre = std::make_shared<IfcSIUnit>();
		metre->m_UnitType = std::make_shared<IfcUnitEnum>(IfcUnitEnum::ENUM_LENGTHUNIT);
		metre->m_Name = std::make_shared<IfcSIUnitName>(IfcSIUnitName::ENUM_METRE);
		const auto crs = std::make_shared<IfcProjectedCRS>();
		crs->m_Name = std::make_shared<IfcLabel>("EPSG:25833");
		crs->m_Description = std::make_shared<IfcText>("ETRS89 / UTM zone 33N");
		crs->m_GeodeticDatum = std::make_shared<IfcIdentifier>("ETRS89");
		crs->m_VerticalDatum = std::make_shared<IfcIdentifier>("DHHN2016");
		crs->m_MapProjection = std::make_shared<IfcIdentifier>("UTM");
		crs->m_MapZone = std::make_shared<IfcIdentifier>("33N");
		crs->m_MapUnit = metre;
		const auto conversion = std::make_shared<IfcMapConversion>();
		conversion->m_SourceCRS = context;
		conversion->m_TargetCRS = crs;
		conversion->m_Eastings = std::make_shared<IfcLengthMeasure>(MAP_POSITION.easting);
		conversion->m_Northings = std::make_shared<IfcLengthMeasure>(MAP_POSITION.northing);
		conversion->m_OrthogonalHeight = std::make_shared<IfcLengthMeasure>(MAP_POSITION.height);
		conversion->m_XAxisAbscissa = std::make_shared<IfcReal>(std::cos(angle));
		conversion->m_XAxisOrdinate = std::make_shared<IfcReal>(std::sin(angle));
		conversion->m_Scale = std::make_shared<IfcReal>(0.001);		// from mm to m
		const auto north = std::make_shared<IfcDirection>();
		north->m_DirectionRatios[0] = std::sin(angle);
		north->m_DirectionRatios[1] = std::cos(angle);
		context->m_TrueNorth = north;
		for (const shared_ptr<BuildingEntity>& entity : { shared_ptr<BuildingEntity>(metre), shared_ptr<BuildingEntity>(crs), shared_ptr<BuildingEntity>(conversion), shared_ptr<BuildingEntity>(north) })
		{
			author.add(entity);
		}
	}

	int run(const std::string& path)
	{
		Author author("IFC++ GlassTower example", "Glass tower", "Design study of a glass tower with two prisms, generated with IFC++");
		Owner owner;
		owner.person = "GlassTower example";
		owner.organization = "IFC++";
		owner.applicationId = "GlassTower";
		owner.date = 1767225600;	// 2026-01-01
		author.setOwner(owner);
		author.useCostGroups();
		addStylesAndMaterials(author);
		author.addStyle("aluminium", { 0.720, 0.735, 0.750, 0, 0.7, 0.30, Style::METAL });
		author.addStyle("glass facade", { 0.450, 0.610, 0.680, 0.66, 0.9, 0.02, Style::GLASS });
		author.addStyle("shadow box", { 0.420, 0.475, 0.505, 0, 0.5, 0.45, Style::METAL });
		author.addStyle("asphalt", { 0.225, 0.228, 0.235, 0, 0.1, 0.90, Style::MATT });
		author.addStyle("neighbour", { 0.735, 0.725, 0.705, 0, 0.1, 0.85, Style::MATT });
		author.addStyle("river", { 0.120, 0.200, 0.190, 0.30, 0.95, 0.03, Style::GLASS });
		author.addMaterial("Aluminium, natural anodised", 2700, "aluminium");
		author.addMaterial("Foam glass", 120, "insulation");
		author.addMaterial("Asphalt", 2400, "other");
		addMapPosition(author);
		GlassTower t(author);
		double gross_area = 0;
		for (int level = B2; level < NUM_LEVELS; ++level)
		{
			gross_area += std::abs(signedArea(t.slab[level])) / 1e6;
		}
		author.setSite("Site", {});
		author.setBuilding("Glass tower", "Office tower with lobby, conference floor, 18 office floors and a public winter garden", {
			{ "Pset_BuildingCommon", "NumberOfStoreys", Property::INTEGER, 23 },
			{ "Pset_BuildingCommon", "OccupancyType", "Office" },
			{ "Pset_BuildingCommon", "GrossPlannedArea", Property::AREA, std::round(gross_area) },
			{ "Pset_BuildingCommon", "ConstructionMethod", "Composite steel frame with concrete cores" },
			{ "Pset_BuildingCommon", "SprinklerProtection", true },
			{ "Pset_BuildingCommon", "SprinklerProtectionAutomatic", true } });
		for (int level = B2; level < NUM_LEVELS; ++level)
		{
			const char* name = level < L1 ? "Basement" : level == L1 ? "Ground floor" : level == L2 ? "Conference floor" : level == PLANT ? "Plant floor below the glass crown" : level == L18 ? "Office floor with winter garden" : "Office floor";
			t.storey[level] = author.addStorey(t.levelName(level), name, floorLevel(level));
		}
		author.addGrid("Grid", { { "A", 9000 }, { "B", 13500 }, { "C", 22500 }, { "D", 31500 }, { "E", 36000 }, { "F", 37500 } },
			{ { "1", 4500 }, { "2", 10500 }, { "3", 22500 }, { "4", 29100 }, { "5", 32100 }, { "6", 38100 }, { "7", 41100 }, { "8", 44100 } }, 6000);

		buildStructure(t);
		buildCores(t);
		buildFacade(t);
		buildCrowns(t);
		buildFitOut(t);
		buildServices(t);
		buildSite(t);

		std::map<std::string, std::vector<int> > zones;
		for (const auto& [space, record] : author.spaces())
		{
			const std::string& use = record.info.occupancy;
			const int level = static_cast<int>(std::find(t.storey.begin(), t.storey.end(), record.storey) - t.storey.begin());
			if (use == "Escape stair") { zones["Escape stairs"].push_back(space); }
			else if (use == "Technical room" || use == "Shaft") { zones["Technical rooms and shafts"].push_back(space); }
			else if (use == "Toilets" || use == "Changing room") { zones["Sanitary rooms"].push_back(space); }
			else if (use == "Winter garden") { zones["Winter garden"].push_back(space); }
			else if (level >= L3 && level <= L20) { zones[fmt("Rental unit L%02d", level - L1 + 1)].push_back(space); }
			else if (level == L2) { zones["Conference centre"].push_back(space); }
			else { zones["Common areas"].push_back(space); }
		}
		for (const auto& [name, spaces] : zones)
		{
			author.addZone(name, name, spaces);
		}

		const std::string base = path.substr(0, path.rfind('.'));
		const DesignResult design = runDesign(t);
		std::ofstream(base + "_design.md", std::ios::binary) << design.report;
		std::printf("Preliminary design: %zu checks, highest utilisation %.2f\n", design.checks.size(), design.maxUtilisation);
		if (design.maxUtilisation > 1.0)
		{
			for (const DesignCheck& c : design.checks)
			{
				if (c.utilisation > 1.0)
				{
					std::printf("  not fulfilled: %s, %s: %s, %.2f\n", c.group.c_str(), c.name.c_str(), c.detail.c_str(), c.utilisation);
				}
			}
			std::cout << "The design fails, the model is not written. See " << base << "_design.md" << std::endl;
			return 1;
		}

		const size_t clashes = author.checkClashes(std::cout, 2);
		author.writeQuantities(base + "_quantities.csv");
		if (!author.write(path, std::cout))
		{
			return 1;
		}
		AuthorStatistics s = author.statistics();
		std::printf("%zu products, %zu different parts, %zu spaces, %zu ports, %zu entities. Steel %.0f t, concrete %.0f m3\n", s.products, s.partDefinitions, s.spaces, s.ports, s.entities, s.structure["steel"].weight / 1000, s.structure["concrete"].volume);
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
		return run(argc > 1 ? argv[1] : "GlassTower.ifc");
	}
	catch (const std::exception& e)
	{
		std::cout << "Error: " << e.what() << std::endl;
		return 1;
	}
}
