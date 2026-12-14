#include <ctime>
#include <fstream>
#include <iostream>

#include <ifcpp/model/BuildingGuid.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/writer/WriterSTEP.h>

#include <IfcApplication.h>
#include <IfcArbitraryClosedProfileDef.h>
#include <IfcAreaMeasure.h>
#include <IfcAxis2Placement3D.h>
#include <IfcBoolean.h>
#include <IfcBoundingBox.h>
#include <IfcBuilding.h>
#include <IfcBuildingStorey.h>
#include <IfcCartesianPoint.h>
#include <IfcClosedShell.h>
#include <IfcDimensionCount.h>
#include <IfcDirection.h>
#include <IfcExtrudedAreaSolid.h>
#include <IfcFace.h>
#include <IfcFacetedBrep.h>
#include <IfcFaceOuterBound.h>
#include <IfcGeometricRepresentationContext.h>
#include <IfcGloballyUniqueId.h>
#include <IfcIdentifier.h>
#include <IfcLabel.h>
#include <IfcLocalPlacement.h>
#include <IfcOpeningElement.h>
#include <IfcOrganization.h>
#include <IfcOwnerHistory.h>
#include <IfcPerson.h>
#include <IfcPersonAndOrganization.h>
#include <IfcPolyline.h>
#include <IfcPolyLoop.h>
#include <IfcPositiveLengthMeasure.h>
#include <IfcProductDefinitionShape.h>
#include <IfcProfileTypeEnum.h>
#include <IfcProject.h>
#include <IfcPropertySet.h>
#include <IfcPropertySingleValue.h>
#include <IfcReal.h>
#include <IfcRelAggregates.h>
#include <IfcRelContainedInSpatialStructure.h>
#include <IfcRelDefinesByProperties.h>
#include <IfcRelVoidsElement.h>
#include <IfcShapeRepresentation.h>
#include <IfcSite.h>
#include <IfcSIUnit.h>
#include <IfcSIUnitName.h>
#include <IfcText.h>
#include <IfcTimeStamp.h>
#include <IfcUnitAssignment.h>
#include <IfcUnitEnum.h>
#include <IfcWall.h>

using namespace IFC4X3;
using NewEntities = std::vector<shared_ptr<BuildingEntity> >;

// Creates an entity, and adds it to the entities that will be inserted into the model
template<typename T>
shared_ptr<T> createEntity(NewEntities& vec_new_entities)
{
	shared_ptr<T> entity = std::make_shared<T>();
	vec_new_entities.push_back(entity);
	return entity;
}

shared_ptr<IfcDirection> createIfcDirection(double x, double y, double z, NewEntities& vec_new_entities)
{
	shared_ptr<IfcDirection> direction = createEntity<IfcDirection>(vec_new_entities);
	direction->m_DirectionRatios[0] = x;
	direction->m_DirectionRatios[1] = y;
	direction->m_DirectionRatios[2] = z;
	return direction;
}

// The z coordinate is not set, so that IFCCARTESIANPOINT is written with 2 coordinates instead of 3
shared_ptr<IfcCartesianPoint> createIfcCartesianPoint(double x, double y, NewEntities& vec_new_entities)
{
	shared_ptr<IfcCartesianPoint> pt = createEntity<IfcCartesianPoint>(vec_new_entities);
	pt->m_Coordinates[0] = x;
	pt->m_Coordinates[1] = y;
	return pt;
}

shared_ptr<IfcCartesianPoint> createIfcCartesianPoint(double x, double y, double z, NewEntities& vec_new_entities)
{
	shared_ptr<IfcCartesianPoint> pt = createIfcCartesianPoint(x, y, vec_new_entities);
	pt->m_Coordinates[2] = z;
	return pt;
}

// Coordinate system at the given location, its axes are parallel to the axes of the parent coordinate system
shared_ptr<IfcAxis2Placement3D> createIfcAxis2Placement3D(double x, double y, double z, NewEntities& vec_new_entities)
{
	shared_ptr<IfcAxis2Placement3D> placement = createEntity<IfcAxis2Placement3D>(vec_new_entities);
	placement->m_Location = createIfcCartesianPoint(x, y, z, vec_new_entities);
	placement->m_Axis = createIfcDirection(0, 0, 1, vec_new_entities);			// z axis
	placement->m_RefDirection = createIfcDirection(1, 0, 0, vec_new_entities);	// x axis
	return placement;
}

shared_ptr<IfcLocalPlacement> createIfcLocalPlacement(const shared_ptr<IfcLocalPlacement>& parent, double x, double y, double z, NewEntities& vec_new_entities)
{
	shared_ptr<IfcLocalPlacement> placement = createEntity<IfcLocalPlacement>(vec_new_entities);
	placement->m_PlacementRelTo = parent;
	placement->m_RelativePlacement = createIfcAxis2Placement3D(x, y, z, vec_new_entities);
	return placement;
}

shared_ptr<IfcFace> createIfcFace(const std::vector<shared_ptr<IfcCartesianPoint> >& points, NewEntities& vec_new_entities)
{
	shared_ptr<IfcPolyLoop> poly_loop = createEntity<IfcPolyLoop>(vec_new_entities);
	poly_loop->m_Polygon = points;

	// a face needs a face bound and an orientation
	shared_ptr<IfcFaceOuterBound> face_bound = createEntity<IfcFaceOuterBound>(vec_new_entities);
	face_bound->m_Bound = poly_loop;
	face_bound->m_Orientation = std::make_shared<IfcBoolean>(true);

	shared_ptr<IfcFace> face = createEntity<IfcFace>(vec_new_entities);
	face->m_Bounds.push_back(face_bound);
	return face;
}

// Box as faceted brep, its edges are parallel to the axes of the coordinate system
shared_ptr<IfcFacetedBrep> createIfcFacetedBrep(double x0, double y0, double z0, double x1, double y1, double z1, NewEntities& vec_new_entities)
{
	//       7----------------6
	//      /|                |
	//     / 4----------------5
	//    / /                /
	//   3 /                / <- 2 (hidden)
	//   |/                /
	//   0----------------1

	// we need 8 points to define a box
	shared_ptr<IfcCartesianPoint> point0 = createIfcCartesianPoint(x0, y0, z0, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point1 = createIfcCartesianPoint(x1, y0, z0, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point2 = createIfcCartesianPoint(x1, y1, z0, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point3 = createIfcCartesianPoint(x0, y1, z0, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point4 = createIfcCartesianPoint(x0, y0, z1, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point5 = createIfcCartesianPoint(x1, y0, z1, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point6 = createIfcCartesianPoint(x1, y1, z1, vec_new_entities);
	shared_ptr<IfcCartesianPoint> point7 = createIfcCartesianPoint(x0, y1, z1, vec_new_entities);

	// The outer bound is a closed shell, that consists of several faces. Seen from outside, the points of each face are counter clockwise
	shared_ptr<IfcClosedShell> closed_shell = createEntity<IfcClosedShell>(vec_new_entities);
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point0, point3, point2, point1 }, vec_new_entities));
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point4, point5, point6, point7 }, vec_new_entities));
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point0, point1, point5, point4 }, vec_new_entities));
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point1, point2, point6, point5 }, vec_new_entities));
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point2, point3, point7, point6 }, vec_new_entities));
	closed_shell->m_CfsFaces.push_back(createIfcFace({ point3, point0, point4, point7 }, vec_new_entities));

	shared_ptr<IfcFacetedBrep> faceted_brep = createEntity<IfcFacetedBrep>(vec_new_entities);
	faceted_brep->m_Outer = closed_shell;
	return faceted_brep;
}

// Rectangle in the xy plane, that is extruded in z direction
shared_ptr<IfcExtrudedAreaSolid> createIfcExtrudedAreaSolid(double length, double thickness, double z0, double z1, NewEntities& vec_new_entities)
{
	// these four points define the 2d polyline that is going to be extruded in z direction. The polyline is closed, so it ends with the first point
	shared_ptr<IfcPolyline> poly_line = createEntity<IfcPolyline>(vec_new_entities);
	poly_line->m_Points.push_back(createIfcCartesianPoint(0, 0, vec_new_entities));
	poly_line->m_Points.push_back(createIfcCartesianPoint(length, 0, vec_new_entities));
	poly_line->m_Points.push_back(createIfcCartesianPoint(length, thickness, vec_new_entities));
	poly_line->m_Points.push_back(createIfcCartesianPoint(0, thickness, vec_new_entities));
	poly_line->m_Points.push_back(poly_line->m_Points.front());

	// swept area as closed profile. It is mandatory to always define an IfcProfileTypeEnum
	shared_ptr<IfcArbitraryClosedProfileDef> swept_area = createEntity<IfcArbitraryClosedProfileDef>(vec_new_entities);
	swept_area->m_ProfileType = std::make_shared<IfcProfileTypeEnum>(IfcProfileTypeEnum::ENUM_AREA);
	swept_area->m_OuterCurve = poly_line;

	shared_ptr<IfcExtrudedAreaSolid> extruded_solid = createEntity<IfcExtrudedAreaSolid>(vec_new_entities);
	extruded_solid->m_SweptArea = swept_area;
	extruded_solid->m_Position = createIfcAxis2Placement3D(0, 0, z0, vec_new_entities);		// position of the solid
	extruded_solid->m_ExtrudedDirection = createIfcDirection(0, 0, 1, vec_new_entities);
	extruded_solid->m_Depth = std::make_shared<IfcPositiveLengthMeasure>(z1 - z0);				// length of extrusion
	return extruded_solid;
}

shared_ptr<IfcShapeRepresentation> createIfcShapeRepresentation(const char* identifier, const char* type, const shared_ptr<IfcRepresentationItem>& item, NewEntities& vec_new_entities)
{
	shared_ptr<IfcShapeRepresentation> shape_representation = createEntity<IfcShapeRepresentation>(vec_new_entities);
	shape_representation->m_RepresentationIdentifier = std::make_shared<IfcLabel>(identifier);
	shape_representation->m_RepresentationType = std::make_shared<IfcLabel>(type);
	shape_representation->m_Items.push_back(item);
	return shape_representation;
}

void addPropertySet(const shared_ptr<IfcObjectDefinition>& object, double footprint_area, NewEntities& vec_new_entities)
{
	shared_ptr<IfcPropertySet> property_set = createEntity<IfcPropertySet>(vec_new_entities);
	property_set->m_Name = std::make_shared<IfcLabel>("MyCompany_Wall");   // the prefix Pset_ is reserved for the property sets that are defined in the IFC standard
	property_set->m_Description = std::make_shared<IfcText>("Property set of my company for walls");

	shared_ptr<IfcPropertySingleValue> prop1 = createEntity<IfcPropertySingleValue>(vec_new_entities);
	prop1->m_Name = std::make_shared<IfcIdentifier>("WallIdentifier");
	prop1->m_NominalValue = std::make_shared<IfcIdentifier>("W1");
	property_set->m_HasProperties.push_back(prop1);

	shared_ptr<IfcPropertySingleValue> prop2 = createEntity<IfcPropertySingleValue>(vec_new_entities);
	prop2->m_Name = std::make_shared<IfcIdentifier>("Footprint area");
	prop2->m_NominalValue = std::make_shared<IfcAreaMeasure>(footprint_area);
	property_set->m_HasProperties.push_back(prop2);

	// relation object to connect the property set to the object
	shared_ptr<IfcRelDefinesByProperties> rel_defines = createEntity<IfcRelDefinesByProperties>(vec_new_entities);
	rel_defines->m_RelatedObjects.push_back(object);
	rel_defines->m_RelatingPropertyDefinition = property_set;
}

// relation object to connect for example a building storey to its building
void connectWithParent(const shared_ptr<IfcObjectDefinition>& child, const shared_ptr<IfcObjectDefinition>& parent, NewEntities& vec_new_entities)
{
	shared_ptr<IfcRelAggregates> rel_aggregates = createEntity<IfcRelAggregates>(vec_new_entities);
	rel_aggregates->m_RelatingObject = parent;
	rel_aggregates->m_RelatedObjects.push_back(child);
}

shared_ptr<IfcOwnerHistory> createIfcOwnerHistory(NewEntities& vec_new_entities)
{
	shared_ptr<IfcPerson> person = createEntity<IfcPerson>(vec_new_entities);
	person->m_Identification = std::make_shared<IfcIdentifier>("MyID");
	person->m_FamilyName = std::make_shared<IfcLabel>("MyFamilyName");
	person->m_GivenName = std::make_shared<IfcLabel>("MyGivenName");

	shared_ptr<IfcOrganization> organization = createEntity<IfcOrganization>(vec_new_entities);
	organization->m_Identification = std::make_shared<IfcIdentifier>("MyOrganization");
	organization->m_Name = std::make_shared<IfcLabel>("My organizations name");
	organization->m_Description = std::make_shared<IfcText>("My organizations description");

	shared_ptr<IfcPersonAndOrganization> person_and_organization = createEntity<IfcPersonAndOrganization>(vec_new_entities);
	person_and_organization->m_ThePerson = person;
	person_and_organization->m_TheOrganization = organization;

	shared_ptr<IfcApplication> application = createEntity<IfcApplication>(vec_new_entities);
	application->m_ApplicationDeveloper = organization;
	application->m_Version = std::make_shared<IfcLabel>("1.0");
	application->m_ApplicationFullName = std::make_shared<IfcLabel>("CreateIfcWallAndWriteFile");
	application->m_ApplicationIdentifier = std::make_shared<IfcIdentifier>("CreateIfcWallAndWriteFile");

	shared_ptr<IfcOwnerHistory> owner_history = createEntity<IfcOwnerHistory>(vec_new_entities);
	owner_history->m_OwningUser = person_and_organization;
	owner_history->m_OwningApplication = application;
	owner_history->m_CreationDate = std::make_shared<IfcTimeStamp>(static_cast<int>(std::time(nullptr)));
	return owner_history;
}

shared_ptr<IfcUnitAssignment> createIfcUnitAssignment(NewEntities& vec_new_entities)
{
	shared_ptr<IfcSIUnit> length_unit = createEntity<IfcSIUnit>(vec_new_entities);
	length_unit->m_UnitType = std::make_shared<IfcUnitEnum>(IfcUnitEnum::ENUM_LENGTHUNIT);
	length_unit->m_Name = std::make_shared<IfcSIUnitName>(IfcSIUnitName::ENUM_METRE);

	shared_ptr<IfcSIUnit> area_unit = createEntity<IfcSIUnit>(vec_new_entities);
	area_unit->m_UnitType = std::make_shared<IfcUnitEnum>(IfcUnitEnum::ENUM_AREAUNIT);
	area_unit->m_Name = std::make_shared<IfcSIUnitName>(IfcSIUnitName::ENUM_SQUARE_METRE);

	shared_ptr<IfcSIUnit> angle_unit = createEntity<IfcSIUnit>(vec_new_entities);
	angle_unit->m_UnitType = std::make_shared<IfcUnitEnum>(IfcUnitEnum::ENUM_PLANEANGLEUNIT);
	angle_unit->m_Name = std::make_shared<IfcSIUnitName>(IfcSIUnitName::ENUM_RADIAN);

	shared_ptr<IfcUnitAssignment> unit_assignment = createEntity<IfcUnitAssignment>(vec_new_entities);
	unit_assignment->m_Units.push_back(length_unit);
	unit_assignment->m_Units.push_back(area_unit);
	unit_assignment->m_Units.push_back(angle_unit);
	return unit_assignment;
}

enum class GeometryType { EXTRUDED_SOLID, BREP };

void createWallExample(const shared_ptr<BuildingModel>& ifc_model, bool add_property_set, bool add_window_opening, GeometryType geometry_type)
{
	NewEntities vec_new_entities;

	// units and coordinate system of the model
	shared_ptr<IfcGeometricRepresentationContext> geom_context = createEntity<IfcGeometricRepresentationContext>(vec_new_entities);
	geom_context->m_ContextType = std::make_shared<IfcLabel>("Model");
	geom_context->m_CoordinateSpaceDimension = std::make_shared<IfcDimensionCount>(3);
	geom_context->m_Precision = std::make_shared<IfcReal>(1.000E-5);
	geom_context->m_WorldCoordinateSystem = createIfcAxis2Placement3D(0, 0, 0, vec_new_entities);

	// building structure
	shared_ptr<IfcProject> ifc_project = createEntity<IfcProject>(vec_new_entities);
	ifc_project->m_Name = std::make_shared<IfcLabel>("Project");
	ifc_project->m_UnitsInContext = createIfcUnitAssignment(vec_new_entities);
	ifc_project->m_RepresentationContexts.push_back(geom_context);
	ifc_model->setIfcProject(ifc_project);

	shared_ptr<IfcSite> ifc_site = createEntity<IfcSite>(vec_new_entities);
	ifc_site->m_ObjectPlacement = createIfcLocalPlacement(nullptr, 0, 0, 0, vec_new_entities);
	connectWithParent(ifc_site, ifc_project, vec_new_entities);

	shared_ptr<IfcBuilding> ifc_building = createEntity<IfcBuilding>(vec_new_entities);
	shared_ptr<IfcLocalPlacement> building_placement = createIfcLocalPlacement(dynamic_pointer_cast<IfcLocalPlacement>(ifc_site->m_ObjectPlacement), 2.7, 0, 0, vec_new_entities);
	ifc_building->m_ObjectPlacement = building_placement;
	connectWithParent(ifc_building, ifc_site, vec_new_entities);

	shared_ptr<IfcBuildingStorey> ifc_building_storey = createEntity<IfcBuildingStorey>(vec_new_entities);
	ifc_building_storey->m_ObjectPlacement = building_placement;
	connectWithParent(ifc_building_storey, ifc_building, vec_new_entities);

	// wall, its placement is relative to the building
	shared_ptr<IfcWall> wall = createEntity<IfcWall>(vec_new_entities);
	wall->m_Name = std::make_shared<IfcLabel>("Hello Wall");
	wall->m_Description = std::make_shared<IfcText>("Wall example");
	shared_ptr<IfcLocalPlacement> wall_placement = createIfcLocalPlacement(building_placement, 0.1, 3.0, 0, vec_new_entities);
	wall->m_ObjectPlacement = wall_placement;

	// relation object to connect the wall to the building storey
	shared_ptr<IfcRelContainedInSpatialStructure> rel_contained = createEntity<IfcRelContainedInSpatialStructure>(vec_new_entities);
	rel_contained->m_RelatingStructure = ifc_building_storey;
	rel_contained->m_RelatedElements.push_back(wall);

	// geometry of the wall
	const double lower_level = 0.2;
	const double upper_level = 3.5;
	const double wall_length = 5.0;
	const double wall_thickness = 0.25;
	if (add_property_set)
	{
		addPropertySet(wall, wall_length * wall_thickness, vec_new_entities);
	}

	shared_ptr<IfcProductDefinitionShape> wall_shape = createEntity<IfcProductDefinitionShape>(vec_new_entities);
	wall->m_Representation = wall_shape;
	if (geometry_type == GeometryType::EXTRUDED_SOLID)
	{
		shared_ptr<IfcExtrudedAreaSolid> extruded_solid = createIfcExtrudedAreaSolid(wall_length, wall_thickness, lower_level, upper_level, vec_new_entities);
		wall_shape->m_Representations.push_back(createIfcShapeRepresentation("Body", "SweptSolid", extruded_solid, vec_new_entities));
	}
	else
	{
		shared_ptr<IfcFacetedBrep> faceted_brep = createIfcFacetedBrep(0, 0, lower_level, wall_length, wall_thickness, upper_level, vec_new_entities);
		wall_shape->m_Representations.push_back(createIfcShapeRepresentation("Body", "Brep", faceted_brep, vec_new_entities));

		// additional representation with the bounding box
		shared_ptr<IfcBoundingBox> bbox = createEntity<IfcBoundingBox>(vec_new_entities);
		bbox->m_Corner = createIfcCartesianPoint(0, 0, lower_level, vec_new_entities);
		bbox->m_XDim = std::make_shared<IfcPositiveLengthMeasure>(wall_length);
		bbox->m_YDim = std::make_shared<IfcPositiveLengthMeasure>(wall_thickness);
		bbox->m_ZDim = std::make_shared<IfcPositiveLengthMeasure>(upper_level - lower_level);
		wall_shape->m_Representations.push_back(createIfcShapeRepresentation("Box", "BoundingBox", bbox, vec_new_entities));
	}

	if (add_window_opening)
	{
		// the opening element has the same structure as the wall. Its placement is relative to the wall
		shared_ptr<IfcOpeningElement> opening = createEntity<IfcOpeningElement>(vec_new_entities);
		opening->m_ObjectPlacement = createIfcLocalPlacement(wall_placement, 0, 0, 0, vec_new_entities);

		shared_ptr<IfcFacetedBrep> opening_brep = createIfcFacetedBrep(0.3, 0, lower_level + 1.5, wall_length * 0.5, wall_thickness, upper_level - 0.3, vec_new_entities);
		shared_ptr<IfcProductDefinitionShape> opening_shape = createEntity<IfcProductDefinitionShape>(vec_new_entities);
		opening_shape->m_Representations.push_back(createIfcShapeRepresentation("Body", "Brep", opening_brep, vec_new_entities));
		opening->m_Representation = opening_shape;

		// IfcRelVoidsElement connects the opening element to the wall
		shared_ptr<IfcRelVoidsElement> rel_voids = createEntity<IfcRelVoidsElement>(vec_new_entities);
		rel_voids->m_RelatedOpeningElement = opening;
		rel_voids->m_RelatingBuildingElement = wall;
	}

	// attributes that all entities of a certain type need
	shared_ptr<IfcOwnerHistory> owner_history = createIfcOwnerHistory(vec_new_entities);
	for (const shared_ptr<BuildingEntity>& entity : vec_new_entities)
	{
		if (shared_ptr<IfcRoot> ifc_root_object = dynamic_pointer_cast<IfcRoot>(entity))
		{
			// each object that is derived from IfcRoot should have a GUID
			ifc_root_object->m_GlobalId = std::make_shared<IfcGloballyUniqueId>(createBase64Uuid());
			ifc_root_object->m_OwnerHistory = owner_history;
		}
		else if (shared_ptr<IfcRepresentation> ifc_representation = dynamic_pointer_cast<IfcRepresentation>(entity))
		{
			ifc_representation->m_ContextOfItems = geom_context;
		}

		// the model assigns an id to each entity
		ifc_model->insertEntity(entity);
	}
	ifc_model->resolveInverseAttributes();
}

int main()
{
	shared_ptr<BuildingModel> ifc_model = std::make_shared<BuildingModel>();
	createWallExample(ifc_model, true, true, GeometryType::BREP);

	// write IFC file in STEP format
	const std::string file_path = "example.ifc";
	ifc_model->initFileHeader(file_path, "IfcPlusPlus");
	std::ofstream file(file_path, std::ios::binary);
	WriterSTEP step_writer;
	step_writer.setMessageCallBack([](const shared_ptr<StatusCallback::Message>& m) { if (!m->m_message_text.empty()) { std::cout << m->m_message_text << std::endl; } });
	step_writer.writeModelToStream(file, ifc_model);
	file.close();
	if (!file)
	{
		std::cout << "Could not write file " << file_path << std::endl;
		return 1;
	}
	std::cout << "Wrote " << ifc_model->getMapIfcEntities().size() << " entities to file " << file_path << std::endl;
	return 0;
}
