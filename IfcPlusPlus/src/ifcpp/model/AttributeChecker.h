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
#include <cmath>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <vector>
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/SchemaCheck.h"

namespace IFC4X3
{
	class IfcObject;
}

enum AttributeCondition { MANDATORY, OPTIONAL_VALUE };
enum ItemCondition { ANY_ITEMS, UNIQUE_ITEMS };

//\brief Allowed size of a list, for example { 1, -1 } for LIST [1:?]
struct ListLimits
{
	int m_min;
	int m_max;		// -1 if there is no limit
};

/*\class AttributeChecker
  \brief Checks the attributes of one entity after the other. The functions in IFC4X3/SchemaRules.cpp call it for each attribute, see checkSchema.
*/
class AttributeChecker
{
public:
	using IsSelectType = bool( * )( const BuildingObject& );

	explicit AttributeChecker( std::vector<SchemaError>& errors ) : m_errors( errors ) {}

	//\param derived_attributes Names of attributes that never have a value, see EntityRules
	void setEntity( const BuildingEntity& entity, const char* class_name, const char* derived_attributes );
	void addError( const char* rule, std::string text );

	//\brief Mandatory reference to an entity. The type is already checked by the compiler, or when the file is read
	void checkReference( const char* name, const BuildingObject* value );

	//\brief Attribute with a TYPE or a select type
	template<typename T>
	void checkValue( const char* name, const shared_ptr<T>& value, AttributeCondition condition, IsSelectType is_select_type = nullptr )
	{
		if( value )
		{
			checkItem( name, *value, is_select_type );
		}
		else if( condition == MANDATORY )
		{
			checkReference( name, nullptr );
		}
	}

	//\brief List of entities, TYPE values or select types
	template<typename T>
	void checkList( const char* name, const std::vector<shared_ptr<T> >& list, AttributeCondition condition, ListLimits limits, ItemCondition item_condition, IsSelectType is_select_type = nullptr )
	{
		checkSize( name, list.size(), condition, limits );
		for( const shared_ptr<T>& item : list )
		{
			if( !item )
			{
				addError( name, "the list contains an item without value" );
			}
			else if( !std::is_base_of<BuildingEntity, T>::value || is_select_type )
			{
				checkItem( name, *item, is_select_type );
			}
		}
		if( item_condition == UNIQUE_ITEMS && list.size() > 1 )
		{
			std::vector<const BuildingObject*> items;
			items.reserve( list.size() );
			for( const shared_ptr<T>& item : list )
			{
				items.push_back( item.get() );
			}
			checkUnique( name, items );
		}
	}

	//\brief List of lists of entities
	template<typename T>
	void checkList( const char* name, const std::vector<std::vector<shared_ptr<T> > >& list, AttributeCondition condition, ListLimits limits, ListLimits row_limits, ItemCondition item_condition )
	{
		checkSize( name, list.size(), condition, limits );
		for( const std::vector<shared_ptr<T> >& row : list )
		{
			checkList( name, row, MANDATORY, row_limits, item_condition );
		}
	}

	//\brief List of numbers or of binary values. Parameter type is the class ID of the numbers, if some values are not allowed
	template<typename T>
	void checkList( const char* name, const std::vector<T>& list, AttributeCondition condition, ListLimits limits, ItemCondition item_condition, uint32_t type = 0 )
	{
		checkSize( name, list.size(), condition, limits );
		checkNumbers( name, list, item_condition, type );
	}

	//\brief List of lists of numbers
	template<typename T>
	void checkList( const char* name, const List2D<T>& list, AttributeCondition condition, ListLimits limits, ListLimits row_limits, ItemCondition item_condition, uint32_t type = 0 )
	{
		checkSize( name, list.size(), condition, limits );
		for( List2DRow<const T> row : list )
		{
			// a list can have millions of rows with the same error
			const size_t num_errors = m_errors.size();
			checkSize( name, row.size(), MANDATORY, row_limits );
			checkNumbers( name, row, item_condition, type );
			if( m_errors.size() != num_errors )
			{
				break;
			}
		}
	}

	//\brief Coordinates of IfcCartesianPoint and IfcDirection, undefined numbers are NaN
	void checkList( const char* name, const double( &numbers )[3], AttributeCondition condition, ListLimits limits, ItemCondition /*item_condition*/ )
	{
		checkSize( name, std::find_if( numbers, numbers + 3, []( double number ) { return std::isnan( number ); } ) - numbers, condition, limits );
	}

	//\brief Number of entities that refer to this one
	template<typename T>
	void checkInverse( const char* name, const WeakPtrVector<T>& list, ListLimits limits )
	{
		size_t size = list.size();
		if( limits.m_max >= 0 && size > static_cast<size_t>( limits.m_max ) )
		{
			// the other entity can contain this one twice, this is another error
			std::vector<const void*> entities;
			for( const weak_ptr<T>& entity : list )
			{
				entities.push_back( entity.lock().get() );
			}
			std::sort( entities.begin(), entities.end() );
			size = std::unique( entities.begin(), entities.end() ) - entities.begin();
		}
		checkInverseSize( name, size, limits );
	}

	template<typename T>
	void checkInverse( const char* name, const weak_ptr<T>& entity )
	{
		checkInverseSize( name, entity.expired() ? 0 : 1, { 1, 1 } );
	}

	//\brief If the predefined type is USERDEFINED, the name of the type has to be given in another attribute
	template<typename T, typename Text>
	void checkUserDefined( const shared_ptr<T>& predefined_type, decltype( T::m_enum ) user_defined, const Text& type_name )
	{
		if( predefined_type && predefined_type->m_enum == user_defined && !type_name )
		{
			addError( "CorrectPredefinedType", "the type is USERDEFINED, but its name is missing in ObjectType, ElementType, ProcessType or ResourceType" );
		}
	}

	//\brief The type object of a wall has to be an IfcWallType
	void checkTypeObject( const IFC4X3::IfcObject& object, std::initializer_list<uint32_t> allowed_types );

private:
	void checkItem( const char* name, const BuildingObject& item, IsSelectType is_select_type );
	void checkSize( const char* name, size_t size, AttributeCondition condition, ListLimits limits );
	void checkInverseSize( const char* name, size_t size, ListLimits limits );
	void checkUnique( const char* name, std::vector<const BuildingObject*>& items );
	void checkNumber( const char* name, uint32_t type, double number );

	template<typename List>
	void checkNumbers( const char* name, const List& list, ItemCondition item_condition, uint32_t type )
	{
		using Number = std::decay_t<decltype( *list.begin() )>;
		if constexpr( std::is_arithmetic<Number>::value )
		{
			if( type != 0 && list.size() > 0 )
			{
				checkNumber( name, type, *std::min_element( list.begin(), list.end() ) );
				checkNumber( name, type, *std::max_element( list.begin(), list.end() ) );
			}
			if( item_condition == UNIQUE_ITEMS && list.size() > 1 )
			{
				std::vector<Number> numbers( list.begin(), list.end() );
				std::sort( numbers.begin(), numbers.end() );
				if( std::adjacent_find( numbers.begin(), numbers.end() ) != numbers.end() )
				{
					addError( name, "the list contains the same number twice" );
				}
			}
		}
	}

	std::vector<SchemaError>& m_errors;
	const BuildingEntity* m_entity = nullptr;
	const char* m_class_name = "";
	const char* m_derived_attributes = nullptr;
};
