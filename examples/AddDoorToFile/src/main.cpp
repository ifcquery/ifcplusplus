// Adds a door to a wall of an IFC file that comes from another application. All entities of the file stay as they are.
//
// AddDoorToFile input.ifc <GlobalId of the wall> <distance in mm> output.ifc
//
// The distance is measured from the start of the wall to the door. That part of the wall has to be free of other openings.
// LoadFileExample lists the GlobalIds of a file.

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/authoring/Author.h>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/reader/ReaderSTEP.h>

using namespace ifcpp;

const double DOOR_WIDTH = 1010, DOOR_HEIGHT = 2130;		// opening in the wall

// Box around the wall in its own coordinates, in mm. The geometry of the other elements is not needed
Bounds wallBounds(const shared_ptr<BuildingModel>& model, const shared_ptr<IFC4X3::IfcElement>& wall)
{
	GeometryConverter converter(model, std::make_shared<GeometrySettings>());
	const shared_ptr<ProductShapeData> shape = std::make_shared<ProductShapeData>();
	shape->m_ifc_object_definition = wall;
	converter.convertIfcProductShape(shape);
	std::vector<vec3> points;		// in m
	shape->getAllMeshPoints(points, false, false);
	if (points.empty())
	{
		throw std::runtime_error("the wall has no geometry");
	}
	Bounds bounds;
	for (const vec3& p : points)
	{
		bounds.add({ p.x * 1000, p.y * 1000, p.z * 1000 });
	}
	return bounds;
}

// GlobalId of the storey that contains the wall
std::string storeyOf(const IFC4X3::IfcElement& wall)
{
	for (const auto& reference : wall.m_ContainedInStructure_inverse)
	{
		const auto relationship = reference.lock();
		if (relationship && relationship->m_RelatingStructure && relationship->m_RelatingStructure->m_GlobalId)
		{
			return relationship->m_RelatingStructure->m_GlobalId->m_value;
		}
	}
	throw std::runtime_error("the wall is not contained in a storey");
}

// Door in an opening: x along the wall, y through the wall, the origin is the lower corner of the opening
PartDef* door(Author& a, double wall_thickness)
{
	const double w = DOOR_WIDTH, h = DOOR_HEIGHT, t = wall_thickness, frame = 65, leaf = 45;
	std::vector<Body> bodies = {
		a.box(0, -10, 0, frame, t + 10, h), a.box(w - frame, -10, 0, w, t + 10, h), a.box(frame, -10, h - frame, w - frame, t + 10, h),
		a.box(frame + 4, 0, 8, w - frame - 4, leaf, h - frame - 4, "oak") };
	const double x = w - frame - 70, z = 1050;		// handles on both sides of the leaf
	bodies.push_back(a.tube({ { x, 0, z }, { x, -55, z }, { x - 120, -55, z } }, 10, "stainless"));
	bodies.push_back(a.tube({ { x, leaf, z }, { x, leaf + 55, z }, { x - 120, leaf + 55, z } }, 10, "stainless"));
	PartDef* part = a.part(Kind::DOOR, "Door 1010 x 2130", "timber door with a steel frame, one leaf", "Oak", "graphite", bodies);
	part->width = w;
	part->height = h;
	part->constituents = { { "Leaf", "Oak" }, { "Frame", "S235" } };
	return part->with({ "Pset_DoorCommon", "HandicapAccessible", false });
}

int main(int argc, char** argv)
{
	if (argc != 5)
	{
		std::cout << "AddDoorToFile input.ifc <GlobalId of the wall> <distance from the start of the wall in mm> output.ifc" << std::endl;
		return 1;
	}
	try
	{
		shared_ptr<BuildingModel> model = std::make_shared<BuildingModel>();
		ReaderSTEP reader;
		reader.setMessageCallBack([](const shared_ptr<StatusCallback::Message>& m)
			{
				if (m->m_message_type == StatusCallback::MESSAGE_TYPE_ERROR)
				{
					std::cout << "Error in the file: " << m->m_message_text << std::endl;
				}
			});
		reader.loadModelFromFile(argv[1], model);

		Author author("AddDoorToFile", model);
		const Element wall = author.element(argv[2]);
		const shared_ptr<IFC4X3::IfcElement> wall_ifc = author.ifc(wall);
		Bounds bounds = wallBounds(model, wall_ifc);

		// coordinate system of the opening: x along the wall, y through the wall
		Frame along = wall.world;
		double length = bounds.hi.x - bounds.lo.x, thickness = bounds.hi.y - bounds.lo.y;
		Vec3 start = bounds.lo;
		if (thickness > length)
		{
			std::swap(length, thickness);
			along = along.turned(90);
			start = { bounds.lo.y, -bounds.hi.x, bounds.lo.z };
		}
		const double distance = std::atof(argv[3]);
		if (along.z.z < 0.9999 || thickness > 1000)
		{
			throw std::runtime_error("the wall is not a straight vertical wall along an axis of its coordinate system");
		}
		if (distance < 0 || distance + DOOR_WIDTH > length || bounds.hi.z - bounds.lo.z < DOOR_HEIGHT)
		{
			throw std::runtime_error("the door does not fit into the wall");
		}
		// the door stands on the floor of the storey, or on the lower end of the wall if the floor is not within the height of the wall
		const int storey = author.spatial(storeyOf(*wall_ifc));
		const double floor = author.frame(storey).o.z - along.o.z;
		if (floor > bounds.lo.z && floor + DOOR_HEIGHT <= bounds.hi.z)
		{
			start.z = floor;
		}
		const Frame corner = along.at(start.x + distance, start.y, start.z);

		const Element opening = author.opening(wall, corner.at(0, -10, 0), DOOR_WIDTH, thickness + 20, DOOR_HEIGHT);
		author.fill(opening, author.place(door(author, thickness), corner, storey));
		if (!author.write(argv[4], std::cout))
		{
			return 1;
		}
		std::cout << "Added a door to the wall '" << (wall_ifc->m_Name ? wall_ifc->m_Name->m_value : "") << "', wrote " << argv[4] << std::endl;
	}
	catch (const std::exception& e)
	{
		std::cout << "Error: " << e.what() << std::endl;
		return 1;
	}
	return 0;
}
