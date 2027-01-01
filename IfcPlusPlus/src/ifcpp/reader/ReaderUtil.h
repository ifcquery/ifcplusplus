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
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/BuildingObject.h"

//\brief Converts a wide string to UTF-8
IFCQUERY_EXPORT std::string wstring2string( const std::wstring& str );
//\brief Converts UTF-8 to a wide string. If str is not valid UTF-8, each byte is treated as one ISO 8859-1 character.
IFCQUERY_EXPORT std::wstring string2wstring( const std::string& str );
//\brief Compares two strings, ignoring upper and lower case of ASCII characters
IFCQUERY_EXPORT bool std_iequal( std::string_view a, std::string_view b );
IFCQUERY_EXPORT void convertStringToUpperCase( std::string& str );
//\brief Returns for example .ifc
IFCQUERY_EXPORT std::string getFileExtension( const std::string& path );

/*\struct StepReadContext
  \brief Data that is needed to read the attributes of entities: the entities that can be referenced, and the errors that occur.
  If entities are read in parallel, each thread needs its own context.
*/
struct IFCQUERY_EXPORT StepReadContext
{
	explicit StepReadContext( const BuildingModelMapType<int, shared_ptr<BuildingEntity> >& map_entities ) : m_map_entities( map_entities ) {}

	static constexpr size_t MAX_NUM_ERRORS = 1000;			// further errors are only counted, a damaged file can have millions of them
	static constexpr size_t MAX_ERROR_TEXT_LENGTH = 300;	// longer texts are cut

	//\brief Adds an error of the current entity
	void addError( const std::string& text );

	//\brief Adds an error that can occur in a lot of entities. Only the first error with the same key is kept.
	void addErrorOnce( const std::string& key, const std::string& text );

	//\brief Adds the errors of another context
	void addErrors( const StepReadContext& other );

	const BuildingModelMapType<int, shared_ptr<BuildingEntity> >& m_map_entities;
	const BuildingEntity* m_current_entity = nullptr;
	std::vector<std::pair<std::string, std::string> > m_errors;		// key (empty in case of addError) and text
	size_t m_num_omitted_errors = 0;								// number of errors which are not in m_errors
	std::unordered_map<std::string, size_t> m_error_keys;			// key and number of errors with it
	std::set<int> m_entity_ids_not_found;
};

//\brief Decodes the content of a STEP string (without the enclosing apostrophes) to UTF-8
IFCQUERY_EXPORT void decodeStepString( std::string_view step_string, std::string& target );

//\brief Returns the position behind the closing apostrophe of the string that begins at position
size_t findEndOfStepString( std::string_view text, size_t position );

/*\brief If an apostrophe is missing or not escaped, then the text between two strings is treated as a string, for example '),$);#13=IFCLABEL(' with a line break behind the semicolon.
  Returns the position of the semicolon in this case, otherwise the size of the string.
*/
size_t findStatementInString( std::string_view string_text );

//\brief Splits for example 'a',$,(1.,2.) into 'a' and $ and (1.,2.)
void splitStepArguments( std::string_view text, std::vector<std::string_view>& args );

//\brief true if the attribute has no value: $ (undefined) or * (derived)
inline bool isNullArgument( std::string_view arg )
{
	return arg.empty() || ( arg.size() == 1 && ( arg[0] == '$' || arg[0] == '*' ) );
}

/*\class StepListReader
  \brief Takes the items one by one from a list like (#1,#2) or ('a',IFCLABEL('b'),$)
*/
class StepListReader
{
public:
	explicit StepListReader( std::string_view list );

	//\brief Returns the number of items of the list, also after next(). This needs to search the text, so use isEmpty() if the number is not necessary
	size_t size() const;
	//\brief Returns true if next() has returned all items
	bool isEmpty() const { return !m_has_item; }

	//\brief Returns the next item
	std::string_view next();

private:
	std::string_view m_remaining_text;
	size_t m_num_taken = 0;
	bool m_has_item = false;		// also true for an item without text, for example the last one of (#1,)
};

// Single values. If the value can not be read, an error is added to the context, and the return value is false.
bool readValue( std::string_view arg, bool& value, StepReadContext& context );
bool readValue( std::string_view arg, LogicalEnum& value, StepReadContext& context );
bool readValue( std::string_view arg, int& value, StepReadContext& context );
IFCQUERY_EXPORT bool readValue( std::string_view arg, int64_t& value, StepReadContext& context );
bool readValue( std::string_view arg, double& value, StepReadContext& context );
bool readValue( std::string_view arg, std::string& value, StepReadContext& context );

// Lists of numbers, for example (1.,2.,3.) or ((1,2,3),(4,5,6))
void readNumberList( std::string_view arg, std::vector<int>& target, StepReadContext& context );
void readNumberList( std::string_view arg, std::vector<double>& target, StepReadContext& context );
void readNumberList( std::string_view arg, List2D<int>& target, StepReadContext& context );
void readNumberList( std::string_view arg, List2D<double>& target, StepReadContext& context );
//\brief Reads up to 3 numbers, the remaining ones are set to NaN
void readNumberList( std::string_view arg, double( &target )[3], StepReadContext& context );

//\brief Returns the index of a value like .STANDARD. in enum_names. If it does not exist, an error is added to the context, and the return value is -1.
int findEnumValue( std::string_view arg, const std::string_view* enum_names, size_t num_enum_names, const char* enum_type_name, StepReadContext& context );

//\brief Returns the entity for a reference like #12. If it does not exist, an error is added to the context, and the return value is nullptr.
const shared_ptr<BuildingEntity>* findEntity( std::string_view reference, StepReadContext& context );

//\brief Adds an error for a reference to an entity that has the wrong type
void addWrongReferenceError( const BuildingEntity& referenced_entity, StepReadContext& context );

//\brief Adds an error for a reference like #12 or a value like IFCLABEL('text') which is not allowed for the attribute
void addWrongTypeError( std::string_view arg, const BuildingObject& object, StepReadContext& context );

//\brief Creates a TYPE object with a single value. The result is nullptr if there is no value.
template<typename T>
shared_ptr<T> readTypeObject( std::string_view arg, StepReadContext& context )
{
	if( isNullArgument( arg ) )
	{
		return shared_ptr<T>();
	}
	shared_ptr<T> type_object = makeStepObject<T>();
	return readValue( arg, type_object->m_value, context ) ? type_object : shared_ptr<T>();
}

//\brief Creates an object of an enumeration type. The result is nullptr if there is no value, or if the value is not known.
template<typename T, size_t N>
shared_ptr<T> readEnumObject( std::string_view arg, const std::string_view( &enum_names )[N], const char* enum_type_name, StepReadContext& context )
{
	const int value = isNullArgument( arg ) ? -1 : findEnumValue( arg, enum_names, N, enum_type_name, context );
	if( value < 0 )
	{
		return shared_ptr<T>();
	}
	shared_ptr<T> type_object = makeStepObject<T>();
	type_object->m_enum = static_cast<decltype( type_object->m_enum )>( value );
	return type_object;
}

template<typename T>
void readEntityReference( std::string_view arg, shared_ptr<T>& target, StepReadContext& context )
{
	target.reset();
	if( isNullArgument( arg ) )
	{
		return;
	}
	if( const shared_ptr<BuildingEntity>* entity = findEntity( arg, context ) )
	{
		T* const referenced_object = fastDynamicCast<T>( entity->get() );
		if( !referenced_object )
		{
			addWrongReferenceError( **entity, context );
			return;
		}
		target = shared_ptr<T>( *entity, referenced_object );
	}
}

//\brief Reads either a reference like #12 or a value with type name like IFCLABEL('text'), without checking the type
shared_ptr<BuildingObject> readEntityOrTypedValue( std::string_view arg, StepReadContext& context );

//\brief Reads a select type. Function is_select_type checks if an object is one of the possible types. T is the common base class of these types
template<typename T>
void readSelectType( std::string_view arg, shared_ptr<T>& target, bool( *is_select_type )( const BuildingObject& ), StepReadContext& context )
{
	target.reset();
	if( isNullArgument( arg ) )
	{
		return;
	}
	const shared_ptr<BuildingObject> object = readEntityOrTypedValue( arg, context );
	if( object && is_select_type( *object ) )
	{
		target = std::static_pointer_cast<T>( object );
	}
	else if( object )
	{
		addWrongTypeError( arg, *object, context );
	}
}

//\brief Adds an error for a list like (#1,$,#2). The list of the attribute does not contain the item without value, so the following items have another position than in the file
void addMissingItemError( std::string_view list, StepReadContext& context );

//\brief Reads a list, without undefined items. readItem converts the text of an item to shared_ptr<T>
template<typename T, typename ReadItem>
void readObjectList( std::string_view arg, std::vector<shared_ptr<T> >& target, ReadItem readItem, StepReadContext& context )
{
	StepListReader list( arg );
	target.clear();
	if( list.isEmpty() )
	{
		return;
	}
	target.reserve( std::count( arg.begin(), arg.end(), ',' ) + 1 );	// exact for a list of references
	bool has_missing_item = false;
	while( !list.isEmpty() )
	{
		if( shared_ptr<T> object = readItem( list.next() ) )
		{
			target.push_back( std::move( object ) );
		}
		else
		{
			has_missing_item = true;
		}
	}
	if( has_missing_item )
	{
		addMissingItemError( arg, context );
	}
}

//\brief As above, for existing code. An item without value gives no error
template<typename T, typename ReadItem>
void readObjectList( std::string_view arg, std::vector<shared_ptr<T> >& target, ReadItem readItem )
{
	StepListReader list( arg );
	target.clear();
	while( !list.isEmpty() )
	{
		if( shared_ptr<T> object = readItem( list.next() ) )
		{
			target.push_back( std::move( object ) );
		}
	}
}

//\brief Reads a list of references, for example (#287,#291,#295)
template<typename T>
void readEntityList( std::string_view arg, std::vector<shared_ptr<T> >& target, StepReadContext& context )
{
	readObjectList( arg, target, [&]( std::string_view item )
		{
			shared_ptr<T> entity;
			readEntityReference( item, entity, context );
			return entity;
		}, context );
}

//\brief Reads a list of lists of references, for example ((#287,#291),(#295,#299))
template<typename T>
void readEntityList( std::string_view arg, std::vector<std::vector<shared_ptr<T> > >& target, StepReadContext& context )
{
	StepListReader list( arg );
	target.clear();
	target.resize( list.size() );
	for( std::vector<shared_ptr<T> >& row : target )
	{
		readEntityList( list.next(), row, context );
	}
}

//\brief Reads a list of select types, for example (#287,IFCLABEL('label'),IFCLENGTHMEASURE(2.0))
template<typename T>
void readSelectTypeList( std::string_view arg, std::vector<shared_ptr<T> >& target, bool( *is_select_type )( const BuildingObject& ), StepReadContext& context )
{
	readObjectList( arg, target, [&]( std::string_view item )
		{
			shared_ptr<T> object;
			readSelectType( item, object, is_select_type, context );
			return object;
		}, context );
}

//\brief Reads a list of TYPE values, for example ('Tahoma','Arial')
template<typename T>
void readTypeList( std::string_view arg, std::vector<shared_ptr<T> >& target, StepReadContext& context )
{
	readObjectList( arg, target, [&]( std::string_view item ) { return T::createObjectFromSTEP( item, context ); }, context );
}

//\brief Finds the name of a class in a map with names in upper case. The names in STEP files should be in upper case, but this is not always the case.
template<typename Map>
typename Map::const_iterator findClassName( const Map& map, std::string_view class_name )
{
	const typename Map::const_iterator it = map.find( class_name );
	if( it != map.end() )
	{
		return it;
	}
	std::string class_name_upper( class_name );
	convertStringToUpperCase( class_name_upper );
	return map.find( class_name_upper );
}
