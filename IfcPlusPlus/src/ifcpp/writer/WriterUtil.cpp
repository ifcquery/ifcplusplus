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

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

#include <external/utf8.h>
#include "WriterUtil.h"

#ifndef __cpp_lib_to_chars
#include <locale>
#include <sstream>
#endif

#ifdef __cpp_lib_to_chars
//\brief Shortest text that is converted back to the same number
static char* formatReal( char* begin, char* end, double value, bool scientific )
{
	return std::to_chars( begin, end, value, scientific ? std::chars_format::scientific : std::chars_format::fixed ).ptr;
}

static char* formatReal( char* begin, char* end, double value, bool scientific, int precision )
{
	return std::to_chars( begin, end, value, scientific ? std::chars_format::scientific : std::chars_format::fixed, precision ).ptr;
}
#else
static char* formatReal( char* begin, char* end, double value, bool scientific, int precision )
{
	std::ostringstream stream;
	stream.imbue( std::locale::classic() );
	stream.precision( precision );
	stream << ( scientific ? std::scientific : std::fixed ) << value;
	const std::string str = stream.str();
	return std::copy_n( str.data(), std::min<size_t>( str.size(), end - begin ), begin );
}

static char* formatReal( char* begin, char* end, double value, bool scientific )
{
	return formatReal( begin, end, value, scientific, scientific ? 16 : 17 );
}
#endif

void writeReal( StepStream& stream, double value, size_t precision )
{
	if( !std::isfinite( value ) )
	{
		// NaN and infinity can not be represented in STEP
		stream << '$';
		return;
	}

	// without exponent, there are up to 17 digits before the decimal point and 22 behind it
	char text[64];
	const double value_abs = std::abs( value );
	const bool scientific = value != 0 && ( value_abs < 1.e-5 || value_abs >= 1.e17 );
	char* text_end = formatReal( text, text + sizeof( text ), value, scientific );
	char* mantissa_end = scientific ? std::find( text, text_end, 'e' ) : text_end;
	char* dot = std::find( text, mantissa_end, '.' );
	if( mantissa_end - dot > static_cast<ptrdiff_t>( precision ) + 1 )
	{
		text_end = formatReal( text, text + sizeof( text ), value, scientific, static_cast<int>( precision ) );
		mantissa_end = scientific ? std::find( text, text_end, 'e' ) : text_end;
		dot = std::find( text, mantissa_end, '.' );
	}

	char* digits_end = mantissa_end;
	if( dot != mantissa_end )
	{
		// 1.500 -> 1.5, 1.000 -> 1.
		while( digits_end[-1] == '0' ) { --digits_end; }
	}
	stream << std::string_view( text, digits_end - text );
	if( dot == mantissa_end )
	{
		// a decimal point is required in STEP
		stream << '.';
	}
	if( scientific )
	{
		stream << 'E' << std::string_view( mantissa_end + 1, text_end - mantissa_end - 1 );
	}
}

void writeBool( StepStream& stream, bool value )
{
	stream << ( value ? ".T." : ".F." );
}

void writeLogical( StepStream& stream, LogicalEnum value )
{
	stream << ( value == LOGICAL_TRUE ? ".T." : value == LOGICAL_FALSE ? ".F." : ".U." );
}

void writeBinary( StepStream& stream, const std::string& value )
{
	stream << '"' << value << '"';
}

void writeEnum( StepStream& stream, const std::string_view* enum_names, size_t num_enum_names, int value )
{
	if( value < 0 || static_cast<size_t>( value ) >= num_enum_names )
	{
		stream << '$';
		return;
	}
	stream << '.' << enum_names[value] << '.';
}

void writeReference( StepStream& stream, const BuildingEntity* entity, char undefined_arg )
{
	if( entity && entity->m_tag >= 0 && ( !stream.m_map_entities || stream.m_map_entities->count( entity->m_tag ) > 0 ) )
	{
		stream << '#' << entity->m_tag;
	}
	else
	{
		stream.m_num_invalid_references += entity ? 1 : 0;
		stream << undefined_arg;
	}
}

void writeEmptyList( StepStream& stream, bool optional_attribute )
{
	stream << ( optional_attribute ? "$" : "()" );
}

static void writeNumber( StepStream& stream, int value, size_t /*precision*/ )
{
	stream << value;
}

static void writeNumber( StepStream& stream, double value, size_t precision )
{
	writeReal( stream, value, precision );
}

//\brief Writes for example (38.5,-1.2,4.)
template<typename NumberList>
static void writeNumbers( StepStream& stream, const NumberList& vec, bool optional_attribute, size_t precision )
{
	if( vec.empty() )
	{
		writeEmptyList( stream, optional_attribute );
		return;
	}
	for( size_t ii = 0; ii < vec.size(); ++ii )
	{
		stream << ( ii == 0 ? '(' : ',' );
		writeNumber( stream, vec[ii], precision );
	}
	stream << ')';
}

//\brief Writes for example ((38,12,4),(38,1,346),(1,1,0))
template<typename T>
static void writeNumbers( StepStream& stream, const List2D<T>& vec, bool optional_attribute, size_t precision )
{
	if( vec.empty() )
	{
		writeEmptyList( stream, optional_attribute );
		return;
	}
	for( size_t ii = 0; ii < vec.size(); ++ii )
	{
		stream << ( ii == 0 ? '(' : ',' );
		writeNumbers( stream, vec[ii], false, precision );
	}
	stream << ')';
}

void writeNumberList( StepStream& stream, const std::vector<int>& vec, bool optional_attribute, size_t precision )
{
	writeNumbers( stream, vec, optional_attribute, precision );
}

void writeNumberList( StepStream& stream, const std::vector<double>& vec, bool optional_attribute, size_t precision )
{
	writeNumbers( stream, vec, optional_attribute, precision );
}

void writeNumberList( StepStream& stream, const List2D<int>& vec, bool optional_attribute, size_t precision )
{
	writeNumbers( stream, vec, optional_attribute, precision );
}

void writeNumberList( StepStream& stream, const List2D<double>& vec, bool optional_attribute, size_t precision )
{
	writeNumbers( stream, vec, optional_attribute, precision );
}

void writeNumberList( StepStream& stream, const double( &vec )[3], bool optional_attribute, size_t precision )
{
	const double* const numbers_end = std::find_if( std::begin( vec ), std::end( vec ), []( double value ) { return std::isnan( value ); } );
	writeNumbers( stream, List2DRow<const double>( vec, numbers_end - vec ), optional_attribute, precision );
}

static bool needsEncoding( char c )
{
	// control characters, apostrophe, backslash, and everything that is not ASCII
	return static_cast<unsigned char>( c ) < 32 || c == '\'' || c == '\\' || static_cast<unsigned char>( c ) >= 127;
}

static void appendHex( std::string& target, uint32_t value, int num_digits )
{
	for( int shift = 4*( num_digits - 1 ); shift >= 0; shift -= 4 )
	{
		target.push_back( "0123456789ABCDEF"[( value >> shift ) & 0xF] );
	}
}

static void appendEncodedString( std::string& target, const std::string& str )
{
	bool in_unicode_block = false;
	const auto endUnicodeBlock = [&]()
		{
			if( in_unicode_block )
			{
				target.append( "\\X0\\" );
				in_unicode_block = false;
			}
		};

	std::string::const_iterator position = str.begin();
	while( position != str.end() )
	{
		const unsigned char c = static_cast<unsigned char>( *position );
		if( c >= 128 )
		{
			uint32_t code_point = 0;
			if( utf8::internal::validate_next( position, str.end(), code_point ) != utf8::internal::UTF8_OK )
			{
				// not valid UTF-8, so it is treated as ISO 8859-1
				code_point = c;
				++position;
			}

			if( code_point <= 0xFFFF )
			{
				if( !in_unicode_block )
				{
					target.append( "\\X2\\" );
					in_unicode_block = true;
				}
				appendHex( target, code_point, 4 );
			}
			else
			{
				// characters outside the BMP have no two-octet representation
				endUnicodeBlock();
				target.append( "\\X4\\" );
				appendHex( target, code_point, 8 );
				target.append( "\\X0\\" );
			}
			continue;
		}

		endUnicodeBlock();
		if( c == '\\' )
		{
			target.append( "\\\\" );
		}
		else if( needsEncoding( *position ) )
		{
			// for example line break: \X\0A, apostrophe: \X\27
			target.append( "\\X\\" );
			appendHex( target, c, 2 );
		}
		else
		{
			target.push_back( *position );
		}
		++position;
	}
	endUnicodeBlock();
}

std::string encodeStepString( const std::string& str )
{
	std::string result;
	appendEncodedString( result, str );
	return result;
}

void writeString( StepStream& stream, const std::string& value )
{
	stream << '\'';
	if( std::any_of( value.begin(), value.end(), needsEncoding ) )
	{
		appendEncodedString( stream.m_buffer, value );
	}
	else
	{
		stream << value;
	}
	stream << '\'';
}
