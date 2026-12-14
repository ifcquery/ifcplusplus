/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <ifcpp/model/AttributeObject.h>
#include <ifcpp/model/BuildingObject.h>
#include <ifcpp/reader/ReaderSTEP.h>
#include <ifcpp/writer/WriterSTEP.h>
#include <IfcElement.h>
#include <IfcFace.h>
#include <IfcFeatureElementAddition.h>
#include <IfcFeatureElementSubtraction.h>
#include <IfcIndexedColourMap.h>
#include <IfcIndexedTextureMap.h>
#include <IfcLayeredItem.h>
#include <IfcMaterial.h>
#include <IfcMaterialDefinitionRepresentation.h>
#include <IfcMaterialProperties.h>
#include <IfcPresentationLayerAssignment.h>
#include <IfcProductRepresentationSelect.h>
#include <IfcProfileDef.h>
#include <IfcProfileProperties.h>
#include <IfcProject.h>
#include <IfcRelAdheresToElement.h>
#include <IfcRelAggregates.h>
#include <IfcRelNests.h>
#include <IfcRelProjectsElement.h>
#include <IfcRelVoidsElement.h>
#include <IfcRepresentationItem.h>
#include <IfcShapeAspect.h>
#include <IfcStyledItem.h>
#include <IfcSurfaceFeature.h>
#include <IfcTessellatedFaceSet.h>
#include <IfcTextureMap.h>
#include "ModelWriter.h"

using namespace IFC4X3;

namespace
{
	using EntitySet = std::unordered_set<const BuildingEntity*>;
	using Attributes = std::vector<std::pair<std::string, shared_ptr<BuildingObject> > >;

	void addEntities( const shared_ptr<BuildingObject>& value, std::vector<const BuildingEntity*>& entities )
	{
		if( const AttributeObjectVector* list = dynamic_cast<const AttributeObjectVector*>( value.get() ) )
		{
			for( const shared_ptr<BuildingObject>& element : list->m_vec )
			{
				addEntities( element, entities );
			}
		}
		else if( const BuildingEntity* entity = dynamic_cast<const BuildingEntity*>( value.get() ) )
		{
			entities.push_back( entity );
		}
	}

	//\brief All entities that are used as attributes
	std::vector<const BuildingEntity*> getReferences( const BuildingEntity& entity )
	{
		Attributes attributes;
		entity.getAttributes( attributes );
		std::vector<const BuildingEntity*> references;
		for( const auto& [name, value] : attributes )
		{
			addEntities( value, references );
		}
		return references;
	}

	//\brief Some entities add information to others that don't have a reference to them, for example a color to geometry. They are useless without these other entities
	std::vector<const BuildingEntity*> getDescribedEntities( const BuildingEntity& entity )
	{
		std::vector<const BuildingEntity*> result;
		const auto add = [&result]( const shared_ptr<BuildingObject>& described ) { addEntities( described, result ); };
		if( const IfcPresentationLayerAssignment* layer = fastDynamicCast<const IfcPresentationLayerAssignment>( &entity ) )
		{
			for( const shared_ptr<IfcLayeredItem>& item : layer->m_AssignedItems )
			{
				add( dynamic_pointer_cast<BuildingObject>( item ) );
			}
		}
		else if( const IfcStyledItem* styled_item = fastDynamicCast<const IfcStyledItem>( &entity ) )									add( styled_item->m_Item );
		else if( const IfcMaterialDefinitionRepresentation* material = fastDynamicCast<const IfcMaterialDefinitionRepresentation>( &entity ) )	add( material->m_RepresentedMaterial );
		else if( const IfcMaterialProperties* material_properties = fastDynamicCast<const IfcMaterialProperties>( &entity ) )			add( material_properties->m_Material );
		else if( const IfcProfileProperties* profile_properties = fastDynamicCast<const IfcProfileProperties>( &entity ) )				add( profile_properties->m_ProfileDefinition );
		else if( const IfcIndexedColourMap* colour_map = fastDynamicCast<const IfcIndexedColourMap>( &entity ) )						add( colour_map->m_MappedTo );
		else if( const IfcIndexedTextureMap* indexed_texture = fastDynamicCast<const IfcIndexedTextureMap>( &entity ) )					add( indexed_texture->m_MappedTo );
		else if( const IfcTextureMap* texture = fastDynamicCast<const IfcTextureMap>( &entity ) )										add( texture->m_MappedTo );
		else if( const IfcShapeAspect* shape_aspect = fastDynamicCast<const IfcShapeAspect>( &entity ) )								add( dynamic_pointer_cast<BuildingObject>( shape_aspect->m_PartOfProductDefinitionShape ) );
		return result;
	}

	//\brief Adds the entities, and everything that is directly or indirectly used by them
	void addWithReferences( std::vector<const BuildingEntity*> entities, EntitySet& result )
	{
		while( !entities.empty() )
		{
			const BuildingEntity* entity = entities.back();
			entities.pop_back();
			if( result.insert( entity ).second )
			{
				const std::vector<const BuildingEntity*> references = getReferences( *entity );
				entities.insert( entities.end(), references.begin(), references.end() );
			}
		}
	}

	//\brief Adds the object and all its parts and openings
	void addObject( const shared_ptr<IfcObjectDefinition>& object, EntitySet& objects )
	{
		if( !object || fastDynamicCast<IfcProject>( object.get() ) || !objects.insert( object.get() ).second )
		{
			return;
		}
		for( const weak_ptr<IfcRelAggregates>& weak_relation : object->m_IsDecomposedBy_inverse )
		{
			if( const shared_ptr<IfcRelAggregates> relation = weak_relation.lock() )
			{
				for( const shared_ptr<IfcObjectDefinition>& part : relation->m_RelatedObjects )
				{
					addObject( part, objects );
				}
			}
		}
		for( const weak_ptr<IfcRelNests>& weak_relation : object->m_IsNestedBy_inverse )
		{
			if( const shared_ptr<IfcRelNests> relation = weak_relation.lock() )
			{
				for( const shared_ptr<IfcObjectDefinition>& part : relation->m_RelatedObjects )
				{
					addObject( part, objects );
				}
			}
		}
		if( const IfcElement* element = fastDynamicCast<const IfcElement>( object.get() ) )
		{
			for( const weak_ptr<IfcRelVoidsElement>& relation : element->m_HasOpenings_inverse )
			{
				addObject( relation.lock() ? relation.lock()->m_RelatedOpeningElement : nullptr, objects );
			}
			for( const weak_ptr<IfcRelProjectsElement>& relation : element->m_HasProjections_inverse )
			{
				addObject( relation.lock() ? relation.lock()->m_RelatedFeatureElement : nullptr, objects );
			}
			for( const weak_ptr<IfcRelAdheresToElement>& weak_relation : element->m_HasSurfaceFeatures_inverse )
			{
				if( const shared_ptr<IfcRelAdheresToElement> relation = weak_relation.lock() )
				{
					for( const shared_ptr<IfcSurfaceFeature>& feature : relation->m_RelatedSurfaceFeatures )
					{
						addObject( feature, objects );
					}
				}
			}
		}
	}

	//\brief A relationship is useless if one of its attributes has only contained removed objects
	bool hasLostSide( const IfcRelationship& relation, const EntitySet& removed_objects )
	{
		Attributes attributes;
		relation.getAttributes( attributes );
		return std::any_of( attributes.begin(), attributes.end(), [&]( const auto& attribute )
		{
			std::vector<const BuildingEntity*> entities;
			addEntities( attribute.second, entities );
			return !entities.empty() && std::all_of( entities.begin(), entities.end(), [&]( const BuildingEntity* entity ) { return removed_objects.count( entity ) > 0; } );
		} );
	}

	void writeFile( const shared_ptr<BuildingModel>& model, const std::filesystem::path& path )
	{
		std::ofstream stream( path, std::ios::binary );
		if( !stream )
		{
			throw std::runtime_error( "The file can't be created in this folder" );
		}
		WriterSTEP().writeModelToStream( stream, model );
		stream.close();
		if( !stream )
		{
			throw std::runtime_error( "The file can't be written completely. Maybe there is not enough space on the disk" );
		}
	}
}

size_t ModelWriter::removeObjects( BuildingModel& model, const std::vector<int>& object_tags )
{
	auto& map_entities = model.getMapIfcEntities();
	EntitySet removed;		// must not be in the file
	for( const int tag : object_tags )
	{
		const auto it_entity = map_entities.find( tag );
		if( it_entity != map_entities.end() )
		{
			addObject( dynamic_pointer_cast<IfcObjectDefinition>( it_entity->second ), removed );
		}
	}
	const size_t num_objects = removed.size();
	if( num_objects == 0 )
	{
		return 0;
	}

	std::vector<const BuildingEntity*> relations;
	std::vector<std::pair<const BuildingEntity*, std::vector<const BuildingEntity*> > > describing_entities;
	for( const auto& [tag, entity] : map_entities )
	{
		if( const IfcRelationship* relation = fastDynamicCast<const IfcRelationship>( entity.get() ) )
		{
			if( hasLostSide( *relation, removed ) )
			{
				relations.push_back( relation );
			}
		}
		std::vector<const BuildingEntity*> described_entities = getDescribedEntities( *entity );
		if( !described_entities.empty() )
		{
			describing_entities.emplace_back( entity.get(), std::move( described_entities ) );
		}
	}
	removed.insert( relations.begin(), relations.end() );

	// everything that is used by the removed entities is possibly not necessary any more. Other entities remain in the file, also if they have not been used before
	EntitySet candidates;
	addWithReferences( std::vector<const BuildingEntity*>( removed.begin(), removed.end() ), candidates );
	for( size_t num_candidates = 0; num_candidates != candidates.size(); )
	{
		num_candidates = candidates.size();
		for( const auto& [entity, described_entities] : describing_entities )
		{
			if( std::all_of( described_entities.begin(), described_entities.end(), [&]( const BuildingEntity* described ) { return candidates.count( described ) > 0; } ) )
			{
				addWithReferences( { entity }, candidates );
			}
		}
	}

	// find the candidates that are still necessary
	EntitySet used;
	std::vector<const BuildingEntity*> stack;
	const auto addReferences = [&]( const BuildingEntity& entity )
	{
		const std::vector<const BuildingEntity*> described_entities = getDescribedEntities( entity );
		for( const BuildingEntity* reference : getReferences( entity ) )
		{
			const bool is_described = std::find( described_entities.begin(), described_entities.end(), reference ) != described_entities.end();
			if( !is_described && candidates.count( reference ) > 0 && removed.count( reference ) == 0 && used.insert( reference ).second )
			{
				stack.push_back( reference );
			}
		}
	};
	const auto addAllReferences = [&]()
	{
		while( !stack.empty() )
		{
			const BuildingEntity* entity = stack.back();
			stack.pop_back();
			addReferences( *entity );
		}
	};
	for( const auto& [tag, entity] : map_entities )
	{
		const bool is_independent = fastDynamicCast<const IfcObjectDefinition>( entity.get() ) || fastDynamicCast<const IfcRelationship>( entity.get() );
		if( candidates.count( entity.get() ) == 0 )
		{
			addReferences( *entity );
		}
		else if( is_independent && removed.count( entity.get() ) == 0 && used.insert( entity.get() ).second )
		{
			stack.push_back( entity.get() );
		}
	}
	addAllReferences();
	for( size_t num_used = 0; num_used != used.size(); )
	{
		num_used = used.size();
		for( const auto& [entity, described_entities] : describing_entities )
		{
			if( candidates.count( entity ) > 0 && used.count( entity ) == 0
				&& std::any_of( described_entities.begin(), described_entities.end(), [&]( const BuildingEntity* described ) { return used.count( described ) > 0; } ) )
			{
				used.insert( entity );
				stack.push_back( entity );
				addAllReferences();
			}
		}
	}

	// the entities are kept until the end, because the sets contain pointers to them
	std::vector<shared_ptr<BuildingEntity> > unused_entities;
	for( const auto& [tag, entity] : map_entities )
	{
		if( candidates.count( entity.get() ) > 0 && used.count( entity.get() ) == 0 )
		{
			unused_entities.push_back( entity );
		}
	}
	for( const shared_ptr<BuildingEntity>& entity : unused_entities )
	{
		model.removeEntity( entity );
	}
	return num_objects;
}

size_t ModelWriter::writeModel( const shared_ptr<BuildingModel>& model, const std::vector<int>& removed_objects, const std::filesystem::path& path )
{
	std::filesystem::path temporary_path = path;
	temporary_path += ".tmp.ifc";
	try
	{
		writeFile( model, temporary_path );
		size_t num_removed_objects = 0;
		if( !removed_objects.empty() )
		{
			// the file is the copy of the model
			shared_ptr<BuildingModel> copy = std::make_shared<BuildingModel>();
			ReaderSTEP().loadModelFromFile( temporary_path.u8string(), copy );
			if( copy->getMapIfcEntities().size() != model->getMapIfcEntities().size() )
			{
				throw std::runtime_error( "The model can't be copied to remove objects" );
			}
			num_removed_objects = removeObjects( *copy, removed_objects );
			writeFile( copy, temporary_path );
		}
		std::filesystem::rename( temporary_path, path );
		return num_removed_objects;
	}
	catch( ... )
	{
		std::error_code ignored_error;
		std::filesystem::remove( temporary_path, ignored_error );
		throw;
	}
}
