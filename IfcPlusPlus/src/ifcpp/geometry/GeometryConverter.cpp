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

#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/model/BuildingGuid.h>
#include <ifcpp/model/ParallelLoop.h>
#include <ifcpp/model/ParallelProgress.h>

#include "GeometryConverter.h"
#include "MeshSetCache.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "StylesConverter.h"

using namespace IFC4X3;

namespace
{
	/// Deeper nested objects are not added to the structure, since it is usually processed with recursive functions
	constexpr int MAX_STRUCTURE_LEVELS = 200;

	template<typename T>
	void moveToEnd( std::vector<T>& target, std::vector<T>& source )
	{
		target.insert( target.end(), std::make_move_iterator( source.begin() ), std::make_move_iterator( source.end() ) );
	}

	const std::string& getGuid( const IfcRoot& root )
	{
		static const std::string undefined;
		return root.m_GlobalId ? root.m_GlobalId->m_value : undefined;
	}

	/// The GlobalIds of all given entities, sorted by their hash values
	class GuidList
	{
	public:
		explicit GuidList( const std::vector<IfcRoot*>& entities ) : m_entities( entities ), m_hashes( entities.size() )
		{
			parallelFor( entities.size(), 1024, [&]( size_t ii )
			{
				m_hashes[ii] = { std::hash<std::string>()( entities[ii]->m_GlobalId->m_value ), ii };
			} );
			parallelSort( m_hashes, []( const GuidHash& a, const GuidHash& b ) { return a.m_hash != b.m_hash ? a.m_hash < b.m_hash : a.m_index < b.m_index; } );
		}

		/// Returns the indexes of all entities whose GlobalId is already used by another entity in front of them
		std::vector<size_t> findDuplicates() const
		{
			std::vector<size_t> duplicates;
			size_t begin = 0;
			for( size_t ii = 1; ii < m_hashes.size(); ++ii )
			{
				if( m_hashes[ii].m_hash != m_hashes[begin].m_hash )
				{
					begin = ii;
				}
				else if( contains( getGuid( *m_entities[m_hashes[ii].m_index] ), begin, ii ) )
				{
					duplicates.push_back( m_hashes[ii].m_index );
				}
			}
			std::sort( duplicates.begin(), duplicates.end() );
			return duplicates;
		}

		bool contains( const std::string& guid ) const
		{
			const size_t hash = std::hash<std::string>()( guid );
			const auto begin = std::lower_bound( m_hashes.begin(), m_hashes.end(), hash, []( const GuidHash& item, size_t value ) { return item.m_hash < value; } );
			const auto end = std::find_if( begin, m_hashes.end(), [hash]( const GuidHash& item ) { return item.m_hash != hash; } );
			return contains( guid, begin - m_hashes.begin(), end - m_hashes.begin() );
		}

	private:
		struct GuidHash
		{
			size_t m_hash;
			size_t m_index;
		};

		bool contains( const std::string& guid, size_t begin, size_t end ) const
		{
			return std::any_of( m_hashes.begin() + begin, m_hashes.begin() + end, [&]( const GuidHash& item ) { return getGuid( *m_entities[item.m_index] ) == guid; } );
		}

		const std::vector<IfcRoot*>& m_entities;
		std::vector<GuidHash> m_hashes;
	};

	/// See GeometryConverter::addSecondaryStructure
	bool hasSecondaryStructure( const IfcObjectDefinition& object )
	{
		if( !object.m_IsNestedBy_inverse.empty() )
		{
			return true;
		}
		const IfcSpatialElement* spatial_element = fastDynamicCast<const IfcSpatialElement>( &object );
		const IfcDistributionElement* distribution_element = fastDynamicCast<const IfcDistributionElement>( &object );
		return ( spatial_element && !spatial_element->m_ServicedBySystems_inverse.empty() ) || ( distribution_element && !distribution_element->m_HasPorts_inverse.empty() );
	}

	int getLevel( const ProductShapeData& product_shape )
	{
		int level = 0;
		for( shared_ptr<ProductShapeData> parent = product_shape.m_parent.lock(); parent; parent = parent->m_parent.lock() )
		{
			++level;
		}
		return level;
	}

	/// Returns the object that contains the given one, or that is composed of it
	shared_ptr<IfcObjectDefinition> getParent( const IfcObjectDefinition& object )
	{
		for( const weak_ptr<IfcRelAggregates>& decomposes_weak : object.m_Decomposes_inverse )
		{
			if( const shared_ptr<IfcRelAggregates> decomposes = decomposes_weak.lock() )
			{
				return decomposes->m_RelatingObject;
			}
		}
		return shared_ptr<IfcObjectDefinition>();
	}

	enum class ClearAction { KEEP, REMOVE, RESET_REFERENCES };

	template<typename... Classes>
	bool isAnyOf( BuildingEntity* entity )
	{
		return ( ( dynamic_cast<Classes*>( entity ) != nullptr ) || ... );
	}

	ClearAction getClearAction( BuildingEntity* entity, bool reset_representation, bool clear_styles, bool clear_elements )
	{
		if( clear_elements && isAnyOf<IfcElement>( entity ) )
		{
			return ClearAction::REMOVE;
		}
		if( isAnyOf<IfcProduct, IfcTypeProduct>( entity ) )
		{
			return reset_representation ? ClearAction::RESET_REFERENCES : ClearAction::KEEP;
		}
		if( isAnyOf<IfcPresentationLayerAssignment, IfcShapeAspect, IfcContext>( entity ) )
		{
			return ClearAction::RESET_REFERENCES;
		}
		if( isAnyOf<IfcStyledItem, IfcStyledRepresentation, IfcPresentationStyle, IfcPresentationItem, IfcMaterialDefinitionRepresentation>( entity ) )
		{
			return clear_styles ? ClearAction::REMOVE : ( isAnyOf<IfcStyledItem>( entity ) ? ClearAction::RESET_REFERENCES : ClearAction::KEEP );
		}
		// IfcRepresentationItem includes also IfcCartesianPoint
		return isAnyOf<IfcObjectPlacement, IfcProductRepresentation, IfcRepresentationItem, IfcProfileDef, IfcShapeRepresentation, IfcRelSpaceBoundary, IfcRepresentationMap,
			IfcConnectionGeometry, IfcGeometricRepresentationContext>( entity ) ? ClearAction::REMOVE : ClearAction::KEEP;
	}

	/// Removes the references to entities with geometry, otherwise these entities would still exist
	void resetReferences( BuildingEntity* entity )
	{
		if( IfcProduct* product = dynamic_cast<IfcProduct*>( entity ) )
		{
			product->m_Representation.reset();
			product->m_ObjectPlacement.reset();
		}
		else if( IfcTypeProduct* type_product = dynamic_cast<IfcTypeProduct*>( entity ) )
		{
			type_product->m_RepresentationMaps.clear();
		}
		else if( IfcPresentationLayerAssignment* layer_assignment = dynamic_cast<IfcPresentationLayerAssignment*>( entity ) )
		{
			layer_assignment->m_AssignedItems.clear();
		}
		else if( IfcShapeAspect* shape_aspect = dynamic_cast<IfcShapeAspect*>( entity ) )
		{
			shape_aspect->m_ShapeRepresentations.clear();
			shape_aspect->m_PartOfProductDefinitionShape.reset();
		}
		else if( IfcContext* context = dynamic_cast<IfcContext*>( entity ) )
		{
			context->m_RepresentationContexts.clear();
		}
		else if( IfcStyledItem* styled_item = dynamic_cast<IfcStyledItem*>( entity ) )
		{
			styled_item->m_Item.reset();
		}
	}
}

GeometryConverter::GeometryConverter( const shared_ptr<BuildingModel>& ifc_model, const shared_ptr<GeometrySettings>& geom_settings )
{
	setGeomSettings( geom_settings );
	setModel( ifc_model );
}

GeometryConverter::~GeometryConverter()
{
	if( m_ifc_model && m_ifc_model->getMessageTarget() == this )
	{
		m_ifc_model->setMessageTarget( nullptr );
	}
	m_representation_converter->setMessageTarget( nullptr );
}

void GeometryConverter::setModel( const shared_ptr<BuildingModel>& model )
{
	if( m_ifc_model && m_ifc_model->getMessageTarget() == this )
	{
		m_ifc_model->setMessageTarget( nullptr );
	}
	clearInputCache();
	m_ifc_model = model;
	if( m_ifc_model )
	{
		m_ifc_model->setMessageTarget( this );
		m_representation_converter->setUnitConverter( m_ifc_model->getUnitConverter() );
	}
}

void GeometryConverter::setGeomSettings( const shared_ptr<GeometrySettings>& settings )
{
	m_geom_settings = settings;
	if( m_representation_converter )
	{
		m_representation_converter->setMessageTarget( nullptr );
	}
	const shared_ptr<UnitConverter> unit_converter = m_ifc_model ? m_ifc_model->getUnitConverter() : std::make_shared<UnitConverter>();
	m_representation_converter = std::make_shared<RepresentationConverter>( m_geom_settings, unit_converter );
	m_representation_converter->setMessageTarget( this );
}

void GeometryConverter::clearInputCache()
{
	m_product_shape_data.clear();
	m_map_outside_spatial_structure.clear();
	m_representation_converter->clearCache();
}

void GeometryConverter::resetModel()
{
	progressTextCallback( "Unloading model, cleaning up memory..." );
	clearInputCache();
	if( m_ifc_model )
	{
		m_ifc_model->clearCache();
		m_ifc_model->clearIfcModel();
	}
	progressTextCallback( "Unloading model done" );
	progressValueCallback( 0.0, "parse" );
}

bool GeometryConverter::isCanceled()
{
	if( !m_is_canceled && ( ( m_ifc_model && m_ifc_model->isLoadingCancelled() ) || StatusCallback::isCanceled() ) )
	{
		m_is_canceled = true;
	}
	return m_is_canceled;
}

void GeometryConverter::clearIfcRepresentationsInModel( bool resetRepresentationInProducts, bool clearStyles, bool clearIfcElements )
{
	if( !m_ifc_model )
	{
		return;
	}
	BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities = m_ifc_model->getMapIfcEntities();
	std::unordered_map<uint32_t, ClearAction> actions;		// for each class

	// In most files, entities refer to entities in front of them, so begin with the last ones. Otherwise a long chain of entities would be destroyed at the end by nested destructor calls
	for( size_t bucket = map_entities.bucket_count(); bucket-- > 0; )
	{
		const auto end = map_entities.end( bucket );
		for( auto it = map_entities.begin( bucket ); it != end; )
		{
			BuildingEntity* entity = it->second.get();
			if( !entity )
			{
				++it;
				continue;
			}

			const auto it_action = actions.emplace( entity->classID(), ClearAction::KEEP );
			ClearAction& action = it_action.first->second;
			if( it_action.second )
			{
				action = getClearAction( entity, resetRepresentationInProducts, clearStyles, clearIfcElements );
			}

			if( action == ClearAction::REMOVE )
			{
				it = map_entities.erase( it );
				continue;
			}
			if( action == ClearAction::RESET_REFERENCES )
			{
				resetReferences( entity );
			}
			++it;
		}
	}
}

void GeometryConverter::convertGeometry()
{
	if( !m_ifc_model )
	{
		return;
	}
	m_is_canceled = false;
	progressTextCallback( "Creating geometry..." );
	progressValueCallback( 0, "geometry" );
	clearInputCache();
	if( m_representation_converter->getUnitConverter() != m_ifc_model->getUnitConverter() )
	{
		m_representation_converter->setUnitConverter( m_ifc_model->getUnitConverter() );	// see BuildingModel::setUnitConverter
	}

	std::vector<shared_ptr<IfcObjectDefinition> > object_definitions;
	std::vector<shared_ptr<IfcObjectPlacement> > object_placements;
	collectObjects( object_definitions, object_placements );

	if( m_set_model_to_origin )
	{
		for( const shared_ptr<IfcObjectDefinition>& object : object_definitions )
		{
			if( const IfcSite* ifc_site = fastDynamicCast<IfcSite>( object.get() ) )
			{
				setIfcSiteToOrigin( *ifc_site );
			}
		}
	}

	// find geometry that is used by several products
	std::vector<shared_ptr<IfcObjectDefinition> > objects_to_convert;
	std::vector<shared_ptr<IfcProduct> > products;
	for( const shared_ptr<IfcObjectDefinition>& object : object_definitions )
	{
		if( !m_geom_settings->skipRenderObject( object->classID() ) )
		{
			objects_to_convert.push_back( object );
			if( const shared_ptr<IfcProduct> product = fastDynamicPointerCast<IfcProduct>( object ) )
			{
				products.push_back( product );
			}
		}
	}
	m_representation_converter->getPlacementConverter()->cacheSharedPlacements( object_placements );
	const size_t num_shared_items = m_representation_converter->findSharedItems( products );

	// leave 20% of the progress to the spatial structure, rendering, file export etc.
	ParallelProgress progress( *this, "geometry", 0, 0.8, num_shared_items + objects_to_convert.size() );
	m_representation_converter->convertSharedItems( progress );

	std::vector<shared_ptr<ProductShapeData> > product_shapes( objects_to_convert.size() );
	parallelFor( objects_to_convert.size(), 64, [&]( size_t ii )
	{
		product_shapes[ii] = std::make_shared<ProductShapeData>( objects_to_convert[ii]->m_GlobalId->m_value );
		product_shapes[ii]->m_ifc_object_definition = objects_to_convert[ii];
	} );
	const auto it_project = std::find_if( object_definitions.begin(), object_definitions.end(), []( const shared_ptr<IfcObjectDefinition>& object ) { return object->classID() == IFCPROJECT; } );
	const shared_ptr<IfcObjectDefinition> project = it_project != object_definitions.end() ? *it_project : nullptr;
	if( project )
	{
		fixModelHierarchy( object_definitions, project );
	}

	// The structure doesn't depend on the geometry, so one thread connects the objects while the other threads create the geometry
	parallelFor( objects_to_convert.size() + 1, 1, [&]( size_t ii )
	{
		if( isCanceled() )
		{
			return;
		}
		if( ii == 0 )
		{
			createStructure( project, objects_to_convert, product_shapes );
			return;
		}
		try
		{
			convertIfcProductShape( product_shapes[ii - 1] );
		}
		catch( std::exception& e )
		{
			messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, objects_to_convert[ii - 1].get() );
		}
		progress.add( 1 );
	} );
	m_representation_converter->clearCache();

	if( isCanceled() )
	{
		clearInputCache();
		return;
	}
	progressTextCallback( "Loading file done" );
	progressValueCallback( 1.0, "geometry" );
}

/// Connects the objects with the objects that contain them. Objects without connection to the project are also stored in a separate map
void GeometryConverter::createStructure( const shared_ptr<IfcObjectDefinition>& project, const std::vector<shared_ptr<IfcObjectDefinition> >& objects, const std::vector<shared_ptr<ProductShapeData> >& product_shapes )
{
	m_product_shape_data.reserve( product_shapes.size() );
	for( const shared_ptr<ProductShapeData>& product_shape : product_shapes )
	{
		m_product_shape_data[product_shape->m_entity_guid] = product_shape;
	}

	const auto it_project_shape = project ? m_product_shape_data.find( getGuid( *project ) ) : m_product_shape_data.end();
	if( it_project_shape != m_product_shape_data.end() )
	{
		// resolve spatial structure first (IfcBuilding -> IfcBuildingStorey -> IfcBuiltElement), then secondary structure (IfcRelConnectsPortToElement etc.)
		resolveStructure( it_project_shape->second, nullptr );

		// The lower levels come first: a port is added to its element, and not to a building that is served by the same system
		std::vector<int> levels( objects.size(), -1 );		// level in the structure, -1 if the object has no secondary structure
		parallelFor( objects.size(), 256, [&]( size_t ii )
		{
			if( product_shapes[ii]->m_added_to_spatial_structure && hasSecondaryStructure( *objects[ii] ) )
			{
				levels[ii] = getLevel( *product_shapes[ii] );
			}
		} );
		std::vector<size_t> secondary_objects;
		for( size_t ii = 0; ii < objects.size(); ++ii )
		{
			if( levels[ii] >= 0 )
			{
				secondary_objects.push_back( ii );
			}
		}
		std::stable_sort( secondary_objects.begin(), secondary_objects.end(), [&]( size_t a, size_t b ) { return levels[a] > levels[b]; } );
		ResolvedGroups resolved_groups;
		for( const size_t index : secondary_objects )
		{
			addSecondaryStructure( product_shapes[index], *objects[index], resolved_groups );
		}
	}

	std::vector<size_t> objects_outside;
	for( size_t ii = 0; ii < objects.size(); ++ii )
	{
		if( !product_shapes[ii]->m_added_to_spatial_structure && !fastDynamicCast<IfcTypeObject>( objects[ii].get() ) )
		{
			m_map_outside_spatial_structure[product_shapes[ii]->m_entity_guid] = objects[ii];
			objects_outside.push_back( ii );
		}
	}
	// begin with storeys, spaces etc., so that their elements are already connected with them
	for( const bool is_spatial_element : { true, false } )
	{
		for( const size_t index : objects_outside )
		{
			const bool is_spatial = fastDynamicCast<IfcSpatialElement>( objects[index].get() ) != nullptr;
			if( is_spatial == is_spatial_element && product_shapes[index]->m_parent.expired() && !isPartOfProduct( *objects[index] ) )
			{
				addParts( product_shapes[index], *objects[index], 1 );
			}
		}
	}
}

/// Finds all object definitions and placements, in the order of the file. GlobalIds that are missing or not unique are replaced, because they are used as key for the product shapes
void GeometryConverter::collectObjects( std::vector<shared_ptr<IfcObjectDefinition> >& object_definitions, std::vector<shared_ptr<IfcObjectPlacement> >& object_placements )
{
	struct Objects
	{
		std::vector<IfcRoot*> m_entities_with_guid;
		std::vector<shared_ptr<IfcObjectDefinition> > m_definitions;
		std::vector<shared_ptr<IfcObjectPlacement> > m_placements;
	};
	const BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities = m_ifc_model->getMapIfcEntities();
	std::vector<Objects> buckets( map_entities.bucket_count() );
	parallelFor( buckets.size(), 1, [&]( size_t ii )
	{
		Objects& objects = buckets[ii];
		const auto end = map_entities.end( ii );
		for( auto it = map_entities.begin( ii ); it != end; ++it )
		{
			if( IfcRoot* root = fastDynamicCast<IfcRoot>( it->second.get() ) )
			{
				if( !getGuid( *root ).empty() )
				{
					objects.m_entities_with_guid.push_back( root );
				}
				if( shared_ptr<IfcObjectDefinition> object_definition = fastDynamicPointerCast<IfcObjectDefinition>( it->second ) )
				{
					objects.m_definitions.push_back( std::move( object_definition ) );
				}
			}
			else if( shared_ptr<IfcObjectPlacement> placement = fastDynamicPointerCast<IfcObjectPlacement>( it->second ) )
			{
				objects.m_placements.push_back( std::move( placement ) );
			}
		}
	} );

	std::vector<IfcRoot*> entities_with_guid;
	for( Objects& objects : buckets )
	{
		moveToEnd( entities_with_guid, objects.m_entities_with_guid );
		moveToEnd( object_definitions, objects.m_definitions );
		moveToEnd( object_placements, objects.m_placements );
	}

	// the new GlobalId depends only on the old one and the tag, so the result is always the same for a file
	const GuidList existing_guids( entities_with_guid );
	std::unordered_set<std::string> new_guids;
	const auto set_new_guid = [&]( IfcRoot& root )
	{
		const std::string name = getGuid( root ) + "#" + std::to_string( root.m_tag );
		std::string guid = createBase64Uuid( name );
		for( int ii = 1; existing_guids.contains( guid ) || !new_guids.insert( guid ).second; ++ii )
		{
			guid = createBase64Uuid( name + "#" + std::to_string( ii ) );
		}
		root.m_GlobalId = std::make_shared<IfcGloballyUniqueId>( guid );
	};

	for( const size_t index : existing_guids.findDuplicates() )
	{
		IfcRoot& root = *entities_with_guid[index];
		const std::string duplicate_guid = getGuid( root );		// copy, because it is replaced
		set_new_guid( root );
		messageCallback( "duplicate GUID in model: " + duplicate_guid + ", replaced by " + getGuid( root ) + " in #" + std::to_string( root.m_tag ), StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, &root );
	}
	for( const shared_ptr<IfcObjectDefinition>& object_definition : object_definitions )
	{
		if( getGuid( *object_definition ).empty() )
		{
			set_new_guid( *object_definition );
			messageCallback( "missing GUID in model, set to " + getGuid( *object_definition ) + " in #" + std::to_string( object_definition->m_tag ), StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, object_definition.get() );
		}
	}
}

void GeometryConverter::setIfcSiteToOrigin( const IfcSite& ifc_site )
{
	const IfcLocalPlacement* local_placement = fastDynamicCast<IfcLocalPlacement>( ifc_site.m_ObjectPlacement.get() );
	const IfcAxis2Placement3D* axis_placement = local_placement ? fastDynamicCast<IfcAxis2Placement3D>( local_placement->m_RelativePlacement.get() ) : nullptr;
	const shared_ptr<IfcCartesianPoint> location = axis_placement ? fastDynamicPointerCast<IfcCartesianPoint>( axis_placement->m_Location ) : shared_ptr<IfcCartesianPoint>();
	vec3 position;
	if( location && PointConverter::convertIfcCartesianPoint( location, position, m_ifc_model->getUnitConverter()->getLengthInMeterFactor() ) )
	{
		constexpr double MAX_DISTANCE = 1000;
		if( position.length2() > MAX_DISTANCE*MAX_DISTANCE )
		{
			std::fill( std::begin( location->m_Coordinates ), std::end( location->m_Coordinates ), 0.0 );
		}
	}
}

void GeometryConverter::convertIfcProductShape( const shared_ptr<ProductShapeData>& product_shape )
{
	product_shape->clearGeometricChildItems();
	product_shape->clearStyleData();
	const shared_ptr<IfcProduct> product = fastDynamicPointerCast<IfcProduct>( product_shape->m_ifc_object_definition.lock() );
	if( !product || !product->m_Representation )
	{
		return;
	}

	for( const shared_ptr<IfcRepresentation>& representation : product->m_Representation->m_Representations )
	{
		if( representation && RepresentationConverter::isPartOfShape( *representation, *product->m_Representation ) )
		{
			const shared_ptr<ItemShapeData> representation_data = std::make_shared<ItemShapeData>();
			m_representation_converter->convertIfcRepresentation( representation, representation_data );
			if( representation_data->m_child_items.size() > 0 )
			{
				product_shape->addGeometricItem( representation_data, product_shape );
			}
		}
	}

	product_shape->m_object_placement = product->m_ObjectPlacement;
	m_representation_converter->getPlacementConverter()->convertIfcObjectPlacement( product->m_ObjectPlacement, product_shape );

	const shared_ptr<StylesConverter>& styles_converter = m_representation_converter->getStylesConverter();
	std::vector<shared_ptr<StyleData> > styles;
	if( const shared_ptr<IfcElement> element = fastDynamicPointerCast<IfcElement>( product ) )
	{
		m_representation_converter->subtractOpenings( element, product_shape );
		styles_converter->convertElementStyle( element, styles );
	}
	for( const shared_ptr<ItemShapeData>& representation_data : product_shape->getGeometricItems() )
	{
		m_representation_converter->getMeshSetCache()->shareMeshSets( *representation_data );
	}
	styles_converter->convertPropertyStyle( product, styles );
	for( const shared_ptr<StyleData>& style : styles )
	{
		product_shape->addStyle( style );
	}
}

/// Sites that are not part of another object are added to the project, buildings and other facilities to the first site, unless they contain it
void GeometryConverter::fixModelHierarchy( const std::vector<shared_ptr<IfcObjectDefinition> >& object_definitions, const shared_ptr<IfcObjectDefinition>& project )
{
	const auto add_to_parent = [&]( const shared_ptr<IfcObjectDefinition>& object, const shared_ptr<IfcObjectDefinition>& parent )
	{
		shared_ptr<IfcRelAggregates> rel_aggregates;
		for( const weak_ptr<IfcRelAggregates>& is_decomposed_by : parent->m_IsDecomposedBy_inverse )
		{
			rel_aggregates = is_decomposed_by.lock();
		}
		if( !rel_aggregates )
		{
			rel_aggregates = std::make_shared<IfcRelAggregates>();
			rel_aggregates->m_GlobalId = std::make_shared<IfcGloballyUniqueId>( createBase64Uuid( getGuid( *parent ) + "#IfcRelAggregates" ) );
			rel_aggregates->m_OwnerHistory = parent->m_OwnerHistory;
			rel_aggregates->m_RelatingObject = parent;
			m_ifc_model->insertEntity( rel_aggregates );
			parent->m_IsDecomposedBy_inverse.push_back( rel_aggregates );
		}
		rel_aggregates->m_RelatedObjects.push_back( object );
		object->m_Decomposes_inverse.push_back( rel_aggregates );
	};

	shared_ptr<IfcObjectDefinition> first_site;
	for( const shared_ptr<IfcObjectDefinition>& object : object_definitions )
	{
		if( object->classID() == IFCSITE )
		{
			if( !first_site )
			{
				first_site = object;
			}
			if( object->m_Decomposes_inverse.empty() )
			{
				add_to_parent( object, project );
			}
		}
	}

	std::vector<shared_ptr<IfcObjectDefinition> > parents_of_site;
	for( shared_ptr<IfcObjectDefinition> parent = first_site ? getParent( *first_site ) : nullptr; parent && parents_of_site.size() < MAX_STRUCTURE_LEVELS; parent = getParent( *parent ) )
	{
		parents_of_site.push_back( parent );
	}
	for( const shared_ptr<IfcObjectDefinition>& object : object_definitions )
	{
		if( object->m_Decomposes_inverse.empty() && fastDynamicCast<IfcFacility>( object.get() ) )
		{
			const bool contains_site = std::find( parents_of_site.begin(), parents_of_site.end(), object ) != parents_of_site.end();
			add_to_parent( object, first_site && !contains_site ? first_site : project );
		}
	}
}

void GeometryConverter::resolveProjectStructure( const shared_ptr<ProductShapeData>& product_data, bool resolveSecondaryStructure )
{
	if( product_data )
	{
		ResolvedGroups resolved_groups;
		resolveStructure( product_data, resolveSecondaryStructure ? &resolved_groups : nullptr );
	}
}

/// \param resolved_groups: if null, the secondary structure is not added
void GeometryConverter::resolveStructure( const shared_ptr<ProductShapeData>& product_data, ResolvedGroups* resolved_groups )
{
	product_data->m_added_to_spatial_structure = true;
	const shared_ptr<IfcObjectDefinition> object = product_data->m_ifc_object_definition.lock();
	if( !object )
	{
		return;
	}

	if( resolved_groups )
	{
		const std::vector<shared_ptr<ProductShapeData> > existing_children = product_data->getChildElements();
		for( const shared_ptr<ProductShapeData>& child : existing_children )
		{
			resolveStructure( child, resolved_groups );
		}
	}

	for( const weak_ptr<IfcRelAggregates>& is_decomposed_by_weak : object->m_IsDecomposedBy_inverse )
	{
		if( const shared_ptr<IfcRelAggregates> is_decomposed_by = is_decomposed_by_weak.lock() )
		{
			addToStructure( is_decomposed_by->m_RelatedObjects, product_data, resolved_groups );
		}
	}
	if( const IfcSpatialElement* spatial_element = fastDynamicCast<IfcSpatialElement>( object.get() ) )
	{
		for( const weak_ptr<IfcRelContainedInSpatialStructure>& contains_elements_weak : spatial_element->m_ContainsElements_inverse )
		{
			if( const shared_ptr<IfcRelContainedInSpatialStructure> contains_elements = contains_elements_weak.lock() )
			{
				auto elements = contains_elements->m_RelatedElements;
				elements.erase( std::remove_if( elements.begin(), elements.end(), [this]( const auto& element ) { return element && isInContainedAssembly( *element ); } ), elements.end() );
				addToStructure( elements, product_data, resolved_groups );
			}
		}
	}

	if( resolved_groups )
	{
		addSecondaryStructure( product_data, *object, *resolved_groups );
	}
}

/// Adds nested objects, objects in systems that serve a building, and the ports of distribution elements
void GeometryConverter::addSecondaryStructure( const shared_ptr<ProductShapeData>& product_data, const IfcObjectDefinition& object, ResolvedGroups& resolved_groups )
{
	for( const weak_ptr<IfcRelNests>& is_nested_by_weak : object.m_IsNestedBy_inverse )
	{
		if( const shared_ptr<IfcRelNests> is_nested_by = is_nested_by_weak.lock() )
		{
			addToStructure( is_nested_by->m_RelatedObjects, product_data, &resolved_groups );
		}
	}
	if( const IfcSpatialElement* spatial_element = fastDynamicCast<const IfcSpatialElement>( &object ) )
	{
		for( const weak_ptr<IfcRelServicesBuildings>& serviced_by_weak : spatial_element->m_ServicedBySystems_inverse )
		{
			const shared_ptr<IfcRelServicesBuildings> serviced_by = serviced_by_weak.lock();
			if( !serviced_by || !serviced_by->m_RelatingSystem )
			{
				continue;
			}
			for( const weak_ptr<IfcRelAssignsToGroup>& is_grouped_by_weak : serviced_by->m_RelatingSystem->m_IsGroupedBy_inverse )
			{
				const shared_ptr<IfcRelAssignsToGroup> is_grouped_by = is_grouped_by_weak.lock();
				if( is_grouped_by && resolved_groups.insert( is_grouped_by.get() ).second )
				{
					addToStructure( is_grouped_by->m_RelatedObjects, product_data, &resolved_groups );
				}
			}
		}
	}
	if( const IfcDistributionElement* distribution_element = fastDynamicCast<const IfcDistributionElement>( &object ) )
	{
		for( const weak_ptr<IfcRelConnectsPortToElement>& has_port_weak : distribution_element->m_HasPorts_inverse )
		{
			if( const shared_ptr<IfcRelConnectsPortToElement> has_port = has_port_weak.lock() )
			{
				addToStructure( std::vector<shared_ptr<IfcPort> >{ has_port->m_RelatingPort }, product_data, &resolved_groups );
			}
		}
	}
}

/// Checks if the object is part of an assembly that has geometry data
bool GeometryConverter::isPartOfProduct( const IfcObjectDefinition& object ) const
{
	const shared_ptr<IfcObjectDefinition> parent = getParent( object );
	return fastDynamicCast<IfcProduct>( parent.get() ) && m_product_shape_data.find( getGuid( *parent ) ) != m_product_shape_data.end();
}

/// Checks if the object is part of an assembly that is in the spatial structure. Some files contain such a part also directly in a storey, but it has only one place in the structure
bool GeometryConverter::isInContainedAssembly( const IfcObjectDefinition& object ) const
{
	shared_ptr<IfcObjectDefinition> parent = getParent( object );
	for( int level = 0; level < MAX_STRUCTURE_LEVELS && parent && m_product_shape_data.find( getGuid( *parent ) ) != m_product_shape_data.end(); ++level )
	{
		const IfcElement* assembly = fastDynamicCast<IfcElement>( parent.get() );
		if( !assembly || !assembly->m_ContainedInStructure_inverse.empty() )
		{
			return assembly != nullptr;
		}
		parent = getParent( *assembly );
	}
	return false;
}

/// Connects an assembly that is not in the spatial structure with its parts, and a spatial element (for example a storey without building) with its elements
void GeometryConverter::addParts( const shared_ptr<ProductShapeData>& product_data, const IfcObjectDefinition& object, int level )
{
	if( !fastDynamicCast<const IfcProduct>( &object ) )
	{
		return;
	}
	const IfcSpatialElement* spatial_element = fastDynamicCast<const IfcSpatialElement>( &object );
	if( level >= MAX_STRUCTURE_LEVELS && ( !object.m_IsDecomposedBy_inverse.empty() || ( spatial_element && !spatial_element->m_ContainsElements_inverse.empty() ) ) )
	{
		messageCallback( "Objects are nested too deeply", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, product_data->m_ifc_object_definition.lock().get() );
		return;
	}
	const auto add_part = [&]( const IfcObjectDefinition& part )
	{
		const auto it_part = m_product_shape_data.find( getGuid( part ) );
		if( it_part != m_product_shape_data.end() && !it_part->second->m_added_to_spatial_structure && it_part->second->m_parent.expired() )
		{
			product_data->addChildProduct( it_part->second, product_data );
			addParts( it_part->second, part, level + 1 );
		}
	};
	for( const weak_ptr<IfcRelAggregates>& is_decomposed_by_weak : object.m_IsDecomposedBy_inverse )
	{
		const shared_ptr<IfcRelAggregates> is_decomposed_by = is_decomposed_by_weak.lock();
		if( !is_decomposed_by )
		{
			continue;
		}
		for( const shared_ptr<IfcObjectDefinition>& part : is_decomposed_by->m_RelatedObjects )
		{
			if( part )
			{
				add_part( *part );
			}
		}
	}
	if( !spatial_element )
	{
		return;
	}
	for( const weak_ptr<IfcRelContainedInSpatialStructure>& contains_elements_weak : spatial_element->m_ContainsElements_inverse )
	{
		const shared_ptr<IfcRelContainedInSpatialStructure> contains_elements = contains_elements_weak.lock();
		if( !contains_elements )
		{
			continue;
		}
		for( const auto& element : contains_elements->m_RelatedElements )
		{
			if( element && !isInContainedAssembly( *element ) )
			{
				add_part( *element );
			}
		}
	}
}

template<typename T>
void GeometryConverter::addToStructure( const std::vector<shared_ptr<T> >& objects, const shared_ptr<ProductShapeData>& parent, ResolvedGroups* resolved_groups )
{
	if( getLevel( *parent ) >= MAX_STRUCTURE_LEVELS && !objects.empty() )
	{
		messageCallback( "Objects are nested too deeply", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, parent->m_ifc_object_definition.lock().get() );
		return;
	}

	const auto find_product_shape = [&]( const shared_ptr<T>& object ) -> const shared_ptr<ProductShapeData>*
	{
		const auto it = object ? m_product_shape_data.find( getGuid( *object ) ) : m_product_shape_data.end();
		return it != m_product_shape_data.end() && !it->second->m_added_to_spatial_structure ? &it->second : nullptr;
	};
	const auto add_product_shape = [&]( const shared_ptr<ProductShapeData>* product_shape )
	{
		if( product_shape && !( *product_shape )->m_added_to_spatial_structure )
		{
			parent->addChildProduct( *product_shape, parent );
			resolveStructure( *product_shape, resolved_groups );
		}
	};

	constexpr size_t MIN_OBJECTS_FOR_THREADS = 1000;
	if( objects.size() < MIN_OBJECTS_FOR_THREADS )
	{
		for( const shared_ptr<T>& object : objects )
		{
			add_product_shape( find_product_shape( object ) );
		}
		return;
	}
	std::vector<const shared_ptr<ProductShapeData>*> product_shapes( objects.size() );
	parallelFor( objects.size(), 128, [&]( size_t ii ) { product_shapes[ii] = find_product_shape( objects[ii] ); } );
	for( const shared_ptr<ProductShapeData>* product_shape : product_shapes )
	{
		add_product_shape( product_shape );
	}
}
