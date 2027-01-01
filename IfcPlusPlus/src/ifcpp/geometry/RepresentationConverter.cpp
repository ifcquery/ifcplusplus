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
#include <cctype>

#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/model/ParallelLoop.h>
#include <ifcpp/model/ParallelProgress.h>

#include "BoxTree.h"
#include "CSG_Adapter.h"
#include "CurveConverter.h"
#include "FaceBuilder.h"
#include "FaceConverter.h"
#include "GeomUtils.h"
#include "MeshOps.h"
#include "MeshSetCache.h"
#include "PlacementConverter.h"
#include "PointConverter.h"
#include "ProfileCache.h"
#include "RepresentationConverter.h"
#include "SolidModelConverter.h"
#include "SplineConverter.h"
#include "StylesConverter.h"
#include "Sweeper.h"

using namespace IFC4X3;
using carve::math::Matrix;

namespace
{
	using MeshSet3 = carve::mesh::MeshSet<3>;

	// limits for invalid files
	constexpr size_t MAX_NESTED_ASSEMBLIES = 200;
	constexpr size_t MAX_NESTED_MAPPED_ITEMS = 100;
	constexpr size_t MAX_ITEMS_OF_NESTED_ITEM = 10000000;		// nested mapped items multiply, so a very small file could need any amount of memory
	constexpr size_t MAX_ITEMS_OF_CYCLIC_ITEM = 1000000;		// lower, because they have to be counted one by one

	vec3 getAxis( const Matrix& matrix, int axis )
	{
		return carve::geom::VECTOR( matrix.m[axis][0], matrix.m[axis][1], matrix.m[axis][2] );
	}

	/// Checks if the matrix has the same scale in all directions, and keeps all angles. It can also mirror the geometry
	bool isSimilarity( const Matrix& matrix )
	{
		constexpr double TOLERANCE = 1.0e-6;
		const vec3 axes[3] = { getAxis( matrix, 0 ), getAxis( matrix, 1 ), getAxis( matrix, 2 ) };
		const double length2 = axes[0].length2();
		const double max_difference = TOLERANCE*length2;
		return length2 > 0.0 && std::abs( axes[1].length2() - length2 ) < max_difference && std::abs( axes[2].length2() - length2 ) < max_difference &&
			std::abs( dot( axes[0], axes[1] ) ) < max_difference && std::abs( dot( axes[0], axes[2] ) ) < max_difference && std::abs( dot( axes[1], axes[2] ) ) < max_difference;
	}

	/// \param identifier: in lower case
	bool hasIdentifier( const IfcRepresentation& representation, const char* identifier )
	{
		std::string text = representation.m_RepresentationIdentifier ? representation.m_RepresentationIdentifier->m_value : std::string();
		std::transform( text.begin(), text.end(), text.begin(), []( unsigned char c ) { return static_cast<char>( std::tolower( c ) ); } );
		return text == identifier;
	}

	/// \return The scale of the drawings that the representation has been made for, for example 0.02 for 1:50. 0 if it is unknown
	double getTargetScale( const IfcRepresentation& representation )
	{
		const IfcGeometricRepresentationSubContext* context = fastDynamicCast<IfcGeometricRepresentationSubContext>( representation.m_ContextOfItems.get() );
		return context && context->m_TargetScale ? context->m_TargetScale->m_value : 0.0;
	}

	/// In IFC2X3, the items of annotations were IfcAnnotationCurveOccurrence etc., the reader converts them to IfcStyledItem. The geometry is the item that has the style
	const shared_ptr<IfcRepresentationItem>& getItemWithGeometry( const shared_ptr<IfcRepresentationItem>& item )
	{
		const IfcStyledItem* styled_item = fastDynamicCast<IfcStyledItem>( item.get() );
		return styled_item && styled_item->m_Item && !fastDynamicCast<IfcStyledItem>( styled_item->m_Item.get() ) ? styled_item->m_Item : item;
	}

	/// Reference to an item in a representation
	struct ItemReference
	{
		const IfcRepresentationItem* m_item;
		const shared_ptr<IfcRepresentationItem>* m_reference;
	};

	void addItems( const shared_ptr<IfcRepresentation>& representation, std::vector<ItemReference>& items )
	{
		if( representation )
		{
			for( const shared_ptr<IfcRepresentationItem>& item : representation->m_Items )
			{
				if( item )
				{
					const shared_ptr<IfcRepresentationItem>& geometry_item = getItemWithGeometry( item );
					items.push_back( { geometry_item.get(), &geometry_item } );
				}
			}
		}
	}

	template<typename Predicate>
	void addItems( const shared_ptr<IfcProductRepresentation>& product_representation, std::vector<ItemReference>& items, Predicate&& is_used )
	{
		if( product_representation )
		{
			for( const shared_ptr<IfcRepresentation>& representation : product_representation->m_Representations )
			{
				if( representation && is_used( *representation ) )
				{
					addItems( representation, items );
				}
			}
		}
	}

	/// Returns null if the mapping source is not valid
	shared_ptr<IfcRepresentation> getMappedRepresentation( const IfcMappedItem& mapped_item )
	{
		return mapped_item.m_MappingSource ? mapped_item.m_MappingSource->m_MappedRepresentation : shared_ptr<IfcRepresentation>();
	}

	/// Checks if the opening is filled by one of the elements, for example by a window
	bool isFilledBy( const IfcFeatureElementSubtraction& opening, const std::vector<const IfcElement*>& elements )
	{
		const IfcOpeningElement* opening_element = fastDynamicCast<const IfcOpeningElement>( &opening );
		if( !opening_element )
		{
			return false;
		}
		const auto& fillings = opening_element->m_HasFillings_inverse;
		return std::any_of( fillings.begin(), fillings.end(), [&elements]( const weak_ptr<IfcRelFillsElement>& rel_fills_weak )
		{
			const shared_ptr<IfcRelFillsElement> rel_fills = rel_fills_weak.lock();
			return rel_fills && std::find( elements.begin(), elements.end(), rel_fills->m_RelatedBuildingElement.get() ) != elements.end();
		} );
	}

	/// Returns the openings of the element, and the openings of all elements it is a part of
	std::vector<shared_ptr<IfcFeatureElementSubtraction> > getOpenings( const IfcElement* element )
	{
		std::vector<shared_ptr<IfcFeatureElementSubtraction> > openings;
		std::vector<const IfcElement*> visited;
		while( element && visited.size() < MAX_NESTED_ASSEMBLIES && std::find( visited.begin(), visited.end(), element ) == visited.end() )
		{
			visited.push_back( element );
			for( const weak_ptr<IfcRelVoidsElement>& rel_voids_weak : element->m_HasOpenings_inverse )
			{
				const shared_ptr<IfcRelVoidsElement> rel_voids = rel_voids_weak.lock();
				if( rel_voids && rel_voids->m_RelatedOpeningElement && rel_voids->m_RelatedOpeningElement->m_Representation && !isFilledBy( *rel_voids->m_RelatedOpeningElement, visited ) )
				{
					openings.push_back( rel_voids->m_RelatedOpeningElement );
				}
			}

			if( fastDynamicCast<const IfcFastener>( element ) || fastDynamicCast<const IfcMechanicalFastener>( element ) )
			{
				break;		// a bolt is in the hole of its assembly
			}
			const IfcElement* assembly = nullptr;
			for( const weak_ptr<IfcRelAggregates>& rel_aggregates_weak : element->m_Decomposes_inverse )
			{
				if( const shared_ptr<IfcRelAggregates> rel_aggregates = rel_aggregates_weak.lock() )
				{
					assembly = fastDynamicCast<IfcElement>( rel_aggregates->m_RelatingObject.get() );
				}
			}
			element = assembly;
		}
		return openings;
	}

	/// Finds the items that are necessary to convert mapped items, including mapped items in mapped representations
	class MappedItemVisitor
	{
	public:
		struct Properties					// small, because there can be one for each product
		{
			uint32_t m_num_items = 0;		// items of the mapped representation, including the items of nested mapped items. Not more than MAX_ITEMS_OF_NESTED_ITEM + 1
			uint16_t m_level = 0;			// nesting level. Level 1 depends only on items that are not mapped. 0 if the item is not completely visited yet
			bool m_is_valid = true;			// false if the item contains itself or an item that contains itself, or if items are nested too deeply
		};
		std::vector<ItemReference> m_items;									// one entry for each time that an item is needed
		std::unordered_map<const IfcMappedItem*, Properties> m_mapped_items;
		bool m_is_valid = true;												// false if there are items that are not valid or too big

		Properties visit( const IfcMappedItem* mapped_item, size_t depth )
		{
			const auto result = m_mapped_items.emplace( mapped_item, Properties() );
			Properties& stored_properties = result.first->second;		// stays valid if other items are added
			if( !result.second )
			{
				Properties properties = stored_properties;
				properties.m_is_valid &= properties.m_level > 0;
				return properties;
			}

			Properties properties;
			properties.m_level = 1;
			properties.m_is_valid = depth <= MAX_NESTED_MAPPED_ITEMS;
			if( properties.m_is_valid )
			{
				const size_t begin = m_items.size();
				addItems( getMappedRepresentation( *mapped_item ), m_items );
				const size_t end = m_items.size();
				size_t num_items = end - begin;
				for( size_t ii = begin; ii < end; ++ii )
				{
					if( const IfcMappedItem* child_item = fastDynamicCast<const IfcMappedItem>( m_items[ii].m_item ) )
					{
						const Properties child = visit( child_item, depth + 1 );
						properties.m_level = std::max( properties.m_level, static_cast<uint16_t>( child.m_level + 1 ) );
						num_items += isTooBig( child ) ? 0 : child.m_num_items;		// too big items are skipped
						properties.m_is_valid &= child.m_is_valid;
					}
				}
				properties.m_num_items = static_cast<uint32_t>( std::min( num_items, MAX_ITEMS_OF_NESTED_ITEM + 1 ) );
			}
			m_is_valid &= properties.m_is_valid && !isTooBig( properties );
			stored_properties = properties;
			return properties;
		}

		/// Only necessary if m_is_valid is false. Finds the items that have to be skipped because they are too big, and the items that can not be shared, because it is not known
		/// how often they are needed. Then m_items contains only the items that are needed without the skipped ones
		void handleInvalidItems( const std::vector<ItemReference>& product_items, std::unordered_set<const IfcMappedItem*>& skipped_items, std::unordered_set<const IfcRepresentationItem*>& items_not_shared )
		{
			std::vector<ItemReference> invalid_items;
			for( const auto& [mapped_item, properties] : m_mapped_items )
			{
				if( isTooBig( properties ) )
				{
					skipped_items.insert( mapped_item );
				}
				if( !properties.m_is_valid )
				{
					invalid_items.push_back( { mapped_item, nullptr } );
					items_not_shared.insert( mapped_item );
				}
			}
			std::unordered_set<const IfcMappedItem*> counted_items;
			for( const ItemReference& item : product_items )
			{
				const IfcMappedItem* mapped_item = items_not_shared.count( item.m_item ) > 0 ? fastDynamicCast<const IfcMappedItem>( item.m_item ) : nullptr;
				if( mapped_item && skipped_items.count( mapped_item ) == 0 && counted_items.insert( mapped_item ).second )
				{
					std::vector<const IfcRepresentation*> path;
					if( countItems( *mapped_item, path, MAX_ITEMS_OF_CYCLIC_ITEM ) >= MAX_ITEMS_OF_CYCLIC_ITEM )
					{
						skipped_items.insert( mapped_item );
					}
				}
			}
			for( const ItemReference& item : collectItems( invalid_items, skipped_items ) )
			{
				items_not_shared.insert( item.m_item );
			}
			m_items = collectItems( product_items, skipped_items );
		}

	private:
		static bool isTooBig( const Properties& properties ) { return properties.m_level > 1 && properties.m_num_items > MAX_ITEMS_OF_NESTED_ITEM; }

		/// Counts the items in the same way as they are converted, see convertIfcMappedItem. Stops at the limit
		static size_t countItems( const IfcMappedItem& mapped_item, std::vector<const IfcRepresentation*>& path, size_t limit )
		{
			const shared_ptr<IfcRepresentation> representation = getMappedRepresentation( mapped_item );
			if( !representation || path.size() > MAX_NESTED_MAPPED_ITEMS || std::find( path.begin(), path.end(), representation.get() ) != path.end() )
			{
				return 0;
			}
			path.push_back( representation.get() );
			std::vector<ItemReference> items;
			addItems( representation, items );
			size_t num_items = 0;
			for( size_t ii = 0; ii < items.size() && num_items < limit; ++ii )
			{
				++num_items;
				if( const IfcMappedItem* child_item = fastDynamicCast<const IfcMappedItem>( items[ii].m_item ) )
				{
					num_items += countItems( *child_item, path, limit - num_items );
				}
			}
			path.pop_back();
			return num_items;
		}

		/// Returns the items of all mapped representations that are needed for the given items. Each mapped item is converted once
		static std::vector<ItemReference> collectItems( const std::vector<ItemReference>& start_items, const std::unordered_set<const IfcMappedItem*>& skipped_items )
		{
			std::vector<ItemReference> items;
			std::unordered_set<const IfcMappedItem*> visited;
			const auto add_mapped_item = [&]( const IfcRepresentationItem* item )
			{
				const IfcMappedItem* mapped_item = fastDynamicCast<const IfcMappedItem>( item );
				if( mapped_item && skipped_items.count( mapped_item ) == 0 && visited.insert( mapped_item ).second )
				{
					addItems( getMappedRepresentation( *mapped_item ), items );
				}
			};
			for( const ItemReference& item : start_items )
			{
				add_mapped_item( item.m_item );
			}
			for( size_t ii = 0; ii < items.size(); ++ii )
			{
				add_mapped_item( items[ii].m_item );
			}
			return items;
		}
	};

	/// Box of the item in the coordinate system that is given by the matrix. The corners are transformed, so it can be bigger than necessary
	AxisAlignedBox getTransformedBox( const ItemShapeData& item, const Matrix& matrix )
	{
		carve::geom::aabb<3> item_box;
		std::unordered_set<ItemShapeData*> visited;
		item.computeItemBoundingBox( item_box, visited );
		AxisAlignedBox box;
		for( int corner = 0; corner < 8 && !item_box.isEmpty(); ++corner )
		{
			const vec3 offset = carve::geom::VECTOR( corner & 1 ? item_box.extent.x : -item_box.extent.x, corner & 2 ? item_box.extent.y : -item_box.extent.y, corner & 4 ? item_box.extent.z : -item_box.extent.z );
			box.extend( matrix * ( item_box.pos + offset ) );
		}
		return box;
	}

	void addPolyline( const std::vector<vec3>& points, ItemShapeData& item_data )
	{
		if( points.size() > 0 )
		{
			shared_ptr<carve::input::PolylineSetData> polyline = std::make_shared<carve::input::PolylineSetData>();
			polyline->beginPolyline();
			for( const vec3& point : points )
			{
				polyline->addPolylineIndex( static_cast<int>( polyline->addVertex( point ) ) );
			}
			item_data.m_polylines.push_back( polyline );
		}
	}

	void addMeshes( const ItemShapeData& item_data, std::vector<shared_ptr<MeshSet3> >& meshes )
	{
		meshes.insert( meshes.end(), item_data.m_meshsets.begin(), item_data.m_meshsets.end() );
		meshes.insert( meshes.end(), item_data.m_meshsets_open.begin(), item_data.m_meshsets_open.end() );
		for( const shared_ptr<ItemShapeData>& child : item_data.m_child_items )
		{
			addMeshes( *child, meshes );
		}
	}

	/// Checks if there is material of the element in the middle of the opening. Solids inside of the opening are ignored, since the shape of a wall can also contain its windows and doors.
	/// Open meshes are ignored, because they don't have an inside
	bool isFilledWithMaterial( const MeshSet3& opening, const MeshSet3& element )
	{
		const carve::geom::aabb<3> opening_box = opening.getAABB();
		const carve::geom::aabb<3> element_box = element.getAABB();
		const vec3 opening_min = opening_box.minPoint(), opening_max = opening_box.maxPoint();
		const vec3 element_min = element_box.minPoint(), element_max = element_box.maxPoint();
		vec3 center;
		for( size_t ii = 0; ii < 3; ++ii )
		{
			const double min = std::max( opening_min[ii], element_min[ii] );
			const double max = std::min( opening_max[ii], element_max[ii] );
			if( min >= max )
			{
				return false;
			}
			center[ii] = 0.5*( min + max );
		}

		const double tolerance = 0.1*opening_box.extent.length();	// the frame of a window can be slightly bigger than the opening
		int winding_number = 0;
		for( const carve::mesh::Mesh<3>* mesh : element.meshes )
		{
			if( !mesh->isClosed() || ( !mesh->isNegative() && opening_box.completelyContains( mesh->getAABB(), tolerance ) ) )
			{
				continue;
			}
			for( const carve::mesh::Face<3>* face : mesh->faces )
			{
				winding_number += MeshOps::countCrossings( *face, center );
			}
		}
		return winding_number != 0;
	}

	/// \param excluded_meshes: openings with the identifier "Reference". These should be excluded from the shape of the element already, but there are files with the complete element
	void subtractMeshes( ItemShapeData& item_data, const std::vector<shared_ptr<MeshSet3> >& meshes, const std::vector<shared_ptr<MeshSet3> >& excluded_meshes, const GeomProcessingParams& params )
	{
		std::vector<shared_ptr<MeshSet3> > operands( meshes );
		std::copy_if( excluded_meshes.begin(), excluded_meshes.end(), std::back_inserter( operands ), [&item_data]( const shared_ptr<MeshSet3>& opening )
		{
			const auto is_filled = [&opening]( const shared_ptr<MeshSet3>& element ) { return isFilledWithMaterial( *opening, *element ); };
			return std::any_of( item_data.m_meshsets.begin(), item_data.m_meshsets.end(), is_filled ) || std::any_of( item_data.m_meshsets_open.begin(), item_data.m_meshsets_open.end(), is_filled );
		} );
		CSG_Adapter::computeCSG( item_data, operands, MeshBoolean::Operation::A_MINUS_B, params );
		for( const shared_ptr<ItemShapeData>& child : item_data.m_child_items )
		{
			subtractMeshes( *child, meshes, excluded_meshes, params );
		}
	}
}

RepresentationConverter::RepresentationConverter( const shared_ptr<GeometrySettings>& geom_settings, const shared_ptr<UnitConverter>& unit_converter )
	: m_geom_settings( geom_settings ), m_unit_converter( unit_converter )
{
	m_styles_converter = std::make_shared<StylesConverter>();
	m_point_converter = std::make_shared<PointConverter>( m_unit_converter );
	m_spline_converter = std::make_shared<SplineConverter>( m_geom_settings, m_point_converter );
	m_sweeper = std::make_shared<Sweeper>( m_geom_settings, m_unit_converter );
	m_placement_converter = std::make_shared<PlacementConverter>( m_unit_converter );
	m_curve_converter = std::make_shared<CurveConverter>( m_geom_settings, m_placement_converter, m_point_converter, m_spline_converter );
	m_placement_converter->setCurveConverter( m_curve_converter );
	m_profile_cache = std::make_shared<ProfileCache>( m_curve_converter );
	m_face_converter = std::make_shared<FaceConverter>( m_geom_settings, m_unit_converter, m_curve_converter, m_sweeper, m_profile_cache );
	m_solid_converter = std::make_shared<SolidModelConverter>( m_geom_settings, m_point_converter, m_curve_converter, m_face_converter, m_profile_cache, m_sweeper, m_styles_converter );
	m_meshset_cache = std::make_shared<MeshSetCache>();

	// this redirects the messages from all converters to the callback of RepresentationConverter
	m_point_converter->setMessageTarget( this );
	m_sweeper->setMessageTarget( this );
	m_placement_converter->setMessageTarget( this );
	m_curve_converter->setMessageTarget( this );
	m_profile_cache->setMessageTarget( this );
	m_face_converter->setMessageTarget( this );
	m_solid_converter->setMessageTarget( this );
}

RepresentationConverter::~RepresentationConverter()
{
	m_point_converter->setMessageTarget( nullptr );
	m_sweeper->setMessageTarget( nullptr );
	m_placement_converter->setMessageTarget( nullptr );
	m_curve_converter->setMessageTarget( nullptr );
	m_profile_cache->setMessageTarget( nullptr );
	m_face_converter->setMessageTarget( nullptr );
	m_solid_converter->setMessageTarget( nullptr );
}

void RepresentationConverter::setUnitConverter( const shared_ptr<UnitConverter>& unit_converter )
{
	m_unit_converter = unit_converter;
	m_point_converter->setUnitConverter( unit_converter );
	m_sweeper->m_unit_converter = unit_converter;
	m_placement_converter->setUnitConverter( unit_converter );
	m_face_converter->m_unit_converter = unit_converter;
	clearCache();
}

void RepresentationConverter::clearCache()
{
	m_profile_cache->clearProfileCache();
	m_styles_converter->clearStylesCache();
	m_placement_converter->clearCache();
	m_curve_converter->clearCache();
	m_face_converter->clearCache();
	m_meshset_cache->clear();
	m_shared_item_levels.clear();
	m_shared_items.clear();
	m_skipped_items.clear();
	m_entity_messages.clear();
}

void RepresentationConverter::messageCallback( shared_ptr<Message> message )
{
	if( const BuildingEntity* entity = message ? dynamic_cast<BuildingEntity*>( message->m_entity ) : nullptr )
	{
		const std::lock_guard<std::mutex> lock( m_mutex_messages );
		if( !m_entity_messages.insert( std::to_string( entity->m_tag ) + " " + message->m_message_text ).second )
		{
			return;
		}
	}
	StatusCallback::messageCallback( message );
}

bool RepresentationConverter::isPartOfShape( const IfcRepresentation& representation, const IfcProductRepresentation& product_representation )
{
	if( hasIdentifier( representation, "clearance" ) )
	{
		return false;
	}
	// The others are different descriptions of the same body, and several bodies for different scales too. All of them together would have a multiple of the volume
	const bool is_body = hasIdentifier( representation, "body" );
	const bool is_alternative = hasIdentifier( representation, "body-fallback" ) || hasIdentifier( representation, "tessellation" ) || hasIdentifier( representation, "facetation" )
		|| hasIdentifier( representation, "surface" ) || hasIdentifier( representation, "reference" );
	const std::vector<shared_ptr<IfcRepresentation> >& representations = product_representation.m_Representations;
	return ( !is_body && !is_alternative ) || std::none_of( representations.begin(), representations.end(), [&]( const shared_ptr<IfcRepresentation>& other )
	{
		return other && other.get() != &representation && hasIdentifier( *other, "body" ) && !other->m_Items.empty() && ( is_alternative || getTargetScale( *other ) > getTargetScale( representation ) );
	} );
}

size_t RepresentationConverter::findSharedItems( const std::vector<shared_ptr<IfcProduct> >& products )
{
	m_shared_item_levels.clear();
	m_shared_items.clear();
	m_skipped_items.clear();

	// collect all items that are directly used by the products or their openings
	constexpr size_t PRODUCTS_PER_GROUP = 1024;
	std::vector<std::vector<ItemReference> > groups( ( products.size() + PRODUCTS_PER_GROUP - 1 )/PRODUCTS_PER_GROUP );
	parallelFor( groups.size(), 1, [&]( size_t group )
	{
		const size_t end = std::min( ( group + 1 )*PRODUCTS_PER_GROUP, products.size() );
		for( size_t ii = group*PRODUCTS_PER_GROUP; ii < end; ++ii )
		{
			const shared_ptr<IfcProductRepresentation>& product_representation = products[ii]->m_Representation;
			addItems( product_representation, groups[group], [&product_representation]( const IfcRepresentation& representation ) { return isPartOfShape( representation, *product_representation ); } );
			for( const shared_ptr<IfcFeatureElementSubtraction>& opening : getOpenings( fastDynamicCast<IfcElement>( products[ii].get() ) ) )
			{
				addItems( opening->m_Representation, groups[group], []( const IfcRepresentation& ) { return true; } );
			}
		}
	} );

	// mapped items need the items of the mapped representation
	MappedItemVisitor mapped_items;
	std::vector<ItemReference> items;
	for( const std::vector<ItemReference>& group_items : groups )
	{
		items.insert( items.end(), group_items.begin(), group_items.end() );
		for( const ItemReference& item : group_items )
		{
			if( const IfcMappedItem* mapped_item = fastDynamicCast<const IfcMappedItem>( item.m_item ) )
			{
				mapped_items.visit( mapped_item, 1 );
			}
		}
	}
	std::unordered_set<const IfcRepresentationItem*> items_not_shared;
	if( !mapped_items.m_is_valid )
	{
		mapped_items.handleInvalidItems( items, m_skipped_items, items_not_shared );
	}
	items.insert( items.end(), mapped_items.m_items.begin(), mapped_items.m_items.end() );

	parallelSort( items, []( const ItemReference& a, const ItemReference& b ) { return a.m_item < b.m_item; } );
	for( size_t begin = 0, end = 0; begin < items.size(); begin = end )
	{
		while( end < items.size() && items[end].m_item == items[begin].m_item )
		{
			++end;
		}
		if( end - begin > 1 && ( items_not_shared.empty() || items_not_shared.count( items[begin].m_item ) == 0 ) )
		{
			SharedItem& shared_item = m_shared_items[items[begin].m_item];
			shared_item.m_item = *items[begin].m_reference;
			shared_item.m_num_uses = end - begin;

			const IfcMappedItem* mapped_item = fastDynamicCast<const IfcMappedItem>( items[begin].m_item );
			const size_t level = mapped_item ? mapped_items.m_mapped_items[mapped_item].m_level : 0;
			if( m_shared_item_levels.size() <= level )
			{
				m_shared_item_levels.resize( level + 1 );
			}
			m_shared_item_levels[level].push_back( &shared_item );
		}
	}
	return m_shared_items.size();
}

void RepresentationConverter::convertSharedItems( ParallelProgress& progress )
{
	for( const std::vector<SharedItem*>& level : m_shared_item_levels )
	{
		parallelFor( level.size(), 1, [&]( size_t ii )
		{
			if( !isCanceled() )
			{
				level[ii]->m_item_data = convertItem( level[ii]->m_item, RepresentationPath() );
				if( level[ii]->m_item_data )
				{
					m_meshset_cache->shareMeshSets( *level[ii]->m_item_data );
				}
			}
			progress.add( 1 );
		} );
	}
}

void RepresentationConverter::convertIfcRepresentation( const shared_ptr<IfcRepresentation>& representation, const shared_ptr<ItemShapeData>& representation_data )
{
	convertRepresentation( representation, representation_data, RepresentationPath() );
}

void RepresentationConverter::convertRepresentation( const shared_ptr<IfcRepresentation>& representation, const shared_ptr<ItemShapeData>& representation_data, RepresentationPath path )
{
	representation_data->m_ifc_representation = representation;
	path.push_back( representation.get() );

	// the items of big representations are converted in several threads
	const std::vector<shared_ptr<IfcRepresentationItem> >& items = representation->m_Items;
	constexpr size_t ITEMS_PER_THREAD = 64;
	std::vector<shared_ptr<ItemShapeData> > vec_item_data( items.size() );
	parallelFor( items.size(), ITEMS_PER_THREAD, [&]( size_t ii )
	{
		vec_item_data[ii] = getItemData( items[ii], path );
	} );

	for( const shared_ptr<ItemShapeData>& item_data : vec_item_data )
	{
		if( item_data )
		{
			representation_data->addGeometricChildItem( item_data, representation_data );
		}
	}
	addLayerStyles( representation->m_LayerAssignments_inverse, nullptr, *representation_data );
}

/// Returns null if the item has no geometry
shared_ptr<ItemShapeData> RepresentationConverter::getItemData( const shared_ptr<IfcRepresentationItem>& representation_item, const RepresentationPath& path )
{
	if( !representation_item )
	{
		return shared_ptr<ItemShapeData>();
	}
	const shared_ptr<IfcRepresentationItem>& item = getItemWithGeometry( representation_item );		// as in findSharedItems, otherwise the number of uses is wrong
	const auto it_shared = m_shared_items.find( item.get() );
	if( it_shared == m_shared_items.end() )
	{
		return convertItem( item, path );
	}

	SharedItem& shared_item = it_shared->second;
	const shared_ptr<ItemShapeData> item_data = shared_item.m_item_data ? shared_item.m_item_data->createSharedCopy() : shared_ptr<ItemShapeData>();
	if( shared_item.m_num_uses.fetch_sub( 1 ) == 1 )
	{
		// the item is not needed any more
		shared_item.m_item_data.reset();
	}
	return item_data;
}

shared_ptr<ItemShapeData> RepresentationConverter::convertItem( const shared_ptr<IfcRepresentationItem>& item, const RepresentationPath& path )
{
	// ENTITY IfcRepresentationItem ABSTRACT SUPERTYPE OF(ONEOF(IfcGeometricRepresentationItem, IfcMappedItem, IfcStyledItem, IfcTopologicalRepresentationItem))
	shared_ptr<ItemShapeData> item_data = std::make_shared<ItemShapeData>();
	try
	{
		if( const shared_ptr<IfcGeometricRepresentationItem> geom_item = fastDynamicPointerCast<IfcGeometricRepresentationItem>( item ) )
		{
			convertIfcGeometricRepresentationItem( geom_item, item_data );
		}
		else if( const shared_ptr<IfcMappedItem> mapped_item = fastDynamicPointerCast<IfcMappedItem>( item ) )
		{
			convertIfcMappedItem( mapped_item, item_data, path );
		}
		else if( const shared_ptr<IfcTopologicalRepresentationItem> topological_item = fastDynamicPointerCast<IfcTopologicalRepresentationItem>( item ) )
		{
			convertTopologicalRepresentationItem( topological_item, item_data );
		}
		else if( !fastDynamicCast<IfcStyledItem>( item.get() ) )	// a styled item is here only if it has no valid item, see getItemWithGeometry
		{
			messageCallback( "unhandled representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, item.get() );
		}
	}
	catch( std::exception& e )
	{
		messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, "", item.get() );
		return shared_ptr<ItemShapeData>();
	}
	return item_data->isItemShapeEmpty() && item_data->m_child_items.empty() ? shared_ptr<ItemShapeData>() : item_data;
}

void RepresentationConverter::convertIfcMappedItem( const shared_ptr<IfcMappedItem>& mapped_item, const shared_ptr<ItemShapeData>& item_data, const RepresentationPath& path )
{
	const shared_ptr<IfcRepresentation> mapped_representation = getMappedRepresentation( *mapped_item );
	if( !mapped_representation )
	{
		messageCallback( "MappingSource not valid", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, mapped_item.get() );
		return;
	}
	if( std::find( path.begin(), path.end(), mapped_representation.get() ) != path.end() )
	{
		messageCallback( "Cyclic IfcRepresentationMap reference", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, mapped_item.get() );
		return;
	}
	if( path.size() > MAX_NESTED_MAPPED_ITEMS )
	{
		messageCallback( "Mapped items are nested too deeply", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, mapped_item.get() );
		return;
	}
	if( m_skipped_items.count( mapped_item.get() ) > 0 )
	{
		messageCallback( "Nested mapped items have too many items, they are ignored", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, mapped_item.get() );
		return;
	}
	addItemStyles( mapped_item, *item_data );
	addLayerStyles( mapped_item->m_LayerAssignment_inverse, mapped_item.get(), *item_data );
	convertRepresentation( mapped_representation, item_data, path );

	const Matrix map_matrix = m_placement_converter->getMatrix( mapped_item->m_MappingTarget ) * m_placement_converter->getMatrix( mapped_item->m_MappingSource->m_MappingOrigin );
	const double eps = m_geom_settings->getEpsilonMergePoints();
	if( !m_geom_settings->isKeepMappedItemTransforms() )
	{
		item_data->applyTransformToItem( map_matrix, eps, false );
	}
	else if( !isSimilarity( map_matrix ) )
	{
		item_data->bakeTransform( eps );
		item_data->applyTransformToItem( map_matrix, eps, true );
	}
	else if( carve::geom::dotcross( getAxis( map_matrix, 0 ), getAxis( map_matrix, 1 ), getAxis( map_matrix, 2 ) ) < 0.0 )
	{
		// only the mirroring changes the geometry. It is the same for all mirrored items, so they can also share their mesh sets
		const Matrix mirror = Matrix::SCALE( -1.0, 1.0, 1.0 );
		item_data->bakeTransform( eps );
		item_data->applyTransformToItem( mirror, eps, true );
		item_data->m_transform = std::make_shared<const Matrix>( map_matrix*mirror );
	}
	else if( !GeomUtils::isMatrixIdentity( map_matrix ) )
	{
		item_data->m_transform = std::make_shared<const Matrix>( map_matrix );
	}
}

/// Adds the styles of the item. addLayerStyles has to be called after the conversion of the geometry, since a boolean result can get the style of its operands
void RepresentationConverter::addItemStyles( const shared_ptr<IfcRepresentationItem>& item, ItemShapeData& item_data )
{
	if( m_geom_settings->handleStyledItems() )
	{
		std::vector<shared_ptr<StyleData> > styles;
		m_styles_converter->convertRepresentationStyle( item, styles );
		for( const shared_ptr<StyleData>& style : styles )
		{
			item_data.addStyle( style );
		}
	}
}

/// Styles of layers are only used if an item or representation has no own style
void RepresentationConverter::addLayerStyles( const WeakPtrVector<IfcPresentationLayerAssignment>& layer_assignments, const IfcRepresentationItem* item, ItemShapeData& item_data )
{
	if( !item_data.m_styles.empty() || !m_geom_settings->handleLayerAssignments() )
	{
		return;
	}
	std::vector<shared_ptr<StyleData> > styles;
	for( const weak_ptr<IfcPresentationLayerAssignment>& layer_assignment_weak : layer_assignments )
	{
		const shared_ptr<IfcPresentationLayerAssignment> layer_assignment = layer_assignment_weak.lock();
		if( const IfcPresentationLayerWithStyle* layer_with_style = fastDynamicCast<IfcPresentationLayerWithStyle>( layer_assignment.get() ) )
		{
			m_styles_converter->convertIfcPresentationStyles( layer_with_style->m_LayerStyles, item, styles );
		}
	}
	for( const shared_ptr<StyleData>& style : styles )
	{
		item_data.addStyle( style );
	}
}

void RepresentationConverter::convertIfcGeometricRepresentationItem( const shared_ptr<IfcGeometricRepresentationItem>& geom_item, shared_ptr<ItemShapeData>& item_data )
{
	// ENTITY IfcGeometricRepresentationItem ABSTRACT SUPERTYPE OF(ONEOF(IfcAnnotationFillArea, IfcBooleanResult, IfcBoundingBox, IfcCartesianPointList, IfcCartesianTransformationOperator,
	//	IfcCsgPrimitive3D, IfcCurve, IfcDirection, IfcFaceBasedSurfaceModel, IfcFillAreaStyleHatching, IfcFillAreaStyleTiles, IfcGeometricSet, IfcHalfSpaceSolid, IfcLightSource, IfcPlacement,
	//	IfcPlanarExtent, IfcPoint, IfcSectionedSpine, IfcSegment, IfcShellBasedSurfaceModel, IfcSolidModel, IfcSurface, IfcTessellatedItem, IfcTextLiteral, IfcVector))
	if( geom_item->classID() == IFCBOUNDINGBOX )
	{
		return;
	}
	const IfcSegment* segment = fastDynamicCast<IfcSegment>( geom_item.get() );
	if( segment && !segment->m_UsingCurves_inverse.empty() )
	{
		return;		// representation of an IfcAlignmentSegment: it is drawn with the complete curve of the IfcAlignment
	}
	addItemStyles( geom_item, *item_data );

	if( const shared_ptr<IfcSolidModel> solid_model = fastDynamicPointerCast<IfcSolidModel>( geom_item ) )
	{
		m_solid_converter->convertIfcSolidModel( solid_model, item_data );
	}
	else if( const shared_ptr<IfcBooleanResult> boolean_result = fastDynamicPointerCast<IfcBooleanResult>( geom_item ) )
	{
		m_solid_converter->convertIfcBooleanResult( boolean_result, item_data );
	}
	else if( const shared_ptr<IfcTessellatedItem> tessellated_item = fastDynamicPointerCast<IfcTessellatedItem>( geom_item ) )
	{
		m_solid_converter->convertTesselatedItem( tessellated_item, item_data );
	}
	else if( const shared_ptr<IfcFaceBasedSurfaceModel> surface_model = fastDynamicPointerCast<IfcFaceBasedSurfaceModel>( geom_item ) )
	{
		for( const shared_ptr<IfcConnectedFaceSet>& face_set : surface_model->m_FbsmFaces )
		{
			if( face_set )
			{
				m_face_converter->convertIfcFaceList( face_set->m_CfsFaces, item_data, FaceConverter::SHELL_TYPE_UNKONWN );
			}
		}
	}
	else if( const shared_ptr<IfcShellBasedSurfaceModel> shell_based_model = fastDynamicPointerCast<IfcShellBasedSurfaceModel>( geom_item ) )
	{
		// TYPE IfcShell = SELECT( IfcClosedShell, IfcOpenShell )
		for( const shared_ptr<IfcShell>& shell : shell_based_model->m_SbsmBoundary )
		{
			if( const IfcConnectedFaceSet* face_set = fastDynamicCast<IfcConnectedFaceSet>( shell.get() ) )
			{
				const bool is_closed = fastDynamicCast<IfcClosedShell>( shell.get() ) != nullptr;
				m_face_converter->convertIfcFaceList( face_set->m_CfsFaces, item_data, is_closed ? FaceConverter::CLOSED_SHELL : FaceConverter::OPEN_SHELL );
			}
		}
	}
	else if( const shared_ptr<IfcCurve> curve = fastDynamicPointerCast<IfcCurve>( geom_item ) )
	{
		addPolyline( m_curve_converter->getCurvePoints( curve ), *item_data );
	}
	else if( const shared_ptr<IfcGeometricSet> geometric_set = fastDynamicPointerCast<IfcGeometricSet>( geom_item ) )
	{
		// TYPE IfcGeometricSetSelect = SELECT( IfcPoint, IfcCurve, IfcSurface )
		for( const shared_ptr<IfcGeometricSetSelect>& element : geometric_set->m_Elements )
		{
			if( const shared_ptr<IfcCurve> element_curve = fastDynamicPointerCast<IfcCurve>( element ) )
			{
				addPolyline( m_curve_converter->getCurvePoints( element_curve ), *item_data );
			}
			else if( const shared_ptr<IfcSurface> element_surface = fastDynamicPointerCast<IfcSurface>( element ) )
			{
				m_face_converter->convertIfcSurface( element_surface, item_data );
			}
			else if( const shared_ptr<IfcCartesianPoint> element_point = fastDynamicPointerCast<IfcCartesianPoint>( element ) )
			{
				vec3 point;
				if( PointConverter::convertIfcCartesianPoint( element_point, point, m_unit_converter->getLengthInMeterFactor() ) )
				{
					item_data->addPoint( point );
				}
			}
		}
	}
	else if( const shared_ptr<IfcSurface> surface = fastDynamicPointerCast<IfcSurface>( geom_item ) )
	{
		m_face_converter->convertIfcSurface( surface, item_data );
	}
	else if( const shared_ptr<IfcCsgPrimitive3D> csg_primitive = fastDynamicPointerCast<IfcCsgPrimitive3D>( geom_item ) )
	{
		m_solid_converter->convertIfcCsgPrimitive3D( csg_primitive, item_data );
	}
	else if( const shared_ptr<IfcSectionedSpine> sectioned_spine = fastDynamicPointerCast<IfcSectionedSpine>( geom_item ) )
	{
		m_solid_converter->convertIfcSectionedSpine( sectioned_spine, item_data );
	}
	else if( const shared_ptr<IfcTextLiteral> text_literal = fastDynamicPointerCast<IfcTextLiteral>( geom_item ) )
	{
		convertIfcTextLiteral( *text_literal, *item_data );
	}
	else if( const shared_ptr<IfcAnnotationFillArea> fill_area = fastDynamicPointerCast<IfcAnnotationFillArea>( geom_item ) )
	{
		PolyInputCache3D poly_cache( m_geom_settings->getEpsilonMergePoints() );
		FaceBuilder face_builder( poly_cache );
		face_builder.addLoop( m_curve_converter->getCurvePoints( fill_area->m_OuterBoundary ) );
		for( const shared_ptr<IfcCurve>& inner_boundary : fill_area->m_InnerBoundaries )
		{
			face_builder.addLoop( m_curve_converter->getCurvePoints( inner_boundary ) );
		}
		face_builder.createFace();
		item_data->addOpenPolyhedron( poly_cache.m_poly_data, GeomProcessingParams( m_geom_settings, geom_item.get(), this ) );
	}
	else if( const shared_ptr<IfcCartesianPoint> cartesian_point = fastDynamicPointerCast<IfcCartesianPoint>( geom_item ) )
	{
		vec3 point;
		if( PointConverter::convertIfcCartesianPoint( cartesian_point, point, m_unit_converter->getLengthInMeterFactor() ) )
		{
			item_data->addPoint( point );
		}
	}
	else
	{
		messageCallback( "Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, geom_item.get() );
	}
	addLayerStyles( geom_item->m_LayerAssignment_inverse, geom_item.get(), *item_data );
}

void RepresentationConverter::convertIfcTextLiteral( const IfcTextLiteral& text_literal, ItemShapeData& item_data )
{
	if( m_geom_settings->isShowTextLiterals() && text_literal.m_Literal )
	{
		shared_ptr<TextItemData> text_item_data = std::make_shared<TextItemData>();
		text_item_data->m_text = text_literal.m_Literal->m_value;
		text_item_data->m_text_position = m_placement_converter->getMatrix( text_literal.m_Placement );
		item_data.m_text_literals.push_back( text_item_data );
	}
}

void RepresentationConverter::convertTopologicalRepresentationItem( const shared_ptr<IfcTopologicalRepresentationItem>& topological_item, shared_ptr<ItemShapeData>& item_data )
{
	// ENTITY IfcTopologicalRepresentationItem ABSTRACT SUPERTYPE OF(ONEOF(IfcConnectedFaceSet, IfcEdge, IfcFace, IfcFaceBound, IfcLoop, IfcPath, IfcVertex))
	addItemStyles( topological_item, *item_data );
	addLayerStyles( topological_item->m_LayerAssignment_inverse, topological_item.get(), *item_data );
	const double length_factor = m_unit_converter->getLengthInMeterFactor();

	if( const shared_ptr<IfcConnectedFaceSet> face_set = fastDynamicPointerCast<IfcConnectedFaceSet>( topological_item ) )
	{
		const bool is_closed = fastDynamicCast<IfcClosedShell>( topological_item.get() ) != nullptr;
		m_face_converter->convertIfcFaceList( face_set->m_CfsFaces, item_data, is_closed ? FaceConverter::CLOSED_SHELL : FaceConverter::SHELL_TYPE_UNKONWN );
	}
	else if( const shared_ptr<IfcFace> face = fastDynamicPointerCast<IfcFace>( topological_item ) )
	{
		m_face_converter->convertIfcFaceList( { face }, item_data, FaceConverter::SHELL_TYPE_UNKONWN );
	}
	else if( const shared_ptr<IfcFaceBound> face_bound = fastDynamicPointerCast<IfcFaceBound>( topological_item ) )
	{
		if( face_bound->m_Bound )
		{
			std::vector<vec3> loop_points;
			m_curve_converter->convertIfcLoop( face_bound->m_Bound, loop_points );
			if( face_bound->m_Orientation && !face_bound->m_Orientation->m_value )
			{
				std::reverse( loop_points.begin(), loop_points.end() );
			}
			PolyInputCache3D poly_cache( m_geom_settings->getEpsilonMergePoints() );
			FaceBuilder face_builder( poly_cache );
			face_builder.addLoop( loop_points );
			face_builder.createFace();
			item_data->addOpenPolyhedron( poly_cache.m_poly_data, GeomProcessingParams( m_geom_settings, topological_item.get(), this ) );
		}
	}
	else if( const shared_ptr<IfcLoop> loop = fastDynamicPointerCast<IfcLoop>( topological_item ) )
	{
		std::vector<vec3> loop_points;
		m_curve_converter->convertIfcLoop( loop, loop_points );
		if( loop_points.size() > 2 )
		{
			loop_points.push_back( vec3( loop_points.front() ) );
		}
		addPolyline( loop_points, *item_data );
	}
	else if( const shared_ptr<IfcEdge> edge = fastDynamicPointerCast<IfcEdge>( topological_item ) )
	{
		std::vector<vec3> edge_points;
		m_curve_converter->convertIfcEdge( edge, edge_points );
		addPolyline( edge_points, *item_data );
	}
	else if( const shared_ptr<IfcPath> path = fastDynamicPointerCast<IfcPath>( topological_item ) )
	{
		for( const shared_ptr<IfcOrientedEdge>& path_edge : path->m_EdgeList )
		{
			std::vector<vec3> edge_points;
			m_curve_converter->convertIfcEdge( path_edge, edge_points );
			addPolyline( edge_points, *item_data );
		}
	}
	else if( const shared_ptr<IfcVertex> vertex = fastDynamicPointerCast<IfcVertex>( topological_item ) )
	{
		vec3 point;
		if( PointConverter::convertIfcVertex( vertex, point, length_factor ) )
		{
			item_data->addPoint( point );
		}
	}
	else
	{
		messageCallback( "Unhandled IFC Representation", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, topological_item.get() );
	}
}

/// Adds the meshes of the opening in the coordinate system of the product, if they overlap with the box of the product: the parts of an assembly get all openings of the assembly
/// \param excluded_meshes: from representations with the identifier "Reference"
void RepresentationConverter::addOpeningMeshes( const shared_ptr<IfcFeatureElementSubtraction>& opening, const shared_ptr<ProductShapeData>& product_shape, const AxisAlignedBox& product_box, std::vector<shared_ptr<MeshSet3> >& meshes,
	std::vector<shared_ptr<MeshSet3> >& excluded_meshes )
{
	shared_ptr<ProductShapeData> opening_shape = std::make_shared<ProductShapeData>();
	m_placement_converter->convertIfcObjectPlacement( opening->m_ObjectPlacement, opening_shape );
	const Matrix relative_transform = opening_shape->getRelativeTransform( product_shape );
	std::vector<std::vector<shared_ptr<MeshSet3> >*> targets;
	for( const shared_ptr<IfcRepresentation>& representation : opening->m_Representation->m_Representations )
	{
		if( representation )
		{
			shared_ptr<ItemShapeData> representation_data = std::make_shared<ItemShapeData>();
			convertIfcRepresentation( representation, representation_data );
			if( !getTransformedBox( *representation_data, relative_transform ).overlaps( product_box ) )
			{
				continue;
			}
			representation_data->bakeTransform( m_geom_settings->getEpsilonMergePoints() );
			opening_shape->addGeometricItem( representation_data, opening_shape );
			targets.push_back( hasIdentifier( *representation, "reference" ) ? &excluded_meshes : &meshes );
		}
	}
	opening_shape->applyTransformToProduct( relative_transform, m_geom_settings->getEpsilonMergePoints(), false, false );

	for( size_t ii = 0; ii < targets.size(); ++ii )
	{
		addMeshes( *opening_shape->getGeometricItems()[ii], *targets[ii] );
	}
}

void RepresentationConverter::subtractOpenings( const shared_ptr<IfcElement>& element, const shared_ptr<ProductShapeData>& product_shape )
{
	const std::vector<shared_ptr<IfcFeatureElementSubtraction> > openings = getOpenings( element.get() );
	if( openings.empty() || !product_shape->hasGeometricRepresentation( false, true, {}, false ) )
	{
		return;
	}

	AxisAlignedBox product_box;
	for( const shared_ptr<ItemShapeData>& representation_data : product_shape->getGeometricItems() )
	{
		product_box.extend( getTransformedBox( *representation_data, Matrix() ) );
	}
	constexpr double MARGIN = 0.001;		// [m] more than the distance that is used by CSG_Adapter
	product_box.addMargin( MARGIN );

	std::vector<shared_ptr<MeshSet3> > opening_meshes;
	std::vector<shared_ptr<MeshSet3> > excluded_meshes;
	for( const shared_ptr<IfcFeatureElementSubtraction>& opening : openings )
	{
		try
		{
			addOpeningMeshes( opening, product_shape, product_box, opening_meshes, excluded_meshes );
		}
		catch( std::exception& e )
		{
			messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, "", opening.get() );
		}
	}
	if( opening_meshes.size() + excluded_meshes.size() > 0 )
	{
		const GeomProcessingParams params( m_geom_settings, element.get(), this );
		for( const shared_ptr<ItemShapeData>& representation_data : product_shape->getGeometricItems() )
		{
			try
			{
				representation_data->bakeTransform( params.epsMergePoints );
				subtractMeshes( *representation_data, opening_meshes, excluded_meshes, params );
			}
			catch( std::exception& e )
			{
				// the product still gets its styles
				messageCallback( e.what(), StatusCallback::MESSAGE_TYPE_ERROR, "", element.get() );
			}
		}
	}
}
