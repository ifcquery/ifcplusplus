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
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>

#include <external/utf8.h>
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/IFC4X3/TypeFactory.h"
#include "ReaderUtil.h"

#ifdef _MSC_VER
#include <intrin.h>
#endif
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

static constexpr std::array<bool, 256> createCharacterTable( std::string_view characters )
{
	std::array<bool, 256> table{};
	for( const char c : characters )
	{
		table[static_cast<unsigned char>( c )] = true;
	}
	return table;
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

//\brief Appends text without escaped characters. STEP files should not contain characters above 127, but there are files with UTF-8 (which is copied), and files with ISO 8859-1
static void appendText( std::string& target, std::string_view text )
{
	if( utf8::is_valid( text.begin(), text.end() ) )
	{
		target.append( text );
		return;
	}
	for( const char c : text )
	{
		appendCodePoint( target, static_cast<unsigned char>( c ) );
	}
}

//\brief Converts a character of the upper half of a code page to unicode. The code page is the letter of the control directive, for example E for \PE\, which is ISO 8859-5
static uint32_t getCodePointOfPage( char code_page, uint32_t character )
{
	static const uint16_t latin2[96] = { 0xA0, 0x104, 0x2D8, 0x141, 0xA4, 0x13D, 0x15A, 0xA7, 0xA8, 0x160, 0x15E, 0x164, 0x179, 0xAD, 0x17D, 0x17B,
		0xB0, 0x105, 0x2DB, 0x142, 0xB4, 0x13E, 0x15B, 0x2C7, 0xB8, 0x161, 0x15F, 0x165, 0x17A, 0x2DD, 0x17E, 0x17C,
		0x154, 0xC1, 0xC2, 0x102, 0xC4, 0x139, 0x106, 0xC7, 0x10C, 0xC9, 0x118, 0xCB, 0x11A, 0xCD, 0xCE, 0x10E,
		0x110, 0x143, 0x147, 0xD3, 0xD4, 0x150, 0xD6, 0xD7, 0x158, 0x16E, 0xDA, 0x170, 0xDC, 0xDD, 0x162, 0xDF,
		0x155, 0xE1, 0xE2, 0x103, 0xE4, 0x13A, 0x107, 0xE7, 0x10D, 0xE9, 0x119, 0xEB, 0x11B, 0xED, 0xEE, 0x10F,
		0x111, 0x144, 0x148, 0xF3, 0xF4, 0x151, 0xF6, 0xF7, 0x159, 0x16F, 0xFA, 0x171, 0xFC, 0xFD, 0x163, 0x2D9 };
	if( code_page == 'B' && character >= 0xA0 )
	{
		return latin2[character - 0xA0];
	}
	if( code_page == 'E' && character > 0xA0 && character != 0xAD )
	{
		return character == 0xF0 ? 0x2116 : character == 0xFD ? 0xA7 : character + 0x360;	// cyrillic
	}
	return character;
}

//\brief true if one of the 8 characters is a backslash, an apostrophe, or above 127
static bool isSpecialBlock( const char* block )
{
	uint64_t characters = 0;
	std::memcpy( &characters, block, 8 );
	constexpr uint64_t ones = 0x0101010101010101ull;
	const uint64_t backslash = characters ^ ( ones*'\\' );		// a byte is zero if the character is a backslash
	const uint64_t apostrophe = characters ^ ( ones*'\'' );
	return ( ( characters | ( ( backslash - ones ) & ~backslash ) | ( ( apostrophe - ones ) & ~apostrophe ) ) & ( ones*0x80 ) ) != 0;
}

//\brief true if the string has to be decoded. Most strings do not, and there are millions of them, so 8 characters are checked at a time
static bool hasSpecialCharacter( std::string_view text )
{
	if( text.size() < 8 )
	{
		return std::any_of( text.begin(), text.end(), []( char c ) { return c == '\\' || c == '\'' || static_cast<unsigned char>( c ) > 127; } );
	}
	const char* const last_block = text.data() + text.size() - 8;
	for( const char* block = text.data(); block < last_block; block += 8 )
	{
		if( isSpecialBlock( block ) )
		{
			return true;
		}
	}
	return isSpecialBlock( last_block );
}

void decodeStepString( std::string_view text, std::string& target )
{
	// ISO 8859-1 has no printable characters between 0x80 and 0x9F, but some applications write characters of the Apple character set with these numbers
	static const unsigned char apple_characters[32] = { 196, 197, 199, 201, 209, 214, 220, 225, 224, 226, 228, 227, 229, 231, 233, 232,
		234, 235, 237, 236, 238, 239, 241, 243, 242, 244, 246, 245, 250, 249, 251, 252 };

	if( !hasSpecialCharacter( text ) )
	{
		target.assign( text );
		return;
	}

	target.clear();
	size_t position = 0;
	char code_page = 'A';
	while( true )
	{
		// copy everything up to the next special character
		const size_t special = std::min( text.find_first_of( "\\'", position ), text.size() );
		appendText( target, text.substr( position, special - position ) );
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
			// upper half of ISO 8859-1, or of the code page: \S\d has the character number of d + 128
			const char c = text[position + 3];
			appendCodePoint( target, getCodePointOfPage( code_page, ( static_cast<unsigned char>( c ) + 128 ) & 0xFF ) );
			position += 4;
			if( ( c == '\\' || c == '\'' ) && position < text.size() && text[position] == c && !isControlDirective( text, position ) )
			{
				// backslash and apostrophe do not need to be escaped here, but some applications do it
				++position;
			}
		}
		else if( startsWith( text, position, "\\P" ) && position + 3 < text.size() && text[position + 3] == '\\' && ( text[position + 2] == 'A' || text[position + 2] == 'B' || text[position + 2] == 'E' )
			&& text.find( "\\S\\", position + 4 ) != std::string_view::npos )
		{
			// code page for the following characters \S\d. Without such a character, it could also be a part of a file path
			code_page = text[position + 2];
			position += 4;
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
	size_t part_begin = position;			// behind the last apostrophe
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
				if( findStatementInString( text.substr( part_begin, position - part_begin ) ) < position - part_begin )
				{
					// The end of the string is missing. Do not continue to the end of the file, because this could happen in each statement
					return position + 1;
				}
				// \S\' is the character 167, so the apostrophe does not end the string. It can be escaped: \S\''
				if( text[position + 1] == '\'' && !isBehindString( position + 2 ) )
				{
					++position;
				}
				part_begin = position + 1;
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
	static constexpr std::array<bool, 256> is_special = createCharacterTable( "',()" );
	int num_open_parentheses = 0;
	while( position < text.size() )
	{
		const char c = text[position];
		if( !is_special[static_cast<unsigned char>( c )] )
		{
			++position;
			continue;
		}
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
	m_has_item = true;
}

size_t StepListReader::size() const
{
	if( !m_has_item )
	{
		return m_num_taken;
	}
	size_t num_items = m_num_taken + 1;
	for( size_t end = findEndOfArgument( m_remaining_text, 0 ); end < m_remaining_text.size(); end = findEndOfArgument( m_remaining_text, end + 1 ) )
	{
		++num_items;
	}
	return num_items;
}

std::string_view StepListReader::next()
{
	const size_t end = findEndOfArgument( m_remaining_text, 0 );
	const std::string_view item = trim( m_remaining_text.substr( 0, end ) );
	if( m_has_item )
	{
		++m_num_taken;
	}
	m_has_item = end < m_remaining_text.size();
	m_remaining_text.remove_prefix( std::min( end + 1, m_remaining_text.size() ) );
	return item;
}

// ------------------------------------------------ numbers ----------------------------------------------------

//\brief Converts text to a number. Returns the position behind the number, or begin if there is no number.
template<typename Integer>
static const char* parseInteger( const char* begin, const char* end, Integer& value )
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

static const char* parseNumber( const char* begin, const char* end, int& value ) { return parseInteger( begin, end, value ); }
static const char* parseNumber( const char* begin, const char* end, int64_t& value ) { return parseInteger( begin, end, value ); }

#if ( defined(__SIZEOF_INT128__) && !defined(_MSC_VER) ) || ( defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__) )
#define IFCPP_HAS_128_BIT_DIVISION
static int countLeadingZeros( uint64_t value )
{
#ifdef _MSC_VER
	unsigned long highest_bit = 0;
	_BitScanReverse64( &highest_bit, value );
	return 63 - static_cast<int>( highest_bit );
#else
	return __builtin_clzll( value );
#endif
}

/*\brief Returns digits/10^num_decimals, correctly rounded, with a single division of integers. Numbers with 17 digits are common in IFC files, and std::from_chars needs much more time for them
  \param[in] digits Must not be 0
  \param[in] num_decimals 1 to 27
*/
static double divideByPowerOfTen( uint64_t digits, int num_decimals )
{
	static const uint64_t powers_of_five[] = { 1ull, 5ull, 25ull, 125ull, 625ull, 3125ull, 15625ull, 78125ull, 390625ull, 1953125ull, 9765625ull, 48828125ull, 244140625ull, 1220703125ull,
		6103515625ull, 30517578125ull, 152587890625ull, 762939453125ull, 3814697265625ull, 19073486328125ull, 95367431640625ull, 476837158203125ull, 2384185791015625ull,
		11920928955078125ull, 59604644775390625ull, 298023223876953125ull, 1490116119384765625ull, 7450580596923828125ull };

	// shift both numbers, so that the highest bit is set. Then the quotient has 63 or 64 bits
	uint64_t divisor = powers_of_five[num_decimals];
	const int shift_digits = countLeadingZeros( digits );
	const int shift_divisor = countLeadingZeros( divisor );
	digits <<= shift_digits;
	divisor <<= shift_divisor;
#ifdef _MSC_VER
	uint64_t remainder = 0;
	const uint64_t quotient = _udiv128( digits >> 1, digits << 63, divisor, &remainder );
#else
	const unsigned __int128 dividend = static_cast<unsigned __int128>( digits ) << 63;
	const uint64_t quotient = static_cast<uint64_t>( dividend/divisor );
	const uint64_t remainder = static_cast<uint64_t>( dividend % divisor );
#endif

	// The conversion to double rounds the 62 or 63 bits to 53. The lowest bit is set if anything has been cut, so that a number is not taken for the middle between two double values
	const uint64_t bits = ( quotient >> 1 ) | ( quotient & 1 ) | ( remainder != 0 ? 1 : 0 );
	const uint64_t power_of_two = static_cast<uint64_t>( 1023 - 62 + shift_divisor - shift_digits - num_decimals ) << 52;
	double factor = 0;
	std::memcpy( &factor, &power_of_two, sizeof( factor ) );
	return static_cast<double>( static_cast<int64_t>( bits ) )*factor;
}
#endif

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
		exponent += std::clamp( explicit_exponent, -100000000, 100000000 );		// avoids an overflow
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
#ifdef IFCPP_HAS_128_BIT_DIVISION
	else if( num_digits <= 19 && digits != 0 && exponent < 0 && exponent >= -27 )
	{
		value = divideByPowerOfTen( digits, -exponent );
	}
#endif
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

bool readValue( std::string_view arg, int64_t& value, StepReadContext& context )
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
		if( text.empty() || text.front() == '#' || text.front() == '(' )
		{
			// for example date and time, which were entities in older IFC versions, or a list of references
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
	if( m_errors.size() >= MAX_NUM_ERRORS )
	{
		++m_num_omitted_errors;
		return;
	}
	std::string entity_name;
	if( m_current_entity )
	{
		entity_name = "#" + std::to_string( m_current_entity->m_tag ) + "=" + IFC4X3::EntityFactory::getStringForClassID( m_current_entity->classID() ) + ": ";
	}
	if( text.size() <= MAX_ERROR_TEXT_LENGTH )
	{
		m_errors.emplace_back( std::string(), entity_name + text );
		return;
	}
	size_t length = MAX_ERROR_TEXT_LENGTH;
	while( length > 0 && ( static_cast<unsigned char>( text[length] ) & 0xC0 ) == 0x80 ) { --length; }		// do not cut a UTF-8 character
	m_errors.emplace_back( std::string(), entity_name + text.substr( 0, length ) + "..." );
}

void StepReadContext::addErrorOnce( const std::string& key, const std::string& text )
{
	const auto it_key = m_error_keys.find( key );
	if( it_key != m_error_keys.end() )
	{
		++it_key->second;
	}
	else if( m_errors.size() >= MAX_NUM_ERRORS )
	{
		++m_num_omitted_errors;
	}
	else
	{
		m_error_keys.emplace( key, 1 );
		addError( text );
		m_errors.back().first = key;
	}
}

void StepReadContext::addErrors( const StepReadContext& other )
{
	for( const std::pair<std::string, std::string>& error : other.m_errors )
	{
		const auto it_other_key = error.first.empty() ? other.m_error_keys.end() : other.m_error_keys.find( error.first );
		const size_t num_errors = it_other_key == other.m_error_keys.end() ? 1 : it_other_key->second;
		const auto it_key = error.first.empty() ? m_error_keys.end() : m_error_keys.find( error.first );
		if( it_key != m_error_keys.end() )
		{
			it_key->second += num_errors;
		}
		else if( m_errors.size() >= MAX_NUM_ERRORS )
		{
			m_num_omitted_errors += num_errors;
		}
		else
		{
			if( !error.first.empty() )
			{
				m_error_keys.emplace( error.first, num_errors );
			}
			m_errors.push_back( error );
		}
	}
	m_num_omitted_errors += other.m_num_omitted_errors;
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
		// texts and numbers are kept with a general type
		const char c = arg.empty() ? '\0' : arg.front();
		const bool is_number = isDigit( c ) || ( ( c == '-' || c == '+' ) && arg.size() > 1 );
		return c == '\'' ? IFC4X3::TypeFactory::createTypeObject( "IFCLABEL", arg, context ) : is_number ? IFC4X3::TypeFactory::createTypeObject( "IFCREAL", arg, context ) : shared_ptr<BuildingObject>();
	}
	return IFC4X3::TypeFactory::createTypeObject( type_name, value, context );
}

void addMissingItemError( std::string_view list, StepReadContext& context )
{
	context.addErrorOnce( getErrorKey( context, "missing item" ), "item without value is left out of a list, so the position of the following items is different: " + std::string( list.substr( 0, 100 ) ) );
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
