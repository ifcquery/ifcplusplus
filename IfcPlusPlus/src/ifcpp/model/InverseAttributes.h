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

#include <algorithm>
#include <new>
#include <type_traits>
#include <vector>
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/WeakPtrVector.h"

// Functions for collectInverseReferences, unlinkFromInverseCounterparts and removeReferencesTo of the IFC entities.
// If entity a has an attribute that refers to entity b, then b can have an inverse attribute that refers to a.

/*\class InverseReferences
  \brief Collects references that need to be added to inverse attributes.
  An inverse attribute is changed by all entities that refer to its owner. To process the entities in several threads, the references are collected first, and
  added to the attributes afterwards. They are divided into groups: all references for the same attribute are in the same group, so that each group can be
  processed by another thread.
*/
class InverseReferences
{
public:
	static constexpr size_t NUM_GROUPS = 32;

	template<typename InverseAttribute, typename T>
	void add( InverseAttribute& inverse_attribute, const shared_ptr<T>& self )
	{
		static_assert( sizeof( weak_ptr<T> ) == sizeof( Reference::m_self ) && alignof( weak_ptr<T> ) == alignof( weak_ptr<void> ), "all weak_ptr types have the same layout" );
		Reference reference;
		reference.m_inverse_attribute = &inverse_attribute;
		reference.m_moveToAttribute = moveToAttribute<InverseAttribute, T>;
		new( reference.m_self ) weak_ptr<T>( self );
		const size_t attribute_id = reinterpret_cast<uintptr_t>( &inverse_attribute )/sizeof( void* );
		m_groups[( attribute_id ^ ( attribute_id >> 5 ) ) % NUM_GROUPS].push_back( reference );
	}

	//\brief Adds the references of one group to the inverse attributes, in the same order as they have been collected
	void moveToAttributes( size_t group )
	{
		for( Reference& reference : m_groups[group] )
		{
			reference.m_moveToAttribute( reference.m_inverse_attribute, reference.m_self );
		}
		m_groups[group].clear();
	}

private:
	struct Reference
	{
		void* m_inverse_attribute;
		void( *m_moveToAttribute )( void* inverse_attribute, void* self );
		alignas( weak_ptr<void> ) unsigned char m_self[sizeof( weak_ptr<void> )];		// weak_ptr<T>, the type is only known in moveToAttribute
	};

	template<typename InverseAttribute, typename T>
	static void moveToAttribute( void* inverse_attribute, void* self )
	{
		weak_ptr<T>* const reference = std::launder( static_cast<weak_ptr<T>*>( self ) );
		InverseAttribute& target = *static_cast<InverseAttribute*>( inverse_attribute );
		if constexpr( std::is_same_v<InverseAttribute, weak_ptr<T> > )
		{
			target = std::move( *reference );
		}
		else
		{
			target.push_back( std::move( *reference ) );
		}
		reference->~weak_ptr<T>();
	}

	std::vector<Reference> m_groups[NUM_GROUPS];
};

template<typename T>
void removeInverse( weak_ptr<T>& inverse_attribute, const T* self )
{
	if( inverse_attribute.lock().get() == self )
	{
		inverse_attribute.reset();
	}
}

//\brief Removes self, and also references to objects that do not exist any more
template<typename T>
void removeInverse( WeakPtrVector<T>& inverse_attribute, const T* self )
{
	const auto isObsolete = [self]( const weak_ptr<T>& reference )
		{
			const shared_ptr<T> object = reference.lock();
			return !object || object.get() == self;
		};
	inverse_attribute.erase( std::remove_if( inverse_attribute.begin(), inverse_attribute.end(), isObsolete ), inverse_attribute.end() );
}

//\brief T can be an entity or a select type, so the addresses are compared in the common base class
template<typename T>
bool isSameObject( const shared_ptr<T>& object, const BuildingEntity* entity )
{
	return static_cast<const BuildingObject*>( object.get() ) == static_cast<const BuildingObject*>( entity );
}

template<typename T>
void removeReference( shared_ptr<T>& attribute, const BuildingEntity* entity )
{
	if( isSameObject( attribute, entity ) )
	{
		attribute.reset();
	}
}

template<typename T>
void removeReference( std::vector<shared_ptr<T> >& attribute, const BuildingEntity* entity )
{
	const auto isEntity = [entity]( const shared_ptr<T>& object ) { return isSameObject( object, entity ); };
	attribute.erase( std::remove_if( attribute.begin(), attribute.end(), isEntity ), attribute.end() );
}
