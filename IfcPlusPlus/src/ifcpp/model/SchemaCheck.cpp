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

#include <array>
#include <functional>
#include <map>
#include <ostream>
#include <set>
#include <sstream>
#include <unordered_map>
#include "ifcpp/IFC4X3/Entities.h"
#include "ifcpp/IFC4X3/EntityFactory.h"
#include "ifcpp/IFC4X3/SchemaRules.h"
#include "ifcpp/IFC4X3/TypeFactory.h"
#include "AttributeChecker.h"
#include "BuildingModel.h"
#include "ParallelLoop.h"

using namespace IFC4X3;

//\brief True if the class is super_class, or derived from it
static bool isDerivedFrom( uint32_t class_id, uint32_t super_class )
{
	while( class_id != super_class )
	{
		const EntityRules* const rules = getEntityRules( class_id );
		if( !rules )
		{
			return false;
		}
		class_id = rules->m_supertype;
	}
	return true;
}

template<typename T, typename S>
static bool isA( const shared_ptr<S>& object )
{
	return fastDynamicCast<const T>( static_cast<const S*>( object.get() ) ) != nullptr;
}

// ---- values -------------------------------------------------------------------------------------------------------------
//\brief Rules of the TYPE declarations for numbers. Returns nullptr if the number is allowed
static const char* findNumberError( uint32_t type, double number )
{
	const auto isInRange = [number]( double min, double max ) { return number >= min && number <= max; };
	switch( type )
	{
	case IFCPOSITIVELENGTHMEASURE:
	case IFCPOSITIVERATIOMEASURE:
	case IFCPOSITIVEPLANEANGLEMEASURE:
	case IFCPOSITIVEINTEGER:
	case IFCHEATINGVALUEMEASURE:
	case IFCCARDINALPOINTREFERENCE: return number > 0 ? nullptr : "has to be greater than 0";
	case IFCNONNEGATIVELENGTHMEASURE: return number >= 0 ? nullptr : "is negative";
	case IFCNORMALISEDRATIOMEASURE:
	case IFCSPECULARROUGHNESS: return isInRange( 0, 1 ) ? nullptr : "is not between 0 and 1";
	case IFCPHMEASURE: return isInRange( 0, 14 ) ? nullptr : "is not between 0 and 14";
	case IFCDIMENSIONCOUNT: return isInRange( 1, 3 ) ? nullptr : "is not between 1 and 3";
	case IFCDAYINMONTHNUMBER: return isInRange( 1, 31 ) ? nullptr : "is not between 1 and 31";
	case IFCDAYINWEEKNUMBER: return isInRange( 1, 7 ) ? nullptr : "is not between 1 and 7";
	case IFCMONTHINYEARNUMBER: return isInRange( 1, 12 ) ? nullptr : "is not between 1 and 12";
	default: return nullptr;
	}
}

static bool isOneOf( const std::string& text, std::initializer_list<const char*> values )
{
	return std::find( values.begin(), values.end(), text ) != values.end();
}

//\brief Number of characters of an UTF-8 text
static size_t countCharacters( const std::string& text )
{
	return std::count_if( text.begin(), text.end(), []( char c ) { return ( c & 0xC0 ) != 0x80; } );
}

void AttributeChecker::checkItem( const char* name, const BuildingObject& item, IsSelectType is_select_type )
{
	const uint32_t type = item.classID();
	if( is_select_type && !is_select_type( item ) )
	{
		addError( name, std::string( "the type " ) + EntityFactory::getStringForClassID( type ) + " is not allowed" );
		return;
	}
	switch( type )
	{
	case IFCPOSITIVELENGTHMEASURE:
	case IFCNONNEGATIVELENGTHMEASURE: checkNumber( name, type, static_cast<const IfcLengthMeasure&>( item ).m_value ); break;
	case IFCPOSITIVERATIOMEASURE:
	case IFCNORMALISEDRATIOMEASURE: checkNumber( name, type, static_cast<const IfcRatioMeasure&>( item ).m_value ); break;
	case IFCPOSITIVEPLANEANGLEMEASURE: checkNumber( name, type, static_cast<const IfcPlaneAngleMeasure&>( item ).m_value ); break;
	case IFCPOSITIVEINTEGER: checkNumber( name, type, static_cast<const IfcInteger&>( item ).m_value ); break;
	case IFCHEATINGVALUEMEASURE: checkNumber( name, type, static_cast<const IfcHeatingValueMeasure&>( item ).m_value ); break;
	case IFCCARDINALPOINTREFERENCE: checkNumber( name, type, static_cast<const IfcCardinalPointReference&>( item ).m_value ); break;
	case IFCSPECULARROUGHNESS: checkNumber( name, type, static_cast<const IfcSpecularRoughness&>( item ).m_value ); break;
	case IFCPHMEASURE: checkNumber( name, type, static_cast<const IfcPHMeasure&>( item ).m_value ); break;
	case IFCDIMENSIONCOUNT: checkNumber( name, type, static_cast<const IfcDimensionCount&>( item ).m_value ); break;
	case IFCDAYINMONTHNUMBER: checkNumber( name, type, static_cast<const IfcDayInMonthNumber&>( item ).m_value ); break;
	case IFCDAYINWEEKNUMBER: checkNumber( name, type, static_cast<const IfcDayInWeekNumber&>( item ).m_value ); break;
	case IFCMONTHINYEARNUMBER: checkNumber( name, type, static_cast<const IfcMonthInYearNumber&>( item ).m_value ); break;
	case IFCLABEL:
		if( countCharacters( static_cast<const IfcLabel&>( item ).m_value ) > 255 )
		{
			addError( name, "the text has more than 255 characters" );
		}
		break;
	case IFCIDENTIFIER:
		if( countCharacters( static_cast<const IfcIdentifier&>( item ).m_value ) > 255 )
		{
			addError( name, "the text has more than 255 characters" );
		}
		break;
	case IFCBOXALIGNMENT:
		if( !isOneOf( static_cast<const IfcBoxAlignment&>( item ).m_value, { "top-left", "top-middle", "top-right", "middle-left", "center", "middle-right", "bottom-left", "bottom-middle", "bottom-right" } ) )
		{
			addError( name, "the value is not known" );
		}
		break;
	case IFCCOMPOUNDPLANEANGLEMEASURE:
	{
		const std::vector<int>& angle = static_cast<const IfcCompoundPlaneAngleMeasure&>( item ).m_vec;
		if( angle.size() < 3 || angle.size() > 4 || std::abs( angle[1] ) >= 60 || std::abs( angle[2] ) >= 60 || ( angle.size() == 4 && std::abs( angle[3] ) >= 1000000 ) )
		{
			addError( name, "the angle needs 3 or 4 numbers, with less than 60 minutes, 60 seconds and 1000000 millionths of a second" );
		}
		else if( *std::min_element( angle.begin(), angle.end() ) < 0 && *std::max_element( angle.begin(), angle.end() ) > 0 )
		{
			addError( name, "the numbers of the angle do not have the same sign" );
		}
		break;
	}
	case IFCLINEINDEX: checkSize( name, static_cast<const IfcLineIndex&>( item ).m_vec.size(), MANDATORY, { 2, -1 } ); break;
	case IFCARCINDEX: checkSize( name, static_cast<const IfcArcIndex&>( item ).m_vec.size(), MANDATORY, { 3, 3 } ); break;
	case IFCPROPERTYSETDEFINITIONSET: checkSize( name, static_cast<const IfcPropertySetDefinitionSet&>( item ).m_vec.size(), MANDATORY, { 1, -1 } ); break;
	default: break;
	}
}

// ---- attributes ---------------------------------------------------------------------------------------------------------
void AttributeChecker::setEntity( const BuildingEntity& entity, const char* class_name, const char* derived_attributes )
{
	m_entity = &entity;
	m_class_name = class_name;
	m_derived_attributes = derived_attributes;
}

void AttributeChecker::addError( const char* rule, std::string text )
{
	m_errors.push_back( { m_entity->m_tag, m_class_name, rule, std::move( text ) } );
}

void AttributeChecker::checkReference( const char* name, const BuildingObject* value )
{
	if( !value && ( !m_derived_attributes || std::string( m_derived_attributes ).find( "," + std::string( name ) + "," ) == std::string::npos ) )
	{
		addError( name, "the attribute is mandatory, but it has no value" );
	}
}

void AttributeChecker::checkNumber( const char* name, uint32_t type, double number )
{
	if( const char* const error = findNumberError( type, number ) )
	{
		std::ostringstream text;
		text << "the number " << number << " " << error;
		addError( name, text.str() );
	}
}

static std::string getLimitText( size_t size, ListLimits limits )
{
	const bool is_too_small = size < static_cast<size_t>( limits.m_min );
	return std::to_string( size ) + ( is_too_small ? ", at least " + std::to_string( limits.m_min ) : ", not more than " + std::to_string( limits.m_max ) );
}

static bool isAllowed( size_t size, ListLimits limits )
{
	return size >= static_cast<size_t>( limits.m_min ) && ( limits.m_max < 0 || size <= static_cast<size_t>( limits.m_max ) );
}

void AttributeChecker::checkSize( const char* name, size_t size, AttributeCondition condition, ListLimits limits )
{
	if( isAllowed( size, limits ) || ( size == 0 && condition == OPTIONAL_VALUE ) )
	{
		return;
	}
	if( size == 0 )
	{
		checkReference( name, nullptr );
		return;
	}
	addError( name, "the number of items in the list is " + getLimitText( size, limits ) + ( size < static_cast<size_t>( limits.m_min ) ? " are necessary" : " are allowed" ) );
}

void AttributeChecker::checkInverseSize( const char* name, size_t size, ListLimits limits )
{
	if( !isAllowed( size, limits ) )
	{
		addError( name, "the number of entities that refer to this one is " + getLimitText( size, limits ) + ( size < static_cast<size_t>( limits.m_min ) ? " is necessary" : " is allowed" ) );
	}
}

void AttributeChecker::checkUnique( const char* name, std::vector<const BuildingObject*>& items )
{
	std::sort( items.begin(), items.end() );
	const auto it = std::adjacent_find( items.begin(), items.end() );
	if( it != items.end() && *it )
	{
		const BuildingEntity* const entity = dynamic_cast<const BuildingEntity*>( *it );
		addError( name, "the list contains the same item twice" + ( entity ? ": #" + std::to_string( entity->m_tag ) : std::string() ) );
	}
}

void AttributeChecker::checkTypeObject( const IfcObject& object, std::initializer_list<uint32_t> allowed_types )
{
	for( const weak_ptr<IfcRelDefinesByType>& relation : object.m_IsTypedBy_inverse )
	{
		const shared_ptr<IfcRelDefinesByType> defines = relation.lock();
		if( !defines || !defines->m_RelatingType )
		{
			continue;
		}
		const uint32_t type = defines->m_RelatingType->classID();
		const bool is_style = type == IFCDOORSTYLE || type == IFCWINDOWSTYLE;		// types of doors and windows until IFC2X3
		if( !is_style && std::none_of( allowed_types.begin(), allowed_types.end(), [type]( uint32_t allowed_type ) { return isDerivedFrom( type, allowed_type ); } ) )
		{
			addError( "CorrectTypeAssigned", std::string( "the type object is an " ) + EntityFactory::getStringForClassID( type ) + ", not an " + EntityFactory::getStringForClassID( *allowed_types.begin() ) );
		}
	}
}

// ---- WHERE rules --------------------------------------------------------------------------------------------------------
namespace
{
	struct WhereRule
	{
		uint32_t m_class_id;
		const char* m_name;
		std::function<bool( const BuildingEntity& )> m_is_fulfilled;	// also true if it is not known, for example because an attribute is missing
		const char* m_text;
	};
}

template<typename T, typename IsFulfilled>
static WhereRule rule( const char* name, IsFulfilled is_fulfilled, const char* text )
{
	return { T().classID(), name, [is_fulfilled]( const BuildingEntity& entity ) { return is_fulfilled( static_cast<const T&>( entity ) ); }, text };
}

// Number of coordinates, 0 if it is not known
static int getDim( const double( &numbers )[3] )
{
	return static_cast<int>( std::find_if( numbers, numbers + 3, []( double number ) { return std::isnan( number ); } ) - numbers );
}

static int getDim( const IfcCurve* curve );

static int getDim( const IfcDirection* direction )
{
	return direction ? getDim( direction->m_DirectionRatios ) : 0;
}

static int getDim( const IfcPoint* point )
{
	if( const IfcCartesianPoint* cartesian_point = fastDynamicCast<const IfcCartesianPoint>( point ) )
	{
		return getDim( cartesian_point->m_Coordinates );
	}
	if( const IfcPointOnCurve* point_on_curve = fastDynamicCast<const IfcPointOnCurve>( point ) )
	{
		return getDim( point_on_curve->m_BasisCurve.get() );
	}
	if( const IfcPointByDistanceExpression* point_by_distance = fastDynamicCast<const IfcPointByDistanceExpression>( point ) )
	{
		return getDim( point_by_distance->m_BasisCurve.get() );
	}
	return point ? 3 : 0;		// IfcPointOnSurface
}

static int getDim( const IfcPlacement* placement )
{
	return placement ? getDim( placement->m_Location.get() ) : 0;
}

static int getDim( const IfcSegment* segment )
{
	if( const IfcCompositeCurveSegment* composite_segment = fastDynamicCast<const IfcCompositeCurveSegment>( segment ) )
	{
		return getDim( composite_segment->m_ParentCurve.get() );
	}
	const IfcCurveSegment* const curve_segment = fastDynamicCast<const IfcCurveSegment>( segment );
	return curve_segment ? getDim( curve_segment->m_ParentCurve.get() ) : 0;
}

static int getDim( const IfcCurve* curve )
{
	if( !curve )
	{
		return 0;
	}
	if( const IfcPolyline* polyline = fastDynamicCast<const IfcPolyline>( curve ) )
	{
		return polyline->m_Points.empty() ? 0 : getDim( polyline->m_Points[0].get() );
	}
	if( const IfcIndexedPolyCurve* poly_curve = fastDynamicCast<const IfcIndexedPolyCurve>( curve ) )
	{
		return isA<IfcCartesianPointList2D>( poly_curve->m_Points ) ? 2 : ( isA<IfcCartesianPointList3D>( poly_curve->m_Points ) ? 3 : 0 );
	}
	if( const IfcTrimmedCurve* trimmed_curve = fastDynamicCast<const IfcTrimmedCurve>( curve ) )
	{
		return getDim( trimmed_curve->m_BasisCurve.get() );
	}
	if( const IfcConic* conic = fastDynamicCast<const IfcConic>( curve ) )
	{
		return getDim( conic->m_Position.get() );
	}
	if( const IfcLine* line = fastDynamicCast<const IfcLine>( curve ) )
	{
		return getDim( line->m_Pnt.get() );
	}
	if( const IfcCompositeCurve* composite_curve = fastDynamicCast<const IfcCompositeCurve>( curve ) )
	{
		if( fastDynamicCast<const IfcGradientCurve>( curve ) || fastDynamicCast<const IfcSegmentedReferenceCurve>( curve ) )
		{
			return 3;
		}
		return composite_curve->m_Segments.empty() ? 0 : getDim( composite_curve->m_Segments[0].get() );
	}
	if( const IfcBSplineCurve* spline = fastDynamicCast<const IfcBSplineCurve>( curve ) )
	{
		return spline->m_ControlPointsList.empty() ? 0 : getDim( spline->m_ControlPointsList[0].get() );
	}
	if( const IfcSpiral* spiral = fastDynamicCast<const IfcSpiral>( curve ) )
	{
		return getDim( spiral->m_Position.get() );
	}
	if( const IfcPolynomialCurve* polynomial_curve = fastDynamicCast<const IfcPolynomialCurve>( curve ) )
	{
		return polynomial_curve->m_CoefficientsZ.empty() ? getDim( polynomial_curve->m_Position.get() ) : 3;
	}
	return fastDynamicCast<const IfcOffsetCurve2D>( curve ) ? 2 : 3;
}

//\brief True if the number of coordinates is correct, or if it is not known
template<typename T>
static bool hasDim( const shared_ptr<T>& object, int dim )
{
	const int object_dim = getDim( object.get() );
	return object_dim == 0 || object_dim == dim;
}

template<typename T>
static bool haveSameDim( const std::vector<shared_ptr<T> >& objects )
{
	return objects.empty() || std::all_of( objects.begin(), objects.end(), [dim = getDim( objects[0].get() )]( const shared_ptr<T>& object ) { return dim == 0 || hasDim( object, dim ); } );
}

//\brief Direction with length 1
static std::array<double, 3> getUnitVector( const IfcDirection& direction )
{
	const double( &r )[3] = direction.m_DirectionRatios;
	const double z = std::isnan( r[2] ) ? 0 : r[2];
	const double length = std::sqrt( r[0]*r[0] + r[1]*r[1] + z*z );
	return { r[0]/length, r[1]/length, z/length };
}

static bool areParallel( const shared_ptr<IfcDirection>& a, const shared_ptr<IfcDirection>& b )
{
	if( !a || !b )
	{
		return false;
	}
	const std::array<double, 3> u = getUnitVector( *a );
	const std::array<double, 3> v = getUnitVector( *b );
	return std::hypot( u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0] ) < 1e-9;
}

//\brief Compares two numbers. The result is true if one of them is not given
template<typename A, typename B>
static bool isLess( const shared_ptr<A>& a, const shared_ptr<B>& b, double factor = 1 )
{
	return !a || !b || a->m_value < b->m_value*factor;
}

//\brief Checks a fillet radius: radius <= ( width - thickness )/2, where thickness is optional
template<typename A, typename B, typename C>
static bool isRadiusPossible( const shared_ptr<A>& radius, const shared_ptr<B>& width, const shared_ptr<C>& thickness, double thickness_factor = 1 )
{
	return !radius || !width || radius->m_value <= ( width->m_value - ( thickness ? thickness->m_value*thickness_factor : 0 ) )/2*( 1 + 1e-9 );
}

static bool isProfileType( const shared_ptr<IfcProfileDef>& profile, IfcProfileTypeEnum::IfcProfileTypeEnumEnum type )
{
	return !profile || !profile->m_ProfileType || profile->m_ProfileType->m_enum == type;
}

static bool haveSameProfileType( const std::vector<shared_ptr<IfcProfileDef> >& profiles )
{
	return std::all_of( profiles.begin(), profiles.end(), [&profiles]( const shared_ptr<IfcProfileDef>& profile )
		{
			return !profiles[0] || !profiles[0]->m_ProfileType || isProfileType( profile, profiles[0]->m_ProfileType->m_enum );
		} );
}

static bool isTaperedProfilePossible( const shared_ptr<IfcProfileDef>& start, const shared_ptr<IfcProfileDef>& end )
{
	if( !start || !end )
	{
		return true;
	}
	if( const IfcDerivedProfileDef* derived_profile = fastDynamicCast<const IfcDerivedProfileDef>( end.get() ) )
	{
		return derived_profile->m_ParentProfile == start;
	}
	return isA<IfcParameterizedProfileDef>( start ) && start->classID() == end->classID();
}

template<typename T, typename List>
static size_t countItems( const List& list )
{
	return std::count_if( list.begin(), list.end(), []( const auto& item ) { return isA<T>( item ); } );
}

template<typename T, typename List>
static bool areAll( const List& list )
{
	return countItems<T>( list ) == list.size();
}

template<typename List, typename T>
static bool contains( const List& list, const T* object )
{
	return std::any_of( list.begin(), list.end(), [object]( const auto& item ) { return static_cast<const BuildingObject*>( item.get() ) == static_cast<const BuildingObject*>( object ); } );
}

//\brief Checks the names of properties and quantities, for example that a property set does not contain two properties with the same name
template<typename T>
static bool haveUniqueNames( const std::vector<shared_ptr<T> >& objects )
{
	std::vector<std::string_view> names;
	names.reserve( objects.size() );
	for( const shared_ptr<T>& object : objects )
	{
		if( object && object->m_Name )
		{
			names.push_back( object->m_Name->m_value );
		}
	}
	std::sort( names.begin(), names.end() );
	return std::adjacent_find( names.begin(), names.end() ) == names.end();
}

static bool haveSameType( const std::vector<shared_ptr<IfcValue> >& values )
{
	return std::all_of( values.begin(), values.end(), [&values]( const shared_ptr<IfcValue>& value ) { return !value || !values[0] || value->classID() == values[0]->classID(); } );
}

static bool haveSameType( const shared_ptr<IfcValue>& a, const shared_ptr<IfcValue>& b )
{
	return !a || !b || a->classID() == b->classID();
}

static std::string getValueText( const BuildingObject& value )
{
	std::stringstream stream;
	value.getStepParameter( stream, true, 15 );
	return stream.str();
}

static bool areEnumerationValues( const IfcPropertyEnumeratedValue& property )
{
	if( !property.m_EnumerationReference )
	{
		return true;
	}
	std::set<std::string> allowed_values;
	for( const shared_ptr<IfcValue>& value : property.m_EnumerationReference->m_EnumerationValues )
	{
		if( value )
		{
			allowed_values.insert( getValueText( *value ) );
		}
	}
	return std::all_of( property.m_EnumerationValues.begin(), property.m_EnumerationValues.end(), [&allowed_values]( const shared_ptr<IfcValue>& value ) { return !value || allowed_values.count( getValueText( *value ) ) > 0; } );
}

static bool hasUnitType( const shared_ptr<IfcNamedUnit>& unit, IfcUnitEnum::IfcUnitEnumEnum type )
{
	return !unit || !unit->m_UnitType || unit->m_UnitType->m_enum == type;
}

//\brief Checks that there is only one unit of each type
static bool areUnitsUnique( const IfcUnitAssignment& units )
{
	std::set<std::pair<int, int> > types;
	for( const shared_ptr<IfcUnit>& unit : units.m_Units )
	{
		std::pair<int, int> type;
		if( const IfcNamedUnit* named_unit = fastDynamicCast<const IfcNamedUnit>( unit.get() ) )
		{
			if( !named_unit->m_UnitType || named_unit->m_UnitType->m_enum == IfcUnitEnum::ENUM_USERDEFINED )
			{
				continue;
			}
			type = { 0, named_unit->m_UnitType->m_enum };
		}
		else if( const IfcDerivedUnit* derived_unit = fastDynamicCast<const IfcDerivedUnit>( unit.get() ) )
		{
			if( !derived_unit->m_UnitType || derived_unit->m_UnitType->m_enum == IfcDerivedUnitEnum::ENUM_USERDEFINED )
			{
				continue;
			}
			type = { 1, derived_unit->m_UnitType->m_enum };
		}
		else
		{
			type = { 2, 0 };		// currency
		}
		if( !types.insert( type ).second )
		{
			return false;
		}
	}
	return true;
}

//\brief Property sets that are assigned to the object by relationships need to have different names
static bool haveUniquePropertySets( const IfcObject& object )
{
	std::vector<shared_ptr<IfcPropertySet> > property_sets;
	const auto addPropertySet = [&property_sets]( const shared_ptr<BuildingObject>& definition )
	{
		const shared_ptr<IfcPropertySet> property_set = fastDynamicPointerCast<IfcPropertySet>( definition );
		if( property_set && !contains( property_sets, property_set.get() ) )
		{
			property_sets.push_back( property_set );
		}
	};
	for( const weak_ptr<IfcRelDefinesByProperties>& relation : object.m_IsDefinedBy_inverse )
	{
		const shared_ptr<IfcRelDefinesByProperties> defines = relation.lock();
		if( !defines )
		{
			continue;
		}
		addPropertySet( defines->m_RelatingPropertyDefinition );
		if( const IfcPropertySetDefinitionSet* definitions = fastDynamicCast<const IfcPropertySetDefinitionSet>( defines->m_RelatingPropertyDefinition.get() ) )
		{
			for( const shared_ptr<IfcPropertySetDefinition>& definition : definitions->m_vec )
			{
				addPropertySet( definition );
			}
		}
	}
	return haveUniqueNames( property_sets );
}

static bool hasUniquePropertySets( const IfcTypeObject& type_object )
{
	std::vector<shared_ptr<IfcPropertySet> > property_sets;
	for( const shared_ptr<IfcPropertySetDefinition>& definition : type_object.m_HasPropertySets )
	{
		property_sets.push_back( fastDynamicPointerCast<IfcPropertySet>( definition ) );
	}
	return haveUniqueNames( property_sets );
}

static bool isPartOfSpatialStructure( const IfcSpatialStructureElement& element )
{
	if( element.m_Decomposes_inverse.size() != 1 )
	{
		return false;
	}
	const shared_ptr<IfcRelAggregates> aggregates = element.m_Decomposes_inverse[0].lock();
	return aggregates && ( isA<IfcProject>( aggregates->m_RelatingObject ) || isA<IfcSpatialStructureElement>( aggregates->m_RelatingObject ) );
}

//\brief An element is contained in the spatial structure itself, or it is a part of another element
static bool isInSpatialStructure( const IfcElement& element )
{
	return !element.m_ContainedInStructure_inverse.empty() || !element.m_Decomposes_inverse.empty() || !element.m_Nests_inverse.empty()
		|| fastDynamicCast<const IfcFeatureElement>( &element ) || !element.m_HasContext_inverse.empty();
}

static size_t countMaterials( const IfcBuiltElement& element )
{
	size_t num_materials = 0;
	for( const weak_ptr<IfcRelAssociates>& relation : element.m_HasAssociations_inverse )
	{
		num_materials += isA<IfcRelAssociatesMaterial>( relation.lock() );
	}
	return num_materials;
}

static bool isBoundaryTypeCorrect( const IfcRelSpaceBoundary& boundary )
{
	if( !boundary.m_PhysicalOrVirtualBoundary || !boundary.m_RelatedBuildingElement )
	{
		return true;
	}
	switch( boundary.m_PhysicalOrVirtualBoundary->m_enum )
	{
	case IfcPhysicalOrVirtualEnum::ENUM_PHYSICAL: return !isA<IfcVirtualElement>( boundary.m_RelatedBuildingElement );
	case IfcPhysicalOrVirtualEnum::ENUM_VIRTUAL: return isA<IfcVirtualElement>( boundary.m_RelatedBuildingElement ) || isA<IfcOpeningElement>( boundary.m_RelatedBuildingElement );
	default: return true;
	}
}

//\brief Function IfcShapeRepresentationTypes of the schema: checks if all items have the type that is given as text, for example SweptSolid
static bool isRepresentationTypeCorrect( const IfcShapeRepresentation& representation )
{
	if( !representation.m_RepresentationType )
	{
		return true;
	}
	using IsAllowed = std::function<bool( const shared_ptr<IfcRepresentationItem>& )>;
	using Item = const shared_ptr<IfcRepresentationItem>&;
	static const auto isSurfaceModel = []( Item item ) { return isA<IfcTessellatedItem>( item ) || isA<IfcShellBasedSurfaceModel>( item ) || isA<IfcFaceBasedSurfaceModel>( item ); };
	static const auto isCurve = []( Item item, int dim ) { const IfcCurve* curve = fastDynamicCast<const IfcCurve>( item.get() ); return curve && ( dim == 0 || getDim( curve ) == dim || getDim( curve ) == 0 ); };
	static const auto isCurveSet = []( Item item )
	{
		const IfcGeometricSet* const geometric_set = fastDynamicCast<const IfcGeometricSet>( item.get() );
		return geometric_set && countItems<IfcSurface>( geometric_set->m_Elements ) == 0;
	};
	static const std::unordered_map<std::string, IsAllowed> types =
	{
		{ "Point", []( Item item ) { return isA<IfcPoint>( item ) || isA<IfcCartesianPointList>( item ); } },
		{ "PointCloud", []( Item item ) { return isA<IfcCartesianPointList3D>( item ); } },
		{ "Curve", []( Item item ) { return isCurve( item, 0 ); } },
		{ "Curve2D", []( Item item ) { return isCurve( item, 2 ); } },
		{ "Curve3D", []( Item item ) { return isCurve( item, 3 ); } },
		{ "Segment", []( Item item ) { return isA<IfcSegment>( item ); } },
		{ "Surface", []( Item item ) { return isA<IfcSurface>( item ); } },
		{ "Surface3D", []( Item item ) { return isA<IfcSurface>( item ); } },
		{ "SectionedSurface", []( Item item ) { return isA<IfcSectionedSurface>( item ); } },
		{ "FillArea", []( Item item ) { return isA<IfcAnnotationFillArea>( item ); } },
		{ "Text", []( Item item ) { return isA<IfcTextLiteral>( item ); } },
		{ "AdvancedSurface", []( Item item ) { return isA<IfcBSplineSurface>( item ); } },
		{ "Annotation2D", []( Item item ) { return isA<IfcPoint>( item ) || isA<IfcCurve>( item ) || isA<IfcGeometricCurveSet>( item ) || isA<IfcAnnotationFillArea>( item ) || isA<IfcTextLiteral>( item ); } },
		{ "GeometricSet", []( Item item ) { return isA<IfcGeometricSet>( item ) || isA<IfcPoint>( item ) || isA<IfcCurve>( item ) || isA<IfcSurface>( item ); } },
		{ "GeometricCurveSet", []( Item item ) { return isCurveSet( item ) || isA<IfcPoint>( item ) || isA<IfcCurve>( item ); } },
		{ "Tessellation", []( Item item ) { return isA<IfcTessellatedItem>( item ); } },
		{ "SurfaceOrSolidModel", []( Item item ) { return isSurfaceModel( item ) || isA<IfcSolidModel>( item ); } },
		{ "SurfaceModel", []( Item item ) { return isSurfaceModel( item ); } },
		{ "SolidModel", []( Item item ) { return isA<IfcSolidModel>( item ); } },
		{ "SweptSolid", []( Item item ) { return ( isA<IfcExtrudedAreaSolid>( item ) && !isA<IfcExtrudedAreaSolidTapered>( item ) ) || ( isA<IfcRevolvedAreaSolid>( item ) && !isA<IfcRevolvedAreaSolidTapered>( item ) ); } },
		{ "AdvancedSweptSolid", []( Item item ) { return isA<IfcSweptAreaSolid>( item ) || isA<IfcSweptDiskSolid>( item ) || isA<IfcSectionedSolidHorizontal>( item ); } },
		{ "CSG", []( Item item ) { return isA<IfcBooleanResult>( item ) || isA<IfcCsgPrimitive3D>( item ) || isA<IfcCsgSolid>( item ); } },
		{ "Clipping", []( Item item ) { return isA<IfcCsgSolid>( item ) || isA<IfcBooleanClippingResult>( item ); } },
		{ "Brep", []( Item item ) { return isA<IfcFacetedBrep>( item ); } },
		{ "AdvancedBrep", []( Item item ) { return isA<IfcManifoldSolidBrep>( item ); } },
		{ "BoundingBox", []( Item item ) { return isA<IfcBoundingBox>( item ); } },
		{ "SectionedSpine", []( Item item ) { return isA<IfcSectionedSpine>( item ); } },
		{ "LightSource", []( Item item ) { return isA<IfcLightSource>( item ); } },
		{ "MappedRepresentation", []( Item item ) { return isA<IfcMappedItem>( item ); } },
	};
	const auto it = types.find( representation.m_RepresentationType->m_value );
	return it == types.end() || std::all_of( representation.m_Items.begin(), representation.m_Items.end(), it->second );
}

static bool isTopologyTypeCorrect( const IfcTopologyRepresentation& representation )
{
	const std::string type = representation.m_RepresentationType ? representation.m_RepresentationType->m_value : "";
	const auto& items = representation.m_Items;
	return ( type != "Vertex" || areAll<IfcVertex>( items ) ) && ( type != "Edge" || areAll<IfcEdge>( items ) ) && ( type != "Path" || areAll<IfcPath>( items ) ) && ( type != "Face" || areAll<IfcFace>( items ) )
		&& ( type != "Shell" || countItems<IfcOpenShell>( items ) + countItems<IfcClosedShell>( items ) == items.size() );
}

//\brief The end of a segment has to be the start of the next one
static bool areSegmentsConsecutive( const IfcIndexedPolyCurve& curve )
{
	int previous = -1;
	for( const shared_ptr<IfcSegmentIndexSelect>& segment : curve.m_Segments )
	{
		const IfcLineIndex* const line = fastDynamicCast<const IfcLineIndex>( segment.get() );
		const IfcArcIndex* const arc = fastDynamicCast<const IfcArcIndex>( segment.get() );
		if( ( !line && !arc ) || ( line ? line->m_vec : arc->m_vec ).empty() )
		{
			return true;
		}
		const std::vector<int>& points = line ? line->m_vec : arc->m_vec;
		if( previous >= 0 && points.front() != previous )
		{
			return false;
		}
		previous = points.back();
	}
	return true;
}

static const IfcVertex* getVertex( const IfcOrientedEdge& edge, bool is_start )
{
	if( !edge.m_EdgeElement || !edge.m_Orientation )
	{
		return nullptr;
	}
	return ( edge.m_Orientation->m_value == is_start ? edge.m_EdgeElement->m_EdgeStart : edge.m_EdgeElement->m_EdgeEnd ).get();
}

static bool isContinuous( const std::vector<shared_ptr<IfcOrientedEdge> >& edges, bool is_closed )
{
	for( size_t ii = is_closed ? 0 : 1; ii < edges.size(); ++ii )
	{
		const shared_ptr<IfcOrientedEdge>& previous = edges[ii == 0 ? edges.size() - 1 : ii - 1];
		if( previous && edges[ii] )
		{
			const IfcVertex* const end = getVertex( *previous, false );
			const IfcVertex* const start = getVertex( *edges[ii], true );
			if( start && end && start != end )
			{
				return false;
			}
		}
	}
	return true;
}

//\brief Function IfcConstraintsParamBSpline of the schema
static bool isSplineCorrect( const shared_ptr<IfcInteger>& degree, size_t num_control_points, const std::vector<int>& multiplicities, const std::vector<double>& knots )
{
	if( !degree || num_control_points == 0 || knots.size() != multiplicities.size() )
	{
		return true;		// see the other rules
	}
	const size_t num_knots = knots.size();
	int sum = 0;
	for( size_t ii = 0; ii < num_knots; ++ii )
	{
		const bool is_end = ii == 0 || ii == num_knots - 1;
		if( multiplicities[ii] < 1 || multiplicities[ii] > degree->m_value + ( is_end ? 1 : 0 ) || ( ii > 0 && knots[ii] <= knots[ii - 1] ) )
		{
			return false;
		}
		sum += multiplicities[ii];
	}
	return degree->m_value >= 1 && num_knots >= 2 && num_control_points > static_cast<size_t>( degree->m_value ) && sum == degree->m_value + static_cast<int>( num_control_points ) + 1;
}

static bool hasBoundedDirectrix( const shared_ptr<IfcCurve>& directrix, bool has_start_and_end )
{
	return !directrix || has_start_and_end || isA<IfcConic>( directrix ) || isA<IfcBoundedCurve>( directrix );
}

//\brief Checks the geometry of all edges of a face
template<typename IsAllowed>
static bool checkEdges( const IfcAdvancedFace& face, IsAllowed is_allowed )
{
	for( const shared_ptr<IfcFaceBound>& bound : face.m_Bounds )
	{
		const IfcEdgeLoop* const loop = bound ? fastDynamicCast<const IfcEdgeLoop>( bound->m_Bound.get() ) : nullptr;
		if( loop && !std::all_of( loop->m_EdgeList.begin(), loop->m_EdgeList.end(), [&is_allowed]( const shared_ptr<IfcOrientedEdge>& edge ) { return !edge || !edge->m_EdgeElement || is_allowed( *edge->m_EdgeElement ); } ) )
		{
			return false;
		}
	}
	return true;
}

static bool hasEdgeCurve( const IfcEdge& edge )
{
	return fastDynamicCast<const IfcEdgeCurve>( &edge ) != nullptr;
}

static bool hasApplicableCurve( const IfcEdge& edge )
{
	const IfcEdgeCurve* const edge_curve = fastDynamicCast<const IfcEdgeCurve>( &edge );
	return !edge_curve || !edge_curve->m_EdgeGeometry || isA<IfcLine>( edge_curve->m_EdgeGeometry ) || isA<IfcConic>( edge_curve->m_EdgeGeometry )
		|| isA<IfcPolyline>( edge_curve->m_EdgeGeometry ) || isA<IfcBSplineCurve>( edge_curve->m_EdgeGeometry );
}

static bool isLocationCartesian( const IfcPlacement& placement )
{
	return !placement.m_Location || isA<IfcCartesianPoint>( placement.m_Location );
}

static bool isClosed( const shared_ptr<IfcBooleanOperand>& operand )
{
	if( const IfcTriangulatedFaceSet* triangles = fastDynamicCast<const IfcTriangulatedFaceSet>( operand.get() ) )
	{
		return triangles->m_Closed && triangles->m_Closed->m_value;
	}
	const IfcPolygonalFaceSet* const polygons = fastDynamicCast<const IfcPolygonalFaceSet>( operand.get() );
	return !polygons || ( polygons->m_Closed && polygons->m_Closed->m_value );
}

static bool isPriorityValid( const shared_ptr<IfcInteger>& priority )
{
	return !priority || ( priority->m_value >= 0 && priority->m_value <= 100 );
}

template<typename Relation, typename Object>
static bool isOther( const Relation& relation, const Object& relating_object )
{
	return !relating_object || !contains( relation.m_RelatedObjects, relating_object.get() );
}

static const char* const SELF_REFERENCE = "the object has a relationship with itself";
static const char* const PROFILE_SIZE = "the thickness is too large for the width or depth of the profile";
static const char* const PROFILE_RADIUS = "the radius is too large for the width or depth of the profile";
static const char* const IS_2D = "the curve, point or direction has to be two-dimensional";
static const char* const IS_3D = "the curve, point or direction has to be three-dimensional";
static const char* const SAME_DIM = "the number of coordinates is not the same for all parts";
static const char* const NAME_IS_MISSING = "the name is missing";
static const char* const SAME_NAMES = "there are two or more with the same name";
static const char* const SAME_TYPES = "the values do not have the same type";
static const char* const NEGATIVE_QUANTITY = "the quantity is negative";
static const char* const WRONG_UNIT = "the unit is not a unit for this kind of value";
static const char* const NOT_BOUNDED = "the start and end parameters are missing, but the directrix is not a bounded curve";
static const char* const SURFACE_STYLES = "there is more than one style element of the same kind";
static const char* const NOT_CARTESIAN = "the location has to be a cartesian point";
static const char* const SECTION_POSITIONS = "the number of cross sections and the number of positions are not the same";

static const std::vector<WhereRule>& getWhereRules()
{
	using ProfileType = IfcProfileTypeEnum;
	static const std::vector<WhereRule> rules =
	{
		// project and spatial structure
		rule<IfcProject>( "HasName", []( const IfcProject& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcProject>( "CorrectContext", []( const IfcProject& e ) { return countItems<IfcGeometricRepresentationSubContext>( e.m_RepresentationContexts ) == 0; }, "RepresentationContexts contains a subcontext" ),
		rule<IfcProject>( "NoDecomposition", []( const IfcProject& e ) { return e.m_Decomposes_inverse.empty(); }, "the project is a part of another object" ),
		rule<IfcSpatialStructureElement>( "WR41", isPartOfSpatialStructure, "the site, building, storey or space is not aggregated to the project or to one other spatial element" ),
		rule<IfcRelContainedInSpatialStructure>( "WR31", []( const IfcRelContainedInSpatialStructure& e ) { return countItems<IfcSpatialStructureElement>( e.m_RelatedElements ) == 0; }, "spatial elements have to be aggregated, not contained" ),
		rule<IfcRelReferencedInSpatialStructure>( "AllowedRelatedElements", []( const IfcRelReferencedInSpatialStructure& e ) { return countItems<IfcSpatialStructureElement>( e.m_RelatedElements ) == countItems<IfcSpace>( e.m_RelatedElements ); }, "spatial elements other than spaces can not be referenced" ),
		rule<IfcElement>( "SpatialStructure", isInSpatialStructure, "the element is neither contained in a spatial element nor a part of another element" ),
		rule<IfcFeatureElement>( "NotContained", []( const IfcFeatureElement& e ) { return e.m_ContainedInStructure_inverse.empty(); }, "an opening or projection can not be contained in the spatial structure" ),
		rule<IfcFeatureElementSubtraction>( "HasNoSubtraction", []( const IfcFeatureElementSubtraction& e ) { return e.m_HasOpenings_inverse.empty(); }, "an opening can not have openings" ),
		rule<IfcFeatureElementSubtraction>( "IsNotFilling", []( const IfcFeatureElementSubtraction& e ) { return e.m_FillsVoids_inverse.empty(); }, "an opening can not fill an opening" ),

		// objects and types
		rule<IfcProduct>( "PlacementForShapeRepresentation", []( const IfcProduct& e ) { return !e.m_Representation || e.m_ObjectPlacement || countItems<IfcShapeRepresentation>( e.m_Representation->m_Representations ) == 0; }, "the product has a shape, but no placement" ),
		rule<IfcPositioningElement>( "HasPlacement", []( const IfcPositioningElement& e ) { return e.m_ObjectPlacement != nullptr; }, "the placement is missing" ),
		rule<IfcObject>( "UniquePropertySetNames", haveUniquePropertySets, "two property sets of the object have the same name" ),
		rule<IfcTypeObject>( "UniquePropertySetNames", hasUniquePropertySets, "two property sets of the type have the same name" ),
		rule<IfcTypeObject>( "NameRequired", []( const IfcTypeObject& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcBuildingElementProxy>( "HasObjectName", []( const IfcBuildingElementProxy& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcTask>( "HasName", []( const IfcTask& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcEvent>( "CorrectTypeAssigned", []( const IfcEvent& e ) { return !e.m_EventTriggerType || e.m_EventTriggerType->m_enum != IfcEventTriggerTypeEnum::ENUM_USERDEFINED || e.m_UserDefinedEventTriggerType; }, "the trigger type is USERDEFINED, but its name is missing" ),
		rule<IfcProcedure>( "HasName", []( const IfcProcedure& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcBuiltElement>( "MaxOneMaterialAssociation", []( const IfcBuiltElement& e ) { return countMaterials( e ) <= 1; }, "more than one material definition is assigned to the element" ),
		rule<IfcTypeProduct>( "ApplicableOccurrence", []( const IfcTypeProduct& e ) { const shared_ptr<IfcRelDefinesByType> types = e.m_Types_inverse.empty() ? nullptr : e.m_Types_inverse[0].lock(); return !types || areAll<IfcProduct>( types->m_RelatedObjects ); }, "the type is assigned to an object that is not a product" ),
		rule<IfcZone>( "WR1", []( const IfcZone& e )
			{
				const shared_ptr<IfcRelAssignsToGroup> group = e.m_IsGroupedBy_inverse.empty() ? nullptr : e.m_IsGroupedBy_inverse[0].lock();
				return !group || countItems<IfcZone>( group->m_RelatedObjects ) + countItems<IfcSpace>( group->m_RelatedObjects ) + countItems<IfcSpatialZone>( group->m_RelatedObjects ) == group->m_RelatedObjects.size();
			}, "a zone can only contain spaces, spatial zones and other zones" ),
		rule<IfcGridAxis>( "WR1", []( const IfcGridAxis& e ) { return hasDim( e.m_AxisCurve, 2 ); }, IS_2D ),
		rule<IfcGridAxis>( "WR2", []( const IfcGridAxis& e ) { return e.m_PartOfU_inverse.size() + e.m_PartOfV_inverse.size() + e.m_PartOfW_inverse.size() == 1; }, "the axis has to be in exactly one of the lists UAxes, VAxes and WAxes of a grid" ),

		// relationships
		rule<IfcRelAggregates>( "NoSelfReference", []( const IfcRelAggregates& e ) { return isOther( e, e.m_RelatingObject ); }, SELF_REFERENCE ),
		rule<IfcRelNests>( "NoSelfReference", []( const IfcRelNests& e ) { return isOther( e, e.m_RelatingObject ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToActor>( "NoSelfReference", []( const IfcRelAssignsToActor& e ) { return isOther( e, e.m_RelatingActor ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToControl>( "NoSelfReference", []( const IfcRelAssignsToControl& e ) { return isOther( e, e.m_RelatingControl ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToGroup>( "NoSelfReference", []( const IfcRelAssignsToGroup& e ) { return isOther( e, e.m_RelatingGroup ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToProcess>( "NoSelfReference", []( const IfcRelAssignsToProcess& e ) { return isOther( e, e.m_RelatingProcess ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToProduct>( "NoSelfReference", []( const IfcRelAssignsToProduct& e ) { return isOther( e, e.m_RelatingProduct ); }, SELF_REFERENCE ),
		rule<IfcRelAssignsToResource>( "NoSelfReference", []( const IfcRelAssignsToResource& e ) { return isOther( e, e.m_RelatingResource ); }, SELF_REFERENCE ),
		rule<IfcRelDeclares>( "NoSelfReference", []( const IfcRelDeclares& e ) { return !e.m_RelatingContext || !contains( e.m_RelatedDefinitions, e.m_RelatingContext.get() ); }, SELF_REFERENCE ),
		rule<IfcRelPositions>( "NoSelfReference", []( const IfcRelPositions& e ) { return !e.m_RelatingPositioningElement || !contains( e.m_RelatedProducts, e.m_RelatingPositioningElement.get() ); }, SELF_REFERENCE ),
		rule<IfcRelConnectsElements>( "NoSelfReference", []( const IfcRelConnectsElements& e ) { return !e.m_RelatingElement || e.m_RelatingElement != e.m_RelatedElement; }, SELF_REFERENCE ),
		rule<IfcRelConnectsPorts>( "NoSelfReference", []( const IfcRelConnectsPorts& e ) { return !e.m_RelatingPort || e.m_RelatingPort != e.m_RelatedPort; }, SELF_REFERENCE ),
		rule<IfcRelInterferesElements>( "NoSelfReference", []( const IfcRelInterferesElements& e ) { return !e.m_RelatingElement || e.m_RelatingElement != e.m_RelatedElement; }, SELF_REFERENCE ),
		rule<IfcRelSequence>( "AvoidInconsistentSequence", []( const IfcRelSequence& e ) { return !e.m_RelatingProcess || e.m_RelatingProcess != e.m_RelatedProcess; }, SELF_REFERENCE ),
		rule<IfcRelSequence>( "CorrectSequenceType", []( const IfcRelSequence& e ) { return !e.m_SequenceType || e.m_SequenceType->m_enum != IfcSequenceEnum::ENUM_USERDEFINED || e.m_UserDefinedSequenceType; }, "the type is USERDEFINED, but its name is missing" ),
		rule<IfcRelAssociatesMaterial>( "NoVoidElement", []( const IfcRelAssociatesMaterial& e ) { return countItems<IfcFeatureElementSubtraction>( e.m_RelatedObjects ) + countItems<IfcVirtualElement>( e.m_RelatedObjects ) == 0; }, "an opening or a virtual element can not have a material" ),
		rule<IfcRelAssociatesMaterial>( "AllowedElements", []( const IfcRelAssociatesMaterial& e )
			{
				return countItems<IfcElement>( e.m_RelatedObjects ) + countItems<IfcElementType>( e.m_RelatedObjects ) + countItems<IfcStructuralMember>( e.m_RelatedObjects ) + countItems<IfcPort>( e.m_RelatedObjects ) == e.m_RelatedObjects.size();
			}, "a material can only be assigned to elements, element types, structural members and ports" ),
		rule<IfcRelDefinesByProperties>( "NoRelatedTypeObject", []( const IfcRelDefinesByProperties& e ) { return countItems<IfcTypeObject>( e.m_RelatedObjects ) == 0; }, "properties of a type have to be in its attribute HasPropertySets" ),
		rule<IfcRelSpaceBoundary>( "CorrectPhysOrVirt", isBoundaryTypeCorrect, "a physical boundary can not belong to a virtual element, and a virtual one only to a virtual element or an opening" ),

		// properties, quantities and units
		rule<IfcPropertySet>( "ExistsName", []( const IfcPropertySet& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcPropertySet>( "UniquePropertyNames", []( const IfcPropertySet& e ) { return haveUniqueNames( e.m_HasProperties ); }, SAME_NAMES ),
		rule<IfcElementQuantity>( "UniqueQuantityNames", []( const IfcElementQuantity& e ) { return haveUniqueNames( e.m_Quantities ); }, SAME_NAMES ),
		rule<IfcComplexProperty>( "WR21", []( const IfcComplexProperty& e ) { return !contains( e.m_HasProperties, &e ); }, SELF_REFERENCE ),
		rule<IfcComplexProperty>( "WR22", []( const IfcComplexProperty& e ) { return haveUniqueNames( e.m_HasProperties ); }, SAME_NAMES ),
		rule<IfcPhysicalComplexQuantity>( "NoSelfReference", []( const IfcPhysicalComplexQuantity& e ) { return !contains( e.m_HasQuantities, &e ); }, SELF_REFERENCE ),
		rule<IfcPhysicalComplexQuantity>( "UniqueQuantityNames", []( const IfcPhysicalComplexQuantity& e ) { return haveUniqueNames( e.m_HasQuantities ); }, SAME_NAMES ),
		rule<IfcPropertySetTemplate>( "ExistsName", []( const IfcPropertySetTemplate& e ) { return e.m_Name != nullptr; }, NAME_IS_MISSING ),
		rule<IfcPropertySetTemplate>( "UniquePropertyNames", []( const IfcPropertySetTemplate& e ) { return haveUniqueNames( e.m_HasPropertyTemplates ); }, SAME_NAMES ),
		rule<IfcComplexPropertyTemplate>( "NoSelfReference", []( const IfcComplexPropertyTemplate& e ) { return !contains( e.m_HasPropertyTemplates, &e ); }, SELF_REFERENCE ),
		rule<IfcComplexPropertyTemplate>( "UniquePropertyNames", []( const IfcComplexPropertyTemplate& e ) { return haveUniqueNames( e.m_HasPropertyTemplates ); }, SAME_NAMES ),
		rule<IfcPropertyBoundedValue>( "SameUnitUpperLower", []( const IfcPropertyBoundedValue& e ) { return haveSameType( e.m_UpperBoundValue, e.m_LowerBoundValue ); }, SAME_TYPES ),
		rule<IfcPropertyBoundedValue>( "SameUnitUpperSet", []( const IfcPropertyBoundedValue& e ) { return haveSameType( e.m_UpperBoundValue, e.m_SetPointValue ); }, SAME_TYPES ),
		rule<IfcPropertyBoundedValue>( "SameUnitLowerSet", []( const IfcPropertyBoundedValue& e ) { return haveSameType( e.m_LowerBoundValue, e.m_SetPointValue ); }, SAME_TYPES ),
		rule<IfcPropertyEnumeratedValue>( "WR21", areEnumerationValues, "the value is not one of the values in EnumerationReference" ),
		rule<IfcPropertyEnumeration>( "WR01", []( const IfcPropertyEnumeration& e ) { return haveSameType( e.m_EnumerationValues ); }, SAME_TYPES ),
		rule<IfcPropertyListValue>( "WR31", []( const IfcPropertyListValue& e ) { return haveSameType( e.m_ListValues ); }, SAME_TYPES ),
		rule<IfcPropertyTableValue>( "WR21", []( const IfcPropertyTableValue& e ) { return e.m_DefiningValues.size() == e.m_DefinedValues.size(); }, "the lists DefiningValues and DefinedValues do not have the same size" ),
		rule<IfcPropertyTableValue>( "WR22", []( const IfcPropertyTableValue& e ) { return haveSameType( e.m_DefiningValues ); }, SAME_TYPES ),
		rule<IfcPropertyTableValue>( "WR23", []( const IfcPropertyTableValue& e ) { return haveSameType( e.m_DefinedValues ); }, SAME_TYPES ),
		rule<IfcPropertyDependencyRelationship>( "NoSelfReference", []( const IfcPropertyDependencyRelationship& e ) { return !e.m_DependingProperty || e.m_DependingProperty != e.m_DependantProperty; }, SELF_REFERENCE ),
		rule<IfcQuantityLength>( "WR21", []( const IfcQuantityLength& e ) { return hasUnitType( e.m_Unit, IfcUnitEnum::ENUM_LENGTHUNIT ); }, WRONG_UNIT ),
		rule<IfcQuantityLength>( "WR22", []( const IfcQuantityLength& e ) { return !e.m_LengthValue || e.m_LengthValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcQuantityArea>( "WR21", []( const IfcQuantityArea& e ) { return hasUnitType( e.m_Unit, IfcUnitEnum::ENUM_AREAUNIT ); }, WRONG_UNIT ),
		rule<IfcQuantityArea>( "WR22", []( const IfcQuantityArea& e ) { return !e.m_AreaValue || e.m_AreaValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcQuantityVolume>( "WR21", []( const IfcQuantityVolume& e ) { return hasUnitType( e.m_Unit, IfcUnitEnum::ENUM_VOLUMEUNIT ); }, WRONG_UNIT ),
		rule<IfcQuantityVolume>( "WR22", []( const IfcQuantityVolume& e ) { return !e.m_VolumeValue || e.m_VolumeValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcQuantityWeight>( "WR21", []( const IfcQuantityWeight& e ) { return hasUnitType( e.m_Unit, IfcUnitEnum::ENUM_MASSUNIT ); }, WRONG_UNIT ),
		rule<IfcQuantityWeight>( "WR22", []( const IfcQuantityWeight& e ) { return !e.m_WeightValue || e.m_WeightValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcQuantityTime>( "WR21", []( const IfcQuantityTime& e ) { return hasUnitType( e.m_Unit, IfcUnitEnum::ENUM_TIMEUNIT ); }, WRONG_UNIT ),
		rule<IfcQuantityTime>( "WR22", []( const IfcQuantityTime& e ) { return !e.m_TimeValue || e.m_TimeValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcQuantityCount>( "WR21", []( const IfcQuantityCount& e ) { return !e.m_CountValue || e.m_CountValue->m_value >= 0; }, NEGATIVE_QUANTITY ),
		rule<IfcUnitAssignment>( "WR01", areUnitsUnique, "there are two or more units of the same type" ),
		rule<IfcDerivedUnit>( "WR1", []( const IfcDerivedUnit& e ) { return e.m_Elements.size() != 1 || !e.m_Elements[0] || e.m_Elements[0]->m_Exponent != 1; }, "a unit with one element and exponent 1 is not a derived unit" ),
		rule<IfcDerivedUnit>( "WR2", []( const IfcDerivedUnit& e ) { return !e.m_UnitType || e.m_UnitType->m_enum != IfcDerivedUnitEnum::ENUM_USERDEFINED || e.m_UserDefinedType; }, "the type is USERDEFINED, but its name is missing" ),

		// materials, actors and references
		rule<IfcMaterialLayer>( "NormalizedPriority", []( const IfcMaterialLayer& e ) { return isPriorityValid( e.m_Priority ); }, "the priority is not between 0 and 100" ),
		rule<IfcMaterialProfile>( "NormalizedPriority", []( const IfcMaterialProfile& e ) { return isPriorityValid( e.m_Priority ); }, "the priority is not between 0 and 100" ),
		rule<IfcPerson>( "IdentifiablePerson", []( const IfcPerson& e ) { return e.m_Identification || e.m_FamilyName || e.m_GivenName; }, NAME_IS_MISSING ),
		rule<IfcOwnerHistory>( "CorrectChangeAction", []( const IfcOwnerHistory& e )
			{
				return e.m_LastModifiedDate || !e.m_ChangeAction || e.m_ChangeAction->m_enum == IfcChangeActionEnum::ENUM_NOTDEFINED || e.m_ChangeAction->m_enum == IfcChangeActionEnum::ENUM_NOCHANGE;
			}, "there is a change action, but LastModifiedDate is missing" ),
		rule<IfcExternalReference>( "WR1", []( const IfcExternalReference& e ) { return e.m_Identification || e.m_Location || e.m_Name; }, "there is neither an identification nor a location nor a name" ),
		rule<IfcDocumentReference>( "WR1", []( const IfcDocumentReference& e ) { return !e.m_Name != !e.m_ReferencedDocument; }, "either Name or ReferencedDocument has to be given" ),
		rule<IfcPostalAddress>( "WR1", []( const IfcPostalAddress& e ) { return e.m_InternalLocation || !e.m_AddressLines.empty() || e.m_PostalBox || e.m_PostalCode || e.m_Town || e.m_Region || e.m_Country; }, "the address has no content" ),
		rule<IfcTelecomAddress>( "MinimumDataProvided", []( const IfcTelecomAddress& e )
			{
				return !e.m_TelephoneNumbers.empty() || !e.m_FacsimileNumbers.empty() || e.m_PagerNumber || !e.m_ElectronicMailAddresses.empty() || e.m_WWWHomePageURL || !e.m_MessagingIDs.empty();
			}, "the address has no content" ),
		rule<IfcMapConversion>( "TargetCRSOnlyProjected", []( const IfcMapConversion& e ) { return !e.m_TargetCRS || isA<IfcProjectedCRS>( e.m_TargetCRS ); }, "the target has to be a projected coordinate reference system" ),
		rule<IfcProjectedCRS>( "MapUnitIsLength", []( const IfcProjectedCRS& e ) { return hasUnitType( e.m_MapUnit, IfcUnitEnum::ENUM_LENGTHUNIT ); }, WRONG_UNIT ),
		rule<IfcCoordinateReferenceSystem>( "NameOrWKT", []( const IfcCoordinateReferenceSystem& e ) { return e.m_Name || !e.m_WellKnownText_inverse.empty(); }, NAME_IS_MISSING ),

		// representations
		rule<IfcShapeModel>( "WR11", []( const IfcShapeModel& e )
			{
				return ( ( e.m_OfProductRepresentation_inverse.size() == 1 ) + ( e.m_RepresentationMap_inverse.size() == 1 ) + ( e.m_OfShapeAspect_inverse.size() == 1 ) ) % 2 == 1;
			}, "the representation has to belong to exactly one product, representation map or shape aspect" ),
		rule<IfcShapeRepresentation>( "CorrectContext", []( const IfcShapeRepresentation& e ) { return !e.m_ContextOfItems || isA<IfcGeometricRepresentationContext>( e.m_ContextOfItems ); }, "the context is not a geometric representation context" ),
		rule<IfcShapeRepresentation>( "CorrectItemsForType", isRepresentationTypeCorrect, "the representation contains items that are not allowed for its RepresentationType" ),
		rule<IfcShapeRepresentation>( "HasRepresentationIdentifier", []( const IfcShapeRepresentation& e ) { return e.m_RepresentationIdentifier != nullptr; }, "RepresentationIdentifier is missing, for example Body" ),
		rule<IfcShapeRepresentation>( "HasRepresentationType", []( const IfcShapeRepresentation& e ) { return e.m_RepresentationType != nullptr; }, "RepresentationType is missing, for example SweptSolid" ),
		rule<IfcShapeRepresentation>( "NoTopologicalItem", []( const IfcShapeRepresentation& e )
			{
				return countItems<IfcTopologicalRepresentationItem>( e.m_Items ) == countItems<IfcVertexPoint>( e.m_Items ) + countItems<IfcEdgeCurve>( e.m_Items ) + countItems<IfcFaceSurface>( e.m_Items );
			}, "the representation contains a topological item without geometry" ),
		rule<IfcTopologyRepresentation>( "WR21", []( const IfcTopologyRepresentation& e ) { return areAll<IfcTopologicalRepresentationItem>( e.m_Items ); }, "the representation contains items that are not topological" ),
		rule<IfcTopologyRepresentation>( "WR22", []( const IfcTopologyRepresentation& e ) { return e.m_RepresentationType != nullptr; }, "RepresentationType is missing" ),
		rule<IfcTopologyRepresentation>( "WR23", isTopologyTypeCorrect, "the representation contains items that are not allowed for its RepresentationType" ),
		rule<IfcProductDefinitionShape>( "OnlyShapeModel", []( const IfcProductDefinitionShape& e ) { return areAll<IfcShapeModel>( e.m_Representations ); }, "the shape contains a representation that is not a shape model" ),
		rule<IfcRepresentationMap>( "ApplicableMappedRepr", []( const IfcRepresentationMap& e ) { return !e.m_MappedRepresentation || isA<IfcShapeModel>( e.m_MappedRepresentation ); }, "the mapped representation is not a shape model" ),
		rule<IfcGeometricRepresentationContext>( "North2D", []( const IfcGeometricRepresentationContext& e ) { return hasDim( e.m_TrueNorth, 2 ); }, IS_2D ),
		rule<IfcGeometricRepresentationSubContext>( "ParentNoSub", []( const IfcGeometricRepresentationSubContext& e ) { return !isA<IfcGeometricRepresentationSubContext>( e.m_ParentContext ); }, "the parent of a subcontext can not be a subcontext" ),
		rule<IfcGeometricRepresentationSubContext>( "NoCoordOperation", []( const IfcGeometricRepresentationSubContext& e ) { return e.m_HasCoordinateOperation_inverse.empty(); }, "a coordinate operation has to refer to the parent context" ),
		rule<IfcGeometricRepresentationSubContext>( "UserTargetProvided", []( const IfcGeometricRepresentationSubContext& e ) { return !e.m_TargetView || e.m_TargetView->m_enum != IfcGeometricProjectionEnum::ENUM_USERDEFINED || e.m_UserDefinedTargetView; }, "the target view is USERDEFINED, but its name is missing" ),

		// styles
		rule<IfcStyledItem>( "ApplicableItem", []( const IfcStyledItem& e ) { return !isA<IfcStyledItem>( e.m_Item ); }, "a styled item can not have a style" ),
		rule<IfcStyledRepresentation>( "OnlyStyledItems", []( const IfcStyledRepresentation& e ) { return areAll<IfcStyledItem>( e.m_Items ); }, "the representation contains items that are not styled items" ),
		rule<IfcMaterialDefinitionRepresentation>( "OnlyStyledRepresentations", []( const IfcMaterialDefinitionRepresentation& e ) { return areAll<IfcStyledRepresentation>( e.m_Representations ); }, "a material can only have styled representations" ),
		rule<IfcSurfaceStyle>( "MaxOneShading", []( const IfcSurfaceStyle& e ) { return countItems<IfcSurfaceStyleShading>( e.m_Styles ) <= 1; }, SURFACE_STYLES ),
		rule<IfcSurfaceStyle>( "MaxOneLighting", []( const IfcSurfaceStyle& e ) { return countItems<IfcSurfaceStyleLighting>( e.m_Styles ) <= 1; }, SURFACE_STYLES ),
		rule<IfcSurfaceStyle>( "MaxOneRefraction", []( const IfcSurfaceStyle& e ) { return countItems<IfcSurfaceStyleRefraction>( e.m_Styles ) <= 1; }, SURFACE_STYLES ),
		rule<IfcSurfaceStyle>( "MaxOneTextures", []( const IfcSurfaceStyle& e ) { return countItems<IfcSurfaceStyleWithTextures>( e.m_Styles ) <= 1; }, SURFACE_STYLES ),
		rule<IfcSurfaceStyle>( "MaxOneExtDefined", []( const IfcSurfaceStyle& e ) { return countItems<IfcExternallyDefinedSurfaceStyle>( e.m_Styles ) <= 1; }, SURFACE_STYLES ),
		rule<IfcCurveStyle>( "IdentifiableCurveStyle", []( const IfcCurveStyle& e ) { return e.m_CurveFont || e.m_CurveWidth || e.m_CurveColour; }, "the style has neither a font nor a width nor a colour" ),
		rule<IfcFillAreaStyle>( "MaxOneColour", []( const IfcFillAreaStyle& e ) { return countItems<IfcColourSpecification>( e.m_FillStyles ) + countItems<IfcPreDefinedColour>( e.m_FillStyles ) <= 1; }, "there is more than one colour" ),
		rule<IfcPresentationLayerAssignment>( "ApplicableItems", []( const IfcPresentationLayerAssignment& e )
			{
				return countItems<IfcShapeRepresentation>( e.m_AssignedItems ) + countItems<IfcGeometricRepresentationItem>( e.m_AssignedItems ) + countItems<IfcMappedItem>( e.m_AssignedItems ) == e.m_AssignedItems.size();
			}, "the layer contains an item that is neither a shape representation nor a geometric item nor a mapped item" ),

		// points, directions and placements
		rule<IfcCartesianPoint>( "CP2Dor3D", []( const IfcCartesianPoint& e ) { return getDim( &e ) != 1; }, "the point has only one coordinate" ),
		rule<IfcDirection>( "MagnitudeGreaterZero", []( const IfcDirection& e ) { return std::any_of( e.m_DirectionRatios, e.m_DirectionRatios + 3, []( double ratio ) { return std::abs( ratio ) > 0; } ); }, "the length of the direction is 0" ),
		rule<IfcVector>( "MagGreaterOrEqualZero", []( const IfcVector& e ) { return !e.m_Magnitude || e.m_Magnitude->m_value >= 0; }, "the length of the vector is negative" ),
		rule<IfcAxis1Placement>( "LocationIsCP", isLocationCartesian, NOT_CARTESIAN ),
		rule<IfcAxis1Placement>( "LocationIs3D", []( const IfcAxis1Placement& e ) { return hasDim( e.m_Location, 3 ); }, IS_3D ),
		rule<IfcAxis1Placement>( "AxisIs3D", []( const IfcAxis1Placement& e ) { return hasDim( e.m_Axis, 3 ); }, IS_3D ),
		rule<IfcAxis2Placement2D>( "LocationIsCP", isLocationCartesian, NOT_CARTESIAN ),
		rule<IfcAxis2Placement2D>( "LocationIs2D", []( const IfcAxis2Placement2D& e ) { return hasDim( e.m_Location, 2 ); }, IS_2D ),
		rule<IfcAxis2Placement2D>( "RefDirIs2D", []( const IfcAxis2Placement2D& e ) { return hasDim( e.m_RefDirection, 2 ); }, IS_2D ),
		rule<IfcAxis2Placement3D>( "LocationIsCP", isLocationCartesian, NOT_CARTESIAN ),
		rule<IfcAxis2Placement3D>( "LocationIs3D", []( const IfcAxis2Placement3D& e ) { return hasDim( e.m_Location, 3 ); }, IS_3D ),
		rule<IfcAxis2Placement3D>( "AxisIs3D", []( const IfcAxis2Placement3D& e ) { return hasDim( e.m_Axis, 3 ); }, IS_3D ),
		rule<IfcAxis2Placement3D>( "RefDirIs3D", []( const IfcAxis2Placement3D& e ) { return hasDim( e.m_RefDirection, 3 ); }, IS_3D ),
		rule<IfcAxis2Placement3D>( "AxisToRefDirPosition", []( const IfcAxis2Placement3D& e ) { return !areParallel( e.m_Axis, e.m_RefDirection ); }, "Axis and RefDirection are parallel" ),
		rule<IfcAxis2Placement3D>( "AxisAndRefDirProvision", []( const IfcAxis2Placement3D& e ) { return !e.m_Axis == !e.m_RefDirection; }, "either both or none of Axis and RefDirection have to be given" ),
		rule<IfcAxis2PlacementLinear>( "WR1", []( const IfcAxis2PlacementLinear& e ) { return !e.m_Location || isA<IfcPointByDistanceExpression>( e.m_Location ); }, "the location has to be a point by distance expression" ),
		rule<IfcAxis2PlacementLinear>( "WR2", []( const IfcAxis2PlacementLinear& e ) { return !areParallel( e.m_Axis, e.m_RefDirection ); }, "Axis and RefDirection are parallel" ),
		rule<IfcLocalPlacement>( "WR21", []( const IfcLocalPlacement& e )
			{
				const IfcLocalPlacement* const parent = fastDynamicCast<const IfcLocalPlacement>( e.m_PlacementRelTo.get() );
				return !parent || !isA<IfcAxis2Placement3D>( e.m_RelativePlacement ) || hasDim( parent->m_RelativePlacement, 3 );
			}, "a three-dimensional placement can not be relative to a two-dimensional one" ),
		rule<IfcCartesianTransformationOperator>( "ScaleGreaterZero", []( const IfcCartesianTransformationOperator& e ) { return !e.m_Scale || e.m_Scale->m_value > 0; }, "the scale has to be greater than 0" ),
		rule<IfcCartesianTransformationOperator2D>( "DimEqual2", []( const IfcCartesianTransformationOperator2D& e ) { return hasDim( e.m_LocalOrigin, 2 ); }, IS_2D ),
		rule<IfcCartesianTransformationOperator2D>( "Axis1Is2D", []( const IfcCartesianTransformationOperator2D& e ) { return hasDim( e.m_Axis1, 2 ); }, IS_2D ),
		rule<IfcCartesianTransformationOperator2D>( "Axis2Is2D", []( const IfcCartesianTransformationOperator2D& e ) { return hasDim( e.m_Axis2, 2 ); }, IS_2D ),
		rule<IfcCartesianTransformationOperator2DnonUniform>( "Scale2GreaterZero", []( const IfcCartesianTransformationOperator2DnonUniform& e ) { return !e.m_Scale2 || e.m_Scale2->m_value > 0; }, "the scale has to be greater than 0" ),
		rule<IfcCartesianTransformationOperator3D>( "DimIs3D", []( const IfcCartesianTransformationOperator3D& e ) { return hasDim( e.m_LocalOrigin, 3 ); }, IS_3D ),
		rule<IfcCartesianTransformationOperator3D>( "Axis1Is3D", []( const IfcCartesianTransformationOperator3D& e ) { return hasDim( e.m_Axis1, 3 ); }, IS_3D ),
		rule<IfcCartesianTransformationOperator3D>( "Axis2Is3D", []( const IfcCartesianTransformationOperator3D& e ) { return hasDim( e.m_Axis2, 3 ); }, IS_3D ),
		rule<IfcCartesianTransformationOperator3D>( "Axis3Is3D", []( const IfcCartesianTransformationOperator3D& e ) { return hasDim( e.m_Axis3, 3 ); }, IS_3D ),
		rule<IfcCartesianTransformationOperator3DnonUniform>( "Scale2GreaterZero", []( const IfcCartesianTransformationOperator3DnonUniform& e ) { return !e.m_Scale2 || e.m_Scale2->m_value > 0; }, "the scale has to be greater than 0" ),
		rule<IfcCartesianTransformationOperator3DnonUniform>( "Scale3GreaterZero", []( const IfcCartesianTransformationOperator3DnonUniform& e ) { return !e.m_Scale3 || e.m_Scale3->m_value > 0; }, "the scale has to be greater than 0" ),

		// curves
		rule<IfcPolyline>( "SameDim", []( const IfcPolyline& e ) { return haveSameDim( e.m_Points ); }, SAME_DIM ),
		rule<IfcPolyLoop>( "AllPointsSameDim", []( const IfcPolyLoop& e ) { return haveSameDim( e.m_Polygon ); }, SAME_DIM ),
		rule<IfcLine>( "SameDim", []( const IfcLine& e ) { return !e.m_Pnt || !e.m_Dir || hasDim( e.m_Dir->m_Orientation, getDim( e.m_Pnt.get() ) ); }, SAME_DIM ),
		rule<IfcIndexedPolyCurve>( "Consecutive", areSegmentsConsecutive, "a segment does not start at the end of the previous one" ),
		rule<IfcCompositeCurve>( "CurveContinuous", []( const IfcCompositeCurve& e )
			{
				return std::none_of( e.m_Segments.begin(), e.m_Segments.empty() ? e.m_Segments.end() : e.m_Segments.end() - 1, []( const shared_ptr<IfcSegment>& segment ) { return segment && segment->m_Transition && segment->m_Transition->m_enum == IfcTransitionCode::ENUM_DISCONTINUOUS; } );
			}, "a segment that is not the last one has the transition DISCONTINUOUS" ),
		rule<IfcCompositeCurve>( "SameDim", []( const IfcCompositeCurve& e ) { return haveSameDim( e.m_Segments ); }, SAME_DIM ),
		rule<IfcCompositeCurveSegment>( "ParentIsBoundedCurve", []( const IfcCompositeCurveSegment& e ) { return !e.m_ParentCurve || isA<IfcBoundedCurve>( e.m_ParentCurve ); }, "the curve of a segment has to be a bounded curve, for example a trimmed curve" ),
		rule<IfcTrimmedCurve>( "NoTrimOfBoundedCurves", []( const IfcTrimmedCurve& e ) { return !isA<IfcBoundedCurve>( e.m_BasisCurve ); }, "the basis curve is already a bounded curve" ),
		rule<IfcTrimmedCurve>( "Trim1ValuesConsistent", []( const IfcTrimmedCurve& e ) { return e.m_Trim1.size() != 2 || e.m_Trim1[0]->classID() != e.m_Trim1[1]->classID(); }, "the two values have to be a point and a parameter" ),
		rule<IfcTrimmedCurve>( "Trim2ValuesConsistent", []( const IfcTrimmedCurve& e ) { return e.m_Trim2.size() != 2 || e.m_Trim2[0]->classID() != e.m_Trim2[1]->classID(); }, "the two values have to be a point and a parameter" ),
		rule<IfcBSplineCurve>( "SameDim", []( const IfcBSplineCurve& e ) { return haveSameDim( e.m_ControlPointsList ); }, SAME_DIM ),
		rule<IfcBSplineCurveWithKnots>( "CorrespondingKnotLists", []( const IfcBSplineCurveWithKnots& e ) { return e.m_KnotMultiplicities.size() == e.m_Knots.size(); }, "the lists KnotMultiplicities and Knots do not have the same size" ),
		rule<IfcBSplineCurveWithKnots>( "ConsistentBSpline", []( const IfcBSplineCurveWithKnots& e ) { return isSplineCorrect( e.m_Degree, e.m_ControlPointsList.size(), e.m_KnotMultiplicities, e.m_Knots ); }, "degree, control points, knots and multiplicities do not fit together" ),
		rule<IfcRationalBSplineCurveWithKnots>( "SameNumOfWeightsAndPoints", []( const IfcRationalBSplineCurveWithKnots& e ) { return e.m_WeightsData.size() == e.m_ControlPointsList.size(); }, "the number of weights is not the number of control points" ),
		rule<IfcRationalBSplineCurveWithKnots>( "WeightsGreaterZero", []( const IfcRationalBSplineCurveWithKnots& e ) { return std::all_of( e.m_WeightsData.begin(), e.m_WeightsData.end(), []( double weight ) { return weight > 0; } ); }, "a weight is not greater than 0" ),
		rule<IfcOffsetCurve2D>( "DimIs2D", []( const IfcOffsetCurve2D& e ) { return hasDim( e.m_BasisCurve, 2 ); }, IS_2D ),
		rule<IfcOffsetCurve3D>( "DimIs2D", []( const IfcOffsetCurve3D& e ) { return hasDim( e.m_BasisCurve, 3 ); }, IS_3D ),
		rule<IfcPcurve>( "DimIs2D", []( const IfcPcurve& e ) { return hasDim( e.m_ReferenceCurve, 2 ); }, IS_2D ),
		rule<IfcSurfaceCurve>( "CurveIs3D", []( const IfcSurfaceCurve& e ) { return hasDim( e.m_Curve3D, 3 ); }, IS_3D ),
		rule<IfcSurfaceCurve>( "CurveIsNotPcurve", []( const IfcSurfaceCurve& e ) { return !isA<IfcPcurve>( e.m_Curve3D ); }, "Curve3D can not be a parameter curve" ),

		// profiles
		rule<IfcArbitraryClosedProfileDef>( "WR1", []( const IfcArbitraryClosedProfileDef& e ) { return hasDim( e.m_OuterCurve, 2 ); }, IS_2D ),
		rule<IfcArbitraryClosedProfileDef>( "WR2", []( const IfcArbitraryClosedProfileDef& e ) { return !isA<IfcLine>( e.m_OuterCurve ); }, "the outer curve can not be a line" ),
		rule<IfcArbitraryClosedProfileDef>( "WR3", []( const IfcArbitraryClosedProfileDef& e ) { return !isA<IfcOffsetCurve2D>( e.m_OuterCurve ); }, "the outer curve can not be an offset curve" ),
		rule<IfcArbitraryProfileDefWithVoids>( "WR1", []( const IfcArbitraryProfileDefWithVoids& e ) { return !e.m_ProfileType || e.m_ProfileType->m_enum == ProfileType::ENUM_AREA; }, "the profile type has to be AREA" ),
		rule<IfcArbitraryProfileDefWithVoids>( "WR2", []( const IfcArbitraryProfileDefWithVoids& e ) { return std::all_of( e.m_InnerCurves.begin(), e.m_InnerCurves.end(), []( const shared_ptr<IfcCurve>& curve ) { return hasDim( curve, 2 ); } ); }, IS_2D ),
		rule<IfcArbitraryProfileDefWithVoids>( "WR3", []( const IfcArbitraryProfileDefWithVoids& e ) { return countItems<IfcLine>( e.m_InnerCurves ) == 0; }, "an inner curve can not be a line" ),
		rule<IfcArbitraryOpenProfileDef>( "WR11", []( const IfcArbitraryOpenProfileDef& e ) { return e.classID() == IFCCENTERLINEPROFILEDEF || !e.m_ProfileType || e.m_ProfileType->m_enum == ProfileType::ENUM_CURVE; }, "the profile type has to be CURVE" ),
		rule<IfcArbitraryOpenProfileDef>( "WR12", []( const IfcArbitraryOpenProfileDef& e ) { return hasDim( e.m_Curve, 2 ); }, IS_2D ),
		rule<IfcCompositeProfileDef>( "InvariantProfileType", []( const IfcCompositeProfileDef& e ) { return haveSameProfileType( e.m_Profiles ); }, "the profiles do not have the same profile type" ),
		rule<IfcCompositeProfileDef>( "NoRecursion", []( const IfcCompositeProfileDef& e ) { return countItems<IfcCompositeProfileDef>( e.m_Profiles ) == 0; }, "a composite profile can not contain another one" ),
		rule<IfcDerivedProfileDef>( "InvariantProfileType", []( const IfcDerivedProfileDef& e ) { return !e.m_ProfileType || isProfileType( e.m_ParentProfile, e.m_ProfileType->m_enum ); }, "the profile type is not the one of the parent profile" ),
		rule<IfcIShapeProfileDef>( "ValidFlangeThickness", []( const IfcIShapeProfileDef& e ) { return isLess( e.m_FlangeThickness, e.m_OverallDepth, 0.5 ); }, PROFILE_SIZE ),
		rule<IfcIShapeProfileDef>( "ValidWebThickness", []( const IfcIShapeProfileDef& e ) { return isLess( e.m_WebThickness, e.m_OverallWidth ); }, PROFILE_SIZE ),
		rule<IfcIShapeProfileDef>( "ValidFilletRadius", []( const IfcIShapeProfileDef& e ) { return isRadiusPossible( e.m_FilletRadius, e.m_OverallWidth, e.m_WebThickness ) && isRadiusPossible( e.m_FilletRadius, e.m_OverallDepth, e.m_FlangeThickness, 2 ); }, PROFILE_RADIUS ),
		rule<IfcAsymmetricIShapeProfileDef>( "ValidFlangeThickness", []( const IfcAsymmetricIShapeProfileDef& e ) { return !e.m_TopFlangeThickness || !e.m_BottomFlangeThickness || !e.m_OverallDepth || e.m_BottomFlangeThickness->m_value + e.m_TopFlangeThickness->m_value < e.m_OverallDepth->m_value; }, PROFILE_SIZE ),
		rule<IfcAsymmetricIShapeProfileDef>( "ValidWebThickness", []( const IfcAsymmetricIShapeProfileDef& e ) { return isLess( e.m_WebThickness, e.m_BottomFlangeWidth ) && isLess( e.m_WebThickness, e.m_TopFlangeWidth ); }, PROFILE_SIZE ),
		rule<IfcAsymmetricIShapeProfileDef>( "ValidBottomFilletRadius", []( const IfcAsymmetricIShapeProfileDef& e ) { return isRadiusPossible( e.m_BottomFlangeFilletRadius, e.m_BottomFlangeWidth, e.m_WebThickness ); }, PROFILE_RADIUS ),
		rule<IfcAsymmetricIShapeProfileDef>( "ValidTopFilletRadius", []( const IfcAsymmetricIShapeProfileDef& e ) { return isRadiusPossible( e.m_TopFlangeFilletRadius, e.m_TopFlangeWidth, e.m_WebThickness ); }, PROFILE_RADIUS ),
		rule<IfcCShapeProfileDef>( "ValidGirth", []( const IfcCShapeProfileDef& e ) { return isLess( e.m_Girth, e.m_Depth, 0.5 ); }, "the girth has to be less than half of the depth" ),
		rule<IfcCShapeProfileDef>( "ValidWallThickness", []( const IfcCShapeProfileDef& e ) { return isLess( e.m_WallThickness, e.m_Width, 0.5 ) && isLess( e.m_WallThickness, e.m_Depth, 0.5 ); }, PROFILE_SIZE ),
		rule<IfcCShapeProfileDef>( "ValidInternalFilletRadius", []( const IfcCShapeProfileDef& e ) { return isRadiusPossible( e.m_InternalFilletRadius, e.m_Width, e.m_WallThickness, 2 ) && isRadiusPossible( e.m_InternalFilletRadius, e.m_Depth, e.m_WallThickness, 2 ); }, PROFILE_RADIUS ),
		rule<IfcLShapeProfileDef>( "ValidThickness", []( const IfcLShapeProfileDef& e ) { return isLess( e.m_Thickness, e.m_Depth ) && isLess( e.m_Thickness, e.m_Width ); }, PROFILE_SIZE ),
		rule<IfcTShapeProfileDef>( "ValidFlangeThickness", []( const IfcTShapeProfileDef& e ) { return isLess( e.m_FlangeThickness, e.m_Depth ); }, PROFILE_SIZE ),
		rule<IfcTShapeProfileDef>( "ValidWebThickness", []( const IfcTShapeProfileDef& e ) { return isLess( e.m_WebThickness, e.m_FlangeWidth ); }, PROFILE_SIZE ),
		rule<IfcUShapeProfileDef>( "ValidFlangeThickness", []( const IfcUShapeProfileDef& e ) { return isLess( e.m_FlangeThickness, e.m_Depth, 0.5 ); }, PROFILE_SIZE ),
		rule<IfcUShapeProfileDef>( "ValidWebThickness", []( const IfcUShapeProfileDef& e ) { return isLess( e.m_WebThickness, e.m_FlangeWidth ); }, PROFILE_SIZE ),
		rule<IfcZShapeProfileDef>( "ValidFlangeThickness", []( const IfcZShapeProfileDef& e ) { return isLess( e.m_FlangeThickness, e.m_Depth, 0.5 ); }, PROFILE_SIZE ),
		rule<IfcCircleHollowProfileDef>( "WR1", []( const IfcCircleHollowProfileDef& e ) { return isLess( e.m_WallThickness, e.m_Radius ); }, PROFILE_SIZE ),
		rule<IfcRectangleHollowProfileDef>( "ValidWallThickness", []( const IfcRectangleHollowProfileDef& e ) { return isLess( e.m_WallThickness, e.m_XDim, 0.5 ) && isLess( e.m_WallThickness, e.m_YDim, 0.5 ); }, PROFILE_SIZE ),
		rule<IfcRectangleHollowProfileDef>( "ValidInnerRadius", []( const IfcRectangleHollowProfileDef& e ) { return isRadiusPossible( e.m_InnerFilletRadius, e.m_XDim, e.m_WallThickness, 2 ) && isRadiusPossible( e.m_InnerFilletRadius, e.m_YDim, e.m_WallThickness, 2 ); }, PROFILE_RADIUS ),
		rule<IfcRectangleHollowProfileDef>( "ValidOuterRadius", []( const IfcRectangleHollowProfileDef& e ) { return isRadiusPossible( e.m_OuterFilletRadius, e.m_XDim, e.m_WallThickness, 0 ) && isRadiusPossible( e.m_OuterFilletRadius, e.m_YDim, e.m_WallThickness, 0 ); }, PROFILE_RADIUS ),
		rule<IfcRoundedRectangleProfileDef>( "ValidRadius", []( const IfcRoundedRectangleProfileDef& e ) { return isRadiusPossible( e.m_RoundingRadius, e.m_XDim, e.m_RoundingRadius, 0 ) && isRadiusPossible( e.m_RoundingRadius, e.m_YDim, e.m_RoundingRadius, 0 ); }, PROFILE_RADIUS ),

		// solids and surfaces
		rule<IfcSweptAreaSolid>( "SweptAreaType", []( const IfcSweptAreaSolid& e ) { return isProfileType( e.m_SweptArea, ProfileType::ENUM_AREA ); }, "the profile type of the swept area has to be AREA" ),
		rule<IfcSweptSurface>( "SweptCurveType", []( const IfcSweptSurface& e ) { return isProfileType( e.m_SweptCurve, ProfileType::ENUM_CURVE ); }, "the profile type of the swept curve has to be CURVE" ),
		rule<IfcExtrudedAreaSolid>( "ValidExtrusionDirection", []( const IfcExtrudedAreaSolid& e ) { return !e.m_ExtrudedDirection || std::abs( e.m_ExtrudedDirection->m_DirectionRatios[2] ) > 0; }, "the direction of the extrusion is parallel to the profile" ),
		rule<IfcExtrudedAreaSolidTapered>( "CorrectProfileAssignment", []( const IfcExtrudedAreaSolidTapered& e ) { return isTaperedProfilePossible( e.m_SweptArea, e.m_EndSweptArea ); }, "the profiles have to be of the same class with parameters, or the second one is derived from the first one" ),
		rule<IfcRevolvedAreaSolid>( "AxisStartInXY", []( const IfcRevolvedAreaSolid& e )
			{
				const IfcCartesianPoint* const location = e.m_Axis ? fastDynamicCast<const IfcCartesianPoint>( e.m_Axis->m_Location.get() ) : nullptr;
				return !location || !( std::abs( location->m_Coordinates[2] ) > 1e-9 );
			}, "the axis is not in the plane of the profile" ),
		rule<IfcRevolvedAreaSolid>( "AxisDirectionInXY", []( const IfcRevolvedAreaSolid& e ) { return !e.m_Axis || ( e.m_Axis->m_Axis && std::abs( getUnitVector( *e.m_Axis->m_Axis )[2] ) < 1e-9 ); }, "the axis is not in the plane of the profile" ),
		rule<IfcRevolvedAreaSolidTapered>( "CorrectProfileAssignment", []( const IfcRevolvedAreaSolidTapered& e ) { return isTaperedProfilePossible( e.m_SweptArea, e.m_EndSweptArea ); }, "the profiles have to be of the same class with parameters, or the second one is derived from the first one" ),
		rule<IfcDirectrixCurveSweptAreaSolid>( "DirectrixBounded", []( const IfcDirectrixCurveSweptAreaSolid& e ) { return hasBoundedDirectrix( e.m_Directrix, e.m_StartParam && e.m_EndParam ); }, NOT_BOUNDED ),
		rule<IfcSweptDiskSolid>( "DirectrixBounded", []( const IfcSweptDiskSolid& e ) { return hasBoundedDirectrix( e.m_Directrix, e.m_StartParam && e.m_EndParam ); }, NOT_BOUNDED ),
		rule<IfcSweptDiskSolid>( "DirectrixDim", []( const IfcSweptDiskSolid& e ) { return hasDim( e.m_Directrix, 3 ); }, IS_3D ),
		rule<IfcSweptDiskSolid>( "InnerRadiusSize", []( const IfcSweptDiskSolid& e ) { return isLess( e.m_InnerRadius, e.m_Radius ); }, "the inner radius is not less than the outer radius" ),
		rule<IfcSweptDiskSolidPolygonal>( "CorrectRadii", []( const IfcSweptDiskSolidPolygonal& e ) { return !e.m_FilletRadius || !e.m_Radius || e.m_FilletRadius->m_value >= e.m_Radius->m_value; }, "the fillet radius is less than the radius of the disk" ),
		rule<IfcSweptDiskSolidPolygonal>( "DirectrixIsPolyline", []( const IfcSweptDiskSolidPolygonal& e )
			{
				const IfcIndexedPolyCurve* const curve = fastDynamicCast<const IfcIndexedPolyCurve>( e.m_Directrix.get() );
				return !e.m_Directrix || isA<IfcPolyline>( e.m_Directrix ) || ( curve && curve->m_Segments.empty() );
			}, "the directrix is not a polyline" ),
		rule<IfcSurfaceOfLinearExtrusion>( "DepthGreaterZero", []( const IfcSurfaceOfLinearExtrusion& e ) { return !e.m_Depth || e.m_Depth->m_value > 0; }, "the depth has to be greater than 0" ),
		rule<IfcToroidalSurface>( "MajorLargerMinor", []( const IfcToroidalSurface& e ) { return isLess( e.m_MinorRadius, e.m_MajorRadius ); }, "the minor radius is not less than the major radius" ),
		rule<IfcSectionedSolid>( "DirectrixIs3D", []( const IfcSectionedSolid& e ) { return hasDim( e.m_Directrix, 3 ); }, IS_3D ),
		rule<IfcSectionedSolid>( "ConsistentProfileTypes", []( const IfcSectionedSolid& e ) { return haveSameProfileType( e.m_CrossSections ); }, "the profiles do not have the same profile type" ),
		rule<IfcSectionedSolidHorizontal>( "CorrespondingSectionPositions", []( const IfcSectionedSolidHorizontal& e ) { return e.m_CrossSections.size() == e.m_CrossSectionPositions.size(); }, SECTION_POSITIONS ),
		rule<IfcSectionedSpine>( "CorrespondingSectionPositions", []( const IfcSectionedSpine& e ) { return e.m_CrossSections.size() == e.m_CrossSectionPositions.size(); }, SECTION_POSITIONS ),
		rule<IfcSectionedSpine>( "ConsistentProfileTypes", []( const IfcSectionedSpine& e ) { return haveSameProfileType( e.m_CrossSections ); }, "the profiles do not have the same profile type" ),
		rule<IfcSectionedSpine>( "SpineCurveDim", []( const IfcSectionedSpine& e ) { return hasDim( std::static_pointer_cast<IfcCurve>( e.m_SpineCurve ), 3 ); }, IS_3D ),
		rule<IfcSectionedSurface>( "CorrespondingSectionPositions", []( const IfcSectionedSurface& e ) { return e.m_CrossSections.size() == e.m_CrossSectionPositions.size(); }, SECTION_POSITIONS ),
		rule<IfcSectionedSurface>( "DirectrixIs3D", []( const IfcSectionedSurface& e ) { return hasDim( e.m_Directrix, 3 ); }, IS_3D ),
		rule<IfcBooleanResult>( "FirstOperandClosed", []( const IfcBooleanResult& e ) { return isClosed( e.m_FirstOperand ); }, "the first operand is a face set that is not marked as closed" ),
		rule<IfcBooleanResult>( "SecondOperandClosed", []( const IfcBooleanResult& e ) { return isClosed( e.m_SecondOperand ); }, "the second operand is a face set that is not marked as closed" ),
		rule<IfcBooleanClippingResult>( "FirstOperandType", []( const IfcBooleanClippingResult& e ) { return !e.m_FirstOperand || isA<IfcSweptAreaSolid>( e.m_FirstOperand ) || isA<IfcSweptDiskSolid>( e.m_FirstOperand ) || isA<IfcBooleanClippingResult>( e.m_FirstOperand ); }, "the first operand has to be a swept solid or another clipping result" ),
		rule<IfcBooleanClippingResult>( "SecondOperandType", []( const IfcBooleanClippingResult& e ) { return !e.m_SecondOperand || isA<IfcHalfSpaceSolid>( e.m_SecondOperand ); }, "the second operand has to be a half space" ),
		rule<IfcBooleanClippingResult>( "OperatorType", []( const IfcBooleanClippingResult& e ) { return !e.m_Operator || e.m_Operator->m_enum == IfcBooleanOperator::ENUM_DIFFERENCE; }, "the operator has to be DIFFERENCE" ),
		rule<IfcPolygonalBoundedHalfSpace>( "BoundaryDim", []( const IfcPolygonalBoundedHalfSpace& e ) { return hasDim( std::static_pointer_cast<IfcCurve>( e.m_PolygonalBoundary ), 2 ); }, IS_2D ),
		rule<IfcPolygonalBoundedHalfSpace>( "BoundaryType", []( const IfcPolygonalBoundedHalfSpace& e ) { return !e.m_PolygonalBoundary || isA<IfcPolyline>( e.m_PolygonalBoundary ) || isA<IfcCompositeCurve>( e.m_PolygonalBoundary ) || isA<IfcIndexedPolyCurve>( e.m_PolygonalBoundary ); }, "the boundary has to be a polyline, a composite curve or an indexed poly curve" ),
		rule<IfcBoxedHalfSpace>( "UnboundedSurface", []( const IfcBoxedHalfSpace& e ) { return !isA<IfcCurveBoundedPlane>( e.m_BaseSurface ); }, "the base surface can not be a bounded plane" ),
		rule<IfcGeometricCurveSet>( "NoSurfaces", []( const IfcGeometricCurveSet& e ) { return countItems<IfcSurface>( e.m_Elements ) == 0; }, "a curve set can not contain surfaces" ),

		// boundary representations
		rule<IfcFace>( "HasOuterBound", []( const IfcFace& e ) { return countItems<IfcFaceOuterBound>( e.m_Bounds ) <= 1; }, "the face has more than one outer bound" ),
		rule<IfcEdgeLoop>( "IsClosed", []( const IfcEdgeLoop& e ) { return isContinuous( { e.m_EdgeList.empty() ? nullptr : e.m_EdgeList.back(), e.m_EdgeList.empty() ? nullptr : e.m_EdgeList.front() }, false ); }, "the last edge does not end at the start of the first one" ),
		rule<IfcEdgeLoop>( "IsContinuous", []( const IfcEdgeLoop& e ) { return isContinuous( e.m_EdgeList, false ); }, "an edge does not start at the end of the previous one" ),
		rule<IfcPath>( "IsContinuous", []( const IfcPath& e ) { return isContinuous( e.m_EdgeList, false ); }, "an edge does not start at the end of the previous one" ),
		rule<IfcOrientedEdge>( "EdgeElementNotOriented", []( const IfcOrientedEdge& e ) { return !isA<IfcOrientedEdge>( e.m_EdgeElement ); }, "the edge of an oriented edge can not be an oriented edge" ),
		rule<IfcAdvancedFace>( "ApplicableSurface", []( const IfcAdvancedFace& e ) { return !e.m_FaceSurface || isA<IfcElementarySurface>( e.m_FaceSurface ) || isA<IfcSweptSurface>( e.m_FaceSurface ) || isA<IfcBSplineSurface>( e.m_FaceSurface ); }, "the surface has to be an elementary surface, a swept surface or a B-spline surface" ),
		rule<IfcAdvancedFace>( "RequiresEdgeCurve", []( const IfcAdvancedFace& e ) { return checkEdges( e, hasEdgeCurve ); }, "an edge has no curve" ),
		rule<IfcAdvancedFace>( "ApplicableEdgeCurves", []( const IfcAdvancedFace& e ) { return checkEdges( e, hasApplicableCurve ); }, "the curve of an edge has to be a line, a conic, a polyline or a B-spline curve" ),
		rule<IfcAdvancedBrep>( "HasAdvancedFaces", []( const IfcAdvancedBrep& e ) { return !e.m_Outer || areAll<IfcAdvancedFace>( e.m_Outer->m_CfsFaces ); }, "a face is not an advanced face" ),
		rule<IfcBSplineSurfaceWithKnots>( "CorrespondingULists", []( const IfcBSplineSurfaceWithKnots& e ) { return e.m_UMultiplicities.size() == e.m_UKnots.size(); }, "the lists UMultiplicities and UKnots do not have the same size" ),
		rule<IfcBSplineSurfaceWithKnots>( "CorrespondingVLists", []( const IfcBSplineSurfaceWithKnots& e ) { return e.m_VMultiplicities.size() == e.m_VKnots.size(); }, "the lists VMultiplicities and VKnots do not have the same size" ),
		rule<IfcBSplineSurfaceWithKnots>( "UDirectionConstraints", []( const IfcBSplineSurfaceWithKnots& e ) { return isSplineCorrect( e.m_UDegree, e.m_ControlPointsList.size(), e.m_UMultiplicities, e.m_UKnots ); }, "degree, control points, knots and multiplicities do not fit together" ),
		rule<IfcBSplineSurfaceWithKnots>( "VDirectionConstraints", []( const IfcBSplineSurfaceWithKnots& e ) { return isSplineCorrect( e.m_VDegree, e.m_ControlPointsList.empty() ? 0 : e.m_ControlPointsList[0].size(), e.m_VMultiplicities, e.m_VKnots ); }, "degree, control points, knots and multiplicities do not fit together" ),
		rule<IfcRationalBSplineSurfaceWithKnots>( "CorrespondingWeightsDataLists", []( const IfcRationalBSplineSurfaceWithKnots& e ) { return e.m_WeightsData.size() == e.m_ControlPointsList.size() && ( e.m_WeightsData.empty() || e.m_WeightsData[0].size() == e.m_ControlPointsList[0].size() ); }, "the number of weights is not the number of control points" ),
		rule<IfcRationalBSplineSurfaceWithKnots>( "WeightValuesGreaterZero", []( const IfcRationalBSplineSurfaceWithKnots& e ) { return std::all_of( e.m_WeightsData.values().begin(), e.m_WeightsData.values().end(), []( double weight ) { return weight > 0; } ); }, "a weight is not greater than 0" ),
	};
	return rules;
}

// ---- model --------------------------------------------------------------------------------------------------------------
namespace
{
	//\brief Everything that has to be checked for the objects of one class
	struct ClassRules
	{
		const char* m_class_name = nullptr;
		const char* m_derived_attributes = nullptr;
		std::vector<void( * )( const BuildingEntity&, AttributeChecker& )> m_attribute_rules;
		std::vector<const WhereRule*> m_where_rules;
	};
}

static ClassRules getClassRules( uint32_t class_id )
{
	ClassRules result;
	result.m_class_name = EntityFactory::getStringForClassID( class_id );
	while( const EntityRules* rules = getEntityRules( class_id ) )
	{
		if( rules->m_check )
		{
			result.m_attribute_rules.push_back( rules->m_check );
		}
		if( rules->m_derived_attributes )
		{
			result.m_derived_attributes = rules->m_derived_attributes;
		}
		for( const WhereRule& where_rule : getWhereRules() )
		{
			if( where_rule.m_class_id == class_id )
			{
				result.m_where_rules.push_back( &where_rule );
			}
		}
		class_id = rules->m_supertype;
	}
	return result;
}

static bool isValidGlobalId( const std::string& guid )
{
	return guid.size() == 22 && guid[0] >= '0' && guid[0] <= '3'
		&& std::all_of( guid.begin(), guid.end(), []( char c ) { return ( c >= '0' && c <= '9' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' ) || c == '_' || c == '$'; } );
}

//\brief Rules that do not exist in IFC2X3, or that are less strict there. A file of this version is not wrong if it does not follow them
static bool isNewInIfc4( const SchemaError& error )
{
	return isOneOf( error.m_rule, { "CorrectTypeAssigned", "AllowedElements", "ApplicableItems", "RelatedBuildingElement", "PredefinedType", "Axis", "FontFamily" } )
		|| ( std::string_view( error.m_class_name ) == "IfcRelConnectsPortToElement" && std::string_view( error.m_rule ) == "RelatedElement" );
}

std::vector<SchemaError> checkSchema( BuildingModel& model )
{
	std::vector<std::pair<const BuildingEntity*, const ClassRules*> > entities;
	std::unordered_map<uint32_t, ClassRules> class_rules;
	std::unordered_map<std::string_view, const IfcRoot*> roots;		// with the GlobalId as key
	std::unordered_map<const BuildingEntity*, const IfcRoot*> duplicates;	// second object with the same GlobalId, and the first one
	const IfcProject* project = nullptr;
	const IfcProject* second_project = nullptr;
	entities.reserve( model.getMapIfcEntities().size() );
	for( const auto& it : model.getMapIfcEntities() )
	{
		const BuildingEntity* const entity = it.second.get();
		if( !entity )
		{
			continue;
		}
		const uint32_t class_id = entity->classID();
		auto it_rules = class_rules.find( class_id );
		if( it_rules == class_rules.end() )
		{
			it_rules = class_rules.emplace( class_id, getClassRules( class_id ) ).first;
		}
		entities.push_back( { entity, &it_rules->second } );
		if( const IfcRoot* root = fastDynamicCast<const IfcRoot>( entity ) )
		{
			if( root->m_GlobalId )
			{
				const auto it_root = roots.emplace( root->m_GlobalId->m_value, root );
				if( !it_root.second )
				{
					duplicates[root] = it_root.first->second;
				}
			}
			if( class_id == IFCPROJECT )
			{
				( project ? second_project : project ) = static_cast<const IfcProject*>( root );
			}
		}
	}

	const size_t batch_size = 1000;
	std::vector<std::vector<SchemaError> > batches( ( entities.size() + batch_size - 1 )/batch_size );
	parallelFor( batches.size(), 1, [&]( size_t batch )
	{
		AttributeChecker checker( batches[batch] );
		for( size_t ii = batch*batch_size; ii < ( std::min )( ( batch + 1 )*batch_size, entities.size() ); ++ii )
		{
			const BuildingEntity& entity = *entities[ii].first;
			const ClassRules& rules = *entities[ii].second;
			checker.setEntity( entity, rules.m_class_name, rules.m_derived_attributes );
			for( auto it = rules.m_attribute_rules.rbegin(); it != rules.m_attribute_rules.rend(); ++it )
			{
				( *it )( entity, checker );
			}
			for( auto it = rules.m_where_rules.rbegin(); it != rules.m_where_rules.rend(); ++it )
			{
				if( !( *it )->m_is_fulfilled( entity ) )
				{
					checker.addError( ( *it )->m_name, ( *it )->m_text );
				}
			}
			if( const IfcRoot* root = fastDynamicCast<const IfcRoot>( &entity ) )
			{
				if( root->m_GlobalId && !isValidGlobalId( root->m_GlobalId->m_value ) )
				{
					checker.addError( "GlobalId", "the GlobalId does not have 22 valid characters: " + root->m_GlobalId->m_value );
				}
				const auto it_duplicate = duplicates.empty() ? duplicates.end() : duplicates.find( root );
				if( it_duplicate != duplicates.end() )
				{
					checker.addError( "GlobalId", "the GlobalId is also used by #" + std::to_string( it_duplicate->second->m_tag ) + ": " + root->m_GlobalId->m_value );
				}
				if( root == second_project )
				{
					checker.addError( "IfcSingleProjectInstance", "there is more than one project" );
				}
			}
		}
	} );

	std::vector<SchemaError> errors;
	for( std::vector<SchemaError>& batch : batches )
	{
		errors.insert( errors.end(), std::make_move_iterator( batch.begin() ), std::make_move_iterator( batch.end() ) );
	}
	const BuildingModel::SchemaVersionEnum version = model.getIfcSchemaVersionEnumOfLoadedFile();
	if( version >= BuildingModel::IFC2X && version <= BuildingModel::IFC2X3 )
	{
		errors.erase( std::remove_if( errors.begin(), errors.end(), isNewInIfc4 ), errors.end() );
	}
	return errors;
}

void writeSchemaErrors( const std::vector<SchemaError>& errors, std::ostream& stream )
{
	std::map<std::string, std::pair<size_t, const SchemaError*> > kinds;
	for( const SchemaError& error : errors )
	{
		std::pair<size_t, const SchemaError*>& kind = kinds[std::string( error.m_class_name ) + "." + error.m_rule];
		if( ++kind.first == 1 )
		{
			kind.second = &error;
		}
	}
	stream << "Schema check: " << errors.size() << " errors of " << kinds.size() << " kinds\n";
	for( const auto& kind : kinds )
	{
		stream << "  " << kind.second.first << " x  " << kind.first << ", first #" << kind.second.second->m_tag << ": " << kind.second.second->m_text << "\n";
	}
}
