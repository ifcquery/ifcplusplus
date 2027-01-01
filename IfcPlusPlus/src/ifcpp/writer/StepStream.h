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

#include <charconv>
#include <string>
#include <string_view>
#include "ifcpp/model/BasicTypes.h"

class BuildingEntity;

/*\class StepStream
  \brief Text buffer for STEP data. std::stringstream takes a global locale lock for each number that is written, so several threads
  would wait for each other all the time. This class only appends to a string. For floating point numbers, use writeReal from WriterUtil.h.
*/
class StepStream
{
public:
	StepStream& operator<<( std::string_view str )
	{
		m_buffer.append( str.data(), str.size() );
		return *this;
	}

	StepStream& operator<<( char c )
	{
		m_buffer.push_back( c );
		return *this;
	}

	StepStream& operator<<( int value ) { return *this << static_cast<int64_t>( value ); }

	StepStream& operator<<( int64_t value )
	{
		char digits[24];
		const std::to_chars_result result = std::to_chars( digits, digits + sizeof( digits ), value );
		m_buffer.append( digits, result.ptr - digits );
		return *this;
	}

	std::string m_buffer;

	// References to entities that are not in the model are written as $, see writeReference. An entity that was never inserted into a model has no tag. Removed entities are only found if m_map_entities is set
	const BuildingModelMapType<int, shared_ptr<BuildingEntity> >* m_map_entities = nullptr;
	size_t m_num_invalid_references = 0;
};
