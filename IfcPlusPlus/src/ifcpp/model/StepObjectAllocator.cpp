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

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#include "ifcpp/model/StepObjectAllocator.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The memory is reserved in regions of 1 MB, because it takes a lot of time to release many small parts. A region is divided into blocks of 64 KB, which are only committed when they
// are needed. The address of a block is a multiple of its size, so the block of an object can be found without a header for each object.
static const size_t BLOCK_SIZE = 64*1024;
static const size_t NUM_BLOCKS_PER_REGION = 16;
static const size_t OBJECT_ALIGNMENT = 8;
static const size_t MAX_OBJECT_SIZE = BLOCK_SIZE/16;
static const uint32_t USED_BY_THREAD = 1u << 31;

//\brief Located at the begin of each block
struct BlockHeader
{
	struct MemoryRegion* m_region;
};

//\brief Located in the first block of the region, behind BlockHeader
struct MemoryRegion
{
	// Number of objects in the region that have not been destroyed. As long as a thread creates objects in the region, only the destroyed objects are counted: USED_BY_THREAD - num_destroyed
	std::atomic<uint32_t> m_num_objects{ USED_BY_THREAD };
};
static_assert( sizeof( BlockHeader ) <= OBJECT_ALIGNMENT && sizeof( MemoryRegion ) <= OBJECT_ALIGNMENT, "the objects are placed behind the headers" );

static void* reserveRegion()
{
#ifdef _WIN32
	void* memory = VirtualAlloc( nullptr, NUM_BLOCKS_PER_REGION*BLOCK_SIZE, MEM_RESERVE, PAGE_READWRITE );		// addresses are always multiples of 64 KB
#else
	void* memory = std::aligned_alloc( BLOCK_SIZE, NUM_BLOCKS_PER_REGION*BLOCK_SIZE );
#endif
	if( !memory )
	{
		throw std::bad_alloc();
	}
	return memory;
}

static void commitBlock( [[maybe_unused]] void* block )
{
#ifdef _WIN32
	if( !VirtualAlloc( block, BLOCK_SIZE, MEM_COMMIT, PAGE_READWRITE ) )
	{
		throw std::bad_alloc();
	}
#endif
}

static void releaseRegion( void* memory )
{
#ifdef _WIN32
	VirtualFree( memory, 0, MEM_RELEASE );
#else
	std::free( memory );
#endif
}

static void removeObjects( MemoryRegion* region, uint32_t num_objects )
{
	if( region->m_num_objects.fetch_sub( num_objects, std::memory_order_acq_rel ) == num_objects )
	{
		releaseRegion( reinterpret_cast<char*>( region ) - OBJECT_ALIGNMENT );
	}
}

static MemoryRegion* getRegion( const void* object )
{
	const uintptr_t address = reinterpret_cast<uintptr_t>( object );
	return reinterpret_cast<const BlockHeader*>( address - address % BLOCK_SIZE )->m_region;
}

//\brief Objects that have been destroyed by the current thread, but are not subtracted from the counter of their region yet. The counter is shared by all threads, so it takes much more time to change it
struct RemovedObjects
{
	MemoryRegion* m_region;
	uint32_t m_num_objects;
	bool m_is_active;		// see StepObjectRemovalScope
};
static thread_local RemovedObjects removed_objects = {};

static void finishRemovedObjects()
{
	if( removed_objects.m_num_objects > 0 )
	{
		removeObjects( removed_objects.m_region, removed_objects.m_num_objects );
	}
	removed_objects.m_region = nullptr;
	removed_objects.m_num_objects = 0;
}

//\brief Region that is used by the current thread to create objects
class CurrentRegion
{
public:
	~CurrentRegion() { finishRegion(); }

	void* allocate( size_t num_bytes )
	{
		if( m_position + num_bytes > BLOCK_SIZE )
		{
			beginBlock();
		}
		void* const memory = m_block + m_position;
		m_position += num_bytes;
		++m_num_objects;
		return memory;
	}

private:
	void beginBlock()
	{
		if( m_region && m_num_blocks < NUM_BLOCKS_PER_REGION )
		{
			commitBlock( m_block + BLOCK_SIZE );
			m_block += BLOCK_SIZE;
			m_position = OBJECT_ALIGNMENT;
			++m_num_blocks;
		}
		else
		{
			finishRegion();
			char* const memory = static_cast<char*>( reserveRegion() );
			try
			{
				commitBlock( memory );
			}
			catch( std::bad_alloc& )
			{
				releaseRegion( memory );
				throw;
			}
			m_region = new( memory + OBJECT_ALIGNMENT ) MemoryRegion();
			m_block = memory;
			m_position = 2*OBJECT_ALIGNMENT;
			m_num_blocks = 1;
			m_num_objects = 0;
		}
		new( m_block ) BlockHeader{ m_region };
	}

	void finishRegion()
	{
		if( m_region )
		{
			removeObjects( m_region, USED_BY_THREAD - m_num_objects );
			m_region = nullptr;
			m_position = BLOCK_SIZE;
		}
	}

	MemoryRegion* m_region = nullptr;
	char* m_block = nullptr;				// objects are created in this block ...
	size_t m_position = BLOCK_SIZE;			// ... at this position
	size_t m_num_blocks = 0;
	uint32_t m_num_objects = 0;
};

void* allocateStepObject( size_t num_bytes )
{
	static thread_local CurrentRegion current_region;
	if( num_bytes > MAX_OBJECT_SIZE )
	{
		return ::operator new( num_bytes );
	}
	return current_region.allocate( ( num_bytes + OBJECT_ALIGNMENT - 1 )/OBJECT_ALIGNMENT*OBJECT_ALIGNMENT );
}

void deallocateStepObject( void* memory, size_t num_bytes )
{
	if( num_bytes > MAX_OBJECT_SIZE )
	{
		::operator delete( memory );
		return;
	}
	MemoryRegion* const region = getRegion( memory );
	if( !removed_objects.m_is_active )
	{
		removeObjects( region, 1 );
		return;
	}
	if( region != removed_objects.m_region )
	{
		finishRemovedObjects();
		removed_objects.m_region = region;
	}
	++removed_objects.m_num_objects;
}

StepObjectRemovalScope::StepObjectRemovalScope()
{
	removed_objects.m_is_active = true;
}

StepObjectRemovalScope::~StepObjectRemovalScope()
{
	finishRemovedObjects();
	removed_objects.m_is_active = false;
}

struct PendingObject
{
	void* m_object;
	void( *m_destroy )( void* object );
};

//\brief Destructors that are running in the current thread
struct NestedDestructors
{
	size_t m_num_nested;
	std::vector<PendingObject>* m_pending;
};
static thread_local NestedDestructors nested_destructors = {};

void destroyStepObject( void* object, void( *destroy )( void* object ) )
{
	const size_t max_num_nested = 200;
	NestedDestructors& nested = nested_destructors;
	if( nested.m_num_nested == 0 )
	{
		std::vector<PendingObject> pending;
		nested.m_pending = &pending;
		nested.m_num_nested = 1;
		destroy( object );
		while( !pending.empty() )
		{
			const PendingObject next = pending.back();
			pending.pop_back();
			next.m_destroy( next.m_object );
			removeObjects( getRegion( next.m_object ), 1 );
		}
		nested.m_num_nested = 0;
		return;
	}

	if( nested.m_num_nested >= max_num_nested )
	{
		try
		{
			nested.m_pending->push_back( { object, destroy } );
			// The caller releases the memory of the object, although it is still needed. So it is counted twice, then the region is not released before the object is destroyed
			getRegion( object )->m_num_objects.fetch_add( 1, std::memory_order_relaxed );
			return;
		}
		catch( const std::bad_alloc& )
		{
			// destroy it immediately
		}
	}
	++nested.m_num_nested;
	destroy( object );
	--nested.m_num_nested;
}
