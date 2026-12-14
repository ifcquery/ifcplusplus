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
#include <string>
#include <vector>
#include "GlobalDefines.h"
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/BuildingObject.h"

class IFCQUERY_EXPORT AttributeObjectVector : public BuildingObject
{
public:
	AttributeObjectVector() = default;
	AttributeObjectVector( const std::vector<shared_ptr<BuildingObject> >& vec ) : m_vec( vec ) {}
	uint32_t classID() const override { return 3667068888; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	std::vector<shared_ptr<BuildingObject> > m_vec;
};

class IFCQUERY_EXPORT BoolAttribute : public BuildingObject
{
public:
	BoolAttribute() = default;
	BoolAttribute( bool value ) : m_value( value ) {}
	uint32_t classID() const override { return 164996446; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	bool m_value = false;
};

class IFCQUERY_EXPORT LogicalAttribute : public BuildingObject
{
public:
	LogicalAttribute() = default;
	LogicalAttribute( LogicalEnum value ) : m_value( value ) {}
	uint32_t classID() const override { return 1777643854; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	LogicalEnum m_value = LOGICAL_UNKNOWN;
};

class IFCQUERY_EXPORT IntegerAttribute : public BuildingObject
{
public:
	IntegerAttribute() = default;
	IntegerAttribute( int value ) : m_value( value ) {}
	uint32_t classID() const override { return 2693262938; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	int m_value = 0;
};

class IFCQUERY_EXPORT RealAttribute : public BuildingObject
{
public:
	RealAttribute() = default;
	RealAttribute( double value ) : m_value( value ) {}
	uint32_t classID() const override { return 93569251; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	double m_value = 0;
};

class IFCQUERY_EXPORT StringAttribute : public BuildingObject
{
public:
	StringAttribute() = default;
	StringAttribute( const std::string& value ) : m_value( value ) {}
	uint32_t classID() const override { return 308612603; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	std::string m_value;
};

class IFCQUERY_EXPORT BinaryAttribute : public BuildingObject
{
public:
	BinaryAttribute() = default;
	BinaryAttribute( const std::string& value ) : m_value( value ) {}
	uint32_t classID() const override { return 2341374947; }
	void writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const override;
	std::string m_value;
};

// The following functions are used in getAttributes and getAttributesInverse of the IFC entities, to add an attribute with name and value
using AttributeNameAndValue = std::pair<std::string, shared_ptr<BuildingObject> >;

inline shared_ptr<BuildingObject> createNumberAttribute( int value ) { return make_shared<IntegerAttribute>( value ); }
inline shared_ptr<BuildingObject> createNumberAttribute( double value ) { return make_shared<RealAttribute>( value ); }

//\brief single attribute
inline void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const shared_ptr<BuildingObject>& value )
{
	vec_attributes.emplace_back( name, value );
}

//\brief single number
inline void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, int value )
{
	vec_attributes.emplace_back( name, createNumberAttribute( value ) );
}

//\brief list of objects
template<typename T>
void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const std::vector<shared_ptr<T> >& values )
{
	shared_ptr<AttributeObjectVector> vec_object = make_shared<AttributeObjectVector>();
	vec_object->m_vec.assign( values.begin(), values.end() );
	vec_attributes.emplace_back( name, vec_object );
}

//\brief list of lists of objects
template<typename T>
void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const std::vector<std::vector<shared_ptr<T> > >& values )
{
	shared_ptr<AttributeObjectVector> vec_object = make_shared<AttributeObjectVector>();
	for( const std::vector<shared_ptr<T> >& row : values )
	{
		shared_ptr<AttributeObjectVector> row_object = make_shared<AttributeObjectVector>();
		row_object->m_vec.assign( row.begin(), row.end() );
		vec_object->m_vec.push_back( row_object );
	}
	vec_attributes.emplace_back( name, vec_object );
}

//\brief list of numbers: std::vector<int>, std::vector<double> or a row of List2D
template<typename NumberList>
shared_ptr<AttributeObjectVector> createNumberListAttribute( const NumberList& values )
{
	shared_ptr<AttributeObjectVector> vec_object = make_shared<AttributeObjectVector>();
	vec_object->m_vec.reserve( values.size() );
	for( auto value : values )
	{
		vec_object->m_vec.push_back( createNumberAttribute( value ) );
	}
	return vec_object;
}

inline void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const std::vector<int>& values )
{
	vec_attributes.emplace_back( name, createNumberListAttribute( values ) );
}

inline void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const std::vector<double>& values )
{
	vec_attributes.emplace_back( name, createNumberListAttribute( values ) );
}

//\brief list of lists of numbers
template<typename T>
void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const List2D<T>& values )
{
	shared_ptr<AttributeObjectVector> vec_object = make_shared<AttributeObjectVector>();
	for( List2DRow<const T> row : values )
	{
		vec_object->m_vec.push_back( createNumberListAttribute( row ) );
	}
	vec_attributes.emplace_back( name, vec_object );
}

//\brief coordinates of IfcCartesianPoint and IfcDirection, undefined numbers are NaN, for example the third one in case of 2D
inline void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const double( &values )[3] )
{
	const double* const values_end = std::find_if( values, values + 3, []( double value ) { return std::isnan( value ); } );
	vec_attributes.emplace_back( name, createNumberListAttribute( List2DRow<const double>( values, values_end - values ) ) );
}

//\brief single inverse attribute
template<typename T>
void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const weak_ptr<T>& value )
{
	vec_attributes.emplace_back( name, value.lock() );
}

//\brief list of inverse attributes
template<typename T>
void addAttribute( std::vector<AttributeNameAndValue>& vec_attributes, const char* name, const WeakPtrVector<T>& values )
{
	shared_ptr<AttributeObjectVector> vec_object = make_shared<AttributeObjectVector>();
	for( const weak_ptr<T>& value : values )
	{
		if( shared_ptr<T> object = value.lock() )
		{
			vec_object->m_vec.push_back( object );
		}
	}
	vec_attributes.emplace_back( name, vec_object );
}
