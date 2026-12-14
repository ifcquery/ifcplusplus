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
#include <charconv>
#include <cmath>
#include <iterator>
#include <limits>

#include <external/utf8.h>
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/IFC4X3/TypeFactory.h"
#include "ReaderUtil.h"

#ifndef __cpp_lib_to_chars
#include <locale>
#include <sstream>
#endif

static char toUpperAscii( char c )
{
	return c >= 'a' && c <= 'z' ? static_cast<char>( c - 'a' + 'A' ) : c;
}

static bool isDigit( char c )
{
	return c >= '0' && c <= '9';
}

static bool startsWith( std::string_view text, size_t position, std::string_view token )
{
	return text.compare( position, token.size(), token ) == 0;
}

static std::string_view trim( std::string_view text )
{
	while( !text.empty() && ( text.front() == ' ' || text.front() == '\t' ) ) { text.remove_prefix( 1 ); }
	while( !text.empty() && ( text.back() == ' ' || text.back() == '\t' ) ) { text.remove_suffix( 1 ); }
	return text;
}

// ------------------------------------------------ unicode ----------------------------------------------------

// characters outside of the basic multilingual plane consist of two UTF-16 units
static bool isSurrogatePair( uint32_t lead, uint32_t trail )
{
	return lead >= 0xD800 && lead <= 0xDBFF && trail >= 0xDC00 && trail <= 0xDFFF;
}

static uint32_t combineSurrogates( uint32_t lead, uint32_t trail )
{
	return 0x10000 + ( ( lead - 0xD800 ) << 10 ) + ( trail - 0xDC00 );
}

static void appendCodePoint( std::string& target, uint32_t code_point )
{
	if( !utf8::internal::is_code_point_valid( code_point ) )
	{
		code_point = 0xFFFD;	// replacement character
	}
	utf8::unchecked::append( code_point, std::back_inserter( target ) );
}

std::string wstring2string( const std::wstring& str )
{
	std::string result;
	for( size_t ii = 0; ii < str.size(); ++ii )
	{
		uint32_t code_point = static_cast<uint32_t>( str[ii] );
		if( ii + 1 < str.size() && isSurrogatePair( code_point, static_cast<uint32_t>( str[ii + 1] ) ) )
		{
			code_point = combineSurrogates( code_point, static_cast<uint32_t>( str[ii + 1] ) );
			++ii;
		}
		appendCodePoint( result, code_point );
	}
	return result;
}

std::wstring string2wstring( const std::string& str )
{
	std::wstring result;
	if( !utf8::is_valid( str.begin(), str.end() ) )
	{
		for( char c : str )
		{
			result.push_back( static_cast<unsigned char>( c ) );
		}
	}
	else if constexpr( sizeof( wchar_t ) == 2 )
	{
		utf8::unchecked::utf8to16( str.begin(), str.end(), std::back_inserter( result ) );
	}
	else
	{
		utf8::unchecked::utf8to32( str.begin(), str.end(), std::back_inserter( result ) );
	}
	return result;
}

// ------------------------------------------------ strings ----------------------------------------------------

bool std_iequal( std::string_view a, std::string_view b )
{
	return std::equal( a.begin(), a.end(), b.begin(), b.end(), []( char ca, char cb ) { return toUpperAscii( ca ) == toUpperAscii( cb ); } );
}

void convertStringToUpperCase( std::string& str )
{
	std::transform( str.begin(), str.end(), str.begin(), toUpperAscii );
}

std::string getFileExtension( const std::string& path )
{
	const size_t position = path.find_last_of( "./\\" );
	return position == std::string::npos || path[position] != '.' ? std::string() : path.substr( position );
}

static bool readHexDigits( std::string_view text, size_t position, size_t num_digits, uint32_t& value )
{
	if( position + num_digits > text.size() )
	{
		return false;
	}
	const char* const end = text.data() + position + num_digits;
	return std::from_chars( end - num_digits, end, value, 16 ).ptr == end;
}

//\brief Decodes the characters between \X2\ (4 digits per character) or \X4\ (8 digits) and \X0\. Returns the position behind it.
static size_t decodeUnicodeBlock( std::string_view text, size_t position, size_t num_digits, std::string& target )
{
	uint32_t code_point = 0;
	uint32_t next_code_point = 0;
	while( readHexDigits( text, position, num_digits, code_point ) )
	{
		position += num_digits;
		if( readHexDigits( text, position, num_digits, next_code_point ) && isSurrogatePair( code_point, next_code_point ) )
		{
			code_point = combineSurrogates( code_point, next_code_point );
			position += num_digits;
		}
		appendCodePoint( target, code_point );
	}
	return startsWith( text, position, "\\X0\\" ) ? position + 4 : position;
}

//\brief true if there is a control directive at position, and not an escaped character
static bool isControlDirective( std::string_view text, size_t position )
{
	const std::string_view directives[] = { "\\S\\", "\\N\\", "\\X\\", "\\X2\\", "\\X4\\" };
	return std::any_of( std::begin( directives ), std::end( directives ), [&]( std::string_view directive ) { return startsWith( text, position, directive ); } );
}

void decodeStepString( std::string_view text, std::string& target )
{
	// ISO 8859-1 has no printable characters between 0x80 and 0x9F, but some applications write characters of the Apple character set with these numbers
	static const unsigned char apple_characters[32] = { 196, 197, 199, 201, 209, 214, 220, 225, 224, 226, 228, 227, 229, 231, 233, 232,
		234, 235, 237, 236, 238, 239, 241, 243, 242, 244, 246, 245, 250, 249, 251, 252 };

	target.clear();
	size_t position = 0;
	while( true )
	{
		// copy everything up to the next special character
		const size_t special = std::min( text.find_first_of( "\\'", position ), text.size() );
		target.append( text.data() + position, special - position );
		position = special;
		if( position == text.size() )
		{
			return;
		}

		uint32_t code_point = 0;
		if( startsWith( text, position, "''" ) || startsWith( text, position, "\\\\" ) )
		{
			// escaped apostrophe or backslash
			target.push_back( text[position] );
			position += 2;
		}
		else if( startsWith( text, position, "\\X2\\" ) )
		{
			position = decodeUnicodeBlock( text, position + 4, 4, target );
		}
		else if( startsWith( text, position, "\\X4\\" ) )
		{
			position = decodeUnicodeBlock( text, position + 4, 8, target );
		}
		else if( startsWith( text, position, "\\X\\" ) && readHexDigits( text, position + 3, 2, code_point ) )
		{
			appendCodePoint( target, code_point >= 0x80 && code_point < 0xA0 ? apple_characters[code_point - 0x80] : code_point );
			position += 5;
		}
		else if( startsWith( text, position, "\\S\\" ) && position + 3 < text.size() )
		{
			// upper half of ISO 8859-1: \S\d has the character number of d + 128
			const char c = text[position + 3];
			appendCodePoint( target, ( static_cast<unsigned char>( c ) + 128 ) & 0xFF );
			position += 4;
			if( ( c == '\\' || c == '\'' ) && position < text.size() && text[position] == c && !isControlDirective( text, position ) )
			{
				// backslash and apostrophe do not need to be escaped here, but some applications do it
				++position;
			}
		}
		else if( startsWith( text, position, "\\N\\" ) )
		{
			target.push_back( '\n' );
			position += 3;
		}
		else if( startsWith( text, position, "\\X0\\" ) )
		{
			position += 4;
		}
		else
		{
			// not escaped, for example in a file path
			target.push_back( text[position] );
			++position;
		}
	}
}

size_t findEndOfStepString( std::string_view text, size_t position )
{
	const size_t string_begin = position;
	const auto isBehindString = [text]( size_t pos )
		{
			const size_t next = text.find_first_not_of( ' ', pos );
			return next == std::string_view::npos || text[next] == ',' || text[next] == ')';
		};

	while( true )
	{
		position = text.find( '\'', position + 1 );
		if( position == std::string_view::npos )
		{
			return text.size();
		}

		if( text[position - 1] == '\\' && position >= string_begin + 4 && startsWith( text, position - 3, "\\S\\" ) && !isBehindString( position + 1 ) )
		{
			size_t num_backslashes = 1;
			while( text[position - 3 - num_backslashes] == '\\' ) { ++num_backslashes; }
			if( num_backslashes % 2 == 1 )
			{
				// \S\' is the character 167, so the apostrophe does not end the string. It can be escaped: \S\''
				if( text[position + 1] == '\'' && !isBehindString( position + 2 ) )
				{
					++position;
				}
				continue;
			}
		}

		++position;
		if( position == text.size() || text[position] != '\'' )
		{
			return position;
		}
		// otherwise '' is an escaped apostrophe
	}
}

// ------------------------------------------------ lists ------------------------------------------------------

//\brief Returns the position of the next comma which is not inside of a string or a nested list. Without a comma, it is the end of text or the position of a surplus closing parenthesis.
static size_t findEndOfArgument( std::string_view text, size_t position )
{
	int num_open_parentheses = 0;
	while( position < text.size() )
	{
		const char c = text[position];
		if( c == '\'' )
		{
			position = findEndOfStepString( text, position );
			continue;
		}
		if( num_open_parentheses == 0 && ( c == ',' || c == ')' ) )
		{
			break;
		}
		if( c == '(' )
		{
			++num_open_parentheses;
		}
		else if( c == ')' )
		{
			--num_open_parentheses;
		}
		++position;
	}
	return position;
}

void splitStepArguments( std::string_view text, std::vector<std::string_view>& args )
{
	args.clear();
	if( trim( text ).empty() )
	{
		return;
	}
	size_t begin = 0;
	size_t end = 0;
	do
	{
		end = findEndOfArgument( text, begin );
		args.push_back( trim( text.substr( begin, end - begin ) ) );
		begin = end + 1;
	} while( end < text.size() && text[end] == ',' );
}

StepListReader::StepListReader( std::string_view list )
{
	if( list.size() >= 2 && list.front() == '(' && list.back() == ')' )
	{
		list = trim( list.substr( 1, list.size() - 2 ) );
		if( list.empty() )
		{
			return;
		}
	}
	else if( isNullArgument( list ) )
	{
		return;
	}
	m_remaining_text = list;
	m_num_items = 1;
	for( size_t end = findEndOfArgument( list, 0 ); end < list.size(); end = findEndOfArgument( list, end + 1 ) )
	{
		++m_num_items;
	}
}

std::string_view StepListReader::next()
{
	const size_t end = findEndOfArgument( m_remaining_text, 0 );
	const std::string_view item = trim( m_remaining_text.substr( 0, end ) );
	m_remaining_text.remove_prefix( std::min( end + 1, m_remaining_text.size() ) );
	return item;
}

// ------------------------------------------------ numbers ----------------------------------------------------

//\brief Converts text to a number. Returns the position behind the number, or begin if there is no number.
static const char* parseNumber( const char* begin, const char* end, int& value )
{
	const std::from_chars_result result = std::from_chars( begin != end && *begin == '+' ? begin + 1 : begin, end, value );
	if( result.ec != std::errc() )
	{
		return begin;
	}

	const char* number_end = result.ptr;
	if( number_end != end && *number_end == '.' )
	{
		// integers are sometimes written like real numbers
		++number_end;
		while( number_end != end && *number_end == '0' ) { ++number_end; }
	}
	return number_end;
}

static const char* parseNumber( const char* begin, const char* end, double& value )
{
	const char* position = begin;
	const bool is_negative = position != end && *position == '-';
	if( position != end && ( *position == '-' || *position == '+' ) )
	{
		++position;
	}

	const char* const digits_begin = position;
	uint64_t digits = 0;
	const auto readDigits = [&]()
		{
			const char* const first = position;
			while( position != end && isDigit( *position ) )
			{
				digits = 10*digits + ( *position - '0' );
				++position;
			}
			return static_cast<int>( position - first );
		};

	int num_digits = readDigits();
	int exponent = 0;
	if( position != end && *position == '.' )
	{
		++position;
		const int num_decimals = readDigits();
		num_digits += num_decimals;
		exponent = -num_decimals;
	}
	if( num_digits == 0 )
	{
		return begin;
	}

	if( position != end && ( *position == 'E' || *position == 'e' ) )
	{
		++position;
		if( position != end && *position == '+' )
		{
			++position;
		}
		int explicit_exponent = 0;
		const std::from_chars_result result = std::from_chars( position, end, explicit_exponent );
		if( result.ec != std::errc() )
		{
			return begin;
		}
		exponent += explicit_exponent;
		position = result.ptr;
	}

	// All powers of ten up to 10^22 and integers up to 2^53 can be represented exactly, so a single multiplication or division gives the correctly rounded result
	static const double powers_of_ten[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17,
		1e18, 1e19, 1e20, 1e21, 1e22 };
	if( num_digits <= 19 && digits <= ( uint64_t( 1 ) << 53 ) && exponent >= -22 && exponent <= 22 )
	{
		value = static_cast<double>( digits );
		value = exponent < 0 ? value/powers_of_ten[-exponent] : value*powers_of_ten[exponent];
	}
	else
	{
#ifdef __cpp_lib_to_chars
		const bool is_out_of_range = std::from_chars( digits_begin, position, value ).ec != std::errc();
#else
		std::istringstream stream( std::string( digits_begin, position ) );
		stream.imbue( std::locale::classic() );
		const bool is_out_of_range = !( stream >> value );
#endif
		if( is_out_of_range )
		{
			value = 0;		// some standard libraries set it to infinity
			if( exponent > 0 )
			{
				return begin;
			}
		}
	}
	if( is_negative )
	{
		value = -value;
	}
	return position;
}

//\brief Splits a value with type name, for example IFCLABEL('text') into IFCLABEL and 'text'. Returns false if there is no type name.
static bool splitTypedValue( std::string_view arg, std::string_view& type_name, std::string_view& value )
{
	if( arg.empty() || arg.back() != ')' || toUpperAscii( arg.front() ) < 'A' || toUpperAscii( arg.front() ) > 'Z' )
	{
		return false;
	}
	const size_t opening = arg.find( '(' );
	if( opening == std::string_view::npos )
	{
		return false;
	}
	type_name = trim( arg.substr( 0, opening ) );
	value = trim( arg.substr( opening + 1, arg.size() - opening - 2 ) );
	return true;
}

//\brief Some applications write the type name also if it is not necessary. This function returns only the value.
static std::string_view removeTypeName( std::string_view arg )
{
	std::string_view type_name, value;
	return splitTypedValue( arg, type_name, value ) ? value : arg;
}

template<typename Number>
static bool readNumber( std::string_view arg, Number& value, StepReadContext& context )
{
	const std::string_view number = removeTypeName( arg );
	const char* const end = number.data() + number.size();
	const char* const number_end = parseNumber( number.data(), end, value );
	if( number.empty() || number_end != end )
	{
		context.addError( "not a valid number: " + std::string( arg ) );
	}
	// in case of invalid characters behind the number, use the number anyway
	return number_end != number.data();
}

bool readValue( std::string_view arg, int& value, StepReadContext& context )
{
	return readNumber( arg, value, context );
}

bool readValue( std::string_view arg, double& value, StepReadContext& context )
{
	return readNumber( arg, value, context );
}

bool readValue( std::string_view arg, LogicalEnum& value, StepReadContext& context )
{
	const std::string_view text = removeTypeName( arg );
	const bool is_true = std_iequal( text, ".T." );
	if( !is_true && !std_iequal( text, ".F." ) && !std_iequal( text, ".U." ) )
	{
		context.addError( "not a valid logical value: " + std::string( arg ) );
		return false;
	}
	value = is_true ? LOGICAL_TRUE : std_iequal( text, ".F." ) ? LOGICAL_FALSE : LOGICAL_UNKNOWN;
	return true;
}

bool readValue( std::string_view arg, bool& value, StepReadContext& context )
{
	const std::string_view text = removeTypeName( arg );
	value = std_iequal( text, ".T." );
	if( !value && !std_iequal( text, ".F." ) )
	{
		context.addError( "not a valid boolean value: " + std::string( arg ) );
		return false;
	}
	return true;
}

bool readValue( std::string_view arg, std::string& value, StepReadContext& context )
{
	const std::string_view text = removeTypeName( arg );
	const bool is_quoted = text.size() >= 2 && text.front() == text.back();
	if( is_quoted && text.front() == '\'' )
	{
		decodeStepString( text.substr( 1, text.size() - 2 ), value );
	}
	else if( is_quoted && ( text.front() == '"' || text.front() == '.' ) )
	{
		// binary data, or an enumeration in older IFC versions, for example the currency .EUR.
		value = text.substr( 1, text.size() - 2 );
	}
	else
	{
		context.addError( "not a valid text: " + std::string( arg ) );
		if( text.empty() || text.front() == '#' )
		{
			// for example date and time, which were entities in older IFC versions
			return false;
		}
		value = text;
	}
	return true;
}

/*\brief Reads a list of numbers without splitting it into items, because such lists can have millions of elements
  \param[in] addValue called for each number
  \param[in] endList called for each closing parenthesis
*/
template<typename Number, typename AddValue, typename EndList>
static void parseNumberList( std::string_view arg, StepReadContext& context, AddValue addValue, EndList endList )
{
	const char* position = arg.data();
	const char* const end = position + arg.size();
	while( position != end )
	{
		const char c = *position;
		if( c == ')' )
		{
			endList();
			++position;
		}
		else if( c == '(' || c == ',' || c == ' ' || c == '\t' )
		{
			++position;
		}
		else
		{
			Number value = 0;
			const char* number_end = parseNumber( position, end, value );
			const bool is_complete = number_end == end || *number_end == ',' || *number_end == ')' || *number_end == ' ' || *number_end == '\t';
			if( number_end == position || !is_complete )
			{
				// add a number anyway, because the position of the other numbers in the list is important
				number_end = std::find_if( number_end, end, []( char cc ) { return cc == ',' || cc == ')'; } );
				context.addError( "not a valid number: " + std::string( position, number_end ) );
			}
			addValue( value );
			position = number_end;
		}
	}
}

template<typename Number>
static void readNumberVector( std::string_view arg, std::vector<Number>& target, StepReadContext& context )
{
	target.clear();
	if( isNullArgument( arg ) )
	{
		return;
	}
	target.reserve( std::count( arg.begin(), arg.end(), ',' ) + 1 );
	parseNumberList<Number>( arg, context, [&]( Number value ) { target.push_back( value ); }, []() {} );
}

template<typename Number>
static void readNumberList2D( std::string_view arg, List2D<Number>& target, StepReadContext& context )
{
	target.clear();
	if( isNullArgument( arg ) )
	{
		return;
	}
	target.reserve( std::count( arg.begin(), arg.end(), ',' ) + 1 );
	const size_t num_lists = std::count( arg.begin(), arg.end(), ')' );
	parseNumberList<Number>( arg, context, [&]( Number value ) { target.addValue( value ); }, [&]()
		{
			// the last parenthesis closes the outer list
			if( target.size() + 1 < num_lists )
			{
				target.endRow();
			}
		} );
	if( target.empty() && !target.values().empty() )
	{
		context.addError( "not a list of lists: " + std::string( arg.substr( 0, 100 ) ) );
		target.clear();
	}
}

void readNumberList( std::string_view arg, std::vector<int>& target, StepReadContext& context )
{
	readNumberVector( arg, target, context );
}

void readNumberList( std::string_view arg, std::vector<double>& target, StepReadContext& context )
{
	readNumberVector( arg, target, context );
}

void readNumberList( std::string_view arg, List2D<int>& target, StepReadContext& context )
{
	readNumberList2D( arg, target, context );
}

void readNumberList( std::string_view arg, List2D<double>& target, StepReadContext& context )
{
	readNumberList2D( arg, target, context );
}

void readNumberList( std::string_view arg, double( &target )[3], StepReadContext& context )
{
	std::fill( std::begin( target ), std::end( target ), std::numeric_limits<double>::quiet_NaN() );
	if( isNullArgument( arg ) )
	{
		return;
	}
	size_t num_values = 0;
	parseNumberList<double>( arg, context, [&]( double value )
		{
			if( num_values < 3 )
			{
				target[num_values] = value;
				++num_values;
			}
		}, []() {} );
}

// ------------------------------------------------ errors -----------------------------------------------------

void StepReadContext::addError( const std::string& text )
{
	std::string entity_name;
	if( m_current_entity )
	{
		entity_name = "#" + std::to_string( m_current_entity->m_tag ) + "=" + IFC4X3::EntityFactory::getStringForClassID( m_current_entity->classID() ) + ": ";
	}
	m_errors.emplace_back( std::string(), entity_name + text );
}

void StepReadContext::addErrorOnce( const std::string& key, const std::string& text )
{
	if( m_error_keys.insert( key ).second )
	{
		addError( text );
		m_errors.back().first = key;
	}
}

void StepReadContext::addErrors( const StepReadContext& other )
{
	for( const std::pair<std::string, std::string>& error : other.m_errors )
	{
		if( error.first.empty() || m_error_keys.insert( error.first ).second )
		{
			m_errors.push_back( error );
		}
	}
	m_entity_ids_not_found.insert( other.m_entity_ids_not_found.begin(), other.m_entity_ids_not_found.end() );
}

//\brief Key for errors which are reported only once for each class
static std::string getErrorKey( const StepReadContext& context, std::string_view text )
{
	const uint32_t class_id = context.m_current_entity ? context.m_current_entity->classID() : 0;
	return std::to_string( class_id ) + " " + std::string( text );
}

// ------------------------------------------------ enumerations, references and typed values -------------------

int findEnumValue( std::string_view arg, const std::string_view* enum_names, size_t num_enum_names, const char* enum_type_name, StepReadContext& context )
{
	std::string_view name = removeTypeName( arg );
	if( name.size() > 2 && name.front() == '.' && name.back() == '.' )
	{
		name = name.substr( 1, name.size() - 2 );
	}

	const std::string_view* const names_end = enum_names + num_enum_names;
	const std::string_view* found = std::find( enum_names, names_end, name );
	if( found == names_end )
	{
		found = std::find_if( enum_names, names_end, [&]( std::string_view enum_name ) { return std_iequal( enum_name, name ); } );
	}
	if( found == names_end )
	{
		const std::string error = "unknown value of " + std::string( enum_type_name ) + ": " + std::string( arg );
		context.addErrorOnce( error, error );
		return -1;
	}
	return static_cast<int>( found - enum_names );
}

const shared_ptr<BuildingEntity>* findEntity( std::string_view reference, StepReadContext& context )
{
	int id = 0;
	const char* const end = reference.data() + reference.size();
	const std::from_chars_result result = std::from_chars( reference.data() + std::min<size_t>( reference.size(), 1 ), end, id );
	if( reference.empty() || reference.front() != '#' || result.ptr != end || result.ec != std::errc() )
	{
		context.addError( "not a valid reference: " + std::string( reference ) );
		return nullptr;
	}
	const auto it = context.m_map_entities.find( id );
	if( it == context.m_map_entities.end() )
	{
		context.m_entity_ids_not_found.insert( id );
		return nullptr;
	}
	return &it->second;
}

void addWrongReferenceError( const BuildingEntity& referenced_entity, StepReadContext& context )
{
	const std::string class_name = IFC4X3::EntityFactory::getStringForClassID( referenced_entity.classID() );
	context.addErrorOnce( getErrorKey( context, class_name ), "reference to an entity with wrong type: #" + std::to_string( referenced_entity.m_tag ) + "=" + class_name );
}

shared_ptr<BuildingObject> readEntityOrTypedValue( std::string_view arg, StepReadContext& context )
{
	if( arg[0] == '#' )
	{
		const shared_ptr<BuildingEntity>* entity = findEntity( arg, context );
		return entity ? *entity : shared_ptr<BuildingEntity>();
	}

	std::string_view type_name, value;
	if( !splitTypedValue( arg, type_name, value ) )
	{
		context.addErrorOnce( getErrorKey( context, "value" ), "value without type name: " + std::string( arg ) );
		return shared_ptr<BuildingObject>();
	}
	return IFC4X3::TypeFactory::createTypeObject( type_name, value, context );
}

void addWrongTypeError( std::string_view arg, const BuildingObject& object, StepReadContext& context )
{
	if( const BuildingEntity* entity = fastDynamicCast<const BuildingEntity>( &object ) )
	{
		addWrongReferenceError( *entity, context );
		return;
	}
	context.addErrorOnce( getErrorKey( context, arg.substr( 0, arg.find( '(' ) ) ), "value with wrong type: " + std::string( arg ) );
}
