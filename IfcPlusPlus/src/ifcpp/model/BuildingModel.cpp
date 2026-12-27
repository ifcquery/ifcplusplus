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

#include <algorithm>
#include <ctime>
#include <limits>
#include <memory>
#include <unordered_set>

#include "ifcpp/IFC4X3/Entities.h"
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/writer/WriterUtil.h"

#include "AttributeObject.h"
#include "BuildingGuid.h"
#include "BuildingException.h"
#include "BuildingModel.h"
#include "InverseAttributes.h"
#include "ParallelLoop.h"
#include "UnitConverter.h"

using namespace IFC4X3;

BuildingModel::BuildingModel()
{
	m_unit_converter = std::make_shared<UnitConverter>( );
	m_unit_converter->setMessageTarget( this );
	initFileHeader( "IfcPlusPlus-export.ifc", "IfcPlusPlus" );
}

BuildingModel::~BuildingModel()
{
	if( m_unit_converter && m_unit_converter->getMessageTarget() == this )
	{
		// the unit converter can be used by others
		m_unit_converter->setMessageTarget( nullptr );
	}
	removeAllEntities();
}

static std::string getIfcSchemaVersionString(BuildingModel::SchemaVersionEnum version)
{
	switch (version)
	{
	case BuildingModel::IFC_VERSION_UNKNOWN: return "IFC_VERSION_UNKNOWN";
	case BuildingModel::IFC2X: return "IFC2X";
	case BuildingModel::IFC2X2: return "IFC2X2";
	case BuildingModel::IFC2X3: return "IFC2X3";
	case BuildingModel::IFC2X4: return "IFC2X4";
	case BuildingModel::IFC4: return "IFC4";
	case BuildingModel::IFC4X1: return "IFC4X1";
	case BuildingModel::IFC4X3: return "IFC4X3";
	default: return "IFC_VERSION_UNDEFINED";
	}
}

std::string BuildingModel::getIfcSchemaVersionOfLoadedFile()
{
	return getIfcSchemaVersionString(m_ifc_schema_version_loaded_file);
}

std::string BuildingModel::getIfcSchemaVersionCurrent()
{
	return getIfcSchemaVersionString(m_ifc_schema_version_current);
}

std::string BuildingModel::getFileSchemaName()
{
	// official name of the schema in ISO 16739-1:2024
	return m_ifc_schema_version_current == IFC4X3 ? "IFC4X3_ADD2" : getIfcSchemaVersionCurrent();
}

static shared_ptr<IfcDirection> createDirection( double x, double y, double z )
{
	shared_ptr<IfcDirection> direction = make_shared<IfcDirection>();
	direction->m_DirectionRatios[0] = x;
	direction->m_DirectionRatios[1] = y;
	direction->m_DirectionRatios[2] = z;
	return direction;
}

static shared_ptr<IfcSIUnit> createUnit( IfcUnitEnum::IfcUnitEnumEnum type, IfcSIUnitName::IfcSIUnitNameEnum name )
{
	shared_ptr<IfcSIUnit> unit = make_shared<IfcSIUnit>();
	unit->m_UnitType = make_shared<IfcUnitEnum>( type );
	unit->m_Name = make_shared<IfcSIUnitName>( name );
	return unit;
}

void BuildingModel::initIfcModel()
{
	clearIfcModel();

	shared_ptr<IfcProject> project = make_shared<IfcProject>( 1 );
	insertEntity(project);

	shared_ptr<IfcPerson> person = make_shared<IfcPerson>();
	person->m_FamilyName = make_shared<IfcLabel>( "FamilyName" );
	person->m_GivenName = make_shared<IfcLabel>( "GivenName" );
	insertEntity(person);

	shared_ptr<IfcOrganization> org = make_shared<IfcOrganization>();
	org->m_Name = make_shared<IfcLabel>( "OrganizationName" );
	insertEntity(org);

	shared_ptr<IfcPersonAndOrganization> person_org = make_shared<IfcPersonAndOrganization>();
	person_org->m_ThePerson = person;
	person_org->m_TheOrganization = org;
	insertEntity(person_org);

	shared_ptr<IfcApplication> app = make_shared<IfcApplication>();
	app->m_ApplicationDeveloper = org;
	app->m_Version = make_shared<IfcLabel>( "1.0" );
	app->m_ApplicationFullName = make_shared<IfcLabel>( "IfcPlusPlus" );
	app->m_ApplicationIdentifier = make_shared<IfcIdentifier>( "IfcPlusPlus" );
	insertEntity(app);

	shared_ptr<IfcOwnerHistory> owner_history = make_shared<IfcOwnerHistory>();
	owner_history->m_OwningUser = person_org;
	owner_history->m_OwningApplication = app;
	owner_history->m_ChangeAction = make_shared<IfcChangeActionEnum>( IfcChangeActionEnum::ENUM_ADDED );
	owner_history->m_CreationDate = make_shared<IfcTimeStamp>( static_cast<int>( std::time( nullptr ) ) );
	insertEntity(owner_history);

	// units: [m] and [rad]
	shared_ptr<IfcUnitAssignment> unit_assignment = make_shared<IfcUnitAssignment>();
	for( const shared_ptr<IfcSIUnit>& unit : { createUnit( IfcUnitEnum::ENUM_LENGTHUNIT, IfcSIUnitName::ENUM_METRE ), createUnit( IfcUnitEnum::ENUM_PLANEANGLEUNIT, IfcSIUnitName::ENUM_RADIAN ) } )
	{
		insertEntity(unit);
		unit_assignment->m_Units.push_back( unit );
	}
	insertEntity(unit_assignment);

	// world coordinate system
	shared_ptr<IfcCartesianPoint> location = make_shared<IfcCartesianPoint>();
	std::fill( std::begin( location->m_Coordinates ), std::end( location->m_Coordinates ), 0.0 );
	insertEntity(location);

	shared_ptr<IfcAxis2Placement3D> world_coordinate_system = make_shared<IfcAxis2Placement3D>();
	world_coordinate_system->m_Location = location;
	world_coordinate_system->m_Axis = createDirection( 0, 0, 1 );
	world_coordinate_system->m_RefDirection = createDirection( 1, 0, 0 );
	insertEntity(world_coordinate_system->m_Axis);
	insertEntity(world_coordinate_system->m_RefDirection);
	insertEntity(world_coordinate_system);

	// 3d representation context
	shared_ptr<IfcGeometricRepresentationContext> geom_context = make_shared<IfcGeometricRepresentationContext>();
	geom_context->m_ContextType = make_shared<IfcLabel>( "Model" );
	geom_context->m_CoordinateSpaceDimension = make_shared<IfcDimensionCount>( 3 );
	geom_context->m_Precision = make_shared<IfcReal>( 1.e-5 );
	geom_context->m_WorldCoordinateSystem = world_coordinate_system;
	insertEntity(geom_context);

	project->m_GlobalId = make_shared<IfcGloballyUniqueId>( createBase64Uuid() );
	project->m_OwnerHistory = owner_history;
	project->m_Name = make_shared<IfcLabel>( "IfcPlusPlus project" );
	project->m_RepresentationContexts.push_back( geom_context );
	project->m_UnitsInContext = unit_assignment;

	// create default IfcSite and IfcBuilding: project -> site -> building
	shared_ptr<IfcSite> site = make_shared<IfcSite>();
	site->m_Name = make_shared<IfcLabel>( "Site" );
	shared_ptr<IfcBuilding> building = make_shared<IfcBuilding>();
	building->m_Name = make_shared<IfcLabel>( "Building" );

	const std::pair<shared_ptr<IfcObjectDefinition>, shared_ptr<IfcObjectDefinition> > parents_and_children[] = { { project, site }, { site, building } };
	for( const auto& [parent, child] : parents_and_children )
	{
		child->m_GlobalId = make_shared<IfcGloballyUniqueId>( createBase64Uuid() );
		child->m_OwnerHistory = owner_history;
		insertEntity(child);

		shared_ptr<IfcRelAggregates> rel_aggregates = make_shared<IfcRelAggregates>();
		rel_aggregates->m_GlobalId = make_shared<IfcGloballyUniqueId>( createBase64Uuid() );
		rel_aggregates->m_OwnerHistory = owner_history;
		rel_aggregates->m_RelatingObject = parent;
		rel_aggregates->m_RelatedObjects.push_back( child );
		insertEntity(rel_aggregates);
	}

	resolveInverseAttributes();
	updateCache();
}

void BuildingModel::initCopyIfcModel( const shared_ptr<BuildingModel>& other )
{
	const shared_ptr<IfcProject> project = other->getIfcProject();
	std::unordered_map<BuildingObject*, shared_ptr<BuildingObject> > map_entities_copy;
	collectDependentEntities( project, map_entities_copy, false);

	// insert them in a defined order
	std::vector<shared_ptr<BuildingEntity> > entities;
	for( const auto& it : map_entities_copy )
	{
		if( shared_ptr<BuildingEntity> entity = dynamic_pointer_cast<BuildingEntity>( it.second ) )
		{
			entities.push_back( entity );
		}
	}
	std::sort( entities.begin(), entities.end(), []( const shared_ptr<BuildingEntity>& a, const shared_ptr<BuildingEntity>& b ) { return a->m_tag < b->m_tag; } );

	clearIfcModel();
	for( const shared_ptr<BuildingEntity>& entity : entities )
	{
		insertEntity(entity);
	}
	updateCache();
}

shared_ptr<IfcProject> BuildingModel::getIfcProject()
{
	return m_ifc_project;
}
shared_ptr<IfcGeometricRepresentationContext> BuildingModel::getIfcGeometricRepresentationContext3D()
{
	return m_geom_context_3d;
}

void BuildingModel::setIfcProject( shared_ptr<IfcProject> project )
{
	m_ifc_project = project;
}

void BuildingModel::setIfcGeometricRepresentationContext3D( shared_ptr<IfcGeometricRepresentationContext>& context )
{
	m_geom_context_3d = context;
}

void BuildingModel::setUnitConverter( shared_ptr<UnitConverter>& uc )
{
	if( m_unit_converter && m_unit_converter != uc && m_unit_converter->getMessageTarget() == this )
	{
		// the previous unit converter can be used by others
		m_unit_converter->setMessageTarget( nullptr );
	}
	m_unit_converter = uc;
	if( uc )
	{
		uc->setMessageTarget( this );
	}
}

void BuildingModel::setMapIfcEntities( BuildingModelMapType<int, shared_ptr<BuildingEntity> > map )
{
	clearIfcModel();
	m_map_entities = std::move( map );
	for( const auto& it : m_map_entities )
	{
		m_max_entity_id = std::max( m_max_entity_id, it.first );
	}
	updateCache();
	// todo: check model consistency
}

void BuildingModel::setMapIfcEntities( const std::unordered_map<int, shared_ptr<BuildingEntity> >& map )
{
	// the order of the elements in a std::unordered_map depends on the standard library
	std::vector<std::pair<int, shared_ptr<BuildingEntity> > > entities( map.begin(), map.end() );
	std::sort( entities.begin(), entities.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
	BuildingModelMapType<int, shared_ptr<BuildingEntity> > map_entities;
	map_entities.insert( entities.begin(), entities.end() );
	setMapIfcEntities( std::move( map_entities ) );
}

bool BuildingModel::insertEntity( shared_ptr<BuildingEntity> e, bool overwrite_existing, bool warn_on_existing_entities )
{
	if( !e )
	{
		return false;
	}
	if( e->m_tag <= 0 )
	{
		e->m_tag = getNextUnusedEntityTagFast();
	}
	m_max_entity_id = std::max( m_max_entity_id, e->m_tag );

	const auto [it, inserted] = m_map_entities.emplace( e->m_tag, e );
	if( inserted || it->second == e )
	{
		return true;
	}

	// key already exists
	if( overwrite_existing )
	{
		// the project and the context are also stored outside of the map
		if( it->second == m_ifc_project )
		{
			m_ifc_project = dynamic_pointer_cast<IfcProject>( e );
		}
		if( it->second == m_geom_context_3d )
		{
			m_geom_context_3d = dynamic_pointer_cast<IfcGeometricRepresentationContext>( e );
		}
		it->second = e;
	}
	else if( warn_on_existing_entities )
	{
		messageCallback( "Entity already in model: #" + std::to_string( e->m_tag ), StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, e.get() );
	}
	return overwrite_existing;
}

void BuildingModel::insertEntities( std::vector<std::pair<int, shared_ptr<BuildingEntity> > >& entities )
{
	for( auto& [tag, entity] : entities )
	{
		if( m_map_entities.tryEmplace( tag, entity ).second )
		{
			m_max_entity_id = std::max( m_max_entity_id, tag );
		}
	}
}

bool BuildingModel::insertEntityLists( const std::vector<std::vector<std::pair<int, shared_ptr<BuildingEntity> > >*>& lists )
{
	if( m_map_entities.insertAscending( lists ) )
	{
		for( const std::vector<std::pair<int, shared_ptr<BuildingEntity> > >* list : lists )
		{
			m_max_entity_id = list->empty() ? m_max_entity_id : std::max( m_max_entity_id, list->back().first );
		}
		return true;
	}

	size_t num_entities = m_map_entities.size();
	for( const std::vector<std::pair<int, shared_ptr<BuildingEntity> > >* list : lists )
	{
		num_entities += list->size();
	}
	m_map_entities.reserve( num_entities );
	for( std::vector<std::pair<int, shared_ptr<BuildingEntity> > >* list : lists )
	{
		insertEntities( *list );
	}
	return m_map_entities.size() == num_entities;
}

//\brief Calls function( entity, bucket ) for all entities in several threads
template<typename Function>
static void forEachEntityParallel( BuildingModelMapType<int, shared_ptr<BuildingEntity> >& entities, Function function )
{
	parallelFor( entities.bucket_count(), 1, [&]( size_t bucket )
		{
			const auto bucket_end = entities.end( bucket );
			for( auto it = entities.begin( bucket ); it != bucket_end; ++it )
			{
				if( it->second )
				{
					function( it->second, bucket );
				}
			}
		} );
}

//\brief Calls the function if object is an entity, or for each entity if it is a list
template<typename Function>
static void forEachEntity( const shared_ptr<BuildingObject>& object, const Function& function )
{
	if( const shared_ptr<BuildingEntity> entity = fastDynamicPointerCast<BuildingEntity>( object ) )
	{
		function( entity );
	}
	else if( const AttributeObjectVector* list = fastDynamicCast<const AttributeObjectVector>( object.get() ) )
	{
		for( const shared_ptr<BuildingObject>& element : list->m_vec )
		{
			forEachEntity( element, function );
		}
	}
	else if( const IfcPropertySetDefinitionSet* property_sets = fastDynamicCast<const IfcPropertySetDefinitionSet>( object.get() ) )
	{
		// the only TYPE that contains entities
		for( const shared_ptr<IfcPropertySetDefinition>& property_set : property_sets->m_vec )
		{
			forEachEntity( property_set, function );
		}
	}
}

//\brief Calls the function for each entity in attributes, including the entities in lists
template<typename Function>
static void forEachEntity( const std::vector<AttributeNameAndValue>& attributes, const Function& function )
{
	for( const AttributeNameAndValue& attribute : attributes )
	{
		forEachEntity( attribute.second, function );
	}
}

void BuildingModel::removeEntity( shared_ptr<BuildingEntity> e )
{
	if( !e )
	{
		messageCallback( "Entity not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, e.get() );
		return;
	}
	const auto it_find = m_map_entities.find( e->m_tag );
	if( it_find == m_map_entities.end() || it_find->second != e )
	{
		messageCallback( "Entity not found in model", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, e.get() );
		return;
	}

	// find references to this entity and remove them
	std::vector<AttributeNameAndValue> attributes_inverse;
	e->getAttributesInverse( attributes_inverse );
	forEachEntity( attributes_inverse, [&e]( const shared_ptr<BuildingEntity>& entity ) { entity->removeReferencesTo( e.get() ); } );

	e->unlinkFromInverseCounterparts();
	eraseEntity( it_find );
}

void BuildingModel::eraseEntity( BuildingModelMapType<int, shared_ptr<BuildingEntity> >::iterator it )
{
	// the project and the context are also stored outside of the map
	if( it->second == m_ifc_project )
	{
		m_ifc_project.reset();
	}
	if( it->second == m_geom_context_3d )
	{
		m_geom_context_3d.reset();
	}
	m_map_entities.erase( it );
	m_has_removed_entities = true;
}

void BuildingModel::removeEntities( const std::vector<shared_ptr<BuildingEntity> >& entities )
{
	std::unordered_set<const BuildingEntity*> removed_entities;
	for( const shared_ptr<BuildingEntity>& e : entities )
	{
		const auto it_find = e ? m_map_entities.find( e->m_tag ) : m_map_entities.end();
		if( it_find == m_map_entities.end() || it_find->second != e )
		{
			messageCallback( "Entity not found in model", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, e.get() );
			continue;
		}
		removed_entities.insert( e.get() );
		eraseEntity( it_find );
	}

	std::vector<AttributeNameAndValue> attributes_inverse;
	for( const BuildingEntity* e : removed_entities )
	{
		attributes_inverse.clear();
		e->getAttributesInverse( attributes_inverse );
		forEachEntity( attributes_inverse, [&]( const shared_ptr<BuildingEntity>& entity )
			{
				if( removed_entities.count( entity.get() ) == 0 )
				{
					entity->removeReferencesTo( e );
				}
			} );
	}

	// this is one pass for all entities, instead of a search in the inverse attributes for each removed one
	resolveInverseAttributes();
}

void BuildingModel::removeEntity( int tag )
{
	auto it_find = m_map_entities.find(tag);
	if( it_find != m_map_entities.end() )
	{
		removeEntity( it_find->second );
	}
}

int BuildingModel::getNextUnusedEntityTagFast()
{
	if( m_map_entities.empty() )
	{
		m_max_entity_id = 0;
		m_next_gap_id = 1;
	}
	// entities can also have been added directly to the map
	while( m_max_entity_id < std::numeric_limits<int>::max() && m_map_entities.count( m_max_entity_id + 1 ) > 0 )
	{
		++m_max_entity_id;
	}
	if( m_max_entity_id < std::numeric_limits<int>::max() )
	{
		return m_max_entity_id + 1;
	}

	// There is no higher tag, so use the gaps. The search continues where the previous one has ended, otherwise it would take longer and longer
	while( m_map_entities.count( m_next_gap_id ) > 0 ) { ++m_next_gap_id; }
	return m_next_gap_id;
}

int BuildingModel::getLowestUnusedEntityTagSlow()
{
	int lowest_unused_id = 1;
	while( m_map_entities.count( lowest_unused_id ) > 0 ) { ++lowest_unused_id; }
	return lowest_unused_id;
}

//\brief true if the entity is part of the model, although no other entity refers to it
static bool isUsedWithoutReference( const shared_ptr<BuildingEntity>& entity )
{
	if( dynamic_pointer_cast<IfcRelationship>( entity ) || dynamic_pointer_cast<IfcResourceLevelRelationship>( entity ) )
	{
		// check if any entities are connected
		const size_t num_root_attributes = dynamic_pointer_cast<IfcRoot>( entity ) ? 4 : 0;		// GlobalId, OwnerHistory, Name, Description
		std::vector<AttributeNameAndValue> attributes;
		entity->getAttributes( attributes );
		attributes.erase( attributes.begin(), attributes.begin() + std::min( num_root_attributes, attributes.size() ) );
		bool has_connected_entities = false;
		forEachEntity( attributes, [&has_connected_entities]( const shared_ptr<BuildingEntity>& ) { has_connected_entities = true; } );
		return has_connected_entities;
	}
	if( const shared_ptr<IfcStyledItem> styled_item = dynamic_pointer_cast<IfcStyledItem>( entity ) )
	{
		return styled_item->m_Item != nullptr;
	}
	return dynamic_pointer_cast<IfcObjectDefinition>( entity )
		|| dynamic_pointer_cast<IfcPresentationLayerAssignment>( entity )
		|| dynamic_pointer_cast<IfcMaterialDefinitionRepresentation>( entity )
		|| dynamic_pointer_cast<IfcExtendedProperties>( entity )
		|| dynamic_pointer_cast<IfcCoordinateOperation>( entity )
		|| dynamic_pointer_cast<IfcIndexedColourMap>( entity )
		|| dynamic_pointer_cast<IfcTextureCoordinate>( entity )
		|| dynamic_pointer_cast<IfcShapeAspect>( entity )
		|| dynamic_pointer_cast<IfcWellKnownText>( entity )
		|| dynamic_pointer_cast<IfcMaterialClassificationRelationship>( entity );
}

void BuildingModel::removeUnreferencedEntities()
{
	// the context is not used only because it is stored here
	const weak_ptr<IfcGeometricRepresentationContext> geom_context_3d = m_geom_context_3d;
	m_geom_context_3d.reset();

	std::vector<int> referenced_entities;		// entities that are kept because of a reference
	referenced_entities.reserve( m_map_entities.size() );
	for( const auto& it : m_map_entities )
	{
		referenced_entities.push_back( it.first );
	}

	// If an entity is removed, the entities in its attributes can become unreferenced. In most files, entities refer to entities in front of them, so begin at the end
	size_t num_entities_before = m_map_entities.size() + 1;
	while( m_map_entities.size() < num_entities_before )
	{
		num_entities_before = m_map_entities.size();
		size_t first_kept = referenced_entities.size();
		for( size_t ii = referenced_entities.size(); ii-- > 0; )
		{
			const int tag = referenced_entities[ii];
			const auto it = m_map_entities.find( tag );
			// if use_count is only 1, the entity is only referenced in m_map_entities, so no other entity or other object holds a shared_ptr
			if( it->second.use_count() > 1 )
			{
				referenced_entities[--first_kept] = tag;
			}
			else if( !isUsedWithoutReference( it->second ) )
			{
				m_map_entities.erase( it );
			}
		}
		referenced_entities.erase( referenced_entities.begin(), referenced_entities.begin() + first_kept );
	}
	m_geom_context_3d = geom_context_3d.lock();

	// the inverse attributes can still contain removed entities. For many entities, this is faster than removing each one from the inverse attributes of others
	resolveInverseAttributes();
}

void BuildingModel::initFileHeader( const std::string& fileName, const std::string& generatingApplication )
{
	const std::time_t now = std::time( nullptr );
	std::tm local_time = {};
#ifdef _WIN32
	localtime_s( &local_time, &now );
#else
	localtime_r( &now, &local_time );
#endif
	char time_stamp[32] = {};	// for example 2011-04-21T14:25:12
	std::strftime( time_stamp, sizeof( time_stamp ), "%Y-%m-%dT%H:%M:%S", &local_time );

	m_file_header = "HEADER;\n"
		"FILE_DESCRIPTION(('ViewDefinition [CoordinationView]'),'2;1');\n"
		"FILE_NAME('" + encodeStepString( fileName ) + "','" + time_stamp + "',(''),(''),'IfcPlusPlus','" + encodeStepString( generatingApplication ) + "','');\n"
		"FILE_SCHEMA(('" + getFileSchemaName() + "'));\n"
		"ENDSEC;\n";
}

void BuildingModel::setFileHeader( const std::string& header )
{
	m_file_header = header;
}

void BuildingModel::setFileDescription( const std::string& description )
{
	m_IFC_FILE_DESCRIPTION = description;
}

void BuildingModel::setFileName( const std::string& name )
{
	m_IFC_FILE_NAME = name;
}

void BuildingModel::removeAllEntities()
{
	clearCache();

	// In most files, entities refer to entities in front of them. Beginning at the end, each thread destroys the entities of its own buckets. In the other direction, most entities would only
	// be destroyed together with a list or relationship at the end of the file, by a few threads. Neighbouring entities share their memory, so several buckets are assigned to a thread at once
	const size_t num_buckets = m_map_entities.bucket_count();
	parallelFor( num_buckets, 16, [this, num_buckets]( size_t ii )
		{
			const StepObjectRemovalScope removal_scope;
			const size_t bucket = num_buckets - 1 - ii;
			const auto bucket_end = m_map_entities.end( bucket );
			for( auto it = m_map_entities.begin( bucket ); it != bucket_end; ++it )
			{
				it->second.reset();
			}
		} );
	m_map_entities.clear();
	m_max_entity_id = 0;
	m_next_gap_id = 1;
	m_has_removed_entities = false;
}

void BuildingModel::clearIfcModel()
{
	removeAllEntities();
	m_ifc_schema_version_current = IFC4X3;
	m_ifc_schema_version_loaded_file = IFC_VERSION_UNDEFINED;
	m_IFC_FILE_NAME = "";
	m_IFC_FILE_DESCRIPTION = "";
	m_file_header = "";
	if( m_unit_converter )
	{
		m_unit_converter->resetComplete();
	}
}

void BuildingModel::resetIfcModel()
{
	initIfcModel();
}

void BuildingModel::updateCache()
{
	clearCache();

	// try to find IfcProject and IfcGeometricRepresentationContext
	std::vector<std::vector<shared_ptr<BuildingEntity> > > projects_and_contexts( m_map_entities.bucket_count() );
	forEachEntityParallel( m_map_entities, [&]( const shared_ptr<BuildingEntity>& entity, size_t bucket )
		{
			const uint32_t class_id = entity->classID();
			if( class_id == IFCPROJECT || class_id == IFCGEOMETRICREPRESENTATIONCONTEXT )
			{
				projects_and_contexts[bucket].push_back( entity );
			}
		} );

	for( const std::vector<shared_ptr<BuildingEntity> >& entities : projects_and_contexts )
	{
		for( const shared_ptr<BuildingEntity>& entity : entities )
		{
			if( const shared_ptr<IfcGeometricRepresentationContext> context = dynamic_pointer_cast<IfcGeometricRepresentationContext>(entity) )
			{
				if( !m_geom_context_3d && context->m_CoordinateSpaceDimension && context->m_CoordinateSpaceDimension->m_value == 3 )
				{
					m_geom_context_3d = context;
				}
			}
			else if( m_ifc_project )
			{
				messageCallback("More than one IfcProject in model", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, entity.get());
			}
			else
			{
				m_ifc_project = dynamic_pointer_cast<IfcProject>(entity);
			}
		}
	}

	if( !m_ifc_project )
	{
		messageCallback("IfcProject not found in model", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__);
	}
	else if( m_unit_converter )
	{
		m_unit_converter->setIfcProject( m_ifc_project );
	}
}

void BuildingModel::clearCache()
{
	m_ifc_project.reset();
	m_geom_context_3d.reset();
}

void BuildingModel::resolveInverseAttributes()
{
	// the inverse attributes can already be set
	unsetInverseAttributes();
	addInverseAttributes();
}

void BuildingModel::addInverseAttributes()
{
	// the number of entities that are processed at the same time is limited, because the list of references needs memory
	const size_t num_buckets = m_map_entities.bucket_count();
	std::vector<InverseReferences> references( std::min( num_buckets, size_t( 128 ) ) );
	for( size_t first_bucket = 0; first_bucket < num_buckets; first_bucket += references.size() )
	{
		parallelFor( references.size(), 1, [&]( size_t ii )
			{
				const size_t bucket = first_bucket + ii;
				const auto bucket_end = m_map_entities.end( bucket );
				for( auto it = m_map_entities.begin( bucket ); it != bucket_end; ++it )
				{
					if( it->second )
					{
						it->second->collectInverseReferences( it->second, references[ii] );
					}
				}
			} );
		parallelFor( InverseReferences::NUM_GROUPS, 1, [&]( size_t group )
			{
				for( InverseReferences& bucket_references : references )
				{
					bucket_references.moveToAttributes( group );
				}
			} );
	}
}

void BuildingModel::unsetInverseAttributes()
{
	forEachEntityParallel( m_map_entities, []( const shared_ptr<BuildingEntity>& entity, size_t ) { entity->clearInverseAttributes(); } );
}

void BuildingModel::collectDependentEntities( shared_ptr<BuildingObject> obj, std::unordered_map<BuildingObject*, shared_ptr<BuildingObject> >& target_map, bool resolveInverseAttributes)
{
	std::vector<shared_ptr<BuildingEntity> > entities;		// attributes need to be collected
	const auto addEntity = [&]( const shared_ptr<BuildingEntity>& entity )
		{
			if( target_map.emplace( entity.get(), entity ).second )
			{
				entities.push_back( entity );
			}
		};

	// the first entity can already be in the map
	forEachEntity( obj, [&]( const shared_ptr<BuildingEntity>& entity )
		{
			target_map[entity.get()] = entity;
			entities.push_back( entity );
		} );

	std::vector<AttributeNameAndValue> attributes;
	while( !entities.empty() )
	{
		const shared_ptr<BuildingEntity> entity = std::move( entities.back() );
		entities.pop_back();

		if( const shared_ptr<IfcElementAssembly> ele_assembly = dynamic_pointer_cast<IfcElementAssembly>( entity ) )
		{
			for( const weak_ptr<IfcRelAggregates>& is_decomposed_weak_ptr : ele_assembly->m_IsDecomposedBy_inverse )
			{
				if( const shared_ptr<IfcRelAggregates> is_decomposed_ptr = is_decomposed_weak_ptr.lock() )
				{
					addEntity( is_decomposed_ptr );
				}
			}
		}

		attributes.clear();
		entity->getAttributes( attributes );
		if( resolveInverseAttributes )
		{
			entity->getAttributesInverse( attributes );
		}
		forEachEntity( attributes, addEntity );
	}
}
