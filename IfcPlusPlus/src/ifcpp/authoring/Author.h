/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2017 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>
#include "ifcpp/authoring/Geometry.h"
#include "ifcpp/authoring/Sections.h"

class BuildingEntity;
class BuildingModel;
namespace IFC4X3
{
	class IfcDistributionSystem;
	class IfcElement;
	class IfcProject;
	class IfcSpatialElement;
	class IfcTypeProduct;
}

// Authoring: writes IFC models without dealing with placements, representations, relationships, GUIDs and owner histories.
//
//  - A part (PartDef) is a thing with its geometry in its own coordinate system: a beam, a pane of glass, a chair. It is described once
//    and placed as often as needed. Equal parts are recognised: they share one IfcRepresentationMap, one type object, one mark,
//    their property sets, materials and classification.
//  - A part consists of bodies: extrusions, turned shapes, tubes and meshes. Each body can have a surface style of its own.
//  - An element is a placed part. It belongs to a storey, to a room, or to another element (a pane belongs to its curtain wall).
//  - An assembly is what leaves the workshop in one piece: a main part with the parts that are welded to it. Equal assemblies get the same mark.
//  - Elements of the building services belong to systems, and connect() joins them with ports.
//  - What is not covered here can be set directly: ifc() returns the IFC entity of a part, an element or a storey.
//
// All lengths are in mm, also if the file has another unit. All placements are given in the coordinates of the model.
// Wrong input throws a std::runtime_error with the name of the part.
namespace ifcpp
{

// What a part is. The list with the IFC classes is in Kinds.def, Author::addKind() adds other ones
enum class Kind
{
#define KIND(NAME, IFC_CLASS, PREDEFINED_TYPE, PREFIX, PSET, FLAGS, QUANTITIES, COST_GROUP, CLASH) NAME,
#include "ifcpp/authoring/Kinds.def"
#undef KIND
	NUM_KINDS
};

// How the clash check treats an element. Elements of all groups are checked against each other, except that things outside can overlap with each other (a tree stands in its soil)
enum class ClashGroup { STRUCTURE, ENVELOPE, PARTITION, SERVICES, FURNITURE, OUTSIDE };

struct KindInfo
{
	enum Flags { LOAD_BEARING = 1, NOT_LOAD_BEARING = 2, EXTERNAL = 4, INTERNAL = 8 };	// written as properties. Without a flag, nothing is written
	std::string ifcClass;				// "IfcWall"
	std::string predefinedType;			// "SHEAR"
	std::string markPrefix;				// "CW": the parts get the marks CW1, CW2 ...
	std::string propertySet;			// "Pset_WallCommon", can be empty
	int flags = 0;
	std::string quantities;				// "Qto_WallBaseQuantities", can be empty
	int costGroup = 0;					// DIN 276, see Author::useCostGroups()
	ClashGroup clash = ClashGroup::STRUCTURE;
};

struct Style
{
	enum Reflectance { MATT, METAL, GLASS, PLASTIC };
	double red = 0, green = 0, blue = 0, transparency = 0, specular = 0, roughness = 1;		// 0 .. 1
	Reflectance reflectance = MATT;
};

// Written as IfcOwnerHistory of all objects
struct Owner
{
	std::string person, organization;
	std::string applicationId, version = "1.0";
	int date = 0;			// seconds since 1970-01-01. 0: the time when the model is finished, then the file is a different one each time
};

enum class LengthUnit { MILLIMETRE, METRE };

struct Profile;		// cross section that is extruded, owned by the author

// Plane that cuts an extrusion: the material on the side of the normal is removed. In the coordinates of the part
struct Cut
{
	Vec3 point, normal;
};

struct Body
{
	enum Type { EXTRUSION, REVOLUTION, TUBE, MESH };
	Type type = EXTRUSION;
	const Profile* profile = nullptr;	// EXTRUSION and REVOLUTION
	Frame position;						// the profile lies in the xy plane. It is extruded along z, or turned around the y axis
	double depth = 0;
	std::vector<Cut> cuts;				// EXTRUSION. The volume of the part is exact if each cut goes through all sides of the extrusion
	std::vector<Vec3> path;				// TUBE
	double radius = 0, innerRadius = 0;
	MeshPtr mesh;
	std::string style;					// empty: the style of the part
};

// Property with the name of its set. The kind of the value decides which IFC type is written.
// Units: mm, m2, kg, W, m3/s, W/(m2 K), degree Celsius, lm, Pa, V
struct Property
{
	enum Value { LABEL, TEXT, IDENTIFIER, BOOL, INTEGER, REAL, LENGTH, AREA, POWER, FLOW, U_VALUE, TEMPERATURE, LUMINOUS_FLUX, RATIO, PRESSURE, ELECTRIC_VOLTAGE, COUNT, MASS };
	std::string set, name;
	Value type = LABEL;
	std::string text;
	double number = 0;

	Property(std::string s, std::string n, std::string value) : set(std::move(s)), name(std::move(n)), text(std::move(value)) {}
	Property(std::string s, std::string n, const char* value) : set(std::move(s)), name(std::move(n)), text(value) {}
	Property(std::string s, std::string n, bool value) : set(std::move(s)), name(std::move(n)), type(BOOL), number(value ? 1 : 0) {}
	Property(std::string s, std::string n, Value t, double value) : set(std::move(s)), name(std::move(n)), type(t), number(value) {}
	Property(std::string s, std::string n, Value t, std::string value) : set(std::move(s)), name(std::move(n)), type(t), text(std::move(value)) {}
	bool operator==(const Property& o) const { return set == o.set && name == o.name && type == o.type && text == o.text && number == o.number; }
};

struct Layer
{
	std::string material;
	double thickness = 0;
	std::string name;
};

enum class Clash
{
	FULL,
	IN_CONCRETE,	// cast into concrete or grout: it can overlap with materials of the category "concrete"
	IN_STEEL,		// a bolt: it can overlap with beams, columns and members of the category "steel", because rolled sections are modelled without holes. Plates need their holes
	NONE			// it can overlap with everything
};

// The values that belong to the kind of part are set after Author::part(), before the part is placed
struct IFCQUERY_EXPORT PartDef
{
	Kind kind = Kind::BEAM;
	std::string mark, name, description, material, style;
	std::vector<Body> bodies;
	double length = 0, width = 0, height = 0;		// mm, for quantities, doors, windows and members
	double volume = 0;								// m3
	double weight = 0;								// kg, 0: volume times density
	double diameter = 0;							// fasteners and reinforcement
	int pieces = 1;									// fasteners: number of bolts in the group
	int risers = 0;									// stair flights
	double riser = 0, tread = 0;
	std::string operation = "SINGLE_SWING_LEFT";	// doors: value of IfcDoorTypeOperationEnum, or another text in lower case letters if there is no value for it
	std::vector<Layer> layers;						// layered construction, in the order from the outside or from the top
	std::vector<std::pair<std::string, std::string> > constituents;	// name and material of the parts of a product, if there are several
	std::vector<Property> properties;
	Clash clash = Clash::FULL;
	int index = -1;
	int count = 0;									// how often the part is placed

	// Adds or replaces a property. All placed parts share their properties, so a placed part can't get another value any more
	PartDef* with(const Property& p);
};

// What leaves the workshop in one piece. The first part is the main part
struct Assembly
{
	struct Part
	{
		PartDef* part = nullptr;
		Frame frame;			// in the coordinate system of the assembly
		std::string name;		// of the element, empty: the name of the part
	};
	// A part of the assembly that connects two others, a weld for example. The numbers are the ones that add() returned
	struct Joint
	{
		int fastener = 0, a = 0, b = 0;
		std::string name;		// of the connection
		std::string type;		// "Welded"
	};
	std::string name;			// "Rafter"
	std::string markPrefix;		// "R"
	std::vector<Part> parts = {};
	std::vector<Property> properties = {};
	std::vector<Joint> joints = {};

	// returns the number of the part in the assembly
	int add(PartDef* part, const Frame& frame, const std::string& element_name = "")
	{
		parts.push_back({ part, frame, element_name });
		return static_cast<int>(parts.size()) - 1;
	}
	// The part 'fastener' connects the parts a and b. It is written as IfcRelConnectsWithRealizingElements
	void join(int fastener, int a, int b, const std::string& connection, const std::string& type = "Welded") { joints.push_back({ fastener, a, b, connection, type }); }
};

// A placed part, or an element that consists of others
struct Element
{
	int id = -1;
	Frame world;
	bool valid() const { return id >= 0; }
};

// Where an element belongs to: a storey or a room, or another element
struct In
{
	int spatial = -1, element = -1;
	In(int storey_or_space) : spatial(storey_or_space) {}
	In(const Element& parent) : element(parent.id) {}
};

enum class Flow { SUPPLY_AIR, EXTRACT_AIR, CHILLED_WATER, HEATING, SPRINKLER, COLD_WATER, HOT_WATER, WASTE_WATER, RAINWATER, ELECTRICAL, LIGHTING, DATA, FIRE_ALARM, CONVEYING };

struct SpaceInfo
{
	std::string number, name;
	std::string occupancy;		// use of the room, "Office", "Meeting"
	int persons = 0;
	bool external = false, accessible = true, publicArea = false;
};

struct SpaceRecord
{
	SpaceInfo info;
	int storey = -1;
	double area = 0, height = 0;	// m2, mm
	Rect bounds;
};

struct ProductCount
{
	std::string name;
	size_t number = 0;
};

struct MaterialAmount
{
	double volume = 0, weight = 0;		// m3, kg
};

struct AuthorStatistics
{
	size_t entities = 0;		// relationships and property sets are included after finish() or write()
	size_t products = 0, partDefinitions = 0, spaces = 0, ports = 0;
	size_t assemblies = 0, assemblyDefinitions = 0;		// that were placed as an Assembly
	std::map<std::string, MaterialAmount> structure;		// load bearing structure, for each category of material: "steel", "concrete"
	std::vector<ProductCount> byClass;
};

class IFCQUERY_EXPORT Author
{
public:
	// Creates a new model. The same input gives the same file. The GUIDs are made from the name of the application and the name of the project, and from what an object is
	// and where it is placed. They stay the same if other objects are added or removed. So different projects need different names
	Author(const std::string& application, const std::string& project_name, const std::string& project_description = "", LengthUnit file_unit = LengthUnit::MILLIMETRE);

	// Adds to a model that was loaded from a file. Its entities are not changed: new relationships are added instead of extending the existing ones.
	// spatial() and element() find the storeys and elements of the file
	Author(const std::string& application, const std::shared_ptr<BuildingModel>& loaded_model);
	~Author();

	// ---- settings, before they are needed for the first time
	void setOwner(const Owner& owner);			// without it, no owner history is written. It is optional since IFC4
	Kind addKind(const KindInfo& info);			// for parts that are not in the list of kinds
	void addStyle(const std::string& name, const Style& style);										// a few styles exist already: steel, concrete, glass, oak, plaster, white, ...
	void addMaterial(const std::string& name, double density, const std::string& category);			// kg/m3. Steel (S355...), concrete (C30/37...) and some others exist already
	void useCostGroups();						// classifies all parts according to DIN 276

	// ---- spatial structure. storeys and spaces are referred to by their number
	void setSite(const std::string& name, const Polygon& outline);		// the outline can be empty
	void setBuilding(const std::string& name, const std::string& long_name = "", const std::vector<Property>& properties = {});
	// for several buildings on one site, instead of setBuilding(). The storeys and grids need the number of their building then
	int addBuilding(const std::string& name, const std::string& long_name, const Frame& world, const std::vector<Property>& properties = {});
	int siteContainer() const;		// for elements that stand outside
	int addStorey(const std::string& name, const std::string& long_name, double elevation, int building = -1);		// elevation: above the origin of the building
	int addSpace(int storey, const SpaceInfo& info, const Region& region, double z, double height);
	void addZone(const std::string& name, const std::string& long_name, const std::vector<int>& spaces);
	void addGrid(const std::string& name, const std::vector<std::pair<std::string, double> >& x_axes, const std::vector<std::pair<std::string, double> >& y_axes, double overhang,
		const Frame& world = Frame(), int building = -1);
	const std::vector<std::pair<int, SpaceRecord> >& spaces() const;

	// ---- objects of a model that was loaded from a file
	int spatial(const std::string& guid_or_name);			// site, building, storey or space
	Element element(const std::string& guid);
	const Frame& frame(int storey_or_space) const;			// its placement

	// ---- profiles
	const Profile* rectangle(double x_dim, double y_dim);			// centred
	const Profile* roundedRectangle(double x_dim, double y_dim, double radius);
	const Profile* circle(double diameter);
	const Profile* ring(double outer_diameter, double inner_diameter);
	const Profile* hollow(double x_dim, double y_dim, double thickness, double radius);	// rectangular hollow section
	const Profile* polygon(const Polygon& outline, const std::vector<Polygon>& voids = {}, const std::vector<Vec3>& round_voids = {});	// round voids: x, y, diameter
	const Profile* section(const std::string& name);				// see steelSection(). The middle of its bounding box is at the origin, the web runs along y

	// ---- bodies
	Body extrude(const Profile* profile, const Frame& position, double depth, const std::string& style = "") const;
	Body box(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style = "");
	Body cylinder(const Vec3& from, const Vec3& to, double diameter, const std::string& style = "");
	Body tube(const std::vector<Vec3>& path, double radius, const std::string& style = "", double inner_radius = 0) const;
	Body revolve(const Polygon& radius_height, const Vec3& origin, const std::string& style = "");
	Body mesh(const Mesh& mesh, const std::string& style = "") const;

	// ---- parts. Returns the existing part if there is an equal one
	PartDef* part(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Body>& bodies);

	// ---- parts of steel and concrete structures
	// Steel section along the z axis from 0 to length, y is the direction of the web. The ends can be cut: the end plane is turned around the x axis,
	// with a positive angle (radian) it is vertical if the member rises by this angle
	PartDef* member(Kind kind, const std::string& description, const std::string& section_name, double length, const std::string& grade, const std::string& style, double cut_start = 0, double cut_end = 0);
	// Plate in the xy plane, from z = 0 to z = thickness. Holes: x, y, diameter
	PartDef* plate(Kind kind, const std::string& description, const Polygon& outline, double thickness, const std::string& grade, const std::string& style, const std::vector<Vec3>& holes = {});
	// Bolt with nut and two washers. The origin is on the surface of the clamped parts below the head, the shank runs along the z axis.
	// Grade "10.9": HV set EN 14399-4 and -6, preloaded, M12 to M36. Other grades: ISO 4017, 4032 and 7089, M10 to M36
	PartDef* bolt(int diameter, const std::string& grade, double grip, const std::string& style = "galvanised");
	// Threaded rod that is cast into the foundation, with an anchor plate. The origin is at the underside of the base plate, z up
	PartDef* anchor(int diameter, const std::string& grade, double embedment, double grout, double base_plate, const std::string& style = "galvanised");
	static double holeDiameter(int bolt_diameter);		// normal round holes, EN 1090-2
	// Bar along the path of its axis
	PartDef* reinforcingBar(const std::string& description, double diameter, const std::vector<Vec3>& path, const std::string& grade = "B500B", const std::string& style = "steel");

	// ---- placing
	Element place(PartDef* part, const Frame& world, In where, const std::string& name = "");
	Element place(const Assembly& assembly, const Frame& world, In where);
	// an element that consists of the elements that are placed into it, for example a curtain wall or a stair
	Element group(Kind kind, const std::string& name, const std::string& description, const Frame& world, In where, const std::vector<Property>& properties = {});
	// same as IfcElementAssembly. type: "Steel assembly"
	Element assembly(const std::string& mark_prefix, const std::string& type, const std::string& name, const Frame& world, In where, const std::vector<Property>& properties = {});
	void connectWith(const Element& a, const Element& b, const Element& fastener, const std::string& connection);		// two elements and the bolts between them
	void connectWith(const Element& a, const Element& b, const std::vector<Element>& fasteners, const std::string& connection, const std::string& type = "Bolted");
	Element opening(const Element& host, const Frame& world, double dx, double dy, double dz);
	Element opening(const Element& host, const Frame& world, const Profile* profile, double depth);
	void fill(const Element& opening, const Element& door_or_window);
	// Property sets of a single element, also of one from a loaded model. The properties of a PartDef belong to all elements that are placed from it
	void addProperties(const Element& element, const std::vector<Property>& properties);

	// ---- building services
	int addSystem(Flow flow, const std::string& name, const std::string& long_name);
	void assign(int system, const Element& element);
	void connect(int system, const Element& from, const Element& to, const Vec3& point);	// in the direction of the flow

	// ---- the IFC entities, for everything that is not covered here. A GlobalId that is set here is kept
	std::shared_ptr<IFC4X3::IfcProject> ifcProject() const;
	std::shared_ptr<IFC4X3::IfcSpatialElement> ifc(int storey_or_space) const;
	std::shared_ptr<IFC4X3::IfcElement> ifc(const Element& element) const;
	std::shared_ptr<IFC4X3::IfcTypeProduct> ifc(PartDef* part);				// the type object. The values of the part have to be set before
	std::shared_ptr<IFC4X3::IfcDistributionSystem> ifcSystem(int system) const;
	void add(const std::shared_ptr<BuildingEntity>& entity);				// adds an entity that the application has created itself

	// ---- result
	// Clashes between the elements that were placed here, with the exact meshes of their IFC geometry. An overlap that is less deep than the tolerance is not a clash. Returns the number of clashes
	size_t checkClashes(std::ostream& log, double tolerance, size_t max_listed = 60);
	AuthorStatistics statistics() const;
	int countOf(Kind kind) const;
	double weightOf(Kind kind) const;		// kg
	void writeQuantities(const std::string& path) const;	// csv: marks, numbers, volumes, weights
	void writePartList(const std::string& path) const;		// csv for the workshop: the assemblies, then the parts, with their marks, numbers, lengths and weights
	// Adds the relationships, property sets and quantities. Nothing can be added after that. The model can be used like a loaded one, for example to create its geometry
	std::shared_ptr<BuildingModel> finish();
	bool write(const std::string& path, std::ostream& log);		// calls finish()

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};

}
