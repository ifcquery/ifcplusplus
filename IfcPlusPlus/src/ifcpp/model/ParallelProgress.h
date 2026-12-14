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

#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include "StatusCallback.h"

/*\class ParallelProgress
  \brief Reports the progress of a loop that runs in several threads. There is at most one message for each percent, and the value never decreases.
*/
class ParallelProgress
{
public:
	/*\param[in] progress_type see StatusCallback::Message, for example "parse"
	  \param[in] progress_begin Value of the progress at the begin of the loop [0...1]
	  \param[in] progress_end Value of the progress at the end of the loop [0...1]
	  \param[in] num_steps Sum of all steps that will be reported with add()
	*/
	ParallelProgress( StatusCallback& status_callback, const std::string& progress_type, double progress_begin, double progress_end, size_t num_steps )
		: m_status_callback( status_callback ), m_progress_type( progress_type ), m_progress_begin( progress_begin ), m_progress_end( progress_end ),
		m_num_steps( num_steps > 0 ? num_steps : 1 )
	{
		m_status_callback.progressValueCallback( progress_begin, progress_type );
	}

	//\brief Can be called from several threads
	void add( size_t num_finished_steps )
	{
		const size_t num_finished = m_num_finished.fetch_add( num_finished_steps ) + num_finished_steps;
		const int percent = static_cast<int>( 100*( m_progress_begin + ( m_progress_end - m_progress_begin )*num_finished/m_num_steps ) );
		if( percent <= m_percent_reported )
		{
			return;
		}
		// if another thread is just sending a message, it is not necessary to wait for it, the next message will have a higher value
		std::unique_lock<std::mutex> lock( m_mutex, std::defer_lock );
		if( num_finished >= m_num_steps )
		{
			lock.lock();
		}
		else if( !lock.try_lock() )
		{
			return;
		}
		if( percent > m_percent_reported )
		{
			m_percent_reported = percent;
			m_status_callback.progressValueCallback( 0.01*percent, m_progress_type );
		}
	}

private:
	StatusCallback& m_status_callback;
	const std::string m_progress_type;
	const double m_progress_begin;
	const double m_progress_end;
	const size_t m_num_steps;
	std::atomic<size_t> m_num_finished{ 0 };
	std::atomic<int> m_percent_reported{ static_cast<int>( 100*m_progress_begin ) };
	std::mutex m_mutex;
};
