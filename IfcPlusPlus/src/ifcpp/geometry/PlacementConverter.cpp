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

#include <ifcpp/IFC4X3/include/IfcAxis2Placement2D.h>
#include <ifcpp/IFC4X3/include/IfcAxis2Placement3D.h>
#include <ifcpp/IFC4X3/include/IfcAxis2PlacementLinear.h>
#include <ifcpp/IFC4X3/include/IfcCartesianPoint.h>
#include <ifcpp/IFC4X3/include/IfcCartesianTransformationOperator2D.h>
#include <ifcpp/IFC4X3/include/IfcCartesianTransformationOperator2DnonUniform.h>
#include <ifcpp/IFC4X3/include/IfcCartesianTransformationOperator3D.h>
#include <ifcpp/IFC4X3/include/IfcCartesianTransformationOperator3DnonUniform.h>
#include <ifcpp/IFC4X3/include/IfcCurve.h>
#include <ifcpp/IFC4X3/include/IfcDirection.h>
#include <ifcpp/IFC4X3/include/IfcLengthMeasure.h>
#include <ifcpp/IFC4X3/include/IfcLinearPlacement.h>
#include <ifcpp/IFC4X3/include/IfcLocalPlacement.h>
#include <ifcpp/IFC4X3/include/IfcParameterValue.h>
#include <ifcpp/IFC4X3/include/IfcPointByDistanceExpression.h>
#include <ifcpp/IFC4X3/include/IfcReal.h>

#include "AlignmentCurve.h"
#include "CurveConverter.h"
#include "PlacementConverter.h"
#include "PointConverter.h"

using namespace IFC4X3;
using carve::math::Matrix;

namespace
{
	constexpr double MIN_DIRECTION_LENGTH = 1e-6;

	const vec3 AXIS_X = carve::geom::VECTOR( 1.0, 0.0, 0.0 );
	const vec3 AXIS_Y = carve::geom::VECTOR( 0.0, 1.0, 0.0 );
	const vec3 AXIS_Z = carve::geom::VECTOR( 0.0, 0.0, 1.0 );

	Matrix createMatrix( const vec3& axis_x, const vec3& axis_y, const vec3& axis_z, const vec3& translate )
	{
		return Matrix(
			axis_x.x, axis_y.x, axis_z.x, translate.x,
			axis_x.y, axis_y.y, axis_z.y, translate.y,
			axis_x.z, axis_y.z, axis_z.z, translate.z,
			0, 0, 0, 1 );
	}

	/// Removes the part of direction that is parallel to axis (which needs to have the length 1), and normalizes the result. Returns false if direction is parallel to axis
	bool makePerpendicular( vec3& direction, const vec3& axis )
	{
		const vec3 perpendicular = direction - axis * dot( axis, direction );
		const double length = perpendicular.length();
		if( !( length > MIN_DIRECTION_LENGTH ) )
		{
			return false;
		}
		direction = perpendicular / length;
		return true;
	}

	/// The x-axis of the coordinate system is perpendicular to the z-axis and has the smallest possible angle to ref_direction. Same result as the function IfcFirstProjAxis of the IFC
	/// specification, where ref_direction is optional. Returns false if ref_direction can not be used
	bool computeAxisX( const vec3& axis_z, const vec3* ref_direction, vec3& axis_x )
	{
		if( ref_direction )
		{
			axis_x = *ref_direction;
			if( makePerpendicular( axis_x, axis_z ) )
			{
				return true;
			}
		}
		axis_x = AXIS_X;
		if( !makePerpendicular( axis_x, axis_z ) )
		{
			axis_x = AXIS_Y;
			makePerpendicular( axis_x, axis_z );
		}
		return !ref_direction;
	}

	template<typename T>
	double getValue( const shared_ptr<T>& value, double default_value )
	{
		return value && std::isfinite( value->m_value ) ? value->m_value : default_value;
	}

	double getDistance( const shared_ptr<IfcCurveMeasureSelect>& measure )
	{
		// TYPE IfcCurveMeasureSelect = SELECT( IfcLengthMeasure, IfcParameterValue )
		const IfcParameterValue* parameter = fastDynamicCast<IfcParameterValue>( measure.get() );
		return parameter ? parameter->m_value : getValue( fastDynamicPointerCast<IfcLengthMeasure>( measure ), 0.0 );
	}

	/// Returns the placement that defines the transform of the object placement relative to its parent, or nullptr if it is defined by a position on a curve
	shared_ptr<IfcAxis2Placement> getRelativePlacement( const IfcObjectPlacement& object_placement )
	{
		if( const IfcLocalPlacement* local_placement = fastDynamicCast<const IfcLocalPlacement>( &object_placement ) )
		{
			return local_placement->m_RelativePlacement;
		}
		if( const IfcLinearPlacement* linear_placement = fastDynamicCast<const IfcLinearPlacement>( &object_placement ) )
		{
			return linear_placement->m_CartesianPosition;
		}
		return shared_ptr<IfcAxis2Placement>();
	}
}

PlacementConverter::PlacementConverter( const shared_ptr<UnitConverter>& unit_converter ) : m_unit_converter( unit_converter )
{
}

void PlacementConverter::setUnitConverter( const shared_ptr<UnitConverter>& unit_converter )
{
	m_unit_converter = unit_converter;
	clearCache();
}

Matrix PlacementConverter::getMatrix( const shared_ptr<IfcAxis2Placement>& placement )
{
	// TYPE IfcAxis2Placement = SELECT( IfcAxis2Placement2D, IfcAxis2Placement3D )
	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	vec3 translate = carve::geom::VECTOR( 0.0, 0.0, 0.0 );
	vec3 axis_x = AXIS_X;
	vec3 axis_z = AXIS_Z;
	vec3 ref_direction;

	if( const IfcAxis2Placement3D* placement_3d = fastDynamicCast<IfcAxis2Placement3D>( placement.get() ) )
	{
		PointConverter::convertIfcCartesianPoint( fastDynamicPointerCast<IfcCartesianPoint>( placement_3d->m_Location ), translate, length_factor );
		PointConverter::convertIfcDirection( placement_3d->m_Axis, axis_z );
		const bool has_ref_direction = PointConverter::convertIfcDirection( placement_3d->m_RefDirection, ref_direction );
		if( !computeAxisX( axis_z, has_ref_direction ? &ref_direction : nullptr, axis_x ) )
		{
			messageCallback( "Axis and RefDirection are parallel", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, placement.get() );
		}
	}
	else if( const IfcAxis2Placement2D* placement_2d = fastDynamicCast<IfcAxis2Placement2D>( placement.get() ) )
	{
		PointConverter::convertIfcCartesianPoint( fastDynamicPointerCast<IfcCartesianPoint>( placement_2d->m_Location ), translate, length_factor );
		translate.z = 0;
		if( PointConverter::convertIfcDirection( placement_2d->m_RefDirection, ref_direction ) )
		{
			computeAxisX( axis_z, &ref_direction, axis_x );
		}
	}
	else
	{
		return Matrix();
	}
	return createMatrix( axis_x, cross( axis_z, axis_x ), axis_z, translate );
}

Matrix PlacementConverter::getMatrix( const shared_ptr<IfcAxis2PlacementLinear>& placement )
{
	const shared_ptr<CurveConverter> curve_converter = m_curve_converter.lock();
	const IfcPointByDistanceExpression* location = placement ? fastDynamicCast<IfcPointByDistanceExpression>( placement->m_Location.get() ) : nullptr;
	const shared_ptr<const AlignmentCurve> curve = curve_converter && location ? curve_converter->getAlignmentCurve( location->m_BasisCurve ) : shared_ptr<const AlignmentCurve>();
	if( !curve )
	{
		messageCallback( "Invalid position on a curve", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, placement.get() );
		return Matrix();
	}

	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	const vec3 offset = carve::geom::VECTOR( getValue( location->m_OffsetLongitudinal, 0.0 ), getValue( location->m_OffsetLateral, 0.0 ), getValue( location->m_OffsetVertical, 0.0 ) );
	const Matrix curve_matrix = curve->getMatrix( getDistanceAlongCurve( placement ) );

	// Axis and RefDirection are directions in the coordinate system of the curve. The default is the direction of the curve
	vec3 ref_direction = carve::geom::VECTOR( curve_matrix._11, curve_matrix._12, curve_matrix._13 );
	vec3 axis_z = carve::geom::VECTOR( curve_matrix._31, curve_matrix._32, curve_matrix._33 );
	PointConverter::convertIfcDirection( placement->m_RefDirection, ref_direction );
	PointConverter::convertIfcDirection( placement->m_Axis, axis_z );
	vec3 axis_x;
	computeAxisX( axis_z, &ref_direction, axis_x );
	return createMatrix( axis_x, cross( axis_z, axis_x ), axis_z, curve_matrix * ( offset * length_factor ) );
}

double PlacementConverter::getDistanceAlongCurve( const shared_ptr<IfcAxis2PlacementLinear>& placement ) const
{
	const IfcPointByDistanceExpression* location = placement ? fastDynamicCast<IfcPointByDistanceExpression>( placement->m_Location.get() ) : nullptr;
	return location ? getDistance( location->m_DistanceAlong ) * m_unit_converter->getLengthInMeterFactor() : 0.0;
}

Matrix PlacementConverter::getMatrix( const shared_ptr<IfcCartesianTransformationOperator>& transform_operator )
{
	// ENTITY IfcCartesianTransformationOperator ABSTRACT SUPERTYPE OF(ONEOF(IfcCartesianTransformationOperator2D, IfcCartesianTransformationOperator3D))
	if( !transform_operator )
	{
		return Matrix();
	}

	vec3 translate = carve::geom::VECTOR( 0.0, 0.0, 0.0 );
	if( !PointConverter::convertIfcCartesianPoint( transform_operator->m_LocalOrigin, translate, m_unit_converter->getLengthInMeterFactor() ) )
	{
		messageCallback( "LocalOrigin is not valid", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__, transform_operator.get() );
	}
	const double scale = getValue( transform_operator->m_Scale, 1.0 );
	double scale_y = scale;
	double scale_z = scale;

	// The axes are computed in the same way as with the function IfcBaseAxis of the IFC specification: the z-axis is exact, the other axes are projected.
	// The result is left handed if the angle between axis 2 and the right handed y-axis is greater than 90 degree. The default for axis 2 is (0,1,0), but only in 3D
	vec3 axis_x = AXIS_X;
	vec3 axis_y = AXIS_Y;
	vec3 axis_z = AXIS_Z;
	bool has_axis_x = PointConverter::convertIfcDirection( transform_operator->m_Axis1, axis_x );
	bool has_axis_y = PointConverter::convertIfcDirection( transform_operator->m_Axis2, axis_y );

	if( const IfcCartesianTransformationOperator3D* operator_3d = fastDynamicCast<IfcCartesianTransformationOperator3D>( transform_operator.get() ) )
	{
		PointConverter::convertIfcDirection( operator_3d->m_Axis3, axis_z );
		has_axis_y = true;
		if( const IfcCartesianTransformationOperator3DnonUniform* non_uniform = fastDynamicCast<IfcCartesianTransformationOperator3DnonUniform>( transform_operator.get() ) )
		{
			scale_y = getValue( non_uniform->m_Scale2, scale );
			scale_z = getValue( non_uniform->m_Scale3, scale );
		}
	}
	else
	{
		translate.z = 0;
		if( has_axis_y && !has_axis_x )
		{
			axis_x = cross( axis_y, axis_z );
			has_axis_x = true;
		}
		if( const IfcCartesianTransformationOperator2DnonUniform* non_uniform = fastDynamicCast<IfcCartesianTransformationOperator2DnonUniform>( transform_operator.get() ) )
		{
			scale_y = getValue( non_uniform->m_Scale2, scale );
		}
	}

	const vec3 direction_x = axis_x;
	computeAxisX( axis_z, has_axis_x ? &direction_x : nullptr, axis_x );
	const vec3 right_handed_axis_y = cross( axis_z, axis_x );
	const bool is_left_handed = has_axis_y && dot( axis_y, right_handed_axis_y ) < -MIN_DIRECTION_LENGTH;
	axis_y = is_left_handed ? right_handed_axis_y * -1.0 : right_handed_axis_y;

	// scale is applied first, then rotation and translation
	return createMatrix( axis_x * scale, axis_y * scale_y, axis_z * scale_z, translate );
}

shared_ptr<TransformData> PlacementConverter::createTransform( const shared_ptr<IfcObjectPlacement>& object_placement )
{
	const shared_ptr<IfcAxis2Placement> relative_placement = getRelativePlacement( *object_placement );
	if( const shared_ptr<BuildingEntity> placement_entity = fastDynamicPointerCast<BuildingEntity>( relative_placement ) )
	{
		return std::make_shared<TransformData>( getMatrix( relative_placement ), placement_entity, placement_entity->m_tag );
	}
	const IfcLinearPlacement* linear_placement = fastDynamicCast<IfcLinearPlacement>( object_placement.get() );
	if( linear_placement && linear_placement->m_RelativePlacement )
	{
		return std::make_shared<TransformData>( getMatrix( linear_placement->m_RelativePlacement ), linear_placement->m_RelativePlacement, linear_placement->m_RelativePlacement->m_tag );
	}
	const bool is_incomplete = linear_placement || fastDynamicCast<IfcLocalPlacement>( object_placement.get() );
	messageCallback( is_incomplete ? "RelativePlacement is missing" : std::string( "placement not supported: " ) + object_placement->getStepClassName(), StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, object_placement.get() );
	return shared_ptr<TransformData>();
}

void PlacementConverter::convertIfcObjectPlacement( const shared_ptr<IfcObjectPlacement>& object_placement, const shared_ptr<ProductShapeData>& product_data )
{
	product_data->m_transforms.clear();
	std::vector<const IfcObjectPlacement*> placements;
	for( const shared_ptr<IfcObjectPlacement>* placement = &object_placement; *placement; placement = &( *placement )->m_PlacementRelTo )
	{
		if( std::find( placements.begin(), placements.end(), placement->get() ) != placements.end() )
		{
			messageCallback( "cyclic PlacementRelTo reference", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, placement->get() );
			return;
		}
		placements.push_back( placement->get() );

		const auto it_shared = m_shared_transforms.find( getRelativePlacement( **placement ).get() );
		const shared_ptr<TransformData> transform = it_shared != m_shared_transforms.end() ? it_shared->second : createTransform( *placement );
		if( transform )
		{
			product_data->m_transforms.push_back( transform );
		}
	}
}

void PlacementConverter::cacheSharedPlacements( const std::vector<shared_ptr<IfcObjectPlacement> >& object_placements )
{
	// number of references to a placement that is used only once: from the model, from the object, and one reference in this function
	constexpr long NUM_REFERENCES_NOT_SHARED = 3;
	for( const shared_ptr<IfcObjectPlacement>& object_placement : object_placements )
	{
		const bool is_parent = object_placement.use_count() > NUM_REFERENCES_NOT_SHARED;
		const shared_ptr<IfcAxis2Placement> relative_placement = getRelativePlacement( *object_placement );
		if( relative_placement && ( is_parent || relative_placement.use_count() > NUM_REFERENCES_NOT_SHARED ) )
		{
			shared_ptr<TransformData>& transform = m_shared_transforms[relative_placement.get()];
			if( !transform )
			{
				transform = createTransform( object_placement );
			}
		}
	}
}

void PlacementConverter::clearCache()
{
	m_shared_transforms.clear();
}

void PlacementConverter::convertMatrix( const Matrix& matrix, shared_ptr<IfcAxis2Placement3D>& axis2placement3d, int& tag, std::vector<shared_ptr<BuildingEntity> >& vec_new_entities )
{
	// points and directions that are also used elsewhere are replaced by new ones. Otherwise there are two references: from the model and from the placement
	constexpr long NUM_REFERENCES_NOT_SHARED = 2;
	const auto add_new_entity = [&]( const shared_ptr<BuildingEntity>& entity )
	{
		if( tag > 0 )
		{
			entity->m_tag = tag++;
		}
		vec_new_entities.push_back( entity );
	};

	if( !axis2placement3d )
	{
		axis2placement3d = std::make_shared<IfcAxis2Placement3D>();
		add_new_entity( axis2placement3d );
	}

	const bool is_location_shared = axis2placement3d->m_Location.use_count() > NUM_REFERENCES_NOT_SHARED;
	shared_ptr<IfcCartesianPoint> location = dynamic_pointer_cast<IfcCartesianPoint>( axis2placement3d->m_Location );
	if( !location || is_location_shared )
	{
		location = std::make_shared<IfcCartesianPoint>();
		axis2placement3d->m_Location = location;
		add_new_entity( location );
	}
	const double length_factor = m_unit_converter->getLengthInMeterFactor();
	location->m_Coordinates[0] = matrix._41 / length_factor;
	location->m_Coordinates[1] = matrix._42 / length_factor;
	location->m_Coordinates[2] = matrix._43 / length_factor;

	const auto set_direction = [&]( shared_ptr<IfcDirection>& ifc_direction, vec3 direction )
	{
		if( !ifc_direction || ifc_direction.use_count() > NUM_REFERENCES_NOT_SHARED )
		{
			ifc_direction = std::make_shared<IfcDirection>();
			add_new_entity( ifc_direction );
		}
		direction.normalize();
		std::copy( direction.v, direction.v + 3, ifc_direction->m_DirectionRatios );
	};
	set_direction( axis2placement3d->m_Axis, carve::geom::VECTOR( matrix._31, matrix._32, matrix._33 ) );
	set_direction( axis2placement3d->m_RefDirection, carve::geom::VECTOR( matrix._11, matrix._12, matrix._13 ) );
}
