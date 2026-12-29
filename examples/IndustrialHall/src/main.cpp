#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "Design.h"
#include "Hall.h"

// Writes the model of an industrial hall as it could be built: steel structure with all plates, bolts and welds, foundations,
// envelope, loading docks and offices. The structural design in Design.cpp runs first and is written next to the model.
//
// IndustrialHall [IndustrialHall.ifc] [number of halls]
//
// With more than one hall the program writes a logistics park: the halls stand in two rows, their loading docks face each other across the yard.
// All halls are equal, so they share their part marks and their geometry. Ten halls make a model of 178,000 products.

int main(int argc, char** argv)
{
	const std::string path = argc > 1 ? argv[1] : "IndustrialHall.ifc";
	const std::string base = path.substr(0, path.rfind('.'));
	const int halls = argc > 2 ? std::max(1, std::atoi(argv[2])) : 1;
	const HallParams params;

	const DesignResult design = runStructuralDesign(params);
	std::ofstream(base + "_design.md", std::ios::binary) << design.report;
	std::cout << "Structural design: " << design.checks.size() << " checks, highest utilisation " << design.maxUtilisation << std::endl;
	if (design.maxUtilisation > 1.0)
	{
		std::cout << "The structural design fails, the model is not written. See " << base << "_design.md" << std::endl;
		return 1;
	}

	HallAuthor author("Industrial hall", "Distribution hall with offices and loading docks, generated with IFC++");
	const SteelSection& column = steelSection(params.outerColumn);
	// distance of the halls of a row: the offices stand between them, and a road
	const double pitch = params.length() + params.officeDepth + 12000, across = 2 * (params.yardDepth + 1000) + 4000;
	for (int i = 0; i < halls; ++i)
	{
		Hall hall(author, params, design);
		hall.name = halls > 1 ? "Hall " + std::to_string(i + 1) : "Hall";
		// the halls of the second row are turned around, their docks face the docks of the first row
		const double x = (i / 2) * pitch;
		hall.origin = i % 2 == 0 ? frameAt(x, 0, 0) : Frame{ { x + params.length(), -across, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
		hall.building = author.addBuilding(hall.name, "Distribution hall", hall.origin);
		hall.storeyFoundation = author.addStorey("Foundations", "Underside of the pad foundations", params.footingTop - params.footingThickness, hall.building);
		hall.storeyGround = author.addStorey("Ground floor", "Finished floor", 0, hall.building);
		hall.storeyRoof = author.addStorey("Roof", "Eaves", params.eavesHeight, hall.building);
		hall.wallX0 = -column.b / 2 - params.wallGap;
		hall.wallX1 = params.length() + column.b / 2 + params.wallGap;
		hall.wallY0 = -column.h / 2 - params.wallGap;
		hall.wallY1 = params.width() + column.h / 2 + params.wallGap;

		std::vector<std::pair<std::string, double> > x_axes, y_axes;
		for (int frame = 0; frame < params.numFrames(); ++frame)
		{
			x_axes.emplace_back(std::to_string(frame + 1), frame * params.baySpacing);
		}
		for (int row = 0; row < params.numRows(); ++row)
		{
			y_axes.emplace_back(std::string(1, static_cast<char>('A' + row)), row * params.span);
		}
		author.addGrid("Grid", x_axes, y_axes, 3000, hall.origin, hall.building);
		Polygon outline;
		for (const Pt& corner : rect(hall.wallX0, hall.wallY0, hall.wallX1, hall.wallY1))
		{
			const Vec3 point = hall.origin.point({ corner.x, corner.y, 0 });
			outline.push_back({ point.x, point.y });
		}
		author.addSpace(hall.storeyGround, { "H.01", "Hall", "Distribution" }, { outline, {} }, 0, params.eavesHeight);

		buildSteel(hall);
		buildConcrete(hall);
		buildEnvelope(hall);
		buildOffice(hall);
	}

	const size_t clashes = author.checkClashes(std::cout, 1.0, 40);
	const AuthorStatistics s = author.statistics();
	const size_t fasteners = author.countOf(Kind::BOLT) + author.countOf(Kind::ANCHOR), welds = author.countOf(author.weld);
	size_t openings = 0;
	for (const ProductCount& entry : s.byClass)
	{
		openings += entry.name == "IFCOPENINGELEMENT" ? entry.number : 0;
	}
	std::printf("%zu products: %zu assemblies (%zu different), %zu parts (%zu different), %zu bolts and anchors, %zu welds, %zu openings\n", s.products, s.assemblies, s.assemblyDefinitions,
		s.products - s.assemblies - fasteners - welds - openings, s.partDefinitions, fasteners, welds, openings);
	std::printf("Steel %.1f t without the reinforcement, concrete %.0f m3\n", (s.structure.at("steel").weight - author.weightOf(Kind::REBAR)) / 1000, s.structure.at("concrete").volume);
	for (const ProductCount& entry : s.byClass)
	{
		std::printf("  %-28s %zu\n", entry.name.c_str(), entry.number);
	}
	author.writePartList(base + "_parts.csv");
	if (!author.write(path, std::cout))
	{
		return 1;
	}
	return clashes == 0 ? 0 : 2;
}
