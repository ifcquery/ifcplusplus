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

#include "Author.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <fstream>
#include <mutex>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "ifcpp/IFC4X3/Entities.h"
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/geometry/ClashCheck.h"
#include "ifcpp/geometry/GeometryConverter.h"
#include "ifcpp/model/BuildingGuid.h"
#include "ifcpp/model/BuildingModel.h"
#include "ifcpp/model/ParallelLoop.h"
#include "ifcpp/model/ParallelProgress.h"
#include "ifcpp/model/UnitConverter.h"
#include "ifcpp/reader/ReaderUtil.h"
#include "ifcpp/writer/WriterSTEP.h"

using namespace IFC4X3;

namespace ifcpp
{

namespace
{
	std::string fmt(const char* format, ...)
	{
		char buffer[1024];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		return buffer;
	}

	// 0.001 mm is enough for coordinates. Adding 0.0 turns -0 into 0
	double roundLength(double v) { return std::round(v * 1000) / 1000 + 0.0; }
	double roundRatio(double v) { return std::round(v * 1e9) / 1e9 + 0.0; }
	std::string num(double v) { return fmt("%.10g", std::round(v * 100) / 100 + 0.0); }
	std::string key(const Vec3& v) { return num(v.x) + "," + num(v.y) + "," + num(v.z); }
	std::string key(const Frame& f) { return key(f.o) + fmt("/%.5f,%.5f,%.5f/%.5f,%.5f,%.5f", f.x.x + 0.0, f.x.y + 0.0, f.x.z + 0.0, f.z.x + 0.0, f.z.y + 0.0, f.z.z + 0.0); }
	// Position for the GUIDs, in steps of 1 mm. The steps begin at odd values, so that the rounding errors of usual dimensions do not change the result
	std::string positionKey(const Vec3& v) { return fmt("%.0f,%.0f,%.0f", std::floor(v.x + 0.363) + 0.0, std::floor(v.y + 0.363) + 0.0, std::floor(v.z + 0.363) + 0.0); }
	// The axes have the length 1 and are perpendicular to each other, y = z x x. IFC can't describe other ones
	void checkFrame(const Frame& f)
	{
		if (!(std::abs(dot(f.x, f.x) - 1) < 1e-6 && std::abs(dot(f.z, f.z) - 1) < 1e-6 && std::abs(dot(f.x, f.z)) < 1e-6 && length(cross(f.z, f.x) - f.y) < 1e-6 && std::isfinite(f.o.x + f.o.y + f.o.z)))
		{
			throw std::runtime_error("wrong coordinate system: the axes need the length 1, x, y and z have to be perpendicular and right-handed, and the origin has to be a number. normalized(), frameZX() and turned() create exact axes");
		}
	}
	bool isIdentityRotation(const Frame& f) { return std::abs(f.x.x - 1) < 1e-10 && std::abs(f.z.z - 1) < 1e-10; }

	shared_ptr<IfcLabel> label(const std::string& s) { return std::make_shared<IfcLabel>(s); }

	// ---- what every author knows --------------------------------------------------------------------------------------
	const std::vector<KindInfo>& builtInKinds()
	{
		constexpr int LB = KindInfo::LOAD_BEARING, NLB = KindInfo::NOT_LOAD_BEARING, EXT = KindInfo::EXTERNAL, INT = KindInfo::INTERNAL;
		constexpr ClashGroup S = ClashGroup::STRUCTURE, E = ClashGroup::ENVELOPE, P = ClashGroup::PARTITION, M = ClashGroup::SERVICES, F = ClashGroup::FURNITURE, X = ClashGroup::OUTSIDE;
		static const std::vector<KindInfo> kinds = {
#define KIND(NAME, IFC_CLASS, PREDEFINED_TYPE, PREFIX, PSET, FLAGS, QUANTITIES, COST_GROUP, CLASH) { IFC_CLASS, PREDEFINED_TYPE, PREFIX, PSET, FLAGS, QUANTITIES, COST_GROUP, CLASH },
#include "Kinds.def"
#undef KIND
		};
		return kinds;
	}

	const char* costGroupName(int number)
	{
		static const std::map<int, const char*> names = {
			{ 322, "Shallow foundations and base slabs" }, { 331, "Load-bearing external walls" }, { 334, "Openings in external walls" }, { 335, "Cladding of external walls, outside" },
			{ 337, "Prefabricated external wall constructions" }, { 338, "Protection against light and sun" }, { 339, "External walls, other items" }, { 341, "Load-bearing internal walls" },
			{ 342, "Non-load-bearing internal walls" }, { 343, "Internal columns" }, { 344, "Openings in internal walls" }, { 345, "Linings of internal walls" }, { 351, "Floor constructions" },
			{ 352, "Openings and guards of floors" }, { 353, "Floor coverings" }, { 354, "Ceilings" }, { 361, "Roof constructions" }, { 362, "Openings in roofs" }, { 363, "Roof coverings" }, { 411, "Sewage systems" },
			{ 412, "Water systems" }, { 421, "Heat generation" }, { 422, "Heat distribution networks" }, { 431, "Ventilation systems" }, { 434, "Refrigeration systems" }, { 441, "High and medium voltage systems" },
			{ 442, "Private power supply systems" }, { 443, "Low voltage switchgear" }, { 444, "Low voltage installations" }, { 445, "Lighting systems" }, { 454, "Electroacoustic systems" },
			{ 456, "Hazard detection and alarm systems" }, { 457, "Data transmission networks" }, { 461, "Lifts" }, { 474, "Fire extinguishing systems" }, { 531, "Paths" }, { 556, "Electrical installations outside" }, { 561, "Fixed equipment outside" },
			{ 565, "Water features" }, { 573, "Planted areas" }, { 610, "General equipment" }, { 630, "Computing equipment" }, { 640, "Artistic and information equipment" } };
		auto it = names.find(number);
		return it != names.end() ? it->second : "Other";
	}

	struct Material
	{
		double density = 0;		// kg/m3
		std::string category;
	};
	const std::map<std::string, Material>& builtInMaterials()
	{
		static const std::map<std::string, Material> materials = {
			{ "Glass", { 2500, "glass" } }, { "Aluminium", { 2700, "aluminium" } }, { "Mineral wool", { 120, "other" } }, { "XPS", { 35, "other" } }, { "Gypsum board", { 800, "other" } }, { "Oak", { 700, "other" } },
			{ "Wood", { 700, "other" } }, { "Ceramic", { 2300, "other" } }, { "Rubber", { 1100, "other" } }, { "Plastic", { 1050, "other" } }, { "Gravel", { 1800, "other" } }, { "Water", { 1000, "other" } },
				{ "8.8", { 7850, "steel" } }, { "10.9", { 7850, "steel" } }, { "B500B", { 7850, "steel" } } };
		return materials;
	}

	const std::map<std::string, Style>& builtInStyles()
	{
		static const std::map<std::string, Style> styles = {
			{ "steel", { 0.340, 0.355, 0.375, 0, 0.5, 0.45, Style::METAL } }, { "galvanised", { 0.665, 0.685, 0.700, 0, 0.6, 0.40, Style::METAL } }, { "stainless", { 0.760, 0.765, 0.770, 0, 0.8, 0.25, Style::METAL } },
			{ "concrete", { 0.660, 0.655, 0.640, 0, 0.1, 0.85, Style::MATT } }, { "glass", { 0.620, 0.760, 0.800, 0.78, 0.9, 0.02, Style::GLASS } }, { "oak", { 0.625, 0.465, 0.305, 0, 0.3, 0.45, Style::MATT } },
			{ "plaster", { 0.890, 0.880, 0.855, 0, 0.1, 0.80, Style::MATT } }, { "insulation", { 0.860, 0.770, 0.400, 0, 0, 1.0, Style::MATT } }, { "white", { 0.935, 0.935, 0.930, 0, 0.4, 0.35, Style::PLASTIC } },
			{ "graphite", { 0.170, 0.175, 0.182, 0, 0.4, 0.50, Style::PLASTIC } }, { "black", { 0.050, 0.050, 0.053, 0, 0.4, 0.45, Style::PLASTIC } } };
		return styles;
	}

	// ---- entities from the names of their classes ---------------------------------------------------------------------
	// Creates an entity and sets its predefined type
	shared_ptr<BuildingEntity> createEntity(const std::string& class_name, const std::string& predefined_type)
	{
		std::string upper = class_name;
		std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
		shared_ptr<BuildingEntity> entity = EntityFactory::createEntityObject(upper);
		if (!entity)
		{
			throw std::runtime_error("unknown IFC class " + class_name);
		}
		static thread_local std::unordered_map<std::string, size_t> positions;		// of the attribute PredefinedType
		auto it = positions.find(upper);
		if (it == positions.end())
		{
			std::vector<std::pair<std::string, shared_ptr<BuildingObject> > > attributes;
			entity->getAttributes(attributes);
			const auto attribute = std::find_if(attributes.begin(), attributes.end(), [](const auto& a) { return a.first == "PredefinedType"; });
			if (attribute == attributes.end())
			{
				throw std::runtime_error(class_name + " has no predefined type");
			}
			it = positions.emplace(upper, attribute - attributes.begin()).first;
		}
		const std::string value = "." + predefined_type + ".";
		std::vector<std::string_view> arguments(entity->getNumAttributes(), "$");
		arguments.at(it->second) = value;
		const BuildingModelMapType<int, shared_ptr<BuildingEntity> > no_references;
		StepReadContext context(no_references);
		entity->readStepArguments(arguments, context);
		if (!context.m_errors.empty())
		{
			throw std::runtime_error(class_name + ": " + context.m_errors.front().second);
		}
		return entity;
	}

	template<typename T>
	shared_ptr<T> createEntityOf(const std::string& class_name, const std::string& predefined_type, const char* expected)
	{
		shared_ptr<T> entity = dynamic_pointer_cast<T>(createEntity(class_name, predefined_type));
		if (!entity)
		{
			throw std::runtime_error(class_name + " is not an " + expected);
		}
		return entity;
	}

	shared_ptr<IfcDoorTypeOperationEnum> doorOperation(const PartDef& part, shared_ptr<IfcLabel>& user_defined)
	{
		if (std::any_of(part.operation.begin(), part.operation.end(), [](unsigned char c) { return std::islower(c) != 0; }))
		{
			user_defined = label(part.operation);
			return std::make_shared<IfcDoorTypeOperationEnum>(IfcDoorTypeOperationEnum::ENUM_USERDEFINED);
		}
		const BuildingModelMapType<int, shared_ptr<BuildingEntity> > no_references;
		StepReadContext context(no_references);
		shared_ptr<IfcDoorTypeOperationEnum> operation = IfcDoorTypeOperationEnum::createObjectFromSTEP("." + part.operation + ".", context);
		if (!operation)
		{
			throw std::runtime_error("IfcDoorTypeOperationEnum has no value '" + part.operation + "'");
		}
		return operation;
	}

	struct FlowInfo
	{
		const char* name;
		IfcDistributionSystemEnum::IfcDistributionSystemEnumEnum system;
		IfcDistributionPortTypeEnum::IfcDistributionPortTypeEnumEnum port;
	};
	const FlowInfo& flowInfo(Flow flow)
	{
		static const std::map<Flow, FlowInfo> table = {
			{ Flow::SUPPLY_AIR, { "Supply air", IfcDistributionSystemEnum::ENUM_VENTILATION, IfcDistributionPortTypeEnum::ENUM_DUCT } },
			{ Flow::EXTRACT_AIR, { "Extract air", IfcDistributionSystemEnum::ENUM_EXHAUST, IfcDistributionPortTypeEnum::ENUM_DUCT } },
			{ Flow::CHILLED_WATER, { "Chilled water", IfcDistributionSystemEnum::ENUM_CHILLEDWATER, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::HEATING, { "Heating", IfcDistributionSystemEnum::ENUM_HEATING, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::SPRINKLER, { "Sprinkler", IfcDistributionSystemEnum::ENUM_FIREPROTECTION, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::COLD_WATER, { "Cold water", IfcDistributionSystemEnum::ENUM_DOMESTICCOLDWATER, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::HOT_WATER, { "Hot water", IfcDistributionSystemEnum::ENUM_DOMESTICHOTWATER, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::WASTE_WATER, { "Waste water", IfcDistributionSystemEnum::ENUM_WASTEWATER, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::RAINWATER, { "Rainwater", IfcDistributionSystemEnum::ENUM_RAINWATER, IfcDistributionPortTypeEnum::ENUM_PIPE } },
			{ Flow::ELECTRICAL, { "Power", IfcDistributionSystemEnum::ENUM_ELECTRICAL, IfcDistributionPortTypeEnum::ENUM_CABLECARRIER } },
			{ Flow::LIGHTING, { "Lighting", IfcDistributionSystemEnum::ENUM_LIGHTING, IfcDistributionPortTypeEnum::ENUM_CABLE } },
			{ Flow::DATA, { "Data network", IfcDistributionSystemEnum::ENUM_DATA, IfcDistributionPortTypeEnum::ENUM_CABLE } },
			{ Flow::FIRE_ALARM, { "Fire alarm", IfcDistributionSystemEnum::ENUM_SIGNAL, IfcDistributionPortTypeEnum::ENUM_CABLE } },
			{ Flow::CONVEYING, { "Lifts", IfcDistributionSystemEnum::ENUM_CONVEYING, IfcDistributionPortTypeEnum::ENUM_CABLE } } };
		return table.at(flow);
	}

	// Convex pieces of a polygon with voids: strips between the heights of all corners
	std::vector<Polygon> strips(const Polygon& outline, const std::vector<Polygon>& voids)
	{
		std::vector<double> ys;
		std::vector<std::pair<Pt, Pt> > edges;
		auto add = [&](const Polygon& p)
		{
			for (size_t i = 0; i < p.size(); ++i)
			{
				ys.push_back(p[i].y);
				edges.emplace_back(p[i], p[(i + 1) % p.size()]);
			}
		};
		add(outline);
		for (const Polygon& v : voids)
		{
			add(v);
		}
		std::sort(ys.begin(), ys.end());
		ys.erase(std::unique(ys.begin(), ys.end(), [](double a, double b) { return b - a < 0.01; }), ys.end());
		std::vector<Polygon> pieces;
		for (size_t i = 0; i + 1 < ys.size(); ++i)
		{
			const double y0 = ys[i], y1 = ys[i + 1], ym = (y0 + y1) / 2;
			std::vector<std::array<double, 3> > cuts;	// x at the middle, the bottom and the top of the strip
			for (const auto& [a, b] : edges)
			{
				if ((a.y > ym) != (b.y > ym))
				{
					auto x = [&, a = a, b = b](double y) { return a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y); };
					cuts.push_back({ x(ym), x(y0), x(y1) });
				}
			}
			std::sort(cuts.begin(), cuts.end());
			for (size_t c = 0; c + 1 < cuts.size(); c += 2)
			{
				Polygon piece = { { cuts[c][1], y0 }, { cuts[c + 1][1], y0 } };
				if (cuts[c + 1][2] - cuts[c + 1][1] != 0 || cuts[c + 1][2] - cuts[c][2] > 0.01) { piece.push_back({ cuts[c + 1][2], y1 }); }
				piece.push_back({ cuts[c][2], y1 });
				pieces.push_back(piece);
			}
		}
		return pieces;
	}

	// The range of an extrusion that its cuts leave at the point (x, y) of the profile
	std::pair<double, double> rangeAt(const Body& body, double x, double y)
	{
		const Frame to_body = body.position.inverse();
		double from = 0, to = body.depth;
		for (const Cut& cut : body.cuts)
		{
			const Vec3 p = to_body.point(cut.point), n = to_body.direction(cut.normal);
			const double z = p.z - (n.x * (x - p.x) + n.y * (y - p.y)) / n.z;
			(n.z > 0 ? to : from) = n.z > 0 ? std::min(to, z) : std::max(from, z);
		}
		return { from, std::max(from, to) };
	}

	struct BoltSize
	{
		double across_flats, head, nut, washer_diameter, washer;
	};
	BoltSize boltSize(int diameter, bool hv)
	{
		static const std::map<int, BoltSize> hv_sets = {		// EN 14399-4 bolts and nuts, EN 14399-6 washers
			{ 12, { 22, 8, 10, 24, 3 } }, { 16, { 27, 10, 13, 30, 4 } }, { 20, { 32, 13, 16, 37, 4 } }, { 22, { 36, 14, 18, 39, 4 } },
			{ 24, { 41, 15, 20, 44, 4 } }, { 27, { 46, 17, 22, 50, 5 } }, { 30, { 50, 19, 24, 56, 5 } }, { 36, { 60, 23, 29, 66, 6 } } };
		static const std::map<int, BoltSize> iso_sets = {		// ISO 4017 bolts, ISO 4032 nuts, ISO 7089 washers
			{ 10, { 16, 6.4, 8.4, 20, 2 } }, { 12, { 18, 7.5, 10.8, 24, 2.5 } }, { 16, { 24, 10, 14.8, 30, 3 } }, { 20, { 30, 12.5, 18, 37, 3 } },
			{ 24, { 36, 15, 21.5, 44, 4 } }, { 30, { 46, 18.7, 25.6, 56, 4 } }, { 36, { 55, 22.5, 31, 66, 5 } } };
		const std::map<int, BoltSize>& sets = hv ? hv_sets : iso_sets;
		const auto it = sets.find(diameter);
		if (it == sets.end())
		{
			throw std::runtime_error(fmt("no dimensions for a bolt M%d%s", diameter, hv ? " HV" : ""));
		}
		return it->second;
	}
	Polygon hexagon(double across_flats) { return regularPolygon(across_flats / std::sqrt(3.0), 6); }

	// Placement of an axis placement. The coordinates are multiplied with factor
	Frame frameOf(const shared_ptr<IfcAxis2Placement>& axis_placement, double factor)
	{
		auto coordinate = [](const double(&v)[3], int i) { return std::isnan(v[i]) ? 0.0 : v[i]; };
		auto ratios = [&](const shared_ptr<IfcDirection>& d, const Vec3& otherwise)
		{
			const Vec3 v = d ? Vec3{ coordinate(d->m_DirectionRatios, 0), coordinate(d->m_DirectionRatios, 1), coordinate(d->m_DirectionRatios, 2) } : otherwise;
			return length(v) > 1e-9 ? v : otherwise;
		};
		const shared_ptr<IfcPlacement> placement = dynamic_pointer_cast<IfcPlacement>(axis_placement);
		const shared_ptr<IfcCartesianPoint> location = placement ? dynamic_pointer_cast<IfcCartesianPoint>(placement->m_Location) : nullptr;
		if (!location)
		{
			throw std::runtime_error("placement without a cartesian point is not supported");
		}
		Vec3 z = { 0, 0, 1 }, x = { 1, 0, 0 };
		if (const shared_ptr<IfcAxis2Placement3D> axes = dynamic_pointer_cast<IfcAxis2Placement3D>(axis_placement))
		{
			z = ratios(axes->m_Axis, z);
			x = ratios(axes->m_RefDirection, x);
		}
		else if (const shared_ptr<IfcAxis2Placement2D> axes_2d = dynamic_pointer_cast<IfcAxis2Placement2D>(axis_placement))
		{
			x = ratios(axes_2d->m_RefDirection, x);
		}
		if (length(cross(normalized(z), normalized(x))) < 1e-6)
		{
			x = std::abs(normalized(z).x) < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 };		// parallel to the z axis
		}
		const Vec3 origin = { coordinate(location->m_Coordinates, 0), coordinate(location->m_Coordinates, 1), coordinate(location->m_Coordinates, 2) };
		return frameZX(origin * factor, z, x);
	}

	Frame frameOf(const shared_ptr<IfcObjectPlacement>& placement, double factor, int depth = 0)
	{
		if (!placement)
		{
			return Frame();
		}
		const shared_ptr<IfcLocalPlacement> local = dynamic_pointer_cast<IfcLocalPlacement>(placement);
		if (!local || depth > 100)
		{
			throw std::runtime_error("only objects with an IfcLocalPlacement are supported");
		}
		return frameOf(local->m_PlacementRelTo, factor, depth + 1) * frameOf(local->m_RelativePlacement, factor);
	}
}

// ---- data ---------------------------------------------------------------------------------------------------------
struct Profile
{
	std::string key;
	shared_ptr<IfcProfileDef> ifc;
	double area = 0;					// mm2
	std::vector<Polygon> pieces;		// convex pieces, for the centre of gravity of cut members
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

PartDef* PartDef::with(const Property& p)
{
	const auto it = std::find_if(properties.begin(), properties.end(), [&](const Property& other) { return other.set == p.set && other.name == p.name; });
	if (it != properties.end() && *it == p)
	{
		return this;
	}
	if (count > 0)
	{
		throw std::runtime_error("part '" + name + "' is already placed, its property " + p.set + "." + p.name + " can't be changed any more");
	}
	if (it != properties.end())
	{
		*it = p;
	}
	else
	{
		properties.push_back(p);
	}
	return this;
}

struct Author::Impl
{
	struct PartIfc
	{
		std::string identity;		// the same for equal parts in different models
		shared_ptr<IfcRepresentationMap> map;
		shared_ptr<IfcTypeProduct> type;
		std::vector<shared_ptr<IfcObject> > occurrences;
	};
	struct Container
	{
		shared_ptr<IfcSpatialElement> ifc;
		shared_ptr<IfcObjectPlacement> placement;
		Frame frame;
		shared_ptr<IfcRelContainedInSpatialStructure> contained;
		shared_ptr<IfcRelAggregates> children;
	};
	struct ElementData
	{
		shared_ptr<IfcElement> ifc;
		shared_ptr<IfcObjectPlacement> placement;
		Frame world;
		shared_ptr<IfcRelAggregates> children;
		shared_ptr<IfcRelNests> ports;
		ClashGroup group = ClashGroup::OUTSIDE;
		int definition = -1;		// index of its part
		bool loaded = false;		// was already in the model
		std::set<std::string> own_sets;		// names of the property sets that only this element has
	};
	struct SystemData
	{
		shared_ptr<IfcDistributionSystem> ifc;
		Flow flow = Flow::SUPPLY_AIR;
		std::vector<shared_ptr<IfcObjectDefinition> > members;
		std::set<int> ids;
	};
	struct GroupUsers
	{
		std::string name, description, mark;
		std::vector<Property> properties;
		std::vector<shared_ptr<IfcObject> > occurrences;
		Kind kind = Kind::CURTAIN_WALL;
		std::string main_part;		// of an Assembly
		double weight = 0;
	};

	std::string application;
	Owner owner;
	bool has_owner = false, has_cost_groups = false, finished = false, incomplete = false;
	shared_ptr<BuildingModel> model;		// loaded, or created by finish()
	bool loaded = false;
	double mm_per_unit = 1;					// length unit of the file
	double radian_per_unit = 1;				// angle unit of the file
	std::vector<KindInfo> kinds = builtInKinds();
	std::map<std::string, Style> style_table = builtInStyles();
	std::map<std::string, Material> material_table = builtInMaterials();
	std::unordered_map<std::string, int> guids;							// all GUIDs, and how often the same text was used for it
	std::unordered_map<std::string, shared_ptr<IfcRoot> > loaded_roots;
	std::unordered_set<std::string> loaded_marks;

	std::vector<shared_ptr<BuildingEntity> > entities;
	shared_ptr<IfcProject> project;
	shared_ptr<IfcGeometricRepresentationContext> model_context;
	shared_ptr<IfcGeometricRepresentationSubContext> body_context, footprint_context;
	shared_ptr<IfcAxis2Placement3D> origin_placement;
	shared_ptr<IfcCartesianTransformationOperator3D> identity_operator;
	shared_ptr<IfcDirection> z_direction;
	shared_ptr<IfcAxis1Placement> turning_axis;
	std::map<int, shared_ptr<IfcUnit> > value_units;		// units that a loaded model does not have itself

	std::vector<Container> containers;		// site, building, storeys, spaces
	int site = -1;
	int building = -1;						// if there is only one
	size_t number_of_buildings = 0;
	std::vector<ElementData> elements;
	std::vector<SystemData> systems;
	std::map<std::string, std::unique_ptr<Profile> > profiles;
	std::map<std::string, std::unique_ptr<PartDef> > parts;
	std::vector<PartDef*> part_list;		// in the order of their creation
	std::vector<PartIfc> part_ifc;
	std::map<std::string, int> mark_counters;
	std::map<std::string, GroupUsers> groups;
	std::vector<const GroupUsers*> assembly_list;		// those that were placed as an Assembly, in the order of their marks
	std::map<std::string, shared_ptr<IfcDirection> > directions;
	std::map<std::string, shared_ptr<IfcSurfaceStyle> > styles;
	std::map<std::string, shared_ptr<IfcMaterial> > materials;
	std::map<int, std::vector<shared_ptr<IfcObjectDefinition> > > cost_groups;
	std::vector<std::pair<int, SpaceRecord> > space_records;
	size_t num_ports = 0;

	// If a function fails after it has created entities, the model is not complete, and finish() refuses to return it
	struct Step
	{
		Impl& author;
		const size_t number_of_entities;
		const int exceptions = std::uncaught_exceptions();
		explicit Step(Impl& a) : author(a), number_of_entities(a.entities.size()) {}
		~Step()
		{
			if (std::uncaught_exceptions() > exceptions && author.entities.size() != number_of_entities)
			{
				author.incomplete = true;
			}
		}
	};

	// ---- creating entities
	void addEntity(const shared_ptr<BuildingEntity>& entity)
	{
		if (finished)
		{
			throw std::runtime_error("the model is finished, nothing can be added any more");
		}
		entities.push_back(entity);
	}
	template<typename T>
	shared_ptr<T> make()
	{
		shared_ptr<T> entity = std::make_shared<T>();
		addEntity(entity);
		return entity;
	}

	// The GUID is made from a text that tells what the object is within its project. If there are several objects with the same text, they are numbered
	void setGuid(const shared_ptr<IfcRoot>& root, const std::string& identity)
	{
		const std::string text = (project->m_GlobalId ? project->m_GlobalId->m_value : application) + "|" + root->getStepClassName() + "|" + identity;
		const std::string first = createBase64Uuid(text);
		std::string guid = first;
		while (!guids.emplace(guid, 0).second)
		{
			guid = createBase64Uuid(text + "#" + std::to_string(++guids[first]));
		}
		root->m_GlobalId = std::make_shared<IfcGloballyUniqueId>(guid);
	}
	static const std::string& guidOf(const shared_ptr<IfcRoot>& root) { return root->m_GlobalId->m_value; }
	template<typename T>
	shared_ptr<T> makeRoot(const std::string& identity)
	{
		shared_ptr<T> root = make<T>();
		setGuid(root, identity);
		return root;
	}

	// ---- settings
	const KindInfo& kindInfo(Kind kind) const
	{
		const size_t index = static_cast<size_t>(kind);
		if (index >= kinds.size() || kind == Kind::NUM_KINDS)
		{
			throw std::runtime_error("unknown kind of part");
		}
		return kinds[index];
	}

	const Material& materialInfo(const std::string& name)
	{
		auto it = material_table.find(name);
		if (it != material_table.end())
		{
			return it->second;
		}
		auto digits = [&](size_t from, size_t number) { return name.size() >= from + number && std::all_of(name.begin() + from, name.begin() + from + number, [](unsigned char c) { return std::isdigit(c) != 0; }); };
		if (digits(1, 2) && name[0] == 'C' && name.find('/') != std::string::npos)
		{
			return material_table[name] = { 2500, "concrete" };		// reinforced concrete
		}
		if (digits(1, 3) && name[0] == 'S')
		{
			return material_table[name] = { 7850, "steel" };
		}
		throw std::runtime_error("unknown material '" + name + "', addMaterial() defines it");
	}

	// ---- units. In a new model, all values have the units of the project. A loaded model can have other ones, then the unit is written next to the value
	double toFile(double mm) const { return mm / mm_per_unit; }
	double fileLength(double mm) const { return toFile(roundLength(mm)); }
	shared_ptr<IfcPositiveLengthMeasure> positive(double mm) const
	{
		if (!(roundLength(mm) > 0))
		{
			throw std::runtime_error("length has to be greater than 0: " + num(mm));
		}
		return std::make_shared<IfcPositiveLengthMeasure>(fileLength(mm));
	}

	shared_ptr<IfcSIUnit> siUnit(IfcUnitEnum::IfcUnitEnumEnum type, IfcSIUnitName::IfcSIUnitNameEnum name, int prefix = -1)
	{
		shared_ptr<IfcSIUnit> u = make<IfcSIUnit>();
		u->m_UnitType = std::make_shared<IfcUnitEnum>(type);
		u->m_Name = std::make_shared<IfcSIUnitName>(name);
		if (prefix >= 0)
		{
			u->m_Prefix = std::make_shared<IfcSIPrefix>(static_cast<IfcSIPrefix::IfcSIPrefixEnum>(prefix));
		}
		return u;
	}
	shared_ptr<IfcDerivedUnit> derivedUnit(IfcDerivedUnitEnum::IfcDerivedUnitEnumEnum type, const std::vector<std::pair<shared_ptr<IfcSIUnit>, int> >& elements_of_unit)
	{
		shared_ptr<IfcDerivedUnit> u = make<IfcDerivedUnit>();
		u->m_UnitType = std::make_shared<IfcDerivedUnitEnum>(type);
		for (const auto& [base, exponent] : elements_of_unit)
		{
			shared_ptr<IfcDerivedUnitElement> e = make<IfcDerivedUnitElement>();
			e->m_Unit = base;
			e->m_Exponent = exponent;
			u->m_Elements.push_back(e);
		}
		return u;
	}
	shared_ptr<IfcNamedUnit> valueUnit(IfcUnitEnum::IfcUnitEnumEnum type, IfcSIUnitName::IfcSIUnitNameEnum name, int prefix = -1)
	{
		if (!loaded)
		{
			return nullptr;
		}
		for (const shared_ptr<IfcUnit>& unit : project->m_UnitsInContext->m_Units)
		{
			const shared_ptr<IfcSIUnit> si = dynamic_pointer_cast<IfcSIUnit>(unit);
			if (si && si->m_UnitType && si->m_UnitType->m_enum == type && si->m_Name && si->m_Name->m_enum == name && (si->m_Prefix ? static_cast<int>(si->m_Prefix->m_enum) : -1) == prefix)
			{
				return nullptr;
			}
		}
		shared_ptr<IfcUnit>& unit = value_units[static_cast<int>(type)];
		if (!unit)
		{
			unit = siUnit(type, name, prefix);
		}
		return dynamic_pointer_cast<IfcNamedUnit>(unit);
	}
	shared_ptr<IfcUnit> derivedValueUnit(IfcDerivedUnitEnum::IfcDerivedUnitEnumEnum type)
	{
		if (!loaded)
		{
			return nullptr;
		}
		shared_ptr<IfcUnit>& unit = value_units[1000 + static_cast<int>(type)];
		if (!unit)
		{
			const shared_ptr<IfcSIUnit> metre = siUnit(IfcUnitEnum::ENUM_LENGTHUNIT, IfcSIUnitName::ENUM_METRE);
			if (type == IfcDerivedUnitEnum::ENUM_VOLUMETRICFLOWRATEUNIT)
			{
				unit = derivedUnit(type, { { metre, 3 }, { siUnit(IfcUnitEnum::ENUM_TIMEUNIT, IfcSIUnitName::ENUM_SECOND), -1 } });
			}
			else if (type == IfcDerivedUnitEnum::ENUM_THERMALTRANSMITTANCEUNIT)
			{
				unit = derivedUnit(type, { { siUnit(IfcUnitEnum::ENUM_POWERUNIT, IfcSIUnitName::ENUM_WATT), 1 }, { metre, -2 }, { siUnit(IfcUnitEnum::ENUM_THERMODYNAMICTEMPERATUREUNIT, IfcSIUnitName::ENUM_KELVIN), -1 } });
			}
			else
			{
				unit = derivedUnit(type, { { siUnit(IfcUnitEnum::ENUM_MASSUNIT, IfcSIUnitName::ENUM_GRAM, IfcSIPrefix::ENUM_KILO), 1 }, { metre, -3 } });
			}
		}
		return unit;
	}
	shared_ptr<IfcUnit> propertyUnit(Property::Value type)
	{
		switch (type)
		{
		case Property::AREA: return valueUnit(IfcUnitEnum::ENUM_AREAUNIT, IfcSIUnitName::ENUM_SQUARE_METRE);
		case Property::POWER: return valueUnit(IfcUnitEnum::ENUM_POWERUNIT, IfcSIUnitName::ENUM_WATT);
		case Property::FLOW: return derivedValueUnit(IfcDerivedUnitEnum::ENUM_VOLUMETRICFLOWRATEUNIT);
		case Property::U_VALUE: return derivedValueUnit(IfcDerivedUnitEnum::ENUM_THERMALTRANSMITTANCEUNIT);
		case Property::TEMPERATURE: return valueUnit(IfcUnitEnum::ENUM_THERMODYNAMICTEMPERATUREUNIT, IfcSIUnitName::ENUM_DEGREE_CELSIUS);
		case Property::LUMINOUS_FLUX: return valueUnit(IfcUnitEnum::ENUM_LUMINOUSFLUXUNIT, IfcSIUnitName::ENUM_LUMEN);
		case Property::PRESSURE: return valueUnit(IfcUnitEnum::ENUM_PRESSUREUNIT, IfcSIUnitName::ENUM_PASCAL);
		case Property::ELECTRIC_VOLTAGE: return valueUnit(IfcUnitEnum::ENUM_ELECTRICVOLTAGEUNIT, IfcSIUnitName::ENUM_VOLT);
		case Property::MASS: return valueUnit(IfcUnitEnum::ENUM_MASSUNIT, IfcSIUnitName::ENUM_GRAM, IfcSIPrefix::ENUM_KILO);
		default: return nullptr;
		}
	}

	shared_ptr<IfcOwnerHistory> ownerHistory();

	// ---- geometry
	void addSharedEntities()
	{
		origin_placement = axis3(Frame());
		z_direction = direction({ 0, 0, 1 });
		identity_operator = make<IfcCartesianTransformationOperator3D>();
		identity_operator->m_LocalOrigin = point({ 0, 0, 0 });
	}

	shared_ptr<IfcCartesianPoint> point(const Vec3& p)
	{
		shared_ptr<IfcCartesianPoint> pt = make<IfcCartesianPoint>();
		pt->m_Coordinates[0] = fileLength(p.x);
		pt->m_Coordinates[1] = fileLength(p.y);
		pt->m_Coordinates[2] = fileLength(p.z);
		return pt;
	}

	shared_ptr<IfcCartesianPoint> point2(double x, double y)
	{
		shared_ptr<IfcCartesianPoint> pt = make<IfcCartesianPoint>();
		pt->m_Coordinates[0] = fileLength(x);
		pt->m_Coordinates[1] = fileLength(y);
		return pt;
	}

	// directions are shared
	shared_ptr<IfcDirection> direction(const Vec3& d)
	{
		const std::string k = fmt("%.9f,%.9f,%.9f", d.x + 0.0, d.y + 0.0, d.z + 0.0);
		shared_ptr<IfcDirection>& dir = directions[k];
		if (!dir)
		{
			dir = make<IfcDirection>();
			dir->m_DirectionRatios[0] = roundRatio(d.x);
			dir->m_DirectionRatios[1] = roundRatio(d.y);
			dir->m_DirectionRatios[2] = roundRatio(d.z);
		}
		return dir;
	}

	shared_ptr<IfcAxis2Placement3D> axis3(const Frame& f)
	{
		checkFrame(f);
		if (isIdentityRotation(f) && length(f.o) < 1e-6 && origin_placement)
		{
			return origin_placement;
		}
		shared_ptr<IfcAxis2Placement3D> placement = make<IfcAxis2Placement3D>();
		placement->m_Location = point(f.o);
		if (!isIdentityRotation(f))
		{
			placement->m_Axis = direction(f.z);
			placement->m_RefDirection = direction(f.x);
		}
		return placement;
	}

	shared_ptr<IfcLocalPlacement> localPlacement(const shared_ptr<IfcObjectPlacement>& parent, const Frame& f)
	{
		shared_ptr<IfcLocalPlacement> placement = make<IfcLocalPlacement>();
		placement->m_PlacementRelTo = parent;
		placement->m_RelativePlacement = axis3(f);
		return placement;
	}

	shared_ptr<IfcIndexedPolyCurve> polyCurve(const Polygon& p)
	{
		shared_ptr<IfcCartesianPointList2D> points = make<IfcCartesianPointList2D>();
		for (size_t i = 0; i <= p.size(); ++i)
		{
			const Pt& pt = p[i % p.size()];		// closed: the first point is repeated at the end
			points->m_CoordList.push_back({ fileLength(pt.x), fileLength(pt.y) });
		}
		shared_ptr<IfcIndexedPolyCurve> curve = make<IfcIndexedPolyCurve>();
		curve->m_Points = points;
		return curve;
	}

	shared_ptr<IfcAxis2Placement2D> axis2(double x, double y)
	{
		shared_ptr<IfcAxis2Placement2D> placement = make<IfcAxis2Placement2D>();
		placement->m_Location = point2(x, y);
		return placement;
	}

	const Profile* find(const std::string& profile_key)
	{
		auto it = profiles.find(profile_key);
		return it != profiles.end() ? it->second.get() : nullptr;
	}

	const Profile* addProfile(const std::string& profile_key, const shared_ptr<IfcProfileDef>& ifc, double area, std::vector<Polygon> pieces)
	{
		ifc->m_ProfileType = std::make_shared<IfcProfileTypeEnum>(IfcProfileTypeEnum::ENUM_AREA);
		std::unique_ptr<Profile> profile = std::make_unique<Profile>();
		profile->key = profile_key;
		profile->ifc = ifc;
		profile->area = area;
		profile->x0 = profile->y0 = 1e30;
		profile->x1 = profile->y1 = -1e30;
		for (const Polygon& piece : pieces)
		{
			for (const Pt& p : piece)
			{
				profile->x0 = std::min(profile->x0, p.x); profile->x1 = std::max(profile->x1, p.x);
				profile->y0 = std::min(profile->y0, p.y); profile->y1 = std::max(profile->y1, p.y);
			}
		}
		profile->pieces = std::move(pieces);
		const Profile* result = profile.get();
		profiles[profile_key] = std::move(profile);
		return result;
	}

	shared_ptr<IfcGeometricRepresentationSubContext> subContext(const char* identifier, IfcGeometricProjectionEnum::IfcGeometricProjectionEnumEnum view)
	{
		shared_ptr<IfcGeometricRepresentationSubContext> sub = make<IfcGeometricRepresentationSubContext>();
		sub->m_ContextIdentifier = label(identifier);
		sub->m_ContextType = label("Model");
		sub->m_ParentContext = model_context;
		sub->m_TargetView = std::make_shared<IfcGeometricProjectionEnum>(view);
		return sub;
	}

	// ---- styles and materials
	shared_ptr<IfcSurfaceStyle> style(const std::string& name)
	{
		const auto entry = style_table.find(name);
		if (entry == style_table.end())
		{
			throw std::runtime_error("unknown style '" + name + "', addStyle() defines it");
		}
		shared_ptr<IfcSurfaceStyle>& surface_style = styles[name];
		if (!surface_style)
		{
			const Style& look = entry->second;
			const IfcReflectanceMethodEnum::IfcReflectanceMethodEnumEnum methods[] = { IfcReflectanceMethodEnum::ENUM_MATT, IfcReflectanceMethodEnum::ENUM_METAL, IfcReflectanceMethodEnum::ENUM_GLASS, IfcReflectanceMethodEnum::ENUM_PLASTIC };
			shared_ptr<IfcColourRgb> colour = make<IfcColourRgb>();
			colour->m_Red = std::make_shared<IfcNormalisedRatioMeasure>(look.red);
			colour->m_Green = std::make_shared<IfcNormalisedRatioMeasure>(look.green);
			colour->m_Blue = std::make_shared<IfcNormalisedRatioMeasure>(look.blue);
			shared_ptr<IfcSurfaceStyleRendering> rendering = make<IfcSurfaceStyleRendering>();
			rendering->m_SurfaceColour = colour;
			rendering->m_Transparency = std::make_shared<IfcNormalisedRatioMeasure>(look.transparency);
			rendering->m_SpecularColour = std::make_shared<IfcNormalisedRatioMeasure>(look.specular);
			rendering->m_SpecularHighlight = std::make_shared<IfcSpecularRoughness>(look.roughness);
			rendering->m_ReflectanceMethod = std::make_shared<IfcReflectanceMethodEnum>(methods[look.reflectance]);
			surface_style = make<IfcSurfaceStyle>();
			surface_style->m_Name = label(name);
			surface_style->m_Side = std::make_shared<IfcSurfaceSide>(IfcSurfaceSide::ENUM_BOTH);
			surface_style->m_Styles.push_back(rendering);
		}
		return surface_style;
	}

	shared_ptr<IfcMaterial> material(const std::string& name)
	{
		shared_ptr<IfcMaterial>& mat = materials[name];
		if (!mat)
		{
			const Material& info = materialInfo(name);
			mat = make<IfcMaterial>();
			mat->m_Name = label(name);
			mat->m_Category = label(info.category);
			shared_ptr<IfcPropertySingleValue> value = make<IfcPropertySingleValue>();
			value->m_Name = std::make_shared<IfcIdentifier>("MassDensity");
			value->m_NominalValue = std::make_shared<IfcMassDensityMeasure>(info.density);
			value->m_Unit = derivedValueUnit(IfcDerivedUnitEnum::ENUM_MASSDENSITYUNIT);
			shared_ptr<IfcMaterialProperties> properties = make<IfcMaterialProperties>();
			properties->m_Name = std::make_shared<IfcIdentifier>("Pset_MaterialCommon");
			properties->m_Properties.push_back(value);
			properties->m_Material = mat;
		}
		return mat;
	}

	template<typename Bar>
	void setBarDimensions(Bar& bar, const PartDef& part) const		// IfcReinforcingBar or its type object
	{
		bar.m_NominalDiameter = positive(part.diameter);
		bar.m_CrossSectionArea = std::make_shared<IfcAreaMeasure>(roundRatio(PI * part.diameter * part.diameter / 4 * 1e-6));
		bar.m_BarLength = positive(part.length);
		bar.m_BarSurface = std::make_shared<IfcReinforcingBarSurfaceEnum>(IfcReinforcingBarSurfaceEnum::ENUM_TEXTURED);
	}
	shared_ptr<IfcShapeRepresentation> representation(const PartDef& part);
	shared_ptr<IfcElement> createElement(const PartDef& part);
	PartIfc& createType(PartDef& part);
	Element addElement(const shared_ptr<IfcElement>& ifc, const Frame& world, const In& where, ClashGroup group);
	Element place(PartDef& part, const Frame& world, const In& where, const std::string& name);
	std::string nextMark(const std::string& prefix)
	{
		std::string mark;
		do
		{
			mark = prefix + std::to_string(++mark_counters[prefix]);
		} while (loaded_marks.count(mark) != 0);
		return mark;
	}

	// ---- spatial structure
	Container& container(int id, const char* what)
	{
		if (id < 0 || id >= static_cast<int>(containers.size()))
		{
			throw std::runtime_error(what);
		}
		return containers[id];
	}
	ElementData& elementData(int id)
	{
		if (id < 0 || id >= static_cast<int>(elements.size()))
		{
			throw std::runtime_error("unknown element");
		}
		return elements[id];
	}
	Container& buildingContainer(int id, const std::string& function)
	{
		Container& c = container(id >= 0 ? id : building, (function + (loaded || number_of_buildings > 1 ? ": the model does not have exactly one building" : ": setBuilding has to be called first")).c_str());
		if (!dynamic_pointer_cast<IfcBuilding>(c.ifc))
		{
			throw std::runtime_error(function + ": this is not the number of a building");
		}
		return c;
	}
	void addChild(Container& parent, const shared_ptr<IfcObjectDefinition>& child)
	{
		if (!parent.children)
		{
			parent.children = makeRoot<IfcRelAggregates>(guidOf(parent.ifc));
			parent.children->m_RelatingObject = parent.ifc;
		}
		parent.children->m_RelatedObjects.push_back(child);
	}
	void addContained(Container& structure, const shared_ptr<IfcProduct>& product)
	{
		if (!structure.contained)
		{
			structure.contained = makeRoot<IfcRelContainedInSpatialStructure>(guidOf(structure.ifc));
			structure.contained->m_RelatingStructure = structure.ifc;
		}
		structure.contained->m_RelatedElements.push_back(product);
	}

	// ---- properties
	void addProperties();
	void addSystems();
	shared_ptr<IfcPropertySingleValue> property(const std::string& name, const shared_ptr<BuildingObject>& value)
	{
		shared_ptr<IfcPropertySingleValue> p = make<IfcPropertySingleValue>();
		p->m_Name = std::make_shared<IfcIdentifier>(name);
		p->m_NominalValue = value;
		return p;
	}
	shared_ptr<BuildingObject> value(const Property& p);
	// identity: of the object that has the property sets, for the GUIDs
	std::vector<shared_ptr<IfcPropertySet> > propertySets(const std::vector<Property>& properties, const std::string& identity);
	template<typename Quantity>
	shared_ptr<Quantity> quantity(const shared_ptr<IfcElementQuantity>& set, const char* name)
	{
		shared_ptr<Quantity> q = make<Quantity>();
		q->m_Name = label(name);
		set->m_Quantities.push_back(q);
		return q;
	}
	void quantityLength(const shared_ptr<IfcElementQuantity>& set, const char* name, double mm)
	{
		quantity<IfcQuantityLength>(set, name)->m_LengthValue = std::make_shared<IfcLengthMeasure>(toFile(mm));
	}
	void quantityArea(const shared_ptr<IfcElementQuantity>& set, const char* name, double m2)
	{
		const shared_ptr<IfcQuantityArea> q = quantity<IfcQuantityArea>(set, name);
		q->m_AreaValue = std::make_shared<IfcAreaMeasure>(m2);
		q->m_Unit = valueUnit(IfcUnitEnum::ENUM_AREAUNIT, IfcSIUnitName::ENUM_SQUARE_METRE);
	}
	void quantityVolume(const shared_ptr<IfcElementQuantity>& set, const char* name, double m3)
	{
		const shared_ptr<IfcQuantityVolume> q = quantity<IfcQuantityVolume>(set, name);
		q->m_VolumeValue = std::make_shared<IfcVolumeMeasure>(m3);
		q->m_Unit = valueUnit(IfcUnitEnum::ENUM_VOLUMEUNIT, IfcSIUnitName::ENUM_CUBIC_METRE);
	}
	void quantityWeight(const shared_ptr<IfcElementQuantity>& set, const char* name, double kg)
	{
		const shared_ptr<IfcQuantityWeight> q = quantity<IfcQuantityWeight>(set, name);
		q->m_WeightValue = std::make_shared<IfcMassMeasure>(kg);
		q->m_Unit = valueUnit(IfcUnitEnum::ENUM_MASSUNIT, IfcSIUnitName::ENUM_GRAM, IfcSIPrefix::ENUM_KILO);
	}
	template<typename Objects>
	void assignSet(const shared_ptr<IfcPropertySetDefinition>& set, const Objects& objects)
	{
		shared_ptr<IfcRelDefinesByProperties> rel = makeRoot<IfcRelDefinesByProperties>(guidOf(set));
		rel->m_RelatingPropertyDefinition = set;
		rel->m_RelatedObjects.assign(objects.begin(), objects.end());
	}
};

// ---- geometry of a part: one item for each body -------------------------------------------------------------------
shared_ptr<IfcShapeRepresentation> Author::Impl::representation(const PartDef& part)
{
	shared_ptr<IfcShapeRepresentation> shape = make<IfcShapeRepresentation>();
	shape->m_ContextOfItems = body_context;
	shape->m_RepresentationIdentifier = label("Body");
	bool swept = false, tubes = false, meshes = false;
	const size_t number_of_cut_bodies = std::count_if(part.bodies.begin(), part.bodies.end(), [](const Body& body) { return !body.cuts.empty(); });
	const bool all_cut = number_of_cut_bodies == part.bodies.size();
	for (const Body& body : part.bodies)
	{
		shared_ptr<IfcGeometricRepresentationItem> item;
		switch (body.type)
		{
		case Body::EXTRUSION:
		{
			shared_ptr<IfcExtrudedAreaSolid> solid = make<IfcExtrudedAreaSolid>();
			solid->m_SweptArea = body.profile->ifc;
			solid->m_Position = axis3(body.position);
			solid->m_ExtrudedDirection = z_direction;
			solid->m_Depth = positive(body.depth);
			item = solid;
			swept = true;
			shared_ptr<IfcBooleanResult> last_cut;
			for (const Cut& cut : body.cuts)
			{
				const Vec3 normal = normalized(cut.normal);
				shared_ptr<IfcPlane> plane = make<IfcPlane>();
				plane->m_Position = axis3(frameZX(cut.point, normal, std::abs(normal.x) < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }));
				shared_ptr<IfcHalfSpaceSolid> half_space = make<IfcHalfSpaceSolid>();
				half_space->m_BaseSurface = plane;
				half_space->m_AgreementFlag = std::make_shared<IfcBoolean>(false);		// the material is on the side of the normal
				shared_ptr<IfcBooleanClippingResult> clipping = make<IfcBooleanClippingResult>();
				clipping->m_Operator = std::make_shared<IfcBooleanOperator>(IfcBooleanOperator::ENUM_DIFFERENCE);
				clipping->m_FirstOperand = dynamic_pointer_cast<IfcBooleanOperand>(item);
				clipping->m_SecondOperand = half_space;
				last_cut = clipping;
				item = clipping;
			}
			if (last_cut && !all_cut)
			{
				// a representation can't have clippings and other solids, an IfcCsgSolid is allowed next to them
				shared_ptr<IfcCsgSolid> csg = make<IfcCsgSolid>();
				csg->m_TreeRootExpression = last_cut;
				item = csg;
			}
			break;
		}
		case Body::REVOLUTION:
		{
			if (!turning_axis)
			{
				turning_axis = make<IfcAxis1Placement>();
				turning_axis->m_Location = point({ 0, 0, 0 });
				turning_axis->m_Axis = direction({ 0, 1, 0 });
			}
			shared_ptr<IfcRevolvedAreaSolid> solid = make<IfcRevolvedAreaSolid>();
			solid->m_SweptArea = body.profile->ifc;
			solid->m_Position = axis3(body.position);
			solid->m_Axis = turning_axis;
			solid->m_Angle = std::make_shared<IfcPlaneAngleMeasure>(loaded ? roundRatio(2 * PI / radian_per_unit) : 2 * PI);
			item = solid;
			swept = true;
			break;
		}
		case Body::TUBE:
		{
			shared_ptr<IfcCartesianPointList3D> points = make<IfcCartesianPointList3D>();
			for (const Vec3& p : body.path)
			{
				points->m_CoordList.push_back({ fileLength(p.x), fileLength(p.y), fileLength(p.z) });
			}
			shared_ptr<IfcIndexedPolyCurve> curve = make<IfcIndexedPolyCurve>();
			curve->m_Points = points;
			shared_ptr<IfcSweptDiskSolid> disk = make<IfcSweptDiskSolid>();
			disk->m_Directrix = curve;
			disk->m_Radius = positive(body.radius);
			if (body.innerRadius > 0)
			{
				disk->m_InnerRadius = positive(body.innerRadius);
			}
			item = disk;
			tubes = true;
			break;
		}
		case Body::MESH:
		{
			shared_ptr<IfcCartesianPointList3D> points = make<IfcCartesianPointList3D>();
			auto coarse = [&](double v) { return body.mesh->exact ? fileLength(v) : toFile(std::round(v * 10) / 10 + 0.0); };
			for (const Vec3& p : body.mesh->points)
			{
				points->m_CoordList.push_back({ coarse(p.x), coarse(p.y), coarse(p.z) });
			}
			shared_ptr<IfcTriangulatedFaceSet> faces = make<IfcTriangulatedFaceSet>();
			faces->m_Coordinates = points;
			faces->m_Closed = std::make_shared<IfcBoolean>(body.mesh->closed);
			for (const std::array<int, 3>& t : body.mesh->triangles)
			{
				faces->m_CoordIndex.push_back({ t[0] + 1, t[1] + 1, t[2] + 1 });
			}
			item = faces;
			meshes = true;
			break;
		}
		}
		shared_ptr<IfcStyledItem> styled = make<IfcStyledItem>();
		styled->m_Item = item;
		styled->m_Styles.push_back(style(body.style.empty() ? part.style : body.style));
		shape->m_Items.push_back(item);
	}
	shape->m_RepresentationType = label(all_cut ? "Clipping" : meshes ? (swept || tubes ? "SurfaceOrSolidModel" : "Tessellation") : number_of_cut_bodies > 0 ? "SolidModel" : tubes ? "AdvancedSweptSolid" : "SweptSolid");
	return shape;
}

// ---- one placed part, with the attributes that only some classes have ----------------------------------------------
shared_ptr<IfcElement> Author::Impl::createElement(const PartDef& part)
{
	const KindInfo& info = kindInfo(part.kind);
	const shared_ptr<IfcElement> element = createEntityOf<IfcElement>(info.ifcClass, info.predefinedType, "IfcElement");
	addEntity(element);
	if (const shared_ptr<IfcDoor> door = dynamic_pointer_cast<IfcDoor>(element))
	{
		door->m_OverallWidth = positive(part.width);
		door->m_OverallHeight = positive(part.height);
		door->m_OperationType = doorOperation(part, door->m_UserDefinedOperationType);
	}
	else if (const shared_ptr<IfcWindow> window = dynamic_pointer_cast<IfcWindow>(element))
	{
		window->m_OverallWidth = positive(part.width);
		window->m_OverallHeight = positive(part.height);
	}
	else if (const shared_ptr<IfcMechanicalFastener> fastener = dynamic_pointer_cast<IfcMechanicalFastener>(element))
	{
		fastener->m_NominalDiameter = positive(part.diameter);
		fastener->m_NominalLength = positive(part.length);
	}
	else if (const shared_ptr<IfcStairFlight> flight = dynamic_pointer_cast<IfcStairFlight>(element))
	{
		flight->m_NumberOfRisers = std::make_shared<IfcInteger>(part.risers);
		flight->m_NumberOfTreads = std::make_shared<IfcInteger>(part.risers - 1);
		flight->m_RiserHeight = positive(part.riser);
		flight->m_TreadLength = positive(part.tread);
	}
	else if (const shared_ptr<IfcReinforcingBar> bar = dynamic_pointer_cast<IfcReinforcingBar>(element))
	{
		bar->m_SteelGrade = label(part.material);
		setBarDimensions(*bar, part);
	}
	return element;
}

// The type object with the geometry, when it is needed for the first time
Author::Impl::PartIfc& Author::Impl::createType(PartDef& part)
{
	PartIfc& ifc = part_ifc.at(part.index);
	if (ifc.type)
	{
		return ifc;
	}
	if (part.weight == 0)
	{
		part.weight = part.volume * materialInfo(part.material).density;
	}
	ifc.map = make<IfcRepresentationMap>();
	ifc.map->m_MappingOrigin = origin_placement;
	ifc.map->m_MappedRepresentation = representation(part);
	const KindInfo& info = kindInfo(part.kind);
	ifc.type = createEntityOf<IfcTypeProduct>(info.ifcClass + "Type", info.predefinedType, "IfcTypeProduct");
	addEntity(ifc.type);
	setGuid(ifc.type, ifc.identity);
	ifc.type->m_Name = label(part.name);
	ifc.type->m_Description = std::make_shared<IfcText>(part.description);
	ifc.type->m_Tag = label(part.mark);
	ifc.type->m_RepresentationMaps.push_back(ifc.map);
	if (const shared_ptr<IfcElementType> element_type = dynamic_pointer_cast<IfcElementType>(ifc.type))
	{
		element_type->m_ElementType = label(part.name);
	}
	if (const shared_ptr<IfcDoorType> door = dynamic_pointer_cast<IfcDoorType>(ifc.type))
	{
		door->m_OperationType = doorOperation(part, door->m_UserDefinedOperationType);
	}
	else if (const shared_ptr<IfcWindowType> window = dynamic_pointer_cast<IfcWindowType>(ifc.type))
	{
		window->m_PartitioningType = std::make_shared<IfcWindowTypePartitioningEnum>(IfcWindowTypePartitioningEnum::ENUM_NOTDEFINED);
	}
	else if (const shared_ptr<IfcFurnitureType> furniture = dynamic_pointer_cast<IfcFurnitureType>(ifc.type))
	{
		furniture->m_AssemblyPlace = std::make_shared<IfcAssemblyPlaceEnum>(IfcAssemblyPlaceEnum::ENUM_FACTORY);
	}
	else if (const shared_ptr<IfcMechanicalFastenerType> fastener = dynamic_pointer_cast<IfcMechanicalFastenerType>(ifc.type))
	{
		fastener->m_NominalDiameter = positive(part.diameter);
		fastener->m_NominalLength = positive(part.length);
	}
	else if (const shared_ptr<IfcReinforcingBarType> bar = dynamic_pointer_cast<IfcReinforcingBarType>(ifc.type))
	{
		setBarDimensions(*bar, part);
	}
	return ifc;
}

// ---- author -------------------------------------------------------------------------------------------------------
Author::Author(const std::string& application, const std::string& project_name, const std::string& project_description, LengthUnit file_unit) : m(std::make_unique<Impl>())
{
	m->application = application;
	m->mm_per_unit = file_unit == LengthUnit::METRE ? 1000 : 1;
	// units: mm, m2, m3, kg, radian, W, lm, Pa, V, degree Celsius, m3/s, W/(m2 K)
	auto unit = [&](IfcUnitEnum::IfcUnitEnumEnum type, IfcSIUnitName::IfcSIUnitNameEnum name, int prefix = -1) { return m->siUnit(type, name, prefix); };
	auto derived = [&](IfcDerivedUnitEnum::IfcDerivedUnitEnumEnum type, const std::vector<std::pair<shared_ptr<IfcSIUnit>, int> >& elements) { return m->derivedUnit(type, elements); };
	shared_ptr<IfcUnitAssignment> units = m->make<IfcUnitAssignment>();
	const shared_ptr<IfcSIUnit> watt = unit(IfcUnitEnum::ENUM_POWERUNIT, IfcSIUnitName::ENUM_WATT), second = unit(IfcUnitEnum::ENUM_TIMEUNIT, IfcSIUnitName::ENUM_SECOND),
		metre = unit(IfcUnitEnum::ENUM_LENGTHUNIT, IfcSIUnitName::ENUM_METRE), kelvin = unit(IfcUnitEnum::ENUM_THERMODYNAMICTEMPERATUREUNIT, IfcSIUnitName::ENUM_KELVIN), kilogram = unit(IfcUnitEnum::ENUM_MASSUNIT, IfcSIUnitName::ENUM_GRAM, IfcSIPrefix::ENUM_KILO);
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_LENGTHUNIT, IfcSIUnitName::ENUM_METRE, file_unit == LengthUnit::METRE ? -1 : static_cast<int>(IfcSIPrefix::ENUM_MILLI)));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_AREAUNIT, IfcSIUnitName::ENUM_SQUARE_METRE));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_VOLUMEUNIT, IfcSIUnitName::ENUM_CUBIC_METRE));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_PLANEANGLEUNIT, IfcSIUnitName::ENUM_RADIAN));
	units->m_Units.push_back(kilogram);
	units->m_Units.push_back(watt);
	units->m_Units.push_back(second);
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_LUMINOUSFLUXUNIT, IfcSIUnitName::ENUM_LUMEN));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_PRESSUREUNIT, IfcSIUnitName::ENUM_PASCAL));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_ELECTRICVOLTAGEUNIT, IfcSIUnitName::ENUM_VOLT));
	units->m_Units.push_back(unit(IfcUnitEnum::ENUM_THERMODYNAMICTEMPERATUREUNIT, IfcSIUnitName::ENUM_DEGREE_CELSIUS));
	units->m_Units.push_back(derived(IfcDerivedUnitEnum::ENUM_VOLUMETRICFLOWRATEUNIT, { { metre, 3 }, { second, -1 } }));
	units->m_Units.push_back(derived(IfcDerivedUnitEnum::ENUM_THERMALTRANSMITTANCEUNIT, { { watt, 1 }, { metre, -2 }, { kelvin, -1 } }));
	units->m_Units.push_back(derived(IfcDerivedUnitEnum::ENUM_MASSDENSITYUNIT, { { kilogram, 1 }, { metre, -3 } }));

	m->addSharedEntities();
	shared_ptr<IfcGeometricRepresentationContext> context = m->make<IfcGeometricRepresentationContext>();
	m->model_context = context;
	context->m_ContextType = label("Model");
	context->m_CoordinateSpaceDimension = std::make_shared<IfcDimensionCount>(3);
	context->m_Precision = std::make_shared<IfcReal>(m->toFile(0.01));
	context->m_WorldCoordinateSystem = m->origin_placement;
	m->body_context = m->subContext("Body", IfcGeometricProjectionEnum::ENUM_MODEL_VIEW);
	m->footprint_context = m->subContext("FootPrint", IfcGeometricProjectionEnum::ENUM_PLAN_VIEW);

	m->project = m->make<IfcProject>();
	m->setGuid(m->project, project_name);
	m->project->m_Name = label(project_name);
	m->project->m_Description = std::make_shared<IfcText>(project_description);
	m->project->m_UnitsInContext = units;
	m->project->m_RepresentationContexts.push_back(context);
}

Author::Author(const std::string& application, const shared_ptr<BuildingModel>& loaded_model) : m(std::make_unique<Impl>())
{
	m->application = application;
	m->model = loaded_model;
	m->loaded = true;
	m->project = loaded_model ? loaded_model->getIfcProject() : nullptr;
	if (!m->project || !m->project->m_GlobalId || !m->project->m_UnitsInContext)
	{
		throw std::runtime_error("the model has no IfcProject with units");
	}
	m->mm_per_unit = loaded_model->getUnitConverter()->getLengthInMeterFactor() * 1000;
	m->radian_per_unit = loaded_model->getUnitConverter()->getAngleInRadiantFactor();
	int number_of_buildings = 0;
	shared_ptr<IfcBuilding> building;
	for (const auto& [tag, entity] : loaded_model->getMapIfcEntities())
	{
		if (const shared_ptr<IfcRoot> root = dynamic_pointer_cast<IfcRoot>(entity))
		{
			if (root->m_GlobalId)
			{
				m->guids.emplace(root->m_GlobalId->m_value, 0);
				m->loaded_roots.emplace(root->m_GlobalId->m_value, root);
			}
			const shared_ptr<IfcElement> element = dynamic_pointer_cast<IfcElement>(root);
			const shared_ptr<IfcTypeProduct> type = dynamic_pointer_cast<IfcTypeProduct>(root);
			if (element && element->m_Tag)
			{
				m->loaded_marks.insert(element->m_Tag->m_value);
			}
			if (type && type->m_Tag)
			{
				m->loaded_marks.insert(type->m_Tag->m_value);
			}
			if (const shared_ptr<IfcBuilding> b = dynamic_pointer_cast<IfcBuilding>(root))
			{
				building = b;
				++number_of_buildings;
			}
		}
		else if (const shared_ptr<IfcGeometricRepresentationSubContext> sub = dynamic_pointer_cast<IfcGeometricRepresentationSubContext>(entity))
		{
			if (!m->body_context && sub->m_ContextIdentifier && sub->m_ContextIdentifier->m_value == "Body" && sub->m_TargetView && sub->m_TargetView->m_enum == IfcGeometricProjectionEnum::ENUM_MODEL_VIEW)
			{
				m->body_context = sub;
			}
		}
		else if (const shared_ptr<IfcGeometricRepresentationContext> context = dynamic_pointer_cast<IfcGeometricRepresentationContext>(entity))
		{
			if (!m->model_context && context->m_ContextType && context->m_ContextType->m_value == "Model")
			{
				m->model_context = context;
			}
		}
		else if (const shared_ptr<IfcMaterial> material = dynamic_pointer_cast<IfcMaterial>(entity))
		{
			if (material->m_Name)
			{
				m->materials.emplace(material->m_Name->m_value, material);
			}
		}
	}
	if (!m->model_context)
	{
		m->model_context = loaded_model->getIfcGeometricRepresentationContext3D();
	}
	if (!m->model_context)
	{
		throw std::runtime_error("the model has no IfcGeometricRepresentationContext with 3 dimensions");
	}
	m->addSharedEntities();
	if (!m->body_context)
	{
		m->body_context = m->subContext("Body", IfcGeometricProjectionEnum::ENUM_MODEL_VIEW);
	}
	if (number_of_buildings == 1 && building->m_GlobalId)
	{
		m->building = spatial(Impl::guidOf(building));
	}
}

Author::~Author() = default;

// ---- settings -----------------------------------------------------------------------------------------------------
void Author::setOwner(const Owner& owner)
{
	m->owner = owner;
	m->has_owner = true;
}

Kind Author::addKind(const KindInfo& info)
{
	createEntityOf<IfcElement>(info.ifcClass, info.predefinedType, "IfcElement");
	createEntityOf<IfcTypeProduct>(info.ifcClass + "Type", info.predefinedType, "IfcTypeProduct");
	if (m->kinds.size() == static_cast<size_t>(Kind::NUM_KINDS))
	{
		m->kinds.emplace_back();	// Kind::NUM_KINDS itself is not a kind
	}
	m->kinds.push_back(info);
	return static_cast<Kind>(m->kinds.size() - 1);
}

void Author::addStyle(const std::string& name, const Style& style)
{
	if (m->styles.count(name) != 0)
	{
		throw std::runtime_error("style '" + name + "' is already used, it can't be changed any more");
	}
	m->style_table[name] = style;
}

void Author::addMaterial(const std::string& name, double density, const std::string& category)
{
	m->material_table[name] = { density, category };
}

void Author::useCostGroups()
{
	m->has_cost_groups = true;
}

// ---- spatial structure --------------------------------------------------------------------------------------------
void Author::setSite(const std::string& name, const Polygon& outline)
{
	const Impl::Step step(*m);
	if (m->site >= 0 || m->loaded)
	{
		throw std::runtime_error("setSite: the model already has a site");
	}
	shared_ptr<IfcSite> site = m->makeRoot<IfcSite>(name);
	site->m_Name = label(name);
	site->m_CompositionType = std::make_shared<IfcElementCompositionEnum>(IfcElementCompositionEnum::ENUM_ELEMENT);
	Impl::Container c;
	c.ifc = site;
	c.placement = m->localPlacement(nullptr, Frame());
	site->m_ObjectPlacement = c.placement;
	if (!outline.empty())
	{
		shared_ptr<IfcGeometricCurveSet> curves = m->make<IfcGeometricCurveSet>();
		curves->m_Elements.push_back(m->polyCurve(outline));
		shared_ptr<IfcShapeRepresentation> shape = m->make<IfcShapeRepresentation>();
		shape->m_ContextOfItems = m->footprint_context;
		shape->m_RepresentationIdentifier = label("FootPrint");
		shape->m_RepresentationType = label("GeometricCurveSet");
		shape->m_Items.push_back(curves);
		shared_ptr<IfcProductDefinitionShape> product_shape = m->make<IfcProductDefinitionShape>();
		product_shape->m_Representations.push_back(shape);
		site->m_Representation = product_shape;
	}
	shared_ptr<IfcRelAggregates> rel = m->makeRoot<IfcRelAggregates>(Impl::guidOf(m->project));
	rel->m_RelatingObject = m->project;
	rel->m_RelatedObjects.push_back(site);
	m->site = static_cast<int>(m->containers.size());
	m->containers.push_back(c);
}

int Author::siteContainer() const { return m->site; }

void Author::setBuilding(const std::string& name, const std::string& long_name, const std::vector<Property>& properties)
{
	if (m->number_of_buildings > 0 || m->loaded)
	{
		throw std::runtime_error("setBuilding: the model already has a building");
	}
	addBuilding(name, long_name, Frame(), properties);
}

int Author::addBuilding(const std::string& name, const std::string& long_name, const Frame& world, const std::vector<Property>& properties)
{
	const Impl::Step step(*m);
	Impl::Container& site = m->container(m->site, "a building needs a site, setSite has to be called first");
	const bool at_origin = length(world.o) < 1;
	shared_ptr<IfcBuilding> building = m->makeRoot<IfcBuilding>(at_origin ? name : name + "|" + positionKey(world.o));
	building->m_Name = label(name);
	building->m_LongName = label(long_name);
	building->m_CompositionType = std::make_shared<IfcElementCompositionEnum>(IfcElementCompositionEnum::ENUM_ELEMENT);
	Impl::Container c;
	c.ifc = building;
	c.frame = world;
	c.placement = m->localPlacement(site.placement, world);
	building->m_ObjectPlacement = c.placement;
	m->addChild(site, building);
	for (const shared_ptr<IfcPropertySet>& set : m->propertySets(properties, Impl::guidOf(building)))
	{
		m->assignSet(set, std::vector<shared_ptr<IfcObject> >{ building });
	}
	m->containers.push_back(c);
	const int id = static_cast<int>(m->containers.size()) - 1;
	m->building = ++m->number_of_buildings == 1 ? id : -1;
	return id;
}

int Author::addStorey(const std::string& name, const std::string& long_name, double elevation, int building_id)
{
	const Impl::Step step(*m);
	Impl::Container& building = m->buildingContainer(building_id, "addStorey");
	shared_ptr<IfcBuildingStorey> storey = m->makeRoot<IfcBuildingStorey>(Impl::guidOf(building.ifc) + "|" + name);
	storey->m_Name = label(name);
	storey->m_LongName = label(long_name);
	storey->m_CompositionType = std::make_shared<IfcElementCompositionEnum>(IfcElementCompositionEnum::ENUM_ELEMENT);
	storey->m_Elevation = std::make_shared<IfcLengthMeasure>(m->toFile(elevation));
	Impl::Container c;
	c.ifc = storey;
	c.frame = building.frame * frameAt(0, 0, elevation);
	c.placement = m->localPlacement(building.placement, frameAt(0, 0, elevation));
	storey->m_ObjectPlacement = c.placement;
	m->addChild(building, storey);
	m->containers.push_back(c);
	return static_cast<int>(m->containers.size()) - 1;
}

int Author::addSpace(int storey, const SpaceInfo& info, const Region& region, double z, double height)
{
	const Impl::Step step(*m);
	const shared_ptr<IfcSpatialElement> storey_ifc = m->container(storey, "addSpace: unknown storey").ifc;
	shared_ptr<IfcSpace> space = m->makeRoot<IfcSpace>(Impl::guidOf(storey_ifc) + "|" + info.number);
	space->m_Name = label(info.number);
	space->m_LongName = label(info.name);
	space->m_ObjectType = label(info.occupancy);
	space->m_CompositionType = std::make_shared<IfcElementCompositionEnum>(IfcElementCompositionEnum::ENUM_ELEMENT);
	space->m_PredefinedType = std::make_shared<IfcSpaceTypeEnum>(info.external ? IfcSpaceTypeEnum::ENUM_EXTERNAL : IfcSpaceTypeEnum::ENUM_INTERNAL);
	Impl::Container c;
	c.ifc = space;
	c.frame = m->containers[storey].frame;		// a room has the coordinate system of its storey
	c.placement = m->localPlacement(m->containers[storey].placement, Frame());
	space->m_ObjectPlacement = c.placement;
	shared_ptr<IfcExtrudedAreaSolid> solid = m->make<IfcExtrudedAreaSolid>();
	const Profile* profile = polygon(region.outline, region.voids);
	solid->m_SweptArea = profile->ifc;
	solid->m_Position = m->axis3(c.frame.inverse() * frameAt(0, 0, z));
	solid->m_ExtrudedDirection = m->z_direction;
	solid->m_Depth = m->positive(height);
	shared_ptr<IfcShapeRepresentation> shape = m->make<IfcShapeRepresentation>();
	shape->m_ContextOfItems = m->body_context;
	shape->m_RepresentationIdentifier = label("Body");
	shape->m_RepresentationType = label("SweptSolid");
	shape->m_Items.push_back(solid);
	shared_ptr<IfcProductDefinitionShape> product_shape = m->make<IfcProductDefinitionShape>();
	product_shape->m_Representations.push_back(shape);
	space->m_Representation = product_shape;

	SpaceRecord record;
	record.info = info;
	record.storey = storey;
	record.area = profile->area * 1e-6;
	record.height = height;
	record.bounds = { profile->x0, profile->y0, profile->x1, profile->y1 };
	double perimeter = 0;
	for (size_t i = 0; i < region.outline.size(); ++i)
	{
		const Pt& a = region.outline[i];
		const Pt& b = region.outline[(i + 1) % region.outline.size()];
		perimeter += std::hypot(b.x - a.x, b.y - a.y);
	}
	shared_ptr<IfcElementQuantity> quantities = m->makeRoot<IfcElementQuantity>(Impl::guidOf(space));
	quantities->m_Name = label("Qto_SpaceBaseQuantities");
	m->quantityLength(quantities, "Height", roundLength(height));
	m->quantityLength(quantities, "NetPerimeter", roundLength(perimeter));
	m->quantityArea(quantities, "NetFloorArea", std::round(record.area * 1000) / 1000);
	m->quantityVolume(quantities, "NetVolume", std::round(record.area * height) / 1000);
	const std::vector<shared_ptr<IfcObject> > user = { space };
	m->assignSet(quantities, user);
	std::vector<Property> properties = { { "Pset_SpaceCommon", "Reference", Property::IDENTIFIER, info.number }, { "Pset_SpaceCommon", "IsExternal", info.external }, { "Pset_SpaceCommon", "NetPlannedArea", Property::AREA, std::round(record.area * 100) / 100 },
		{ "Pset_SpaceCommon", "PubliclyAccessible", info.publicArea }, { "Pset_SpaceCommon", "HandicapAccessible", info.accessible }, { "Pset_SpaceOccupancyRequirements", "OccupancyType", info.occupancy } };
	if (info.persons > 0)
	{
		properties.push_back({ "Pset_SpaceOccupancyRequirements", "OccupancyNumber", Property::INTEGER, static_cast<double>(info.persons) });
		properties.push_back({ "Pset_SpaceOccupancyRequirements", "AreaPerOccupant", Property::AREA, std::round(record.area / info.persons * 10) / 10 });
	}
	for (const shared_ptr<IfcPropertySet>& set : m->propertySets(properties, Impl::guidOf(space)))
	{
		m->assignSet(set, user);
	}
	m->addChild(m->containers[storey], space);
	m->containers.push_back(c);
	const int id = static_cast<int>(m->containers.size()) - 1;
	m->space_records.emplace_back(id, record);
	return id;
}

const std::vector<std::pair<int, SpaceRecord> >& Author::spaces() const { return m->space_records; }

void Author::addZone(const std::string& name, const std::string& long_name, const std::vector<int>& spaces)
{
	const Impl::Step step(*m);
	if (spaces.empty())
	{
		return;
	}
	shared_ptr<IfcZone> zone = m->makeRoot<IfcZone>(name);
	zone->m_Name = label(name);
	zone->m_LongName = label(long_name);
	shared_ptr<IfcRelAssignsToGroup> rel = m->makeRoot<IfcRelAssignsToGroup>(Impl::guidOf(zone));
	rel->m_RelatingGroup = zone;
	for (int space : spaces)
	{
		rel->m_RelatedObjects.push_back(m->container(space, "addZone: unknown space").ifc);
	}
}

void Author::addGrid(const std::string& name, const std::vector<std::pair<std::string, double> >& x_axes, const std::vector<std::pair<std::string, double> >& y_axes, double overhang,
	const Frame& world, int building_id)
{
	const Impl::Step step(*m);
	if (x_axes.empty() || y_axes.empty())
	{
		throw std::runtime_error("addGrid: the grid needs axes in both directions");
	}
	Impl::Container& building = m->buildingContainer(building_id, "addGrid");
	if (!m->footprint_context)
	{
		m->footprint_context = m->subContext("FootPrint", IfcGeometricProjectionEnum::ENUM_PLAN_VIEW);
	}
	shared_ptr<IfcGrid> grid = m->makeRoot<IfcGrid>(building_id < 0 ? name : Impl::guidOf(building.ifc) + "|" + name);
	grid->m_Name = label(name);
	grid->m_PredefinedType = std::make_shared<IfcGridTypeEnum>(IfcGridTypeEnum::ENUM_RECTANGULAR);
	grid->m_ObjectPlacement = m->localPlacement(building.placement, building.frame.inverse() * world);
	shared_ptr<IfcGeometricCurveSet> curves = m->make<IfcGeometricCurveSet>();
	auto axis = [&](const std::string& tag, double x0, double y0, double x1, double y1)
	{
		shared_ptr<IfcPolyline> line = m->make<IfcPolyline>();
		line->m_Points.push_back(m->point2(x0, y0));
		line->m_Points.push_back(m->point2(x1, y1));
		shared_ptr<IfcGridAxis> grid_axis = m->make<IfcGridAxis>();
		grid_axis->m_AxisTag = label(tag);
		grid_axis->m_AxisCurve = line;
		grid_axis->m_SameSense = std::make_shared<IfcBoolean>(true);
		curves->m_Elements.push_back(line);
		return grid_axis;
	};
	for (const auto& a : x_axes)
	{
		grid->m_UAxes.push_back(axis(a.first, a.second, y_axes.front().second - overhang, a.second, y_axes.back().second + overhang));
	}
	for (const auto& a : y_axes)
	{
		grid->m_VAxes.push_back(axis(a.first, x_axes.front().second - overhang, a.second, x_axes.back().second + overhang, a.second));
	}
	shared_ptr<IfcShapeRepresentation> shape = m->make<IfcShapeRepresentation>();
	shape->m_ContextOfItems = m->footprint_context;
	shape->m_RepresentationIdentifier = label("FootPrint");
	shape->m_RepresentationType = label("GeometricCurveSet");
	shape->m_Items.push_back(curves);
	shared_ptr<IfcProductDefinitionShape> product_shape = m->make<IfcProductDefinitionShape>();
	product_shape->m_Representations.push_back(shape);
	grid->m_Representation = product_shape;
	m->addContained(building, grid);
}

// ---- objects of a loaded model ------------------------------------------------------------------------------------
int Author::spatial(const std::string& guid_or_name)
{
	auto matches = [&](const shared_ptr<IfcSpatialElement>& s) { return Impl::guidOf(s) == guid_or_name || (s->m_Name && s->m_Name->m_value == guid_or_name); };
	std::vector<int> found;
	for (size_t i = 0; i < m->containers.size(); ++i)
	{
		if (matches(m->containers[i].ifc))
		{
			found.push_back(static_cast<int>(i));
		}
	}
	for (const auto& [guid, root] : m->loaded_roots)
	{
		const shared_ptr<IfcSpatialElement> structure = dynamic_pointer_cast<IfcSpatialElement>(root);
		if (structure && matches(structure) && std::none_of(m->containers.begin(), m->containers.end(), [&](const Impl::Container& c) { return c.ifc == structure; }))
		{
			Impl::Container c;
			c.ifc = structure;
			c.placement = structure->m_ObjectPlacement;
			c.frame = frameOf(c.placement, m->mm_per_unit);
			m->containers.push_back(c);
			found.push_back(static_cast<int>(m->containers.size()) - 1);
		}
	}
	if (found.size() != 1)
	{
		throw std::runtime_error((found.empty() ? "the model has no storey or space '" : "the model has more than one storey or space '") + guid_or_name + "'");
	}
	return found.front();
}

Element Author::element(const std::string& guid)
{
	const auto it = m->loaded_roots.find(guid);
	const shared_ptr<IfcElement> ifc = it != m->loaded_roots.end() ? dynamic_pointer_cast<IfcElement>(it->second) : nullptr;
	if (!ifc)
	{
		throw std::runtime_error("the loaded model has no element with the GlobalId '" + guid + "'");
	}
	for (size_t i = 0; i < m->elements.size(); ++i)
	{
		if (m->elements[i].ifc == ifc)
		{
			return { static_cast<int>(i), m->elements[i].world };
		}
	}
	Impl::ElementData data;
	data.ifc = ifc;
	data.placement = ifc->m_ObjectPlacement;
	data.world = frameOf(data.placement, m->mm_per_unit);
	data.loaded = true;
	m->elements.push_back(data);
	return { static_cast<int>(m->elements.size()) - 1, data.world };
}

const Frame& Author::frame(int storey_or_space) const { return m->container(storey_or_space, "frame: unknown storey or space").frame; }

// ---- profiles -----------------------------------------------------------------------------------------------------
const Profile* Author::rectangle(double x_dim, double y_dim)
{
	const std::string k = "rectangle " + num(x_dim) + "x" + num(y_dim);
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	shared_ptr<IfcRectangleProfileDef> p = std::make_shared<IfcRectangleProfileDef>();
	p->m_XDim = m->positive(x_dim);
	p->m_YDim = m->positive(y_dim);
	m->addEntity(p);
	return m->addProfile(k, p, x_dim * y_dim, { rect(-x_dim / 2, -y_dim / 2, x_dim / 2, y_dim / 2) });
}

const Profile* Author::roundedRectangle(double x_dim, double y_dim, double radius)
{
	const std::string k = "rounded " + num(x_dim) + "x" + num(y_dim) + "r" + num(radius);
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	if (2 * radius > std::min(x_dim, y_dim))
	{
		throw std::runtime_error("roundedRectangle: the radius is too big");
	}
	shared_ptr<IfcRoundedRectangleProfileDef> p = std::make_shared<IfcRoundedRectangleProfileDef>();
	p->m_XDim = m->positive(x_dim);
	p->m_YDim = m->positive(y_dim);
	p->m_RoundingRadius = m->positive(radius);
	m->addEntity(p);
	return m->addProfile(k, p, x_dim * y_dim - (4 - PI) * radius * radius, { roundedRect(-x_dim / 2, -y_dim / 2, x_dim / 2, y_dim / 2, radius, 2) });
}

const Profile* Author::circle(double diameter)
{
	const std::string k = "circle " + num(diameter);
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	shared_ptr<IfcCircleProfileDef> p = std::make_shared<IfcCircleProfileDef>();
	p->m_Radius = m->positive(diameter / 2);
	m->addEntity(p);
	return m->addProfile(k, p, PI * diameter * diameter / 4, { regularPolygon(diameter / 2, 12) });
}

const Profile* Author::ring(double outer_diameter, double inner_diameter)
{
	const std::string k = "ring " + num(outer_diameter) + "/" + num(inner_diameter);
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	shared_ptr<IfcCircleHollowProfileDef> p = std::make_shared<IfcCircleHollowProfileDef>();
	p->m_Radius = m->positive(outer_diameter / 2);
	p->m_WallThickness = m->positive((outer_diameter - inner_diameter) / 2);
	m->addEntity(p);
	return m->addProfile(k, p, PI * (outer_diameter * outer_diameter - inner_diameter * inner_diameter) / 4, strips(regularPolygon(outer_diameter / 2, 12), { regularPolygon(inner_diameter / 2, 12) }));
}

const Profile* Author::hollow(double x_dim, double y_dim, double thickness, double radius)
{
	const std::string k = "hollow " + num(x_dim) + "x" + num(y_dim) + "x" + num(thickness) + "r" + num(radius);
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	if (2 * std::max(thickness, radius) >= std::min(x_dim, y_dim))
	{
		throw std::runtime_error("hollow: the thickness or the radius is too big");
	}
	shared_ptr<IfcRectangleHollowProfileDef> p = std::make_shared<IfcRectangleHollowProfileDef>();
	p->m_XDim = m->positive(x_dim);
	p->m_YDim = m->positive(y_dim);
	p->m_WallThickness = m->positive(thickness);
	if (radius > 0)
	{
		p->m_OuterFilletRadius = std::make_shared<IfcNonNegativeLengthMeasure>(m->toFile(radius));
		p->m_InnerFilletRadius = std::make_shared<IfcNonNegativeLengthMeasure>(m->toFile(std::max(0.0, radius - thickness)));
	}
	const double t = thickness;
	m->addEntity(p);
	return m->addProfile(k, p, x_dim * y_dim - (x_dim - 2 * t) * (y_dim - 2 * t), strips(rect(-x_dim / 2, -y_dim / 2, x_dim / 2, y_dim / 2), { rect(-x_dim / 2 + t, -y_dim / 2 + t, x_dim / 2 - t, y_dim / 2 - t) }));
}

const Profile* Author::polygon(const Polygon& outline, const std::vector<Polygon>& voids, const std::vector<Vec3>& round_voids)
{
	const Impl::Step step(*m);
	std::string k = "polygon";
	for (const Pt& p : outline)
	{
		k += " " + num(p.x) + "," + num(p.y);
	}
	for (const Polygon& v : voids)
	{
		k += " v";
		for (const Pt& p : v)
		{
			k += " " + num(p.x) + "," + num(p.y);
		}
	}
	for (const Vec3& h : round_voids)
	{
		k += " o" + key(h);
	}
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	double area = std::abs(signedArea(outline));
	if (outline.size() < 3 || area < 0.01)
	{
		throw std::runtime_error("polygon: the outline has no area");
	}
	shared_ptr<IfcArbitraryClosedProfileDef> ifc;
	std::vector<Polygon> clash_voids = voids;
	if (voids.empty() && round_voids.empty())
	{
		ifc = m->make<IfcArbitraryClosedProfileDef>();
	}
	else
	{
		shared_ptr<IfcArbitraryProfileDefWithVoids> with_voids = m->make<IfcArbitraryProfileDefWithVoids>();
		for (const Vec3& h : round_voids)
		{
			shared_ptr<IfcCircle> circle = m->make<IfcCircle>();
			circle->m_Position = m->axis2(h.x, h.y);
			circle->m_Radius = m->positive(h.z / 2);
			with_voids->m_InnerCurves.push_back(circle);
			area -= PI * h.z * h.z / 4;
			if (h.z > 60)
			{
				Polygon p = regularPolygon(h.z / 2, 12);
				for (Pt& q : p)
				{
					q = { q.x + h.x, q.y + h.y };
				}
				clash_voids.push_back(p);
			}
		}
		for (const Polygon& v : voids)
		{
			with_voids->m_InnerCurves.push_back(m->polyCurve(v));
			area -= std::abs(signedArea(v));
		}
		ifc = with_voids;
	}
	Polygon outer = outline;	// the outer curve runs counter clockwise
	if (signedArea(outer) < 0)
	{
		std::reverse(outer.begin(), outer.end());
	}
	ifc->m_OuterCurve = m->polyCurve(outer);
	std::vector<Polygon> pieces = clash_voids.empty() ? convexPieces(outer) : std::vector<Polygon>();
	if (!clash_voids.empty() || pieces.size() > 1)
	{
		pieces = strips(outer, clash_voids);
	}
	return m->addProfile(k, ifc, area, pieces);
}

const Profile* Author::section(const std::string& name)
{
	const std::string k = "section " + name;
	if (const Profile* existing = m->find(k))
	{
		return existing;
	}
	const Impl::Step step(*m);
	const SteelSection& s = steelSection(name);
	auto radius = [&](double v) { return std::make_shared<IfcNonNegativeLengthMeasure>(m->toFile(v)); };
	const double x = s.b / 2, y = s.h / 2;
	shared_ptr<IfcProfileDef> ifc;
	std::vector<Polygon> pieces;
	switch (s.kind)
	{
	case SteelSection::I_SHAPE:
	{
		shared_ptr<IfcIShapeProfileDef> p = m->make<IfcIShapeProfileDef>();
		p->m_OverallWidth = m->positive(s.b);
		p->m_OverallDepth = m->positive(s.h);
		p->m_WebThickness = m->positive(s.tw);
		p->m_FlangeThickness = m->positive(s.tf);
		p->m_FilletRadius = radius(s.r);
		ifc = p;
		pieces = { rect(-x, y - s.tf, x, y), rect(-x, -y, x, -y + s.tf), rect(-s.tw / 2, -y + s.tf, s.tw / 2, y - s.tf) };
		break;
	}
	case SteelSection::CHS:
	{
		shared_ptr<IfcCircleHollowProfileDef> p = m->make<IfcCircleHollowProfileDef>();
		p->m_Radius = m->positive(y);
		p->m_WallThickness = m->positive(s.tw);
		ifc = p;
		pieces = strips(regularPolygon(y, 12), { regularPolygon(y - s.tw, 12) });
		break;
	}
	case SteelSection::RHS:
	{
		shared_ptr<IfcRectangleHollowProfileDef> p = m->make<IfcRectangleHollowProfileDef>();
		p->m_XDim = m->positive(s.b);
		p->m_YDim = m->positive(s.h);
		p->m_WallThickness = m->positive(s.tw);
		p->m_OuterFilletRadius = radius(s.r);
		p->m_InnerFilletRadius = radius(s.tw);
		ifc = p;
		pieces = strips(rect(-x, -y, x, y), { rect(-x + s.tw, -y + s.tw, x - s.tw, y - s.tw) });
		break;
	}
	case SteelSection::ANGLE:
	{
		// the corner of the angle is at (-b/2, -h/2), the legs point to +x and +y
		shared_ptr<IfcLShapeProfileDef> p = m->make<IfcLShapeProfileDef>();
		p->m_Depth = m->positive(s.h);
		p->m_Width = m->positive(s.b);
		p->m_Thickness = m->positive(s.tw);
		p->m_FilletRadius = radius(s.r);
		ifc = p;
		pieces = { rect(-x, -y, -x + s.tw, y), rect(-x + s.tw, -y, x, -y + s.tw) };
		break;
	}
	case SteelSection::CHANNEL:
	{
		// the web is at x = -b/2, the flanges point to +x
		shared_ptr<IfcUShapeProfileDef> p = m->make<IfcUShapeProfileDef>();
		p->m_Depth = m->positive(s.h);
		p->m_FlangeWidth = m->positive(s.b);
		p->m_WebThickness = m->positive(s.tw);
		p->m_FlangeThickness = m->positive(s.tf);
		p->m_FilletRadius = radius(s.r);
		ifc = p;
		pieces = { rect(-x, -y, -x + s.tw, y), rect(-x + s.tw, y - s.tf, x, y), rect(-x + s.tw, -y, x, -y + s.tf) };
		break;
	}
	case SteelSection::FLAT:
	{
		shared_ptr<IfcRectangleProfileDef> p = m->make<IfcRectangleProfileDef>();
		p->m_XDim = m->positive(s.b);
		p->m_YDim = m->positive(s.h);
		ifc = p;
		pieces = { rect(-x, -y, x, y) };
		break;
	}
	}
	ifc->m_ProfileName = label(name);
	return m->addProfile(k, ifc, s.A, pieces);
}

// ---- bodies -------------------------------------------------------------------------------------------------------
Body Author::extrude(const Profile* profile, const Frame& position, double depth, const std::string& style) const
{
	Body body;
	body.profile = profile;
	body.position = position;
	body.depth = depth;
	body.style = style;
	return body;
}

Body Author::box(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style)
{
	return extrude(rectangle(x1 - x0, y1 - y0), frameAt((x0 + x1) / 2, (y0 + y1) / 2, z0), z1 - z0, style);
}

Body Author::cylinder(const Vec3& from, const Vec3& to, double diameter, const std::string& style)
{
	const Vec3 axis = to - from;
	const bool vertical = std::abs(axis.x) + std::abs(axis.y) < 1e-6 && axis.z > 0;
	return extrude(circle(diameter), vertical ? frameAt(from) : frameZX(from, axis, std::abs(normalized(axis).x) < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }), length(axis), style);
}

Body Author::tube(const std::vector<Vec3>& path, double radius, const std::string& style, double inner_radius) const
{
	Body body;
	body.type = Body::TUBE;
	body.path = path;
	body.radius = radius;
	body.innerRadius = inner_radius;
	body.style = style;
	return body;
}

Body Author::revolve(const Polygon& radius_height, const Vec3& origin, const std::string& style)
{
	Body body;
	body.type = Body::REVOLUTION;
	body.profile = polygon(radius_height);
	body.position = Frame{ origin, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
	body.style = style;
	return body;
}

Body Author::mesh(const Mesh& mesh, const std::string& style) const
{
	Body body;
	body.type = Body::MESH;
	body.mesh = std::make_shared<Mesh>(mesh);
	body.style = style;
	return body;
}

// ---- parts --------------------------------------------------------------------------------------------------------
PartDef* Author::part(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, const std::vector<Body>& bodies)
{
	const KindInfo& info = m->kindInfo(kind);
	auto check = [&](bool condition, const char* text)
	{
		if (!condition)
		{
			throw std::runtime_error("part '" + name + "': " + text);
		}
	};
	check(!bodies.empty(), "has no bodies");
	std::string part_key = "|" + name + "|" + description + "|" + material + "|" + style;
	double volume = 0;
	for (const Body& b : bodies)
	{
		part_key += "|" + b.style + "@";
		check(b.cuts.empty() || b.type == Body::EXTRUSION, "only extrusions can be cut");
		switch (b.type)
		{
		case Body::EXTRUSION:
			check(b.profile && b.depth > 0, "an extrusion has no profile or no depth");
			part_key += b.profile->key + "@" + key(b.position) + "*" + num(b.depth);
			for (const Cut& cut : b.cuts)
			{
				check(length(cut.normal) > 1e-9 && std::abs(dot(normalized(cut.normal), b.position.z)) > 1e-6, "a cut is parallel to the extrusion, the profile has to be changed instead");
				part_key += "cut" + key(frameZX(cut.point, cut.normal, std::abs(normalized(cut.normal).x) < 0.9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }));
			}
			volume += b.profile->area * b.depth;
			if (!b.cuts.empty())
			{
				// a cut through all sides leaves the length at the centre of gravity
				double area = 0, x = 0, y = 0;
				for (const Polygon& piece : b.profile->pieces)
				{
					for (size_t i = 0; i < piece.size(); ++i)
					{
						const Pt &p = piece[i], &q = piece[(i + 1) % piece.size()];
						const double w = (p.x * q.y - q.x * p.y) / 2;
						area += w;
						x += w * (p.x + q.x) / 3;
						y += w * (p.y + q.y) / 3;
					}
				}
				const std::pair<double, double> range = rangeAt(b, x / area, y / area);
				check(range.second > range.first, "the cuts leave nothing of an extrusion");
				volume += b.profile->area * (range.second - range.first - b.depth);
			}
			break;
		case Body::REVOLUTION:
			check(b.profile != nullptr, "a turned body has no profile");
			part_key += "turned " + b.profile->key + "@" + key(b.position);
			volume += b.profile->area * PI * (b.profile->x0 + b.profile->x1);
			break;
		case Body::TUBE:
			check(b.path.size() > 1 && b.radius > b.innerRadius, "a tube has no path or no thickness");
			part_key += "tube" + num(b.radius) + "/" + num(b.innerRadius);
			for (size_t i = 0; i < b.path.size(); ++i)
			{
				part_key += " " + key(b.path[i]);
				if (i > 0)
				{
					volume += PI * (b.radius * b.radius - b.innerRadius * b.innerRadius) * length(b.path[i] - b.path[i - 1]);
				}
			}
			break;
		case Body::MESH:
		{
			check(b.mesh && !b.mesh->triangles.empty(), "a mesh has no triangles");
			uint64_t hash = 1469598103934665603ULL;
			double six_volumes = 0;
			for (const Vec3& p : b.mesh->points)
			{
				for (double v : { p.x, p.y, p.z })
				{
					hash = (hash ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 10)))) * 1099511628211ULL;
				}
			}
			for (const std::array<int, 3>& t : b.mesh->triangles)
			{
				six_volumes += dot(b.mesh->points[t[0]], cross(b.mesh->points[t[1]], b.mesh->points[t[2]]));
			}
			part_key += fmt("mesh %zu/%zu/%llx%s", b.mesh->points.size(), b.mesh->triangles.size(), static_cast<unsigned long long>(hash), b.mesh->exact ? " exact" : "");
			volume += b.mesh->closed ? std::abs(six_volumes) / 6 : 0;
			break;
		}
		}
	}
	check(volume < 1e18, "a body is too big, or its dimensions are not numbers");
	const std::string identity = info.ifcClass + "|" + info.predefinedType + part_key;
	part_key = std::to_string(static_cast<int>(kind)) + part_key;
	auto it = m->parts.find(part_key);
	if (it != m->parts.end())
	{
		return it->second.get();
	}
	try
	{
		m->materialInfo(material);
	}
	catch (const std::runtime_error& e)
	{
		check(false, e.what());
	}
	std::unique_ptr<PartDef> def = std::make_unique<PartDef>();
	def->kind = kind;
	def->name = name;
	def->description = description;
	def->material = material;
	def->style = style;
	def->bodies = bodies;
	def->volume = volume * 1e-9;
	def->index = static_cast<int>(m->part_list.size());
	def->mark = info.markPrefix.empty() ? name : m->nextMark(info.markPrefix);
	PartDef* result = def.get();
	m->part_list.push_back(result);
	m->part_ifc.emplace_back();
	m->part_ifc.back().identity = createBase64Uuid(identity);
	m->parts[part_key] = std::move(def);
	return result;
}

PartDef* Author::member(Kind kind, const std::string& description, const std::string& section_name, double length, const std::string& grade, const std::string& style, double cut_start, double cut_end)
{
	const double half = steelSection(section_name).h / 2;
	const double extra_start = cut_start != 0 ? half * std::abs(std::tan(cut_start)) + 1 : 0;
	const double extra_end = cut_end != 0 ? half * std::abs(std::tan(cut_end)) + 1 : 0;
	Body body = extrude(section(section_name), frameAt(0, 0, -extra_start), length + extra_start + extra_end);
	if (cut_start != 0)
	{
		body.cuts.push_back({ { 0, 0, 0 }, { 0, std::sin(cut_start), -std::cos(cut_start) } });
	}
	if (cut_end != 0)
	{
		body.cuts.push_back({ { 0, 0, length }, { 0, -std::sin(cut_end), std::cos(cut_end) } });
	}
	PartDef* def = part(kind, section_name, description, grade, style, { body });
	def->length = length;
	return def;
}

PartDef* Author::plate(Kind kind, const std::string& description, const Polygon& outline, double thickness, const std::string& grade, const std::string& style, const std::vector<Vec3>& holes)
{
	const Profile* profile = polygon(outline, {}, holes);
	const double dx = profile->x1 - profile->x0, dy = profile->y1 - profile->y0;
	PartDef* def = part(kind, fmt("PL%gx%.0fx%.0f", thickness, std::min(dx, dy), std::max(dx, dy)), description, grade, style, { extrude(profile, Frame(), thickness) });
	def->length = std::max(dx, dy);
	def->width = thickness;
	return def;
}

double Author::holeDiameter(int bolt_diameter)
{
	return bolt_diameter + (bolt_diameter <= 14 ? 1 : bolt_diameter <= 24 ? 2 : 3);
}

PartDef* Author::bolt(int diameter, const std::string& grade, double grip, const std::string& style)
{
	const bool hv = grade == "10.9";
	const BoltSize size = boltSize(diameter, hv);
	// the thread stands out of the nut by at least one pitch
	const double bolt_length = std::ceil((grip + 2 * size.washer + size.nut + 0.25 * diameter) / 5) * 5;
	const Profile* washer = ring(size.washer_diameter, diameter + 1);
	PartDef* def = part(Kind::BOLT, fmt("M%dx%.0f %s%s", diameter, bolt_length, grade.c_str(), hv ? " HV" : ""), "Bolt", grade, style, {
		extrude(polygon(hexagon(size.across_flats)), frameAt(0, 0, -size.washer - size.head), size.head),
		extrude(washer, frameAt(0, 0, -size.washer), size.washer),
		extrude(circle(diameter), frameAt(0, 0, -size.washer), bolt_length),
		extrude(washer, frameAt(0, 0, grip), size.washer),
		extrude(polygon(hexagon(size.across_flats), {}, { { 0, 0, static_cast<double>(diameter) } }), frameAt(0, 0, grip + size.washer), size.nut) });
	def->diameter = diameter;
	def->length = bolt_length;
	def->clash = Clash::IN_STEEL;
	def->with({ "Pset_MechanicalFastenerBolt", "ThreadDiameter", Property::LENGTH, static_cast<double>(diameter) })
		->with({ "Pset_MechanicalFastenerBolt", "NutsCount", Property::COUNT, 1.0 })->with({ "Pset_MechanicalFastenerBolt", "WashersCount", Property::COUNT, 2.0 })
		->with({ "Pset_MechanicalFastenerBolt", "HeadShape", "HEXAGON" })->with({ "Pset_MechanicalFastenerBolt", "NutShape", "HEXAGON" })->with({ "Pset_MechanicalFastenerBolt", "WasherShape", "ROUND" })
		->with({ "Fastener", "Standard", hv ? "EN 14399-4 bolt and nut, EN 14399-6 washers, k-class K1" : "ISO 4017 bolt, ISO 4032 nut, ISO 7089 washers" })
		->with({ "Fastener", "Preloaded", hv ? "yes, to Fp,C by the combined method (EN 1090-2)" : "no" })
		->with({ "Fastener", "HoleDiameter", Property::LENGTH, holeDiameter(diameter) })->with({ "Fastener", "Grip", Property::LENGTH, grip });
	return def;
}

PartDef* Author::anchor(int diameter, const std::string& grade, double embedment, double grout, double base_plate, const std::string& style)
{
	const BoltSize size = boltSize(diameter, false);
	const double plate_size = 4 * diameter, plate_thickness = std::round(0.8 * diameter / 5) * 5;
	const double bottom = -grout - embedment;
	const double top = base_plate + size.washer + size.nut + diameter;	// the thread stands out for the lock nut
	const Profile* nut = polygon(hexagon(size.across_flats), {}, { { 0, 0, static_cast<double>(diameter) } });
	PartDef* def = part(Kind::ANCHOR, fmt("M%dx%.0f %s", diameter, top - bottom, grade.c_str()), "Anchor bolt", grade, style, {
		extrude(circle(diameter), frameAt(0, 0, bottom), top - bottom),
		extrude(polygon(rect(-plate_size / 2, -plate_size / 2, plate_size / 2, plate_size / 2), {}, { { 0, 0, diameter + 2.0 } }), frameAt(0, 0, bottom + size.nut + 10), plate_thickness),
		extrude(nut, frameAt(0, 0, bottom + 10), size.nut),
		extrude(ring(size.washer_diameter + 10, diameter + 2), frameAt(0, 0, base_plate), size.washer + 2),
		extrude(nut, frameAt(0, 0, base_plate + size.washer + 2), size.nut) });
	def->diameter = diameter;
	def->length = top - bottom;
	def->clash = Clash::IN_CONCRETE;
	def->with({ "Fastener", "Standard", "threaded rod with anchor plate, cast into the foundation" })->with({ "Fastener", "Embedment", Property::LENGTH, embedment })
		->with({ "Fastener", "AnchorPlate", fmt("%.0fx%.0fx%.0f", plate_size, plate_size, plate_thickness) });
	return def;
}

PartDef* Author::reinforcingBar(const std::string& description, double diameter, const std::vector<Vec3>& path, const std::string& grade, const std::string& style)
{
	double bar_length = 0;
	for (size_t i = 1; i < path.size(); ++i)
	{
		bar_length += length(path[i] - path[i - 1]);
	}
	PartDef* def = part(Kind::REBAR, fmt("%g mm, L = %.0f", diameter, bar_length), description, grade, style, { tube(path, diameter / 2) });
	def->diameter = diameter;
	def->length = bar_length;
	def->clash = Clash::IN_CONCRETE;
	return def;
}

// ---- placing ------------------------------------------------------------------------------------------------------
Element Author::Impl::addElement(const shared_ptr<IfcElement>& ifc, const Frame& world, const In& where, ClashGroup group)
{
	shared_ptr<IfcObjectPlacement> parent;
	Frame parent_frame;
	std::string parent_guid;
	if (where.element >= 0)
	{
		ElementData& e = elementData(where.element);
		parent = e.placement;
		parent_frame = e.world;
		parent_guid = guidOf(e.ifc);
		if (!e.children)
		{
			e.children = makeRoot<IfcRelAggregates>(parent_guid);
			e.children->m_RelatingObject = e.ifc;
		}
		e.children->m_RelatedObjects.push_back(ifc);
	}
	else
	{
		Container& c = container(where.spatial, "an element has to be placed in a storey, a space or another element");
		parent = c.placement;
		parent_frame = c.frame;
		parent_guid = guidOf(c.ifc);
		addContained(c, ifc);
	}
	const Frame local = parent_frame.inverse() * world;
	setGuid(ifc, parent_guid + "|" + ifc->m_Name->m_value + "|" + positionKey(local.o));
	ElementData data;
	data.ifc = ifc;
	data.world = world;
	data.group = group;
	data.placement = localPlacement(parent, local);
	ifc->m_ObjectPlacement = data.placement;
	elements.push_back(data);
	return { static_cast<int>(elements.size()) - 1, world };
}

Element Author::place(PartDef* part, const Frame& world, In where, const std::string& name)
{
	if (!part)
	{
		throw std::runtime_error("place: the part is missing");
	}
	try
	{
		return m->place(*part, world, where, name);
	}
	catch (const std::runtime_error& e)
	{
		throw std::runtime_error("part '" + part->name + "' at " + key(world.o) + ": " + e.what());
	}
}

Element Author::Impl::place(PartDef& part, const Frame& world, const In& where, const std::string& name)
{
	const Step step(*this);
	checkFrame(world);
	Impl::PartIfc& ifc = createType(part);
	shared_ptr<IfcElement> element = createElement(part);
	element->m_Name = label(name.empty() ? part.name : name);
	element->m_ObjectType = label(part.name);
	element->m_Tag = std::make_shared<IfcIdentifier>(part.mark);
	shared_ptr<IfcMappedItem> mapped = make<IfcMappedItem>();
	mapped->m_MappingSource = ifc.map;
	mapped->m_MappingTarget = identity_operator;
	shared_ptr<IfcShapeRepresentation> shape = make<IfcShapeRepresentation>();
	shape->m_ContextOfItems = body_context;
	shape->m_RepresentationIdentifier = label("Body");
	shape->m_RepresentationType = label("MappedRepresentation");
	shape->m_Items.push_back(mapped);
	shared_ptr<IfcProductDefinitionShape> product_shape = make<IfcProductDefinitionShape>();
	product_shape->m_Representations.push_back(shape);
	element->m_Representation = product_shape;

	ifc.occurrences.push_back(element);
	++part.count;
	const Element result = addElement(element, world, where, kindInfo(part.kind).clash);
	elements[result.id].definition = part.index;
	return result;
}

// Groups with the same values have the same mark and share their property sets
static std::string groupKey(const std::string& name, const std::string& description, Kind kind, const std::vector<Property>& properties)
{
	std::string k = name + "|" + description + "|" + std::to_string(static_cast<int>(kind));
	for (const Property& p : properties)
	{
		k += "|" + p.set + "." + p.name + "=" + p.text + num(p.number);
	}
	return k;
}

Element Author::group(Kind kind, const std::string& name, const std::string& description, const Frame& world, In where, const std::vector<Property>& properties)
{
	const Impl::Step step(*m);
	PartDef def;
	def.kind = kind;
	def.name = name;
	def.description = description;
	Impl::GroupUsers& users = m->groups[groupKey(name, description, kind, properties)];
	if (users.occurrences.empty())
	{
		users.name = name;
		users.description = description;
		users.kind = kind;
		users.properties = properties;
		users.mark = m->nextMark(m->kindInfo(kind).markPrefix);
	}
	shared_ptr<IfcElement> element = m->createElement(def);
	element->m_Name = label(name);
	element->m_Description = std::make_shared<IfcText>(description);
	element->m_ObjectType = label(name);
	element->m_Tag = std::make_shared<IfcIdentifier>(users.mark);
	users.occurrences.push_back(element);
	return m->addElement(element, world, where, m->kindInfo(kind).clash);
}

Element Author::assembly(const std::string& mark_prefix, const std::string& type, const std::string& name, const Frame& world, In where, const std::vector<Property>& properties)
{
	const Impl::Step step(*m);
	Impl::GroupUsers& users = m->groups["assembly " + groupKey(mark_prefix, name, Kind::ASSEMBLY, properties)];
	if (users.occurrences.empty())
	{
		users.name = name;
		users.description = name;
		users.kind = Kind::ASSEMBLY;
		users.properties = properties;
		users.mark = m->nextMark(mark_prefix);
	}
	shared_ptr<IfcElementAssembly> element = m->make<IfcElementAssembly>();
	element->m_AssemblyPlace = std::make_shared<IfcAssemblyPlaceEnum>(IfcAssemblyPlaceEnum::ENUM_FACTORY);
	element->m_PredefinedType = std::make_shared<IfcElementAssemblyTypeEnum>(IfcElementAssemblyTypeEnum::ENUM_USERDEFINED);
	element->m_Name = label(name);
	element->m_ObjectType = label(type);
	element->m_Tag = std::make_shared<IfcIdentifier>(users.mark);
	users.occurrences.push_back(element);
	return m->addElement(element, world, where, ClashGroup::STRUCTURE);
}

Element Author::place(const Assembly& assembly, const Frame& world, In where)
{
	const Impl::Step step(*m);
	if (assembly.parts.empty() || std::any_of(assembly.parts.begin(), assembly.parts.end(), [](const Assembly::Part& p) { return !p.part; }))
	{
		throw std::runtime_error("assembly '" + assembly.name + "': has no parts, or a part is missing");
	}
	// what makes two assemblies equal
	std::string k = "assembly " + groupKey(assembly.markPrefix, assembly.name, Kind::ASSEMBLY, assembly.properties);
	double weight = 0;
	for (const Assembly::Part& p : assembly.parts)
	{
		m->createType(*p.part);		// calculates the weight
		weight += p.part->weight;
		k += "|" + m->part_ifc[p.part->index].identity + "@" + key(p.frame);
	}
	Impl::GroupUsers& users = m->groups[k];
	if (users.occurrences.empty())
	{
		users.name = assembly.name;
		users.description = assembly.name;
		users.kind = Kind::ASSEMBLY;
		users.main_part = assembly.parts.front().part->name;
		users.weight = weight;
		users.properties = { { "Fabrication", "Name", assembly.name }, { "Fabrication", "MainPart", users.main_part }, { "Fabrication", "Weight", Property::MASS, std::round(weight * 10) / 10 } };
		users.properties.insert(users.properties.end(), assembly.properties.begin(), assembly.properties.end());
		users.mark = m->nextMark(assembly.markPrefix);
		m->assembly_list.push_back(&users);
	}
	shared_ptr<IfcElementAssembly> element = m->make<IfcElementAssembly>();
	element->m_AssemblyPlace = std::make_shared<IfcAssemblyPlaceEnum>(IfcAssemblyPlaceEnum::ENUM_FACTORY);
	element->m_PredefinedType = std::make_shared<IfcElementAssemblyTypeEnum>(IfcElementAssemblyTypeEnum::ENUM_USERDEFINED);
	element->m_Name = label(assembly.name);
	element->m_ObjectType = label(assembly.name);
	element->m_Tag = std::make_shared<IfcIdentifier>(users.mark);
	users.occurrences.push_back(element);
	const Element result = m->addElement(element, world, where, ClashGroup::STRUCTURE);
	element->m_Name = label(assembly.name + " " + users.mark);		// after the GUID was made from the name: the mark changes if other assemblies are added
	std::vector<Element> placed;
	for (const Assembly::Part& p : assembly.parts)
	{
		placed.push_back(place(p.part, world * p.frame, result, p.name));
	}
	for (const Assembly::Joint& joint : assembly.joints)
	{
		connectWith(placed.at(joint.a), placed.at(joint.b), std::vector<Element>{ placed.at(joint.fastener) }, joint.name, joint.type);
	}
	return result;
}

void Author::connectWith(const Element& a, const Element& b, const Element& fastener, const std::string& connection)
{
	connectWith(a, b, std::vector<Element>{ fastener }, connection);
}

void Author::connectWith(const Element& a, const Element& b, const std::vector<Element>& fasteners, const std::string& connection, const std::string& type)
{
	const Impl::Step step(*m);
	if (fasteners.empty())
	{
		throw std::runtime_error("connection '" + connection + "': has no fasteners");
	}
	shared_ptr<IfcRelConnectsWithRealizingElements> rel = m->makeRoot<IfcRelConnectsWithRealizingElements>(Impl::guidOf(m->elementData(fasteners.front().id).ifc));
	rel->m_Name = label(connection);
	rel->m_ConnectionType = label(type);
	rel->m_RelatingElement = m->elementData(a.id).ifc;
	rel->m_RelatedElement = m->elementData(b.id).ifc;
	for (const Element& fastener : fasteners)
	{
		rel->m_RealizingElements.push_back(m->elementData(fastener.id).ifc);
	}
}

Element Author::opening(const Element& host, const Frame& world, const Profile* profile, double depth)
{
	const Impl::Step step(*m);
	Impl::ElementData& h = m->elementData(host.id);
	const Frame local = h.world.inverse() * world;
	shared_ptr<IfcOpeningElement> opening = m->makeRoot<IfcOpeningElement>(Impl::guidOf(h.ifc) + "|" + positionKey(local.o));
	opening->m_Name = label("Opening");
	opening->m_PredefinedType = std::make_shared<IfcOpeningElementTypeEnum>(IfcOpeningElementTypeEnum::ENUM_OPENING);
	shared_ptr<IfcLocalPlacement> placement = m->localPlacement(h.placement, local);
	opening->m_ObjectPlacement = placement;
	shared_ptr<IfcExtrudedAreaSolid> solid = m->make<IfcExtrudedAreaSolid>();
	solid->m_SweptArea = profile->ifc;
	solid->m_ExtrudedDirection = m->z_direction;
	solid->m_Depth = m->positive(depth);
	shared_ptr<IfcShapeRepresentation> shape = m->make<IfcShapeRepresentation>();
	shape->m_ContextOfItems = m->body_context;
	shape->m_RepresentationIdentifier = label("Body");
	shape->m_RepresentationType = label("SweptSolid");
	shape->m_Items.push_back(solid);
	shared_ptr<IfcProductDefinitionShape> product_shape = m->make<IfcProductDefinitionShape>();
	product_shape->m_Representations.push_back(shape);
	opening->m_Representation = product_shape;
	shared_ptr<IfcRelVoidsElement> voids = m->makeRoot<IfcRelVoidsElement>(Impl::guidOf(opening));
	voids->m_RelatingBuildingElement = h.ifc;
	voids->m_RelatedOpeningElement = opening;
	Impl::ElementData data;
	data.ifc = opening;
	data.placement = placement;
	data.world = world;
	m->elements.push_back(data);
	return { static_cast<int>(m->elements.size()) - 1, world };
}

Element Author::opening(const Element& host, const Frame& world, double dx, double dy, double dz)
{
	return opening(host, world.at(dx / 2, dy / 2, 0), rectangle(dx, dy), dz);
}

void Author::fill(const Element& opening, const Element& door_or_window)
{
	const Impl::Step step(*m);
	const shared_ptr<IfcOpeningElement> opening_ifc = dynamic_pointer_cast<IfcOpeningElement>(m->elementData(opening.id).ifc);
	if (!opening_ifc)
	{
		throw std::runtime_error("fill: the first element is not an opening");
	}
	const shared_ptr<IfcElement> filling = m->elementData(door_or_window.id).ifc;
	shared_ptr<IfcRelFillsElement> fills = m->makeRoot<IfcRelFillsElement>(Impl::guidOf(filling));
	fills->m_RelatingOpeningElement = opening_ifc;
	fills->m_RelatedBuildingElement = filling;
}

void Author::addProperties(const Element& element, const std::vector<Property>& properties)
{
	const Impl::Step step(*m);
	Impl::ElementData& e = m->elementData(element.id);
	std::set<std::string> names = e.own_sets;		// an object can't have two property sets with the same name
	if (e.definition >= 0)
	{
		const PartDef& part = *m->part_list[e.definition];
		names.insert("Component");
		names.insert(m->kindInfo(part.kind).propertySet);
		for (const Property& p : part.properties)
		{
			names.insert(p.set);
		}
	}
	for (const weak_ptr<IfcRelDefinesByProperties>& reference : e.ifc->m_IsDefinedBy_inverse)
	{
		const shared_ptr<IfcRelDefinesByProperties> rel = reference.lock();
		const shared_ptr<IfcPropertySetDefinition> set = rel ? dynamic_pointer_cast<IfcPropertySetDefinition>(rel->m_RelatingPropertyDefinition) : nullptr;
		if (set && set->m_Name)
		{
			names.insert(set->m_Name->m_value);
		}
	}
	for (const Property& p : properties)
	{
		if (names.count(p.set) != 0)
		{
			throw std::runtime_error("the element '" + (e.ifc->m_Name ? e.ifc->m_Name->m_value : "") + "' already has a property set " + p.set);
		}
		e.own_sets.insert(p.set);
	}
	for (const shared_ptr<IfcPropertySet>& set : m->propertySets(properties, Impl::guidOf(e.ifc)))
	{
		m->assignSet(set, std::vector<shared_ptr<IfcObjectDefinition> >{ e.ifc });
	}
}

// ---- building services --------------------------------------------------------------------------------------------
int Author::addSystem(Flow flow, const std::string& name, const std::string& long_name)
{
	Impl::SystemData s;
	s.flow = flow;
	s.ifc = m->makeRoot<IfcDistributionSystem>(name);
	s.ifc->m_Name = label(name);
	s.ifc->m_LongName = label(long_name);
	s.ifc->m_ObjectType = label(flowInfo(flow).name);
	s.ifc->m_PredefinedType = std::make_shared<IfcDistributionSystemEnum>(flowInfo(flow).system);
	m->systems.push_back(s);
	return static_cast<int>(m->systems.size()) - 1;
}

void Author::assign(int system, const Element& element)
{
	Impl::SystemData& s = m->systems.at(system);
	if (s.ids.insert(element.id).second)
	{
		s.members.push_back(m->elements[element.id].ifc);
	}
}

void Author::connect(int system, const Element& from, const Element& to, const Vec3& point)
{
	const Impl::Step step(*m);
	const FlowInfo& info = flowInfo(m->systems.at(system).flow);
	auto port = [&](const Element& element, IfcFlowDirectionEnum::IfcFlowDirectionEnumEnum direction)
	{
		Impl::ElementData& e = m->elementData(element.id);
		const Vec3 local = e.world.inverse().point(point);
		shared_ptr<IfcDistributionPort> p = m->makeRoot<IfcDistributionPort>(Impl::guidOf(e.ifc) + "|" + (direction == IfcFlowDirectionEnum::ENUM_SOURCE ? "Outlet" : "Inlet") + "|" + positionKey(local));
		p->m_Name = label(direction == IfcFlowDirectionEnum::ENUM_SOURCE ? "Outlet" : "Inlet");
		p->m_FlowDirection = std::make_shared<IfcFlowDirectionEnum>(direction);
		p->m_PredefinedType = std::make_shared<IfcDistributionPortTypeEnum>(info.port);
		p->m_SystemType = std::make_shared<IfcDistributionSystemEnum>(info.system);
		p->m_ObjectPlacement = m->localPlacement(e.placement, frameAt(local));
		if (!e.ports)
		{
			e.ports = m->makeRoot<IfcRelNests>(Impl::guidOf(e.ifc));
			e.ports->m_RelatingObject = e.ifc;
		}
		e.ports->m_RelatedObjects.push_back(p);
		++m->num_ports;
		return p;
	};
	shared_ptr<IfcRelConnectsPorts> rel = m->make<IfcRelConnectsPorts>();
	rel->m_RelatingPort = port(from, IfcFlowDirectionEnum::ENUM_SOURCE);
	rel->m_RelatedPort = port(to, IfcFlowDirectionEnum::ENUM_SINK);
	m->setGuid(rel, Impl::guidOf(rel->m_RelatingPort));
	assign(system, from);
	assign(system, to);
}

void Author::Impl::addSystems()
{
	for (SystemData& s : systems)
	{
		if (s.members.empty())
		{
			continue;
		}
		shared_ptr<IfcRelAssignsToGroup> rel = makeRoot<IfcRelAssignsToGroup>(guidOf(s.ifc));
		rel->m_RelatingGroup = s.ifc;
		rel->m_RelatedObjects = s.members;
		if (building >= 0)
		{
			shared_ptr<IfcRelServicesBuildings> services = makeRoot<IfcRelServicesBuildings>(guidOf(s.ifc));
			services->m_RelatingSystem = s.ifc;
			services->m_RelatedBuildings.push_back(containers[building].ifc);
		}
	}
}

// ---- IFC entities -------------------------------------------------------------------------------------------------
shared_ptr<IfcProject> Author::ifcProject() const { return m->project; }
shared_ptr<IfcSpatialElement> Author::ifc(int storey_or_space) const { return m->container(storey_or_space, "ifc: unknown storey or space").ifc; }
shared_ptr<IfcElement> Author::ifc(const Element& element) const { return m->elementData(element.id).ifc; }
shared_ptr<IfcTypeProduct> Author::ifc(PartDef* part)
{
	const Impl::Step step(*m);
	return m->createType(*part).type;
}
shared_ptr<IfcDistributionSystem> Author::ifcSystem(int system) const { return m->systems.at(system).ifc; }
void Author::add(const shared_ptr<BuildingEntity>& entity) { m->addEntity(entity); }

// ---- clash check --------------------------------------------------------------------------------------------------
size_t Author::checkClashes(std::ostream& log, double tolerance, size_t max_listed)
{
	// The geometry is created from the IFC entities, in the same way as by a program that reads the file. This needs the inverse attributes for the openings. finish() creates all of them again
	for (const shared_ptr<BuildingEntity>& entity : m->entities)
	{
		if (entity->classID() == IFCRELVOIDSELEMENT || entity->classID() == IFCRELFILLSELEMENT || entity->classID() == IFCRELAGGREGATES)
		{
			entity->unlinkFromInverseCounterparts();
			entity->setInverseCounterparts(entity);
		}
	}
	const shared_ptr<GeometrySettings> settings = std::make_shared<GeometrySettings>();
	settings->setKeepMappedItemTransforms(true);
	settings->setHandleStyledItems(false);
	ClashCheck::setCircleTolerance(*settings, tolerance / 1000 / 2);
	GeometryConverter converter(std::make_shared<BuildingModel>(), settings);
	std::mutex log_mutex;
	converter.setMessageCallBack([&](const shared_ptr<StatusCallback::Message>& message)
	{
		if (message->m_message_type == StatusCallback::MESSAGE_TYPE_WARNING || message->m_message_type == StatusCallback::MESSAGE_TYPE_ERROR)
		{
			const std::lock_guard<std::mutex> lock(log_mutex);
			log << message->m_message_text << std::endl;
		}
	});
	const shared_ptr<RepresentationConverter>& representation_converter = converter.getRepresentationConverter();
	shared_ptr<UnitConverter> units = m->loaded ? m->model->getUnitConverter() : std::make_shared<UnitConverter>();
	if (!m->loaded)
	{
		units->setLengthInMeterFactor(m->mm_per_unit / 1000);
		units->setAngleUnit(UnitConverter::RADIANT);
	}
	representation_converter->setUnitConverter(units);

	struct Checked
	{
		const PartDef* part;
		bool isConcrete;
		bool isSteelSection;
		bool isOutside;
	};
	std::vector<Checked> elements;
	std::vector<shared_ptr<IfcProduct> > products;
	for (const Impl::ElementData& element : m->elements)
	{
		const PartDef* part = element.definition >= 0 ? m->part_list[element.definition] : nullptr;
		if (part && part->clash != Clash::NONE)
		{
			const std::string &category = m->materialInfo(part->material).category, &ifc_class = m->kindInfo(part->kind).ifcClass;
			const bool is_section = ifc_class == "IfcBeam" || ifc_class == "IfcColumn" || ifc_class == "IfcMember";
			elements.push_back({ part, category == "concrete", category == "steel" && is_section, element.group == ClashGroup::OUTSIDE });
			products.push_back(element.ifc);
		}
	}
	auto isInside = [](const Checked& a, const Checked& b) { return (a.part->clash == Clash::IN_CONCRETE && b.isConcrete) || (a.part->clash == Clash::IN_STEEL && b.isSteelSection); };
	ParallelProgress progress(converter, "geometry", 0, 1, representation_converter->findSharedItems(products));
	representation_converter->convertSharedItems(progress);
	std::vector<shared_ptr<ProductShapeData> > shapes(products.size());
	parallelFor(products.size(), 64, [&](size_t i)
	{
		shapes[i] = std::make_shared<ProductShapeData>();
		shapes[i]->m_ifc_object_definition = products[i];
		converter.convertIfcProductShape(shapes[i]);
	});

	const ClashCheck::Result result = ClashCheck::compute(shapes, tolerance / 1000, [&](size_t a, size_t b)
	{
		return !(elements[a].isOutside && elements[b].isOutside) && !isInside(elements[a], elements[b]) && !isInside(elements[b], elements[a]);
	});

	// the same pair of parts clashes on every storey: list each kind of clash once
	std::map<std::string, std::pair<size_t, std::string> > kinds;
	auto text = [&](size_t element) { return fastDynamicPointerCast<IfcElement>(products[element])->m_Name->m_value + " [" + elements[element].part->mark + "]"; };
	for (const ClashCheck::Clash& clash : result.clashes)
	{
		auto& kind = kinds[text(clash.first) + " / " + text(clash.second)];
		if (kind.first++ == 0)
		{
			kind.second = fmt("depth %.1f mm at x = %.0f, y = %.0f, z = %.0f", clash.depth * 1000, clash.position.x * 1000, clash.position.y * 1000, clash.position.z * 1000);
		}
	}
	log << "Clash check: " << elements.size() - result.numWithoutBody << " elements, " << result.numPairs << " pairs close to each other, " << result.clashes.size() << " clashes of " << kinds.size() << " kinds" << std::endl;
	if (result.numWithoutBody > 0)
	{
		log << "  " << result.numWithoutBody << " elements have no closed body, they are not checked" << std::endl;
	}
	size_t listed = 0;
	for (const auto& k : kinds)
	{
		if (listed++ >= max_listed)
		{
			log << "  ..." << std::endl;
			break;
		}
		log << "  " << k.second.first << " x  " << k.first << "  (" << k.second.second << ")" << std::endl;
	}
	return result.clashes.size();
}

// ---- property sets, quantities, types, materials: one relationship for all parts that are equal --------------------
shared_ptr<BuildingObject> Author::Impl::value(const Property& p)
{
	switch (p.type)
	{
	case Property::TEXT: return std::make_shared<IfcText>(p.text);
	case Property::IDENTIFIER: return std::make_shared<IfcIdentifier>(p.text);
	case Property::BOOL: return std::make_shared<IfcBoolean>(p.number != 0);
	case Property::INTEGER: return std::make_shared<IfcInteger>(static_cast<int>(p.number));
	case Property::REAL: return std::make_shared<IfcReal>(p.number);
	case Property::LENGTH: return positive(p.number);
	case Property::AREA: return std::make_shared<IfcAreaMeasure>(p.number);
	case Property::POWER: return std::make_shared<IfcPowerMeasure>(p.number);
	case Property::FLOW: return std::make_shared<IfcVolumetricFlowRateMeasure>(p.number);
	case Property::U_VALUE: return std::make_shared<IfcThermalTransmittanceMeasure>(p.number);
	case Property::TEMPERATURE: return std::make_shared<IfcThermodynamicTemperatureMeasure>(p.number);
	case Property::LUMINOUS_FLUX: return std::make_shared<IfcLuminousFluxMeasure>(p.number);
	case Property::RATIO: return std::make_shared<IfcPositiveRatioMeasure>(p.number);
	case Property::PRESSURE: return std::make_shared<IfcPressureMeasure>(p.number);
	case Property::ELECTRIC_VOLTAGE: return std::make_shared<IfcElectricVoltageMeasure>(p.number);
	case Property::COUNT: return std::make_shared<IfcCountMeasure>(static_cast<int>(p.number));
	case Property::MASS: return std::make_shared<IfcMassMeasure>(p.number);
	default: return label(p.text);
	}
}

std::vector<shared_ptr<IfcPropertySet> > Author::Impl::propertySets(const std::vector<Property>& properties, const std::string& identity)
{
	std::vector<shared_ptr<IfcPropertySet> > sets;
	for (const Property& p : properties)
	{
		auto it = std::find_if(sets.begin(), sets.end(), [&](const shared_ptr<IfcPropertySet>& s) { return s->m_Name->m_value == p.set; });
		if (it == sets.end())
		{
			sets.push_back(makeRoot<IfcPropertySet>(identity + "|" + p.set));
			sets.back()->m_Name = label(p.set);
			it = sets.end() - 1;
		}
		shared_ptr<IfcPropertySingleValue> single = property(p.name, value(p));
		single->m_Unit = propertyUnit(p.type);
		(*it)->m_HasProperties.push_back(single);
	}
	return sets;
}

// The common property set of a kind, then the own properties of the part. An own property replaces the one of the kind
static void addCommonProperties(std::vector<Property>& properties, const KindInfo& info, const std::string& mark, const std::vector<Property>& own_properties)
{
	std::vector<Property> common;
	if (!info.propertySet.empty())
	{
		common.push_back({ info.propertySet, "Reference", Property::IDENTIFIER, mark });
		if (info.flags & (KindInfo::LOAD_BEARING | KindInfo::NOT_LOAD_BEARING))
		{
			common.push_back({ info.propertySet, "LoadBearing", (info.flags & KindInfo::LOAD_BEARING) != 0 });
		}
		if (info.flags & (KindInfo::EXTERNAL | KindInfo::INTERNAL))
		{
			common.push_back({ info.propertySet, "IsExternal", (info.flags & KindInfo::EXTERNAL) != 0 });
		}
	}
	for (const Property& p : common)
	{
		if (std::none_of(own_properties.begin(), own_properties.end(), [&](const Property& own) { return own.set == p.set && own.name == p.name; }))
		{
			properties.push_back(p);
		}
	}
	properties.insert(properties.end(), own_properties.begin(), own_properties.end());
}

void Author::Impl::addProperties()
{
	std::map<std::string, std::vector<shared_ptr<IfcDefinitionSelect> > > material_users;
	for (PartDef* part : part_list)
	{
		PartIfc& ifc = part_ifc[part->index];
		if (ifc.occurrences.empty())
		{
			continue;
		}
		const KindInfo& info = kindInfo(part->kind);
		const std::string type_guid = guidOf(ifc.type);
		shared_ptr<IfcRelDefinesByType> by_type = makeRoot<IfcRelDefinesByType>(type_guid);
		by_type->m_RelatingType = ifc.type;
		by_type->m_RelatedObjects = ifc.occurrences;
		cost_groups[info.costGroup].push_back(ifc.type);

		std::vector<Property> properties;
		addCommonProperties(properties, info, part->mark, part->properties);
		properties.push_back({ "Component", "Mark", part->mark });
		properties.push_back({ "Component", "Description", part->description });
		properties.push_back({ "Component", "Material", part->material });
		if (part->weight > 0)
		{
			properties.push_back({ "Component", "Weight", Property::MASS, std::round(part->weight * 100) / 100 });
		}
		properties.push_back({ "Component", "NumberInModel", Property::INTEGER, static_cast<double>(part->count) });
		for (const shared_ptr<IfcPropertySet>& set : propertySets(properties, type_guid))
		{
			assignSet(set, ifc.occurrences);
		}

		const std::string& qto = info.quantities;
		if (!qto.empty())
		{
			shared_ptr<IfcElementQuantity> q = makeRoot<IfcElementQuantity>(type_guid);
			q->m_Name = label(qto);
			const double kg = std::round(part->weight * 100) / 100, m3 = std::round(part->volume * 1e6) / 1e6;
			const bool door = qto == "Qto_DoorBaseQuantities" || qto == "Qto_WindowBaseQuantities", covering = qto == "Qto_CoveringBaseQuantities", plate = qto == "Qto_PlateBaseQuantities", bar = qto == "Qto_ReinforcingElementBaseQuantities";
			if (door)
			{
				quantityLength(q, "Width", roundLength(part->width));
				quantityLength(q, "Height", roundLength(part->height));
				quantityArea(q, "Area", std::round(part->width * part->height * 1e-6 * 1000) / 1000);
			}
			else
			{
				if (part->length > 0 && !covering && !plate)
				{
					quantityLength(q, "Length", roundLength(part->length));
				}
				if (part->width > 0 && (covering || plate))
				{
					quantityLength(q, "Width", roundLength(part->width));
					quantityArea(q, "NetArea", std::round(part->volume * 1e9 / part->width * 1e-3) / 1000);
				}
				if (m3 > 0 && !covering && !bar && qto.find("Segment") == std::string::npos && qto != "Qto_RailingBaseQuantities")
				{
					quantityVolume(q, "NetVolume", m3);
				}
				if (kg > 0 && !covering && qto != "Qto_RailingBaseQuantities" && qto != "Qto_StairFlightBaseQuantities")
				{
					quantityWeight(q, bar ? "Weight" : qto.find("Segment") != std::string::npos ? "GrossWeight" : "NetWeight", kg);
				}
			}
			if (!q->m_Quantities.empty())
			{
				assignSet(q, ifc.occurrences);
			}
			else
			{
				throw std::runtime_error("part '" + part->name + "': no values for " + qto + ", set its length, width or height");
			}
		}

		// material: layers, constituents, or a single one
		if (!part->layers.empty() || !part->constituents.empty())
		{
			shared_ptr<IfcRelAssociatesMaterial> rel = makeRoot<IfcRelAssociatesMaterial>(type_guid);
			if (!part->layers.empty())
			{
				shared_ptr<IfcMaterialLayerSet> set = make<IfcMaterialLayerSet>();
				set->m_LayerSetName = label(part->name);
				for (const Layer& l : part->layers)
				{
					shared_ptr<IfcMaterialLayer> layer = make<IfcMaterialLayer>();
					layer->m_Material = material(l.material);
					layer->m_LayerThickness = std::make_shared<IfcNonNegativeLengthMeasure>(toFile(l.thickness));
					layer->m_Name = label(l.name.empty() ? l.material : l.name);
					set->m_MaterialLayers.push_back(layer);
				}
				rel->m_RelatingMaterial = set;
			}
			else
			{
				shared_ptr<IfcMaterialConstituentSet> set = make<IfcMaterialConstituentSet>();
				set->m_Name = label(part->name);
				for (const auto& c : part->constituents)
				{
					shared_ptr<IfcMaterialConstituent> constituent = make<IfcMaterialConstituent>();
					constituent->m_Name = label(c.first);
					constituent->m_Material = material(c.second);
					set->m_MaterialConstituents.push_back(constituent);
				}
				rel->m_RelatingMaterial = set;
			}
			rel->m_RelatedObjects.push_back(ifc.type);
			rel->m_RelatedObjects.insert(rel->m_RelatedObjects.end(), ifc.occurrences.begin(), ifc.occurrences.end());
		}
		else
		{
			auto& users = material_users[part->material];
			users.push_back(ifc.type);
			users.insert(users.end(), ifc.occurrences.begin(), ifc.occurrences.end());
		}
	}
	for (const auto& [name, users] : material_users)
	{
		shared_ptr<IfcRelAssociatesMaterial> rel = makeRoot<IfcRelAssociatesMaterial>(name);
		rel->m_RelatingMaterial = material(name);
		rel->m_RelatedObjects = users;
	}

	for (auto& [k, users] : groups)
	{
		const KindInfo& info = kindInfo(users.kind);
		std::vector<Property> properties;
		if (users.kind == Kind::ASSEMBLY)
		{
			properties.push_back({ "Fabrication", "AssemblyMark", users.mark });
		}
		addCommonProperties(properties, info, users.mark, users.properties);
		std::vector<shared_ptr<IfcObjectDefinition> >& list = cost_groups[info.costGroup];
		list.insert(list.end(), users.occurrences.begin(), users.occurrences.end());
		properties.push_back({ "Component", "Description", users.description });
		properties.push_back({ "Component", "NumberInModel", Property::INTEGER, static_cast<double>(users.occurrences.size()) });
		for (const shared_ptr<IfcPropertySet>& set : propertySets(properties, k))
		{
			assignSet(set, users.occurrences);
		}
	}

	if (!has_cost_groups)
	{
		return;
	}
	shared_ptr<IfcClassification> classification = make<IfcClassification>();
	classification->m_Source = label("DIN Deutsches Institut fuer Normung e.V.");
	classification->m_Edition = label("2018-12");
	classification->m_Name = label("DIN 276");
	classification->m_Description = std::make_shared<IfcText>("Building costs, cost groups");
	for (const auto& [number, users] : cost_groups)
	{
		if (number == 0)
		{
			continue;	// kinds without a cost group
		}
		shared_ptr<IfcClassificationReference> reference = make<IfcClassificationReference>();
		reference->m_Identification = std::make_shared<IfcIdentifier>(std::to_string(number));
		reference->m_Name = label(costGroupName(number));
		reference->m_ReferencedSource = classification;
		shared_ptr<IfcRelAssociatesClassification> rel = makeRoot<IfcRelAssociatesClassification>("DIN 276|" + std::to_string(number));
		rel->m_Name = label("DIN 276");
		rel->m_RelatingClassification = reference;
		rel->m_RelatedObjects.assign(users.begin(), users.end());
	}
}

// ---- result -------------------------------------------------------------------------------------------------------
AuthorStatistics Author::statistics() const
{
	AuthorStatistics stats;
	stats.entities = m->entities.size();
	stats.spaces = m->space_records.size();
	stats.ports = m->num_ports;
	stats.assemblyDefinitions = m->assembly_list.size();
	for (const Impl::GroupUsers* assembly : m->assembly_list)
	{
		stats.assemblies += assembly->occurrences.size();
	}
	std::map<std::string, size_t> by_class;
	for (const Impl::ElementData& e : m->elements)
	{
		if (e.loaded)
		{
			continue;
		}
		++by_class[e.ifc->getStepClassName()];
		++stats.products;
	}
	for (const auto& [name, number] : by_class)
	{
		stats.byClass.push_back({ name, number });
	}
	std::sort(stats.byClass.begin(), stats.byClass.end(), [](const ProductCount& a, const ProductCount& b) { return a.number > b.number; });
	for (const PartDef* part : m->part_list)
	{
		stats.partDefinitions += part->count > 0;
		if (part->count > 0 && m->kindInfo(part->kind).clash == ClashGroup::STRUCTURE)
		{
			MaterialAmount& amount = stats.structure[m->materialInfo(part->material).category];
			amount.volume += part->volume * part->count;
			amount.weight += part->weight * part->count;
		}
	}
	return stats;
}

int Author::countOf(Kind kind) const
{
	int n = 0;
	for (const PartDef* part : m->part_list)
	{
		n += part->kind == kind ? part->count : 0;
	}
	return n;
}

double Author::weightOf(Kind kind) const
{
	double w = 0;
	for (const PartDef* part : m->part_list)
	{
		w += part->kind == kind ? part->weight * part->count : 0;
	}
	return w;
}

void Author::writeQuantities(const std::string& path) const
{
	std::ofstream file(path, std::ios::binary);
	file << (m->has_cost_groups ? "Cost group DIN 276;Cost group;" : "") << "Mark;Name;Description;Material;Number;Volume each [m3];Weight each [kg];Weight total [kg]\n";
	std::vector<const PartDef*> list(m->part_list.begin(), m->part_list.end());
	if (m->has_cost_groups)
	{
		std::stable_sort(list.begin(), list.end(), [&](const PartDef* a, const PartDef* b) { return m->kindInfo(a->kind).costGroup < m->kindInfo(b->kind).costGroup; });
	}
	for (const PartDef* part : list)
	{
		if (part->count > 0)
		{
			if (m->has_cost_groups)
			{
				const int group = m->kindInfo(part->kind).costGroup;
				file << group << ";" << costGroupName(group) << ";";
			}
			file << part->mark << ";" << part->name << ";" << part->description << ";" << part->material << ";" << part->count << ";"
				<< fmt("%.4f;%.2f;%.1f", part->volume, part->weight, part->weight * part->count) << "\n";
		}
	}
}

void Author::writePartList(const std::string& path) const
{
	std::ofstream file(path, std::ios::binary);
	file << "Mark;Name;Description;Material;Number;Length [mm];Weight each [kg];Weight total [kg]\n";
	file << "Assemblies\n";
	for (const Impl::GroupUsers* a : m->assembly_list)
	{
		file << a->mark << ";" << a->main_part << ";" << a->name << ";;" << a->occurrences.size() << ";;" << fmt("%.1f;%.1f", a->weight, a->weight * a->occurrences.size()) << "\n";
	}
	file << "Parts\n";
	for (const PartDef* part : m->part_list)
	{
		if (part->count > 0)
		{
			file << part->mark << ";" << part->name << ";" << part->description << ";" << part->material << ";" << part->count << ";" << fmt("%.0f;%.2f;%.1f", part->length, part->weight, part->weight * part->count) << "\n";
		}
	}
}

shared_ptr<BuildingModel> Author::finish()
{
	if (m->finished)
	{
		return m->model;
	}
	if (m->incomplete)
	{
		throw std::runtime_error("the model is not complete, because an earlier function call has failed");
	}
	const Impl::Step step(*m);
	m->addProperties();
	m->addSystems();
	const shared_ptr<IfcOwnerHistory> owner_history = m->has_owner ? m->ownerHistory() : nullptr;

	std::unordered_set<std::string> used_guids;
	for (const auto& loaded_root : m->loaded_roots)
	{
		used_guids.insert(loaded_root.first);
	}
	size_t number = 0;
	for (const shared_ptr<BuildingEntity>& entity : m->entities)
	{
		if (const shared_ptr<IfcRoot> root = dynamic_pointer_cast<IfcRoot>(entity))
		{
			if (!root->m_GlobalId)
			{
				m->setGuid(root, "added by the application " + std::to_string(++number));
			}
			if (!used_guids.insert(Impl::guidOf(root)).second)
			{
				throw std::runtime_error(std::string("the GlobalId of an ") + root->getStepClassName() + " is used twice: " + Impl::guidOf(root));
			}
			if (!root->m_OwnerHistory)
			{
				root->m_OwnerHistory = owner_history;
			}
		}
	}

	if (!m->model)
	{
		m->model = std::make_shared<BuildingModel>();
	}
	for (const shared_ptr<BuildingEntity>& entity : m->entities)
	{
		m->model->insertEntity(entity);
	}
	if (!m->loaded)
	{
		m->model->updateCache();
	}
	m->model->resolveInverseAttributes();
	m->finished = true;
	return m->model;
}

shared_ptr<IfcOwnerHistory> Author::Impl::ownerHistory()
{
	shared_ptr<IfcOrganization> organization = make<IfcOrganization>();
	organization->m_Name = label(owner.organization);
	shared_ptr<IfcPerson> person = make<IfcPerson>();
	person->m_FamilyName = label(owner.person);
	shared_ptr<IfcPersonAndOrganization> person_and_organization = make<IfcPersonAndOrganization>();
	person_and_organization->m_ThePerson = person;
	person_and_organization->m_TheOrganization = organization;
	shared_ptr<IfcApplication> owning_application = make<IfcApplication>();
	owning_application->m_ApplicationDeveloper = organization;
	owning_application->m_Version = label(owner.version);
	owning_application->m_ApplicationFullName = label(application);
	owning_application->m_ApplicationIdentifier = std::make_shared<IfcIdentifier>(owner.applicationId.empty() ? application : owner.applicationId);
	shared_ptr<IfcOwnerHistory> owner_history = make<IfcOwnerHistory>();
	owner_history->m_OwningUser = person_and_organization;
	owner_history->m_OwningApplication = owning_application;
	owner_history->m_CreationDate = std::make_shared<IfcTimeStamp>(owner.date != 0 ? owner.date : static_cast<int>(std::time(nullptr)));
	return owner_history;
}

bool Author::write(const std::string& path, std::ostream& log)
{
	const shared_ptr<BuildingModel> model = finish();
	const size_t name_begin = path.find_last_of("/\\");
	model->initFileHeader(name_begin == std::string::npos ? path : path.substr(name_begin + 1), m->application);
	std::ofstream file(path, std::ios::binary);
	WriterSTEP writer;
	if (!m->loaded)
	{
		writer.m_writeNumberPrecision = 10;
	}
	writer.setMessageCallBack([&](const shared_ptr<StatusCallback::Message>& message) { if (!message->m_message_text.empty()) { log << message->m_message_text << std::endl; } });
	writer.writeModelToStream(file, model);
	file.close();
	return static_cast<bool>(file);
}

}
