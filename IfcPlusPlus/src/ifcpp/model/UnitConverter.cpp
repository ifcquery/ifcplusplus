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

#define _USE_MATH_DEFINES
#include <cmath>
#include <IfcConversionBasedUnit.h>
#include <IfcLabel.h>
#include <IfcLengthMeasure.h>
#include <IfcMeasureWithUnit.h>
#include <IfcNumericMeasure.h>
#include <IfcPlaneAngleMeasure.h>
#include <IfcProject.h>
#include <IfcRatioMeasure.h>
#include <IfcReal.h>
#include <IfcUnit.h>
#include <IfcSIUnit.h>
#include <IfcSIUnitName.h>
#include <IfcSIPrefix.h>
#include <IfcUnitAssignment.h>
#include <IfcUnitEnum.h>
#include <IfcValue.h>

#include "ifcpp/reader/ReaderUtil.h"
#include "UnitConverter.h"

using namespace IFC4X3;

struct SIPrefix
{
	IfcSIPrefix::IfcSIPrefixEnum m_prefix;
	double m_factor;
	const char* m_label;
};

static const SIPrefix si_prefixes[] = {
	{ IfcSIPrefix::ENUM_EXA, 1E18, "exa_" },
	{ IfcSIPrefix::ENUM_PETA, 1E15, "peta_" },
	{ IfcSIPrefix::ENUM_TERA, 1E12, "tera_" },
	{ IfcSIPrefix::ENUM_GIGA, 1E9, "giga_" },
	{ IfcSIPrefix::ENUM_MEGA, 1E6, "mega_" },
	{ IfcSIPrefix::ENUM_KILO, 1E3, "kilo_" },
	{ IfcSIPrefix::ENUM_HECTO, 1E2, "hecto_" },
	{ IfcSIPrefix::ENUM_DECA, 1E1, "deca_" },
	{ IfcSIPrefix::ENUM_DECI, 1E-1, "deci_" },
	{ IfcSIPrefix::ENUM_CENTI, 1E-2, "centi_" },
	{ IfcSIPrefix::ENUM_MILLI, 1E-3, "milli_" },
	{ IfcSIPrefix::ENUM_MICRO, 1E-6, "micro_" },
	{ IfcSIPrefix::ENUM_NANO, 1E-9, "nano_" },
	{ IfcSIPrefix::ENUM_PICO, 1E-12, "pico_" },
	{ IfcSIPrefix::ENUM_FEMTO, 1E-15, "femto_" },
	{ IfcSIPrefix::ENUM_ATTO, 1E-18, "atto_" } };

//\brief Returns factor and label of the prefix, for example 0.001 and milli_
static SIPrefix getPrefix( const IfcSIUnit& unit )
{
	for( const SIPrefix& prefix : si_prefixes )
	{
		if( unit.m_Prefix && unit.m_Prefix->m_enum == prefix.m_prefix )
		{
			return prefix;
		}
	}
	return { IfcSIPrefix::ENUM_EXA, 1.0, "" };
}

template<typename T>
static bool getNumber( const shared_ptr<IfcValue>& value, double& number )
{
	const T* measure = dynamic_cast<const T*>( value.get() );
	if( measure )
	{
		number = measure->m_value;
	}
	return measure != nullptr;
}

//\brief Returns how many SI units (meter, radian ...) are one unit, for example 0.0254 for inch. The return value is 0 if it is not defined.
static double getFactorToSI( const shared_ptr<IfcUnit>& unit, int recursion_depth = 0 )
{
	if( const shared_ptr<IfcSIUnit> si_unit = dynamic_pointer_cast<IfcSIUnit>( unit ) )
	{
		return getPrefix( *si_unit ).m_factor;
	}

	const shared_ptr<IfcConversionBasedUnit> conversion_based_unit = dynamic_pointer_cast<IfcConversionBasedUnit>( unit );
	if( !conversion_based_unit || !conversion_based_unit->m_ConversionFactor || recursion_depth > 10 )
	{
		return 0;
	}
	const IfcMeasureWithUnit& conversion_factor = *conversion_based_unit->m_ConversionFactor;
	const shared_ptr<IfcValue>& value = conversion_factor.m_ValueComponent;
	double number = 0;
	if( getNumber<IfcRatioMeasure>( value, number ) || getNumber<IfcLengthMeasure>( value, number ) || getNumber<IfcPlaneAngleMeasure>( value, number )
		|| getNumber<IfcReal>( value, number ) || getNumber<IfcNumericMeasure>( value, number ) )
	{
		return number*getFactorToSI( conversion_factor.m_UnitComponent, recursion_depth + 1 );
	}
	return 0;
}

//\brief Returns the factor of units with a well known name, or 0
static double getFactorOfKnownUnit( const shared_ptr<IfcLabel>& name )
{
	static const std::pair<const char*, double> known_units[] = { { "INCH", 0.0254 }, { "FOOT", 0.3048 }, { "YARD", 0.9144 }, { "MILE", 1609.344 }, { "DEGREE", M_PI/180.0 } };
	for( const auto& [unit_name, factor] : known_units )
	{
		if( name && std_iequal( name->m_value, unit_name ) )
		{
			return factor;
		}
	}
	return 0;
}

static double getAngleFactor( UnitConverter::AngularUnit unit )
{
	switch( unit )
	{
	case UnitConverter::RADIANT: return 1.0;
	case UnitConverter::GON: return M_PI/200.0;		// 400 gon
	default: return M_PI/180.0;						// 360 degrees
	}
}

UnitConverter::UnitConverter()
{
	resetComplete();
}

void UnitConverter::resetUnitFactors()
{
	m_loaded_prefix.reset();
	m_length_unit_factor = 1.0;
	m_plane_angle_factor = getAngleFactor( m_angular_unit );
}
void UnitConverter::resetComplete()
{
	m_angular_unit = UNDEFINED;
	m_length_unit_found = false;
	m_length_warning_sent = false;
	m_angle_warning_sent = false;
	m_loaded_units.clear();
	resetUnitFactors();
}

double UnitConverter::getAngleInRadiantFactor( double angle, double max_angle )
{
	const double factor = getAngleInRadiantFactor();
	if( m_angular_unit != UNDEFINED )
	{
		return factor;
	}
	return std::abs( angle ) > max_angle*( 1.0 + 1e-6 ) ? getAngleFactor( DEGREE ) : 1.0;
}

void UnitConverter::setAngleUnit(AngularUnit unit)
{
	if( unit != RADIANT && unit != DEGREE && unit != GON )
	{
		messageCallback("Could not set angular unit", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__);
		return;
	}
	m_angular_unit = unit;
	m_plane_angle_factor = getAngleFactor( unit );
}

std::string UnitConverter::getUnitLabel(IFC4X3::IfcUnitEnum::IfcUnitEnumEnum unitEnum)
{
	auto itFind = m_loaded_units.find(unitEnum);
	if( itFind == m_loaded_units.end() || !itFind->second )
	{
		return "";
	}

	const IfcSIUnit& si_unit = *itFind->second;
	const std::string prefix = getPrefix( si_unit ).m_label;
	switch( unitEnum )
	{
	case IfcUnitEnum::ENUM_LENGTHUNIT: return prefix == "milli_" ? "mm" : prefix + "m";
	case IfcUnitEnum::ENUM_AREAUNIT: return prefix + "m2";
	case IfcUnitEnum::ENUM_VOLUMEUNIT: return prefix + "m3";
	case IfcUnitEnum::ENUM_MASSUNIT: return prefix + "gram";
	default: return prefix;
	}
}

//  example: #10 = IFCSIUNIT( *, .LENGTHUNIT., $, .METRE. );
void UnitConverter::setUnit( const shared_ptr<IfcSIUnit>& unit )
{
	if( !unit->m_UnitType )
	{
		return;
	}
	m_loaded_units[unit->m_UnitType->m_enum] = unit;
	if( unit->m_UnitType->m_enum == IfcUnitEnum::ENUM_LENGTHUNIT )
	{
		if( unit->m_Prefix || ( unit->m_Name && unit->m_Name->m_enum == IfcSIUnitName::ENUM_METRE ) )
		{
			m_loaded_prefix = unit->m_Prefix;
			setLengthInMeterFactor( getPrefix( *unit ).m_factor );
		}
	}
	else if( unit->m_UnitType->m_enum == IfcUnitEnum::ENUM_PLANEANGLEUNIT )
	{
		if( unit->m_Name && unit->m_Name->m_enum == IfcSIUnitName::ENUM_RADIAN )
		{
			m_angular_unit = RADIANT;
			m_plane_angle_factor = getPrefix( *unit ).m_factor;
		}
	}
	// TODO: implement ENUM_AREAUNIT and ENUM_VOLUMEUNIT
}

//  example: #11 = IFCCONVERSIONBASEDUNIT( #12, .LENGTHUNIT., 'INCH', #13 );  #13 = IFCMEASUREWITHUNIT( IFCRATIOMEASURE( 25.4 ), #10 );
void UnitConverter::setUnit( const shared_ptr<IfcConversionBasedUnit>& unit )
{
	shared_ptr<IfcUnitEnum> unit_type = unit->m_UnitType;
	if( !unit_type && unit->m_ConversionFactor )
	{
		const shared_ptr<IfcSIUnit> unit_component = dynamic_pointer_cast<IfcSIUnit>( unit->m_ConversionFactor->m_UnitComponent );
		unit_type = unit_component ? unit_component->m_UnitType : unit_type;
	}
	if( !unit_type || ( unit_type->m_enum != IfcUnitEnum::ENUM_LENGTHUNIT && unit_type->m_enum != IfcUnitEnum::ENUM_PLANEANGLEUNIT ) )
	{
		return;
	}

	// Some files have a wrong conversion factor, which does not match to the name of the unit
	double factor = getFactorToSI( unit );
	const double factor_expected = getFactorOfKnownUnit( unit->m_Name );
	if( std::abs( factor - factor_expected ) > 0.01*factor_expected && factor_expected > 0 )
	{
		factor = factor_expected;
	}
	if( factor <= 0 )
	{
		messageCallback( "Unit conversion factor not defined", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, unit.get() );
		return;
	}

	if( unit_type->m_enum == IfcUnitEnum::ENUM_LENGTHUNIT )
	{
		setLengthInMeterFactor( factor );
	}
	else
	{
		m_angular_unit = CONVERSION_BASED;
		m_plane_angle_factor = factor;
	}
}

void UnitConverter::setIfcProject( shared_ptr<IfcProject> project )
{
	resetComplete();

	if( !project || !project->m_UnitsInContext )
	{
		messageCallback( "IfcProject.UnitsInContext not defined", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__ );
		return;
	}

	for( const shared_ptr<IfcUnit>& unit : project->m_UnitsInContext->m_Units )
	{
		if( const shared_ptr<IfcSIUnit> si_unit = dynamic_pointer_cast<IfcSIUnit>( unit ) )
		{
			setUnit( si_unit );
		}
		else if( const shared_ptr<IfcConversionBasedUnit> conversion_based_unit = dynamic_pointer_cast<IfcConversionBasedUnit>( unit ) )
		{
			setUnit( conversion_based_unit );
		}
	}
}
