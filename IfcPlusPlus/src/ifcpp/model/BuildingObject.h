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

#include "GlobalDefines.h"
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/List2D.h"
#include "ifcpp/model/StepObjectAllocator.h"
#include "ifcpp/model/WeakPtrVector.h"

class StepStream;			// see ifcpp/writer/StepStream.h
struct StepReadContext;		// see ifcpp/reader/ReaderUtil.h
class InverseReferences;	// see ifcpp/model/InverseAttributes.h

enum LogicalEnum { LOGICAL_TRUE, LOGICAL_FALSE, LOGICAL_UNKNOWN };

class IFCQUERY_EXPORT BuildingObject
{
public:
	virtual ~BuildingObject() = default;
	virtual uint32_t classID() const = 0;

	/** \brief Appends the value in STEP format, for example 'text' or #12. If is_select_type is true, the type name is added: IFCLABEL('text') */
	virtual void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const = 0;

	/** \brief Same as writeStepParameter, for std::stringstream */
	void getStepParameter( std::stringstream& stream, bool is_select_type, size_t precision ) const;
};

// ENTITY
class IFCQUERY_EXPORT BuildingEntity : public BuildingObject
{
public:
	BuildingEntity() = default;
	BuildingEntity( int tag ) : m_tag(tag) {}

	/** \brief Class name in upper case, as it is written in STEP files, for example IFCWALL */
	virtual const char* getStepClassName() const = 0;

	/** \brief Appends a line in STEP format to stream, including all attributes. */
	void writeStepLine( StepStream& stream, size_t precision ) const;

	/** \brief Same as writeStepLine, for std::stringstream */
	void getStepLine( std::stringstream& stream, size_t precision ) const;

	/** \brief Appends the reference to this entity, for example #12 */
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;

	/** \brief Reads all attributes from args, which needs to have getNumAttributes() elements. References to other entities are taken from context. */
	void readStepArguments( const std::vector<std::string_view>& args, StepReadContext& context );

	/** \brief Appends all attributes (including inherited attributes), separated by commas. */
	virtual void writeAttributes( StepStream& /*stream*/, size_t /*precision*/ ) const {}

	/** \brief Reads the attributes of this class and its supertypes, called by readStepArguments. */
	virtual void readAttributes( const std::vector<std::string_view>& /*args*/, StepReadContext& /*context*/ ) {}

	/** \brief Number of attributes, including inherited attributes, without inverse attributes */
	virtual uint8_t getNumAttributes() const { return 0; }

	/** \brief Adds all attributes (including inherited attributes) with name and value to vec_attributes. Single attributes can be accessed directly, without this method.*/
	virtual void getAttributes( std::vector<std::pair<std::string, shared_ptr<BuildingObject> > >& /*vec_attributes*/ ) const {}

	/** \brief Same as getAttributes, but for inverse attributes.*/
	virtual void getAttributesInverse( std::vector<std::pair<std::string, shared_ptr<BuildingObject> > >& /*vec_attributes*/ ) const {}

	/** \brief If there is a reference from object a to object b, and b has an inverse reference to a, the inverse reference is established here. ptr_self needs to point to this object.*/
	void setInverseCounterparts( const shared_ptr<BuildingEntity>& ptr_self );

	/** \brief Same as setInverseCounterparts, but the inverse references are only added to the list references.*/
	virtual void collectInverseReferences( const shared_ptr<BuildingEntity>& /*ptr_self*/, InverseReferences& /*references*/ ) const {}

	/** \brief Removes the inverse reference established in setInverseCounterparts.*/
	virtual void unlinkFromInverseCounterparts() {}

	/** \brief Removes all references from the inverse attributes of this entity.*/
	virtual void clearInverseAttributes() {}

	/** \brief Removes entity from all attributes which have an inverse counterpart.*/
	virtual void removeReferencesTo( const BuildingEntity* /*entity*/ ) {}

	/// Entity ID (same as STEP ID)
	int m_tag = -1;
};

/*\brief Same result as dynamic_cast<T*>( object ), but much faster if there are a lot of casts for objects of the same classes.
  The result only depends on the class of the object, so it is stored for a few classes.
*/
template<typename T, typename S>
T* fastDynamicCast( S* object )
{
	struct CastResult
	{
		const std::type_info* m_class;
		ptrdiff_t m_offset;			// from object to the result
		bool m_is_valid;
	};
	static thread_local CastResult results[8] = {};

	if( !object )
	{
		return nullptr;
	}
	const std::type_info* const object_class = &typeid( *object );
	CastResult& result = results[( reinterpret_cast<uintptr_t>( object_class ) >> 4 ) % 8];
	if( result.m_class != object_class )
	{
		T* const target = dynamic_cast<T*>( object );
		result.m_class = object_class;
		result.m_is_valid = target != nullptr;
		result.m_offset = target ? reinterpret_cast<const char*>( target ) - reinterpret_cast<const char*>( object ) : 0;
	}
	using Byte = std::conditional_t<std::is_const<S>::value, const char, char>;
	return result.m_is_valid ? reinterpret_cast<T*>( reinterpret_cast<Byte*>( object ) + result.m_offset ) : nullptr;
}

//\brief Same result as dynamic_pointer_cast<T>( object ), but faster, see fastDynamicCast
template<typename T, typename S>
shared_ptr<T> fastDynamicPointerCast( const shared_ptr<S>& object )
{
	T* const target = fastDynamicCast<T>( object.get() );
	return target ? shared_ptr<T>( object, target ) : shared_ptr<T>();
}

//\brief All entities and types of a model are created here, with one memory allocation for object and reference count.
template<typename T, typename... Args>
shared_ptr<T> makeStepObject( Args&&... args )
{
	return std::allocate_shared<T>( StepObjectAllocator<T>(), std::forward<Args>( args )... );
}
