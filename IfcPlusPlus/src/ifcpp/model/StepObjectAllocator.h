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

#include <cstddef>
#include <type_traits>
#include "GlobalDefines.h"

class BuildingEntity;

// Memory for the entities and types of a model. A model consists of millions of small objects. They are created in the order of the file, and most of them are destroyed
// at the same time. So each thread places its objects one behind the other in blocks of 64 KB. Compared to separate heap allocations, this is faster, needs less memory
// because there is no header for each object, and objects that belong together are close to each other. The memory is released in regions of 1 MB, when all objects of a region are
// destroyed.
IFCQUERY_EXPORT void* allocateStepObject( size_t num_bytes );
IFCQUERY_EXPORT void deallocateStepObject( void* memory, size_t num_bytes );

//\brief Calls destroy( object ). In a long chain of entities, each destructor calls the destructor of the next entity. To avoid a stack overflow, only a limited number of these calls is
// nested, the other objects are destroyed one after the other when the first destructor is finished
IFCQUERY_EXPORT void destroyStepObject( void* object, void( *destroy )( void* object ) );

/*\class StepObjectRemovalScope
  \brief Makes it faster to destroy many objects in several threads. As long as such an object exists, the destroyed objects of the current thread are only counted for each region together
*/
class IFCQUERY_EXPORT StepObjectRemovalScope
{
public:
	StepObjectRemovalScope();
	~StepObjectRemovalScope();
	StepObjectRemovalScope( const StepObjectRemovalScope& ) = delete;
	StepObjectRemovalScope& operator=( const StepObjectRemovalScope& ) = delete;
};

//\brief Allocator for std::allocate_shared, see makeStepObject
template<typename T>
class StepObjectAllocator
{
public:
	using value_type = T;

	StepObjectAllocator() = default;
	template<typename U>
	StepObjectAllocator( const StepObjectAllocator<U>& ) {}

	T* allocate( size_t num_objects ) { return static_cast<T*>( allocateStepObject( num_objects*sizeof( T ) ) ); }
	void deallocate( T* memory, size_t num_objects ) { deallocateStepObject( memory, num_objects*sizeof( T ) ); }

	template<typename U>
	void destroy( U* object )
	{
		// types do not refer to other objects. Large objects are not in a region, there are no entities of this size
		if constexpr( std::is_base_of<BuildingEntity, U>::value && sizeof( U ) <= 2048 )
		{
			destroyStepObject( object, []( void* memory ) { static_cast<U*>( memory )->~U(); } );
		}
		else
		{
			object->~U();
		}
	}
};

template<typename T, typename U>
bool operator==( const StepObjectAllocator<T>&, const StepObjectAllocator<U>& ) { return true; }
template<typename T, typename U>
bool operator!=( const StepObjectAllocator<T>&, const StepObjectAllocator<U>& ) { return false; }
