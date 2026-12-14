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
#include <atomic>
#include <cstddef>
#include <functional>
#include <vector>
#include "GlobalDefines.h"

/*\brief Calls func in several threads at the same time, and returns when all calls are finished. The number of threads is limited by the number of processor cores and by max_num_threads.
  If func throws an exception, the first one is thrown again in the current thread, after all calls are finished. In debug builds, func is called only once in the current thread.
*/
IFCQUERY_EXPORT void runInParallel( size_t max_num_threads, const std::function<void()>& func );

/*\brief Calls func( index ) for each index in [0, num_items), in several threads. The items are assigned to the threads while the loop is running, so that all threads
  have work until the end, also if some items take much longer than others. If func throws an exception, some of the items are not processed, and the exception is thrown again
  in the current thread.
  \param[in] batch_size Number of consecutive items that are assigned to a thread at once
*/
template<typename Func>
void parallelFor( size_t num_items, size_t batch_size, const Func& func )
{
	std::atomic<size_t> next_item( 0 );
	runInParallel( ( num_items + batch_size - 1 )/batch_size, [&]()
	{
		for( size_t begin = next_item.fetch_add( batch_size ); begin < num_items; begin = next_item.fetch_add( batch_size ) )
		{
			const size_t end = ( std::min )( begin + batch_size, num_items );
			for( size_t ii = begin; ii < end; ++ii )
			{
				func( ii );
			}
		}
	} );
}

//\brief Same as std::sort, but in several threads
template<typename T, typename Compare>
void parallelSort( std::vector<T>& items, const Compare& compare )
{
	const size_t num_parts = 16;
	if( items.size() < 1000*num_parts )
	{
		std::sort( items.begin(), items.end(), compare );
		return;
	}

	// sort each part, then merge two parts at a time
	const auto getPosition = [&]( size_t part ) { return items.begin() + items.size()*part/num_parts; };
	parallelFor( num_parts, 1, [&]( size_t part ) { std::sort( getPosition( part ), getPosition( part + 1 ), compare ); } );
	for( size_t num_merged = 1; num_merged < num_parts; num_merged *= 2 )
	{
		parallelFor( num_parts/( 2*num_merged ), 1, [&]( size_t ii )
		{
			const size_t part = 2*num_merged*ii;
			std::inplace_merge( getPosition( part ), getPosition( part + num_merged ), getPosition( part + 2*num_merged ), compare );
		} );
	}
}
