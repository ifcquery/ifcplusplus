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
#include "GlobalDefines.h"

// Memory for the entities and types of a model. A model consists of millions of small objects. They are created in the order of the file, and most of them are destroyed
// at the same time. So each thread places its objects one behind the other in blocks of 64 KB. Compared to separate heap allocations, this is faster, needs less memory
// because there is no header for each object, and objects that belong together are close to each other. The memory is released in regions of 1 MB, when all objects of a region are
// destroyed.
IFCQUERY_EXPORT void* allocateStepObject( size_t num_bytes );
IFCQUERY_EXPORT void deallocateStepObject( void* memory, size_t num_bytes );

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
};

template<typename T, typename U>
bool operator==( const StepObjectAllocator<T>&, const StepObjectAllocator<U>& ) { return true; }
template<typename T, typename U>
bool operator!=( const StepObjectAllocator<T>&, const StepObjectAllocator<U>& ) { return false; }
