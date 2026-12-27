// The wall of main.cpp, with the authoring layer of IFC++: it creates the placements, representations, relationships, types, GUIDs and units.
// main.cpp shows the same with the IFC entities themselves

#include <iostream>

#include <ifcpp/authoring/Author.h>

using namespace ifcpp;

int main()
{
	const std::string file_path = "example_with_author.ifc";
	try
	{
		// all lengths are given in mm, the file has the unit metre
		Author author("CreateIfcWallWithAuthor", "Project", "Wall example", LengthUnit::METRE);
		author.setSite("Site", rect(-5000, -5000, 15000, 15000));
		author.setBuilding("Building");
		const int storey = author.addStorey("Ground floor", "", 0);

		// a part is described once, in its own coordinates, and can be placed several times
		const double wall_length = 5000, wall_thickness = 250, lower_level = 200, upper_level = 3500;
		PartDef* wall_part = author.part(Kind::WALL, "Hello Wall", "Wall example", "C25/30", "concrete", { author.box(0, 0, lower_level, wall_length, wall_thickness, upper_level) });
		wall_part->length = wall_length;
		wall_part->width = wall_thickness;
		wall_part->with({ "MyCompany_Wall", "WallIdentifier", Property::IDENTIFIER, "W1" });	// the prefix Pset_ is reserved for the property sets that are defined in the IFC standard
		wall_part->with({ "MyCompany_Wall", "Footprint area", Property::AREA, wall_length * wall_thickness * 1e-6 });
		const Element wall = author.place(wall_part, frameAt(100, 3000, 0), storey);

		// opening for a window, 2.2 m wide and 1.5 m high
		author.opening(wall, frameAt(400, 3000, lower_level + 1500), 2200, wall_thickness, 1500);

		if (!author.write(file_path, std::cout))
		{
			return 1;
		}
		std::cout << "Wrote " << author.statistics().entities << " entities to file " << file_path << std::endl;
	}
	catch (const std::exception& e)
	{
		std::cout << "Error: " << e.what() << std::endl;
		return 1;
	}
	return 0;
}
