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


#include <exception>
#include <thread>
#if defined(_MSC_VER) && _MSVC_LANG >= 201703L
#include <execution>
#endif

#include "ParallelLoop.h"

void runInParallel( size_t max_num_threads, const std::function<void()>& thread_func )
{
#if defined(_DEBUG) || defined(_DEBUG_LOOP_SEQENTIAL)
	const size_t num_processors = 1;
#else
	static const size_t num_processors = std::max( 1u, std::thread::hardware_concurrency() );	// the system needs some time for each query
#endif
	const size_t num_threads = std::min( num_processors, max_num_threads );
	if( num_threads <= 1 )
	{
		if( num_threads == 1 )
		{
			thread_func();
		}
		return;
	}

	// an exception that leaves a thread would end the program
	std::exception_ptr exception;
	std::atomic<bool> has_exception( false );
	const auto func = [&]()
		{
			try
			{
				thread_func();
			}
			catch( ... )
			{
				if( !has_exception.exchange( true ) )
				{
					exception = std::current_exception();
				}
			}
		};

#if defined(_MSC_VER) && defined(__cpp_lib_execution)
	// This uses the threads of the system thread pool, so it is not necessary to create threads for each call.
	// No memory is allocated here, because this function is also used to destroy a model after an allocation has failed
	char workers[256];
	std::for_each( std::execution::par, workers, workers + std::min( num_threads, sizeof( workers ) ), [&]( char& ) { func(); } );
#else
	// other standard libraries execute std::execution::par in a single thread if an additional library is not installed
	std::vector<std::thread> threads;
	try
	{
		threads.reserve( num_threads - 1 );
		while( threads.size() < num_threads - 1 )
		{
			threads.emplace_back( func );
		}
	}
	catch( const std::exception& )
	{
		// the system does not allow more threads, or there is not enough memory, so continue with the existing ones
	}
	func();
	for( std::thread& thread : threads )
	{
		thread.join();
	}
#endif

	if( exception )
	{
		std::rethrow_exception( exception );
	}
}
