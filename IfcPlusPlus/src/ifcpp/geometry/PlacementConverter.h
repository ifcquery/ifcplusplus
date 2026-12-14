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

#include <unordered_map>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/model/UnitConverter.h>
#include <ifcpp/IFC4X3/include/IfcAxis2Placement.h>
#include "GeometryInputData.h"
#include "IncludeCarveHeaders.h"

class CurveConverter;

namespace IFC4X3
{
	class IfcAxis2Placement3D;
	class IfcAxis2PlacementLinear;
	class IfcCartesianTransformationOperator;
	class IfcObjectPlacement;
}

/*\brief Class PlacementConverter: converts placements and transformation operators to matrices. Lengths are converted to meter
*/
class IFCQUERY_EXPORT PlacementConverter : public StatusCallback
{
public:
	explicit PlacementConverter( const shared_ptr<UnitConverter>& unit_converter );

	void setUnitConverter( const shared_ptr<UnitConverter>& unit_converter );

	/// The curve converter is used for placements that are relative to a curve
	void setCurveConverter( const weak_ptr<CurveConverter>& curve_converter ) { m_curve_converter = curve_converter; }

	/// Matrix of an IfcAxis2Placement2D or IfcAxis2Placement3D. The result is the identity matrix if the placement is null
	carve::math::Matrix getMatrix( const shared_ptr<IFC4X3::IfcAxis2Placement>& placement );

	/// Matrix of a placement at a distance along a curve. The result is the identity matrix if the placement is not valid
	carve::math::Matrix getMatrix( const shared_ptr<IFC4X3::IfcAxis2PlacementLinear>& placement );

	/// Distance from the start of the curve in meter, without the offsets
	double getDistanceAlongCurve( const shared_ptr<IFC4X3::IfcAxis2PlacementLinear>& placement ) const;

	/// The result is the identity matrix if transform_operator is null
	carve::math::Matrix getMatrix( const shared_ptr<IFC4X3::IfcCartesianTransformationOperator>& transform_operator );

	/// Adds the transform of the placement and the transforms of all placements it is relative to
	void convertIfcObjectPlacement( const shared_ptr<IFC4X3::IfcObjectPlacement>& object_placement, const shared_ptr<ProductShapeData>& product_data );

	/// Converts all placements in the list that are used by several objects. These objects will use the same transform, until clearCache is called
	void cacheSharedPlacements( const std::vector<shared_ptr<IFC4X3::IfcObjectPlacement> >& object_placements );
	void clearCache();

	/// Creates a placement from a matrix, or changes the given placement. If tag is greater than 0, it is used for the first new entity and incremented for each further new entity
	void convertMatrix( const carve::math::Matrix& matrix, shared_ptr<IFC4X3::IfcAxis2Placement3D>& axis2placement3d, int& tag, std::vector<shared_ptr<BuildingEntity> >& vec_new_entities );

private:
	shared_ptr<TransformData> createTransform( const shared_ptr<IFC4X3::IfcObjectPlacement>& object_placement );

	shared_ptr<UnitConverter> m_unit_converter;
	weak_ptr<CurveConverter> m_curve_converter;
	std::unordered_map<const IFC4X3::IfcAxis2Placement*, shared_ptr<TransformData> > m_shared_transforms;		// only for placements that are used by several objects
};
