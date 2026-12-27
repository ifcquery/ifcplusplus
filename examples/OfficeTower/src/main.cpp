#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>

#include "Design.h"
#include "Tower.h"

// Writes the model of an office tower as it could be built: steel frame with bolted connections, concrete cores, unitised facade,
// interior with furniture, building services from the plant to the last sprinkler, and the site.
//
// OfficeTower [OfficeTower.ifc]
//
// The model is written only if the preliminary design in Design.cpp is fulfilled. The return value is 2 if elements clash.

namespace
{
	int run(const std::string& path)
	{
		Author author("IFC++ OfficeTower example", "Office tower", "Office tower with 12 storeys, generated with IFC++");
		Owner owner;
		owner.person = "OfficeTower example";
		owner.organization = "IFC++";
		owner.applicationId = "OfficeTower";
		owner.date = 1767225600;	// 2026-01-01
		author.setOwner(owner);
		author.useCostGroups();
		addStylesAndMaterials(author);
		Tower t(author);
		double gross_area = 0;
		for (int level = B1; level < ROOF; ++level)
		{
			gross_area += std::abs(signedArea(t.slab[std::max<int>(level, L1)])) / 1e6;
		}
		author.setSite("Site", rect(-35100, -29700, 59400, 64800));
		author.setBuilding("Office tower", "Office tower with lobby, conference centre and 10 office floors", {
			{ "Pset_BuildingCommon", "NumberOfStoreys", Property::INTEGER, 13 },
			{ "Pset_BuildingCommon", "OccupancyType", "Office" },
			{ "Pset_BuildingCommon", "GrossPlannedArea", Property::AREA, std::round(gross_area) },
			{ "Pset_BuildingCommon", "ConstructionMethod", "Composite steel frame with concrete cores" },
			{ "Pset_BuildingCommon", "SprinklerProtection", true },
			{ "Pset_BuildingCommon", "SprinklerProtectionAutomatic", true } });
		for (int level = B1; level <= ROOF; ++level)
		{
			const char* name = level == B1 ? "Basement" : level == L1 ? "Ground floor" : level == L2 ? "Conference centre" : level == ROOF ? "Roof" : level == L6 ? "Office floor with terrace" : level == L8 ? "Office floor with roof garden" : "Office floor";
			t.storey[level] = author.addStorey(level == B1 ? "B1" : level == ROOF ? "Roof" : "L" + std::to_string(level), name, floorLevel(level));
		}
		// the axes of the columns
		author.addGrid("Grid", { { "A", -1500 }, { "B", 4500 }, { "C", 13500 }, { "D", 22500 }, { "E", 31500 }, { "F", 40500 } },
			{ { "1", 4500 }, { "2", 13500 }, { "3", 22500 }, { "4", 31500 }, { "5", 40500 }, { "6", 49500 }, { "7", 58500 } }, 6000);

		buildStructure(t);
		buildCores(t);
		buildFacade(t);
		buildFitOut(t);
		buildServices(t);
		buildRoofGarden(t);
		buildSite(t);

		std::map<std::string, std::vector<int> > zones;
		for (const auto& [space, record] : author.spaces())
		{
			const std::string& use = record.info.occupancy;
			const int level = static_cast<int>(std::find(t.storey.begin(), t.storey.end(), record.storey) - t.storey.begin());
			if (use == "Escape stair") { zones["Escape stairs"].push_back(space); }
			else if (use == "Technical room" || use == "Shaft") { zones["Technical rooms and shafts"].push_back(space); }
			else if (use == "Toilets" || use == "Changing room") { zones["Sanitary rooms"].push_back(space); }
			else if (level >= L3 && level <= L12) { zones[fmt("Rental unit L%02d", level)].push_back(space); }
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
		return run(argc > 1 ? argv[1] : "OfficeTower.ifc");
	}
	catch (const std::exception& e)
	{
		std::cout << "Error: " << e.what() << std::endl;
		return 1;
	}
}
