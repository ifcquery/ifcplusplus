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
#include <cstdint>
#include <memory>
#include <new>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include <external/zip-master/zip.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/model/BuildingException.h"
#include "ifcpp/model/ParallelLoop.h"
#include "ifcpp/model/ParallelProgress.h"
#include "MappedFile.h"
#include "OlderVersions.h"
#include "ReaderSTEP.h"
#include "ReaderUtil.h"

using namespace IFC4X3;

// ------------------------------------------------ statements -------------------------------------------------

//\brief Statement in a STEP file, for example #12=IFCDIRECTION((0.,0.,1.)) without the semicolon
struct StepStatement
{
	std::string_view m_text;
	bool m_needs_cleaning = false;		// true if there are comments or line breaks inside of the statement
	bool m_is_damaged = false;			// true if the semicolon at the end is missing, or an apostrophe of a string
};

static bool isWhitespace( char c )
{
	return c == ' ' || ( c >= '\t' && c <= '\r' );
}

static bool isDigit( char c )
{
	return c >= '0' && c <= '9';
}

static bool startsWith( std::string_view text, std::string_view begin )
{
	return text.substr( 0, begin.size() ) == begin;
}

static bool endsWith( std::string_view text, std::string_view end )
{
	return text.size() >= end.size() && text.substr( text.size() - end.size() ) == end;
}

static std::string_view removeWhitespaceAtEnd( std::string_view text )
{
	while( !text.empty() && isWhitespace( text.back() ) ) { text.remove_suffix( 1 ); }
	return text;
}

static bool isCommentBegin( std::string_view text, size_t position )
{
	return text[position] == '/' && position + 1 < text.size() && text[position + 1] == '*';
}

static size_t findEndOfComment( std::string_view text, size_t position )
{
	const size_t comment_end = text.find( "*/", position + 2 );
	return comment_end == std::string_view::npos ? text.size() : comment_end + 2;
}

static size_t skipWhitespace( std::string_view text, size_t position )
{
	while( position < text.size() && isWhitespace( text[position] ) ) { ++position; }
	return position;
}

static size_t skipWhitespaceAndComments( std::string_view text, size_t position )
{
	position = skipWhitespace( text, position );
	while( position < text.size() && isCommentBegin( text, position ) )
	{
		position = skipWhitespace( text, findEndOfComment( text, position ) );
	}
	return position;
}

//\brief true if a statement like #12=IFCDIRECTION... begins at position
static bool isEntityBegin( std::string_view text, size_t position )
{
	if( position >= text.size() || text[position] != '#' )
	{
		return false;
	}
	const size_t digits_begin = ++position;
	while( position < text.size() && isDigit( text[position] ) ) { ++position; }
	const size_t equal_sign = skipWhitespace( text, position );
	return position > digits_begin && equal_sign < text.size() && text[equal_sign] == '=';
}

size_t findStatementInString( std::string_view string_text )
{
	// In damaged files, there can be a lot of semicolons in front of the same comment or statement. Each part of the text is searched only once, otherwise this could take hours
	size_t comments_end = 0;			// end of the comments that have been skipped
	size_t other_text = 0;				// position where no statement begins
	size_t semicolon = string_text.find( ';' );
	while( semicolon != std::string_view::npos )
	{
		size_t next = skipWhitespace( string_text, semicolon + 1 );
		if( next < string_text.size() && isCommentBegin( string_text, next ) )
		{
			// if the semicolon is inside of a comment, then the end is already known. Only the end of /*/ would be different
			if( next >= comments_end || string_text.substr( next, 3 ) == "/*/" )
			{
				comments_end = std::max( comments_end, skipWhitespaceAndComments( string_text, next ) );
			}
			next = comments_end;
		}

		size_t search_begin = semicolon + 1;
		if( next != other_text && isEntityBegin( string_text, next ) )
		{
			if( string_text.substr( semicolon, next - semicolon ).find_first_of( "\r\n" ) != std::string_view::npos )
			{
				return semicolon;
			}
			// there is no line break behind the other semicolons in front of this statement either
			search_begin = next;
		}
		else
		{
			other_text = next;
		}
		semicolon = string_text.find( ';', search_begin );
	}
	return string_text.size();
}

static constexpr std::array<bool, 256> createStatementCharacterTable()
{
	std::array<bool, 256> table{};
	for( const char c : { ';', '\'', '/', '\r', '\n' } )
	{
		table[static_cast<unsigned char>( c )] = true;
	}
	return table;
}

/*\brief Reads the statement at position, and moves position to the begin of the next statement
  \param[in] ignore_strings If true, then apostrophes have no meaning, and the statement ends at the first semicolon behind a closing parenthesis, or behind a keyword without arguments
*/
static StepStatement readStatement( std::string_view text, size_t& position, bool ignore_strings = false )
{
	// characters that can end a statement, or that need a special treatment
	static constexpr std::array<bool, 256> is_special = createStatementCharacterTable();

	StepStatement statement;
	bool has_arguments = false;			// only used if ignore_strings is true
	const size_t statement_begin = position;
	while( position < text.size() )
	{
		const char c = text[position];
		if( !is_special[static_cast<unsigned char>( c )] )
		{
			++position;
		}
		else if( c == ';' )
		{
			if( !ignore_strings )
			{
				break;
			}
			const std::string_view previous_text = removeWhitespaceAtEnd( text.substr( statement_begin, position - statement_begin ) );
			has_arguments = has_arguments || previous_text.find( '(' ) != std::string_view::npos;
			if( endsWith( previous_text, ")" ) || !has_arguments )
			{
				break;
			}
			++position;
		}
		else if( c == '\'' )
		{
			if( ignore_strings )
			{
				++position;
				continue;
			}
			std::string_view string_text = text.substr( position, findEndOfStepString( text, position ) - position );
			if( string_text.find( '\n' ) != std::string_view::npos || string_text.find( '\r' ) != std::string_view::npos )
			{
				const size_t string_end = findStatementInString( string_text );
				statement.m_is_damaged |= string_end < string_text.size();
				statement.m_needs_cleaning = true;
				string_text = string_text.substr( 0, string_end );
			}
			position += string_text.size();
		}
		else if( c != '/' )
		{
			// line break. Continue behind the whitespace, so that a lot of empty lines are not searched again for each line
			const size_t next = skipWhitespace( text, position );
			if( isEntityBegin( text, next ) )
			{
				break;
			}
			statement.m_needs_cleaning = true;
			position = next;
		}
		else if( isCommentBegin( text, position ) )
		{
			statement.m_needs_cleaning = true;
			position = findEndOfComment( text, position );
		}
		else
		{
			++position;
		}
	}
	statement.m_is_damaged |= position >= text.size() || text[position] != ';';
	statement.m_text = text.substr( statement_begin, position - statement_begin );
	position = skipWhitespaceAndComments( text, std::min( position + 1, text.size() ) );
	return statement;
}

//\brief Removes comments and line breaks. They have no meaning in STEP files, neither inside nor outside of strings
static std::string_view cleanStatement( std::string_view statement, std::string& buffer )
{
	buffer.clear();
	size_t position = 0;
	while( position < statement.size() )
	{
		if( isCommentBegin( statement, position ) )
		{
			position = findEndOfComment( statement, position );
			continue;
		}
		const size_t end = statement[position] == '\'' ? findEndOfStepString( statement, position ) : position + 1;
		for( ; position < end; ++position )
		{
			if( statement[position] != '\n' && statement[position] != '\r' )
			{
				buffer.push_back( statement[position] );
			}
		}
	}
	return buffer;
}

//\brief Splits for example #12=IFCAXIS2PLACEMENT3D(#10,$,$) into 12, IFCAXIS2PLACEMENT3D and #10,$,$
static bool splitStatement( std::string_view statement, int& tag, std::string_view& keyword, std::string_view& arguments )
{
	// std::from_chars also accepts negative numbers, which are not valid here
	if( statement.size() < 2 || statement[0] != '#' || !isDigit( statement[1] ) )
	{
		return false;
	}
	const char* const statement_end = statement.data() + statement.size();
	const std::from_chars_result result = std::from_chars( statement.data() + 1, statement_end, tag );
	if( result.ec != std::errc() )
	{
		return false;
	}

	size_t position = skipWhitespace( statement, result.ptr - statement.data() );
	if( position == statement.size() || statement[position] != '=' )
	{
		return false;
	}

	const size_t keyword_begin = skipWhitespace( statement, position + 1 );
	position = keyword_begin;
	while( position < statement.size() && statement[position] != '(' && !isWhitespace( statement[position] ) ) { ++position; }
	keyword = statement.substr( keyword_begin, position - keyword_begin );

	const size_t arguments_begin = statement.find( '(', position );
	if( keyword.empty() || arguments_begin == std::string_view::npos )
	{
		return false;
	}

	// the closing parenthesis is missing if the file is truncated
	const size_t arguments_end = std::min( statement.rfind( ')' ), statement.size() );
	arguments = arguments_end > arguments_begin ? statement.substr( arguments_begin + 1, arguments_end - arguments_begin - 1 ) : std::string_view();
	return true;
}

// ------------------------------------------------ entities ---------------------------------------------------

//\brief Arguments of an entity, which are read after all entities have been created
struct EntityArguments
{
	BuildingEntity* m_entity;
	uint32_t m_begin;						// position in the chunk
	uint32_t m_size : 31;
	uint32_t m_is_complete_statement : 1;	// the statement needs to be cleaned, so position and size refer to the complete statement instead of the arguments
};

//\brief Part of the file that is read by one thread
struct ReadChunk
{
	ReadChunk( size_t begin, size_t end, const BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities ) : m_begin( begin ), m_end( end ), m_context( map_entities ) {}

	size_t m_begin;
	size_t m_end;
	size_t m_next_statement = 0;			// begin of the first statement behind this chunk
	std::vector<std::pair<int, shared_ptr<BuildingEntity> > > m_entities;
	std::vector<EntityArguments> m_arguments;
	std::vector<IfcStyledItem*> m_styled_items;
	std::vector<IfcPresentationStyleAssignment*> m_style_assignments;
	std::set<std::string> m_unknown_entities;
	bool m_has_section_end = false;			// true if there is a statement ENDSEC
	StepReadContext m_context;

	//\brief Removes everything that has been read
	void reset( size_t begin )
	{
		m_begin = begin;
		m_entities.clear();
		m_arguments.clear();
		m_unknown_entities.clear();
		m_has_section_end = false;
		m_context.m_errors.clear();
		m_context.m_error_keys.clear();
		m_context.m_num_omitted_errors = 0;
	}
};

//\brief Creates an object for each entity in the chunk, without attributes
static void createEntities( std::string_view data, ReadChunk& chunk )
{
	std::string buffer;
	size_t position = chunk.m_begin;
	while( position < chunk.m_end )
	{
		const StepStatement statement = readStatement( data, position );
		if( !startsWith( statement.m_text, "#" ) && statement.m_text.find( '=' ) == std::string_view::npos )
		{
			// DATA, ENDSEC or END-ISO-10303-21
			chunk.m_has_section_end |= std_iequal( statement.m_text.substr( 0, 6 ), "ENDSEC" );
			continue;
		}

		int tag = 0;
		std::string_view keyword, arguments;
		const std::string_view text = statement.m_needs_cleaning ? cleanStatement( statement.m_text, buffer ) : statement.m_text;
		if( !splitStatement( text, tag, keyword, arguments ) || statement.m_text.size() > INT32_MAX )
		{
			chunk.m_context.addError( "Could not read STEP line: " + std::string( text.substr( 0, 200 ) ) );
			continue;
		}
		if( statement.m_is_damaged )
		{
			chunk.m_context.addError( "Semicolon or apostrophe is missing: " + std::string( text.substr( 0, 200 ) ) );
		}

		shared_ptr<BuildingEntity> entity = EntityFactory::createEntityObject( keyword );
		if( !entity )
		{
			entity = createReplacedEntity( keyword );
			if( std_iequal( keyword, "IFCRELOVERRIDESPROPERTIES" ) )
			{
				chunk.m_context.addErrorOnce( "IfcRelOverridesProperties", "OverridingProperties of IfcRelOverridesProperties is not supported, the values of the property set are used: " + std::string( text.substr( 0, 100 ) ) );
			}
		}
		if( !entity )
		{
			std::string keyword_upper( keyword );
			convertStringToUpperCase( keyword_upper );
			chunk.m_unknown_entities.insert( keyword_upper );
			continue;
		}

		entity->m_tag = tag;
		const std::string_view arguments_source = statement.m_needs_cleaning ? statement.m_text : arguments;
		const size_t arguments_begin = arguments_source.data() ? arguments_source.data() - data.data() - chunk.m_begin : 0;
		chunk.m_arguments.push_back( { entity.get(), static_cast<uint32_t>( arguments_begin ), static_cast<uint32_t>( arguments_source.size() ), statement.m_needs_cleaning } );
		chunk.m_entities.emplace_back( tag, std::move( entity ) );
	}
	chunk.m_next_statement = position;
}

//\brief Returns the position of the first statement like #12=... behind position
static size_t findEntityStatement( std::string_view data, size_t position )
{
	while( ( position = data.find( ';', position ) ) != std::string_view::npos )
	{
		position = skipWhitespaceAndComments( data, position + 1 );
		if( position + 1 < data.size() && data[position] == '#' && isDigit( data[position + 1] ) )
		{
			return position;
		}
	}
	return data.size();
}

static void readEntityArguments( std::string_view data, ReadChunk& chunk )
{
	std::vector<std::string_view> args;
	std::string buffer;
	ArgumentConverter argument_converter;
	for( const EntityArguments& arguments : chunk.m_arguments )
	{
		BuildingEntity* entity = arguments.m_entity;
		if( !entity )
		{
			continue;
		}

		std::string_view text = data.substr( chunk.m_begin + arguments.m_begin, arguments.m_size );
		if( arguments.m_is_complete_statement )
		{
			int tag = 0;
			std::string_view keyword;
			splitStatement( cleanStatement( text, buffer ), tag, keyword, text );
		}

		splitStepArguments( text, args );
		argument_converter.convert( *entity, args );
		chunk.m_context.m_current_entity = entity;
		try
		{
			entity->readStepArguments( args, chunk.m_context );
		}
		catch( const std::bad_alloc& )
		{
			// not an error of this entity, the model would not be complete
			throw;
		}
		catch( std::exception& e )
		{
			chunk.m_context.addError( e.what() );
		}

		if( entity->classID() == IFCSTYLEDITEM )
		{
			chunk.m_styled_items.push_back( static_cast<IfcStyledItem*>( entity ) );
		}
		else if( entity->classID() == IFCPRESENTATIONSTYLEASSIGNMENT )
		{
			chunk.m_style_assignments.push_back( static_cast<IfcPresentationStyleAssignment*>( entity ) );
		}
	}
	chunk.m_context.m_current_entity = nullptr;
}

/*\brief IfcPresentationStyleAssignment does not exist any more in IFC4X3
  IFC2X3, IFC4:  IfcStyledItem -> IfcPresentationStyleAssignment -> IfcSurfaceStyle
  IFC4X3:        IfcStyledItem -> IfcSurfaceStyle
*/
static void replaceStyleAssignments( const std::vector<ReadChunk>& chunks, BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities )
{
	if( std::all_of( chunks.begin(), chunks.end(), []( const ReadChunk& chunk ) { return chunk.m_style_assignments.empty(); } ) )
	{
		return;
	}

	for( const ReadChunk& chunk : chunks )
	{
		for( IfcStyledItem* styled_item : chunk.m_styled_items )
		{
			std::vector<shared_ptr<IfcPresentationStyle> > styles;
			for( const shared_ptr<IfcPresentationStyle>& style : styled_item->m_Styles )
			{
				if( style->classID() != IFCPRESENTATIONSTYLEASSIGNMENT )
				{
					styles.push_back( style );
					continue;
				}
				const std::vector<shared_ptr<IfcPresentationStyle> >& assigned_styles = static_cast<const IfcPresentationStyleAssignment&>( *style ).m_Styles;
				std::copy_if( assigned_styles.begin(), assigned_styles.end(), std::back_inserter( styles ),
					[]( const shared_ptr<IfcPresentationStyle>& assigned_style ) { return assigned_style->classID() != IFCPRESENTATIONSTYLEASSIGNMENT; } );
			}
			styled_item->m_Styles = std::move( styles );
		}
	}

	// the assignments are not needed any more, except if they are used by an entity with an unknown type
	for( const ReadChunk& chunk : chunks )
	{
		for( const IfcPresentationStyleAssignment* assignment : chunk.m_style_assignments )
		{
			const auto it = map_entities.find( assignment->m_tag );
			if( it != map_entities.end() && it->second.use_count() == 1 )
			{
				map_entities.erase( it );
			}
		}
	}
}

// ------------------------------------------------ header -----------------------------------------------------

//\brief Decodes all strings of a statement, for example FILE_NAME('F\X\FCr.ifc',...)
static std::string decodeStrings( std::string_view statement )
{
	std::string result;
	std::string decoded;
	size_t position = 0;
	while( position < statement.size() )
	{
		const size_t string_begin = std::min( statement.find( '\'', position ), statement.size() );
		result.append( statement.data() + position, string_begin - position );
		if( string_begin == statement.size() )
		{
			break;
		}
		position = findEndOfStepString( statement, string_begin );
		const size_t content_begin = string_begin + 1;
		decodeStepString( statement.substr( content_begin, std::max( position, content_begin + 1 ) - content_begin - 1 ), decoded );
		result += '\'' + decoded + '\'';
	}
	return result;
}

//\brief Returns the version for example for FILE_SCHEMA(('IFC4X3_ADD2'))
static BuildingModel::SchemaVersionEnum getSchemaVersion( std::string_view file_schema_statement )
{
	const size_t name_begin = std::min( file_schema_statement.find( '\'' ), file_schema_statement.size() );
	const size_t name_end = std::min( file_schema_statement.find( '\'', name_begin + 1 ), file_schema_statement.size() );
	std::string schema( file_schema_statement.substr( std::min( name_begin + 1, name_end ), name_end - std::min( name_begin + 1, name_end ) ) );
	convertStringToUpperCase( schema );
	schema.erase( std::remove( schema.begin(), schema.end(), ' ' ), schema.end() );

	// There are suffixes for example for addenda and release candidates, so only the begin of the name is compared. Longer names come first.
	static const std::pair<const char*, BuildingModel::SchemaVersionEnum> schema_versions[] = {
		{ "IFC4X3", BuildingModel::IFC4X3 },
		{ "IFC4X2", BuildingModel::IFC4X1 },		// IFC4X2 is an extension of IFC4X1 for bridges
		{ "IFC4X1", BuildingModel::IFC4X1 },
		{ "IFC4X", BuildingModel::IFC_VERSION_UNKNOWN },
		{ "IFC4", BuildingModel::IFC4 },
		{ "IFC2X4", BuildingModel::IFC2X4 },
		{ "IFC2X3", BuildingModel::IFC2X3 },
		{ "IFC2X2", BuildingModel::IFC2X2 },
		{ "IFC2X", BuildingModel::IFC2X },
		{ "IFC20", BuildingModel::IFC2X } };
	for( const auto& [name, version] : schema_versions )
	{
		if( startsWith( schema, name ) )
		{
			return version;
		}
	}
	return BuildingModel::IFC_VERSION_UNKNOWN;
}

/*\brief Reads the statements of the header section, from HEADER to ENDSEC, without comments and line breaks
  \param[in] ignore_strings see readStatement
  \param[out] position Position behind the header section
  \return false if the end of the section was not found
*/
static bool readHeaderStatements( std::string_view content, bool ignore_strings, std::vector<std::string>& statements, size_t& position )
{
	std::string buffer;
	position = skipWhitespaceAndComments( content, 0 );
	while( position < content.size() )
	{
		const size_t statement_begin = position;
		const StepStatement statement = readStatement( content, position, ignore_strings );
		std::string text( removeWhitespaceAtEnd( statement.m_needs_cleaning ? cleanStatement( statement.m_text, buffer ) : statement.m_text ) );
		std::string keyword = text.substr( 0, text.find( '(' ) );
		convertStringToUpperCase( keyword );
		text.replace( 0, keyword.size(), keyword );
		if( startsWith( text, "#" ) || startsWith( text, "DATA" ) )
		{
			// ENDSEC is missing
			position = statement_begin;
			return true;
		}
		if( statement.m_is_damaged && !ignore_strings )
		{
			return false;
		}
		if( !statements.empty() )
		{
			statements.emplace_back( text );
		}
		else if( endsWith( text, "HEADER" ) )
		{
			// the statement in front of it is ISO-10303-21
			statements.emplace_back( "HEADER" );
		}
		if( text == "ENDSEC" )
		{
			return true;
		}
	}
	return false;
}

static bool hasFileSchema( const std::vector<std::string>& header_statements )
{
	return std::any_of( header_statements.begin(), header_statements.end(), []( const std::string& statement ) { return startsWith( statement, "FILE_SCHEMA" ); } );
}

// ------------------------------------------------ ReaderSTEP -------------------------------------------------

ReaderSTEP::ReaderSTEP() = default;
ReaderSTEP::~ReaderSTEP() = default;

//\brief Unpacks the first .ifc file of a zip archive, or the first file if there is no .ifc file
static bool unzip( std::string_view archive_content, std::string& target )
{
	const std::unique_ptr<zip_t, decltype( &zip_stream_close )> archive( zip_stream_open( archive_content.data(), archive_content.size(), 0, 'r' ), zip_stream_close );
	if( !archive )
	{
		return false;
	}

	const ssize_t num_entries = zip_entries_total( archive.get() );
	ssize_t ifc_index = -1;
	ssize_t first_file_index = -1;
	for( ssize_t ii = 0; ii < num_entries && ifc_index < 0; ++ii )
	{
		if( zip_entry_openbyindex( archive.get(), ii ) != 0 )
		{
			continue;
		}
		if( zip_entry_isdir( archive.get() ) == 0 )
		{
			// archives from macOS contain additional files with the same name in folder __MACOSX
			const char* const entry_name = zip_entry_name( archive.get() );
			const std::string name = entry_name ? entry_name : "";
			ifc_index = std_iequal( getFileExtension( name ), ".ifc" ) && !startsWith( name, "__MACOSX/" ) ? ii : -1;
			first_file_index = first_file_index < 0 ? ii : first_file_index;
		}
		zip_entry_close( archive.get() );
	}

	// closing the archive does not release the name of the entry
	const std::unique_ptr<zip_t, decltype( &zip_entry_close )> entry( archive.get(), zip_entry_close );
	const ssize_t index = ifc_index >= 0 ? ifc_index : first_file_index;
	if( index < 0 || zip_entry_openbyindex( archive.get(), index ) != 0 )
	{
		return false;
	}
	// a small archive can contain or state a huge size, to use up the memory. IFC files are usually 5 to 20 times larger than the compressed data
	constexpr unsigned long long MAX_SIZE_ANY_RATIO = 100ull*1024*1024;		// [bytes]
	constexpr unsigned long long MAX_RATIO = 200;							// for larger files: size of the file / size of the compressed data
	const unsigned long long size = zip_entry_size( archive.get() );
	const unsigned long long compressed_size = zip_entry_comp_size( archive.get() );
	if( compressed_size > archive_content.size() || ( compressed_size == 0 && size > 0 ) || ( size > MAX_SIZE_ANY_RATIO && size/MAX_RATIO > compressed_size ) )
	{
		return false;
	}
	try
	{
		target.resize( static_cast<size_t>( size ) );
	}
	catch( std::exception& )
	{
		// not enough memory, or a wrong size in a damaged file
		return false;
	}
	return zip_entry_noallocread( archive.get(), &target[0], target.size() ) == static_cast<ssize_t>( target.size() );
}

//\brief Reads everything from the current position of the stream to the end
static std::string readStream( std::istream& stream, std::streampos file_end_pos )
{
	const std::streampos begin = stream.tellg();
	std::streamoff expected_size = file_end_pos - begin;
	constexpr std::streamoff MAX_UNCHECKED_SIZE = 64*1024*1024;		// [bytes]
	if( expected_size > MAX_UNCHECKED_SIZE )
	{
		// do not allocate more memory than necessary if file_end_pos is wrong
		std::streamoff real_size = -1;
		if( begin != std::streampos( -1 ) )
		{
			stream.seekg( 0, std::ios::end );
			real_size = stream.tellg() - begin;
			stream.clear();
			stream.seekg( begin );
		}
		expected_size = std::min( expected_size, real_size >= 0 ? real_size : MAX_UNCHECKED_SIZE );
	}
	size_t block_size = expected_size > 0 ? static_cast<size_t>( expected_size ) + 1 : 1 << 20;
	std::string content;
	while( stream )
	{
		const size_t size = content.size();
		content.resize( size + block_size );
		stream.read( &content[size], block_size );
		content.resize( size + static_cast<size_t>( stream.gcount() ) );
		block_size = std::max<size_t>( content.size(), 1 << 20 );		// for the case that the expected size is wrong
	}
	return content;
}

void ReaderSTEP::loadModelFromFile( const std::string& filePath, shared_ptr<BuildingModel>& targetModel )
{
	const std::string ext = getFileExtension( filePath );
	const bool is_zip = std_iequal( ext, ".ifcZIP" ) || std_iequal( ext, ".zip" );
	if( std_iequal( ext, ".ifcXML" ) )
	{
		// TODO: implement xml reader
		messageCallback( "ifcXML not yet implemented", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
		return;
	}
	if( !is_zip && !std_iequal( ext, ".ifc" ) )
	{
		messageCallback( "Unsupported file type: " + ext, StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
		return;
	}

	const MappedFile file( filePath );
	if( !file.isOpen() )
	{
		messageCallback( "Could not open file: " + filePath, StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
		return;
	}
	if( !is_zip )
	{
		loadModelFromBuffer( file.content(), targetModel );
		return;
	}

	std::string uncompressed_content;
	if( !unzip( file.content(), uncompressed_content ) )
	{
		messageCallback( "Could not unzip file: " + filePath, StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
		return;
	}
	loadModelFromBuffer( uncompressed_content, targetModel );
}

void ReaderSTEP::loadModelFromStream( std::istream& content, std::streampos file_end_pos, shared_ptr<BuildingModel>& targetModel )
{
	loadModelFromBuffer( readStream( content, file_end_pos ), targetModel );
}

void ReaderSTEP::loadModelFromBuffer( std::string_view content, shared_ptr<BuildingModel>& targetModel )
{
	if( !targetModel )
	{
		throw BuildingException( "Model not set.", __FUNC__ );
	}
	targetModel->resetLoadingCancelled();
	const size_t data_begin = readHeader( content, *targetModel );
	readDataOrClear( content.substr( data_begin ), *targetModel );
	if( isReadingCanceled( *targetModel ) )
	{
		targetModel->clearIfcModel();
		return;
	}

	// The model also sends messages, for example about the units. If it has no callback function, then they go to the callback function of the reader
	std::unique_ptr<BuildingModel, void (*)( BuildingModel* )> redirected_model( nullptr, []( BuildingModel* model ) { model->setMessageTarget( nullptr ); } );
	if( !targetModel->hasMessageReceiver() && m_redirect_target != targetModel.get() )
	{
		targetModel->setMessageTarget( this );
		redirected_model.reset( targetModel.get() );
	}
	targetModel->updateCache();
	progressValueCallback( 1.0, "parse" );
}

void ReaderSTEP::readHeader( std::istream& in, shared_ptr<BuildingModel>& target_model )
{
	if( !target_model )
	{
		throw BuildingException( "Model not set.", __FUNC__ );
	}

	std::string header;
	std::string statement;
	bool is_complete = false;
	while( !is_complete )
	{
		const std::streampos statement_begin = in.tellg();
		if( !std::getline( in, statement, ';' ) )
		{
			break;
		}
		header += statement + ';';
		convertStringToUpperCase( statement );
		const std::string_view text = removeWhitespaceAtEnd( std::string_view( statement ).substr( skipWhitespaceAndComments( statement, 0 ) ) );
		is_complete = endsWith( text, "ENDSEC" );
		if( text == "DATA" || startsWith( text, "DATA(" ) || isEntityBegin( text, 0 ) )
		{
			// ENDSEC is missing. The data section should not be read here, and this statement belongs to it
			is_complete = true;
			if( statement_begin != std::streampos( -1 ) )
			{
				in.clear();
				in.seekg( statement_begin );
			}
		}
	}
	readHeader( header, *target_model );
}

void ReaderSTEP::readData( std::istream& in, std::streampos file_end_pos, shared_ptr<BuildingModel>& model )
{
	if( !model )
	{
		throw BuildingException( "Model not set.", __FUNC__ );
	}
	model->resetLoadingCancelled();
	readDataOrClear( readStream( in, file_end_pos ), *model );
}

//\brief Returns the position behind the header section
size_t ReaderSTEP::readHeader( std::string_view content, BuildingModel& model )
{
	model.setFileHeader( "" );
	model.setFileDescription( "" );
	model.setFileName( "" );
	model.setIfcSchemaVersionEnumOfLoadedFile( BuildingModel::IFC_VERSION_UNDEFINED );

	std::vector<std::string> statements;
	size_t position = 0;
	const bool is_complete = readHeaderStatements( content, false, statements, position );
	if( !is_complete || !hasFileSchema( statements ) )
	{
		// If an apostrophe is missing or not escaped, for example in the name of the author, then the text between two strings is treated as a string
		std::vector<std::string> other_statements;
		size_t other_position = 0;
		if( readHeaderStatements( content, true, other_statements, other_position ) && ( !is_complete || hasFileSchema( other_statements ) ) )
		{
			messageCallback( "Apostrophe is missing in the HEADER section", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
			statements.swap( other_statements );
			position = other_position;
		}
	}

	// The header text contains each statement in one line. The strings are still encoded, so that the text can be written into another file
	std::string header;
	for( const std::string& statement : statements )
	{
		header += statement + ";\n";
		if( startsWith( statement, "FILE_DESCRIPTION" ) )
		{
			model.setFileDescription( decodeStrings( statement ) );
		}
		else if( startsWith( statement, "FILE_NAME" ) )
		{
			model.setFileName( decodeStrings( statement ) );
		}
		else if( startsWith( statement, "FILE_SCHEMA" ) )
		{
			model.setIfcSchemaVersionEnumOfLoadedFile( getSchemaVersion( statement ) );
		}
	}
	if( statements.empty() )
	{
		messageCallback( "Invalid file content, couldn't find HEADER section", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
	}
	else if( statements.back() != "ENDSEC" )
	{
		header += "ENDSEC;\n";
	}
	model.setFileHeader( header );

	// The generated IFC classes are IFC4X3, files with older versions are converted. So after loading, the schema is always IFC4X3
	model.setIfcSchemaVersionEnumCurrent( BuildingModel::IFC4X3 );
	messageCallback( "Detected IFC version: " + model.getIfcSchemaVersionOfLoadedFile(), StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, __FUNC__ );
	return position;
}

bool ReaderSTEP::isReadingCanceled( BuildingModel& model )
{
	if( isCanceled() )
	{
		// all threads need to stop, also if the cancel callback returns true only once
		model.cancelLoading();
	}
	return model.isLoadingCancelled();
}

//\brief If there is not enough memory, then the model is cleared, because it is not complete. The exception is passed on
void ReaderSTEP::readDataOrClear( std::string_view data, BuildingModel& model )
{
	try
	{
		readData( data, model );
	}
	catch( const std::bad_alloc& )
	{
		model.clearIfcModel();
		throw;
	}
}

void ReaderSTEP::readData( std::string_view data, BuildingModel& model )
{
	BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities = model.getMapIfcEntities();

	// Split the data into chunks that are read in parallel. A chunk needs to begin with a statement. The search for the begin could find a text inside of a string
	// or comment that only looks like a statement, so this is checked below
	const size_t chunk_size = 128*1024;
	std::vector<ReadChunk> chunks;
	for( size_t begin = skipWhitespaceAndComments( data, 0 ); begin < data.size(); begin = chunks.back().m_end )
	{
		chunks.emplace_back( begin, findEntityStatement( data, begin + chunk_size ), map_entities );
	}

	// First step: create all entities, so that they can be found when the attributes are read
	ParallelProgress progress_entities( *this, "parse", 0.05, 0.3, data.size() );
	parallelFor( chunks.size(), 1, [&]( size_t ii )
		{
			if( !isReadingCanceled( model ) )
			{
				createEntities( data, chunks[ii] );
				progress_entities.add( chunks[ii].m_end - chunks[ii].m_begin );
			}
		} );

	// each chunk has to begin where the previous one has ended
	for( size_t ii = 1; ii < chunks.size() && !isReadingCanceled( model ); ++ii )
	{
		if( chunks[ii].m_begin != chunks[ii - 1].m_next_statement )
		{
			chunks[ii].reset( chunks[ii - 1].m_next_statement );
			createEntities( data, chunks[ii] );
		}
	}

	const bool is_new_model = map_entities.empty();
	std::vector<std::vector<std::pair<int, shared_ptr<BuildingEntity> > >*> entity_lists;
	for( ReadChunk& chunk : chunks )
	{
		entity_lists.push_back( &chunk.m_entities );
	}
	const bool has_duplicates = !model.insertEntityLists( entity_lists );
	std::set<int> duplicate_ids;
	for( ReadChunk& chunk : chunks )
	{
		for( size_t ii = 0; has_duplicates && ii < chunk.m_entities.size(); ++ii )
		{
			if( chunk.m_entities[ii].second )
			{
				// there is already an entity with the same id
				chunk.m_arguments[ii].m_entity = nullptr;
				duplicate_ids.insert( chunk.m_entities[ii].first );
			}
		}
		chunk.m_entities = std::vector<std::pair<int, shared_ptr<BuildingEntity> > >();
	}

	// Second step: read the attributes
	ParallelProgress progress_attributes( *this, "parse", 0.3, 0.9, data.size() );
	parallelFor( chunks.size(), 1, [&]( size_t ii )
		{
			ReadChunk& chunk = chunks[ii];
			if( !isReadingCanceled( model ) )
			{
				readEntityArguments( data, chunk );
				progress_attributes.add( chunk.m_end - chunk.m_begin );
			}
			chunk.m_arguments = std::vector<EntityArguments>();
		} );

	if( isReadingCanceled( model ) )
	{
		// the attributes are not complete
		model.clearIfcModel();
		return;
	}
	replaceStyleAssignments( chunks, map_entities );
	if( is_new_model )
	{
		// no inverse attributes are set yet, so the lists do not have to be cleared first
		model.addInverseAttributes();
	}
	else
	{
		model.resolveInverseAttributes();
	}

	// Collect all errors in the order of the file
	StepReadContext context( map_entities );
	std::set<std::string> unknown_entities;
	for( const ReadChunk& chunk : chunks )
	{
		context.addErrors( chunk.m_context );
		unknown_entities.insert( chunk.m_unknown_entities.begin(), chunk.m_unknown_entities.end() );
	}

	std::string text;
	for( const std::string& unknown_entity : unknown_entities )
	{
		text += "unknown IFC entity: " + unknown_entity + "\n";
	}
	model.addUnknownEntityNames( unknown_entities );
	if( !text.empty() )
	{
		messageCallback( text, StatusCallback::MESSAGE_TYPE_UNKNOWN_ENTITY, __FUNC__ );
	}

	text.clear();
	for( const std::pair<std::string, std::string>& error : context.m_errors )
	{
		const auto it_key = error.first.empty() ? context.m_error_keys.end() : context.m_error_keys.find( error.first );
		const bool is_repeated = it_key != context.m_error_keys.end() && it_key->second > 1;
		text += error.second + ( is_repeated ? " (and " + std::to_string( it_key->second - 1 ) + " more of this kind)" : "" ) + "\n";
	}
	if( context.m_num_omitted_errors > 0 )
	{
		text += "... and " + std::to_string( context.m_num_omitted_errors ) + " more errors\n";
	}
	const auto add_message_with_ids = [&text]( const std::set<int>& ids, const char* message )
	{
		if( !ids.empty() )
		{
			constexpr size_t MAX_NUM_IDS = 1000;
			text += "Entity with id # ";
			size_t num_ids = 0;
			for( const int id : ids )
			{
				if( num_ids == MAX_NUM_IDS )
				{
					text += " ... and " + std::to_string( ids.size() - MAX_NUM_IDS ) + " more";
					break;
				}
				text += ( num_ids == 0 ? "" : ", " ) + std::to_string( id );
				++num_ids;
			}
			text += message;
		}
	};
	add_message_with_ids( context.m_entity_ids_not_found, "  not found\n" );
	add_message_with_ids( duplicate_ids, " defined more than once, only the first definition is used\n" );
	if( !text.empty() )
	{
		messageCallback( text, StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
	}
	if( std::none_of( chunks.begin(), chunks.end(), []( const ReadChunk& chunk ) { return chunk.m_has_section_end; } ) )
	{
		messageCallback( "The end of the DATA section was not found, the file is probably not complete", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__ );
	}
}
