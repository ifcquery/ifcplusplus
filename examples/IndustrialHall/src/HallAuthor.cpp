#include "HallAuthor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
	constexpr int LB = KindInfo::LOAD_BEARING, NLB = KindInfo::NOT_LOAD_BEARING, EXT = KindInfo::EXTERNAL, INT = KindInfo::INTERNAL;

	const char* const WELD_METAL = "Weld metal G 42 4 M21 3Si1";	// solid wire electrode EN ISO 14341-A, for S235 and S355

	struct Material
	{
		const char* name;
		double density;
		const char* category;
	};
	const Material MATERIALS[] = {
		{ "Grout", 2300, "concrete" }, { "Sandwich panel", 105, "other" }, { "Mineral wool", 150, "other" }, { "PVC membrane", 1300, "plastic" }, { "Polycarbonate", 1200, "plastic" },
		{ "Gypsum board", 900, "gypsum" }, { "Screed", 2100, "concrete" }, { "Sheet steel", 7850, "steel" }, { "Galvanised steel", 7850, "steel" }, { "Timber", 500, "wood" },
		{ WELD_METAL, 7850, "steel" } };

	struct NamedStyle
	{
		const char* name;
		Style style;
	};
	const NamedStyle STYLES[] = {
		{ "steel frame", { 0.20, 0.33, 0.50, 0, 0.4, 0.5, Style::PLASTIC } }, { "steel secondary", { 0.66, 0.69, 0.72, 0, 0.5, 0.45, Style::METAL } }, { "steel plate", { 0.27, 0.41, 0.58, 0, 0.4, 0.5, Style::PLASTIC } },
		{ "steel bracing", { 0.80, 0.42, 0.14, 0, 0.4, 0.5, Style::PLASTIC } }, { "bolt", { 0.22, 0.22, 0.24, 0, 0.5, 0.45, Style::METAL } }, { "anchor", { 0.45, 0.45, 0.48, 0, 0.5, 0.45, Style::METAL } },
		{ "concrete", { 0.74, 0.74, 0.72 } }, { "concrete precast", { 0.80, 0.80, 0.78 } }, { "grout", { 0.52, 0.52, 0.50 } }, { "rebar", { 0.50, 0.30, 0.22 } },
		{ "wall panel", { 0.82, 0.84, 0.86, 0, 0.3, 0.5, Style::PLASTIC } }, { "wall panel dark", { 0.28, 0.31, 0.34, 0, 0.3, 0.5, Style::PLASTIC } },
		{ "roof sheet", { 0.80, 0.82, 0.84, 0, 0.4, 0.5, Style::METAL } }, { "insulation", { 0.93, 0.84, 0.42 } }, { "membrane", { 0.87, 0.87, 0.85 } },
		{ "glass", { 0.55, 0.76, 0.88, 0.6, 0.9, 0.02, Style::GLASS } }, { "rooflight", { 0.86, 0.92, 0.96, 0.5, 0.6, 0.2, Style::GLASS } },
		{ "door", { 0.16, 0.30, 0.48, 0, 0.3, 0.5, Style::PLASTIC } }, { "gate", { 0.90, 0.90, 0.90, 0, 0.3, 0.5, Style::PLASTIC } }, { "rubber", { 0.10, 0.10, 0.10 } }, { "paving", { 0.62, 0.62, 0.60 } },
		{ "gutter", { 0.58, 0.60, 0.62, 0, 0.5, 0.45, Style::METAL } }, { "white", { 0.95, 0.95, 0.93 } }, { "screed", { 0.60, 0.60, 0.58 } }, { "plaster", { 0.92, 0.91, 0.87 } }, { "timber", { 0.72, 0.56, 0.36 } },
		{ "galvanised", { 0.70, 0.72, 0.74, 0, 0.5, 0.45, Style::METAL } }, { "red", { 0.75, 0.12, 0.10, 0, 0.3, 0.5, Style::PLASTIC } },
		{ "weld", { 0.90, 0.88, 0.78, 0, 0.6, 0.35, Style::METAL } } };

	// "Rafter IPE600". The description of a weld names its joint after a colon, the element is called "Fillet weld a5 x 380"
	std::string elementName(const PartDef& part) { return part.description.substr(0, part.description.find(": ")) + " " + part.name; }

	std::string text(const char* format, double a, double b = 0)
	{
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), format, a, b);
		return buffer;
	}
}

// The parts of an assembly have marks in lower case letters, other parts and the assemblies in capital letters
HallAuthor::HallAuthor(const std::string& project_name, const std::string& project_description) : Author("IFC++ IndustrialHall example", project_name, project_description),
	beam(addKind({ "IfcBeam", "BEAM", "b", "Pset_BeamCommon", LB | INT, "Qto_BeamBaseQuantities" })),
	column(addKind({ "IfcColumn", "COLUMN", "c", "Pset_ColumnCommon", LB | INT, "Qto_ColumnBaseQuantities" })),
	gablePost(addKind({ "IfcMember", "POST", "gp", "Pset_MemberCommon", LB | INT, "Qto_MemberBaseQuantities" })),
	brace(addKind({ "IfcMember", "BRACE", "br", "Pset_MemberCommon", LB | INT, "Qto_MemberBaseQuantities" })),
	paving(addKind({ "IfcSlab", "PAVING", "S", "Pset_SlabCommon", NLB | EXT, "Qto_SlabBaseQuantities" })),
	landing(addKind({ "IfcSlab", "LANDING", "S", "Pset_SlabCommon", LB | INT, "Qto_SlabBaseQuantities" })),
	wall(addKind({ "IfcWall", "SOLIDWALL", "W", "Pset_WallCommon", LB | INT, "Qto_WallBaseQuantities" })),
	retainingWall(addKind({ "IfcWall", "RETAININGWALL", "W", "Pset_WallCommon", LB | EXT, "Qto_WallBaseQuantities" })),
	externalDoor(addKind({ "IfcDoor", "DOOR", "D", "Pset_DoorCommon", EXT, "Qto_DoorBaseQuantities", 0, ClashGroup::ENVELOPE })),
	railing(addKind({ "IfcRailing", "GUARDRAIL", "RA", "Pset_RailingCommon", INT, "", 0, ClashGroup::PARTITION })),
	bumper(addKind({ "IfcImpactProtectionDevice", "BUMPER", "DB", "", 0, "", 0, ClashGroup::ENVELOPE })),
	dockLeveller(addKind({ "IfcBuildingElementProxy", "ELEMENT", "DL", "Pset_BuildingElementProxyCommon", NLB | INT, "", 0, ClashGroup::ENVELOPE })),
	dockShelter(addKind({ "IfcBuildingElementProxy", "ELEMENT", "DS", "Pset_BuildingElementProxyCommon", NLB | EXT, "", 0, ClashGroup::ENVELOPE })),
	proxy(addKind({ "IfcBuildingElementProxy", "ELEMENT", "X", "Pset_BuildingElementProxyCommon", NLB | INT, "", 0, ClashGroup::ENVELOPE })),
	weld(addKind({ "IfcFastener", "WELD", "w", "Pset_ElementComponentCommon", 0, "" }))
{
	setOwner({ "IndustrialHall example", "IFC++", "IndustrialHall", "1.0", 1767225600 });	// 2026-01-01, fixed: the same input gives the same file
	for (const Material& material : MATERIALS)
	{
		addMaterial(material.name, material.density, material.category);
	}
	for (const NamedStyle& style : STYLES)
	{
		addStyle(style.name, style.style);
	}
	setSite("Site", {});
}

PartDef* HallAuthor::member(Kind kind, const std::string& description, const std::string& section_name, double length, const std::string& grade, const std::string& style, double cut_start, double cut_end)
{
	return fabricated(Author::member(kind, description, section_name, length, grade, style, cut_start, cut_end), length, section_name);
}

PartDef* HallAuthor::plate(Kind kind, const std::string& description, const Polygon& outline, double thickness, const std::string& grade, const std::string& style, const std::vector<Vec3>& holes)
{
	PartDef* part = Author::plate(kind, description, outline, thickness, grade, style, holes);
	return fabricated(part, part->length);
}

PartDef* HallAuthor::fabricated(PartDef* part, double length, const std::string& section_name)
{
	part->length = length;
	if (!section_name.empty())
	{
		part->with({ "Fabrication", "Profile", section_name });
	}
	return part->with({ "Fabrication", "Length", Property::LENGTH, length })->with({ "Fabrication", "ExecutionClass", "EXC2" })->with({ "Fabrication", "Standard", "EN 1090-2" });
}

PartDef* HallAuthor::weldSeam(const Weld& w, const std::vector<Mesh>& beads)
{
	std::vector<Body> bodies;
	for (const Mesh& bead : beads)
	{
		bodies.push_back(mesh(bead));
	}
	const std::string name = w.bevel ? text("HV%g x %.0f", w.penetration, w.length) : text("a%g x %.0f", w.throat, w.length);
	const std::string type = w.bevel ? "Single bevel butt weld" : w.bothSides ? "Double fillet weld" : "Fillet weld";
	PartDef* part = Author::part(weld, name, type + ": " + w.joint, WELD_METAL, "weld", bodies);
	part->length = w.length;
	part->clash = w.clash;
	// Pset_FastenerWeld: the types of the weld after ISO 2553, the process after ISO 4063
	const char* set = "Pset_FastenerWeld";
	part->with({ set, "Type1", w.bevel ? "Single-bevel butt weld" : "Fillet weld" });
	if (w.bevel || w.bothSides)
	{
		part->with({ set, "Type2", "Fillet weld" });
	}
	part->with({ set, "Process", Property::INTEGER, 135 })->with({ set, "ProcessName", "MAG, metal active gas welding with solid wire electrode" });
	part->with({ set, "NominalThroatThickness", Property::LENGTH, w.throat })->with({ set, "WeldElementLength", Property::LENGTH, w.length })->with({ set, "NumberOfWeldElements", Property::COUNT, static_cast<double>(w.runs) });
	if (w.bevel)
	{
		part->with({ set, "DeepPenetrationThroatThickness", Property::LENGTH, w.penetration })->with({ set, "WeldLegLength", Property::LENGTH, w.leg });
	}
	else
	{
		part->with({ set, "WeldLegLength", Property::LENGTH, std::round(w.throat * std::sqrt(2.0) * 10) / 10 });
	}
	part->with({ set, "Intermittent", false });
	// for the workshop
	part->with({ "Fabrication", "Joint", w.joint })->with({ "Fabrication", "Weld", w.bevel ? text("single bevel butt weld with full penetration through %g mm, fillet weld a = %g mm at the root", w.penetration, w.throat) : text("fillet weld a = %g mm", w.throat) });
	if (!w.preparation.empty())
	{
		part->with({ "Fabrication", "Preparation", w.preparation });
	}
	part->with({ "Fabrication", "Filler", "G 42 4 M21 3Si1 (EN ISO 14341-A)" })->with({ "Fabrication", "QualityLevel", "C (EN ISO 5817)" })->with({ "Fabrication", "ExecutionClass", "EXC2" })->with({ "Fabrication", "Standard", "EN 1090-2" });
	// a weld without a design force has no utilisation
	if (w.utilisation >= 0.005)
	{
		part->with({ "Fabrication", "DesignUtilisation", Property::RATIO, std::round(w.utilisation * 100) / 100 });
	}
	return part;
}

PartDef* HallAuthor::box(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double dx, double dy, double dz)
{
	PartDef* def = part(kind, name, description, material, style, { box(0, 0, 0, dx, dy, dz) });
	def->length = std::max({ dx, dy, dz });
	def->width = std::min({ dx, dy, dz });
	return def;
}

PartDef* HallAuthor::prism(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const Polygon& outline, double depth, const std::vector<Polygon>& voids)
{
	PartDef* def = part(kind, name, description, material, style, { extrude(polygon(outline, voids), Frame(), depth) });
	def->length = depth;
	return def;
}

Element HallAuthor::place(PartDef* part, const Frame& world, In where, const std::string& name)
{
	return Author::place(part, world, where, name.empty() ? elementName(*part) : name);
}

Element HallAuthor::place(Assembly assembly, const Frame& world, In where)
{
	for (Assembly::Part& p : assembly.parts)
	{
		p.name = elementName(*p.part);
	}
	assembly.properties = { { "Fabrication", "ExecutionClass", "EXC2" }, { "Fabrication", "CorrosionProtection", "C2 high, EN ISO 12944-5: shop primer and top coat, 160 um" } };
	return Author::place(assembly, world, where);
}

void HallAuthor::bolts(PartDef* bolt, const std::vector<Frame>& world, int storey, const Element& a, const Element& b, const std::string& connection)
{
	std::vector<Element> fasteners;
	for (const Frame& frame : world)
	{
		fasteners.push_back(place(bolt, frame, storey));
	}
	connectWith(a, b, fasteners, connection, bolt->kind == Kind::ANCHOR ? "Anchored" : "Bolted");
}
