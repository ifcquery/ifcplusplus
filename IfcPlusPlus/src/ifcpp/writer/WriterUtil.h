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

#include <string>
#include <string_view>
#include <vector>
#include "ifcpp/model/GlobalDefines.h"
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/writer/StepStream.h"

//\brief Encodes a UTF-8 string for STEP files. The result contains only ASCII characters, everything else is written as \X2\....\X0\.
IFCQUERY_EXPORT std::string encodeStepString( const std::string& str );

/*\brief Appends a number in STEP format, for example 1.5 or 2. or 1.2E-07
  \param[in] precision Maximum number of digits after the decimal point. Less digits are written if they already represent the exact number.
*/
IFCQUERY_EXPORT void writeReal( StepStream& stream, double value, size_t precision );

void writeBool( StepStream& stream, bool value );
void writeLogical( StepStream& stream, LogicalEnum value );
void writeString( StepStream& stream, const std::string& value );
void writeBinary( StepStream& stream, const std::string& value );
void writeEnum( StepStream& stream, const std::string_view* enum_names, size_t num_enum_names, int value );

template<size_t N>
void writeEnum( StepStream& stream, const std::string_view( &enum_names )[N], int value )
{
	writeEnum( stream, enum_names, N, value );
}

//\brief Writes a reference like #12, or undefined_arg if there is no entity, or if the entity is not in the model
void writeReference( StepStream& stream, const BuildingEntity* entity, char undefined_arg = '$' );

// Empty lists are written as $ if the attribute is optional, otherwise as ()
void writeEmptyList( StepStream& stream, bool optional_attribute );
void writeNumberList( StepStream& stream, const std::vector<int>& vec, bool optional_attribute, size_t precision );
void writeNumberList( StepStream& stream, const std::vector<double>& vec, bool optional_attribute, size_t precision );
void writeNumberList( StepStream& stream, const List2D<int>& vec, bool optional_attribute, size_t precision );
void writeNumberList( StepStream& stream, const List2D<double>& vec, bool optional_attribute, size_t precision );
//\brief Writes the numbers in front of the first NaN, for example (1.,2.) for a 2D point
void writeNumberList( StepStream& stream, const double( &vec )[3], bool optional_attribute, size_t precision );

//\brief Writes a TYPE object, or undefined_arg if there is no object
template<typename T>
void writeAttribute( StepStream& stream, const shared_ptr<T>& object, bool is_select_type, size_t precision, char undefined_arg = '$' )
{
	if( object )
	{
		const size_t begin = stream.m_buffer.size();
		object->writeStepParameter( stream, is_select_type, precision );
		if( is_select_type && stream.m_buffer.size() >= begin + 3 && stream.m_buffer.compare( stream.m_buffer.size() - 3, 3, "($)" ) == 0 )
		{
			// The value is not valid, for example NaN. IFCREAL($) is not allowed in STEP
			stream.m_buffer.resize( begin );
			stream << '$';
		}
	}
	else
	{
		stream << undefined_arg;
	}
}

//\brief Writes a list of TYPE objects or select types, for example ('a','b') or (IFCPARAMETERVALUE(0.5),#299)
template<typename T>
void writeTypeList( StepStream& stream, const std::vector<shared_ptr<T> >& vec, bool is_select_type, bool optional_attribute, size_t precision )
{
	if( vec.empty() )
	{
		writeEmptyList( stream, optional_attribute );
		return;
	}
	for( size_t ii = 0; ii < vec.size(); ++ii )
	{
		stream << ( ii == 0 ? '(' : ',' );
		writeAttribute( stream, vec[ii], is_select_type, precision );
	}
	stream << ')';
}

//\brief Writes a list of references, for example (#287,#291,#299)
template<typename T>
void writeEntityList( StepStream& stream, const std::vector<shared_ptr<T> >& vec, bool optional_attribute )
{
	if( vec.empty() )
	{
		writeEmptyList( stream, optional_attribute );
		return;
	}
	for( size_t ii = 0; ii < vec.size(); ++ii )
	{
		stream << ( ii == 0 ? '(' : ',' );
		writeReference( stream, vec[ii].get() );
	}
	stream << ')';
}

//\brief Writes a list of lists of references, for example ((#287,#291),(#295,#299))
template<typename T>
void writeEntityList( StepStream& stream, const std::vector<std::vector<shared_ptr<T> > >& vec, bool optional_attribute )
{
	if( vec.empty() )
	{
		writeEmptyList( stream, optional_attribute );
		return;
	}
	for( size_t ii = 0; ii < vec.size(); ++ii )
	{
		stream << ( ii == 0 ? '(' : ',' );
		writeEntityList( stream, vec[ii], false );
	}
	stream << ')';
}
