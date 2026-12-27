#pragma once

#include <string>
#include <vector>

#include <ifcpp/authoring/Author.h>

using namespace ifcpp;

// The authoring layer of the library, with what all parts of the hall have in common:
//  - the kinds of parts that are not in the library, or that have other marks here
//  - materials and colours
//  - the names of the elements, and the data for the workshop
class HallAuthor : public Author
{
public:
	HallAuthor(const std::string& project_name, const std::string& project_description);

	const Kind beam, column, gablePost, brace, paving, landing, wall, retainingWall, externalDoor, railing, bumper, dockLeveller, dockShelter, proxy;

	// ---- parts
	PartDef* member(Kind kind, const std::string& description, const std::string& section_name, double length, const std::string& grade, const std::string& style, double cut_start = 0, double cut_end = 0);
	PartDef* plate(Kind kind, const std::string& description, const Polygon& outline, double thickness, const std::string& grade, const std::string& style, const std::vector<Vec3>& holes = {});
	PartDef* bolt(int diameter, const std::string& grade, double grip) { return Author::bolt(diameter, grade, grip, "bolt"); }
	PartDef* anchor(int diameter, const std::string& grade, double embedment, double grout, double base_plate) { return Author::anchor(diameter, grade, embedment, grout, base_plate, "anchor"); }
	// Part from the workshop: the property set "Fabrication" tells how it is made
	PartDef* fabricated(PartDef* part, double length, const std::string& section_name = "");
	// Box from the origin to (dx, dy, dz)
	using Author::box;
	PartDef* box(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double dx, double dy, double dz);
	// Polygon in the xy plane, extruded from z = 0 to z = depth
	PartDef* prism(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const Polygon& outline, double depth, const std::vector<Polygon>& voids = {});

	// ---- placing. The elements are named after their part: "Rafter IPE600"
	Element place(PartDef* part, const Frame& world, In where, const std::string& name = "");
	Element place(Assembly assembly, const Frame& world, In where);
	// bolts that connect two elements
	void bolts(PartDef* bolt, const std::vector<Frame>& world, int storey, const Element& a, const Element& b, const std::string& connection);
};
