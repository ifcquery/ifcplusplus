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

#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "GeometryInputData.h"
#include "IncludeCarveHeaders.h"
#include "MeshBoolean.h"

class AlignmentCurve;
class CurveConverter;
class FaceConverter;
class PointConverter;
class ProfileCache;
class StylesConverter;
class Sweeper;

namespace IFC4X3
{
	class IfcBooleanResult;
	class IfcCsgPrimitive3D;
	class IfcCurve;
	class IfcDirectrixCurveSweptAreaSolid;
	class IfcExtrudedAreaSolid;
	class IfcHalfSpaceSolid;
	class IfcManifoldSolidBrep;
	class IfcParameterValue;
	class IfcProfileDef;
	class IfcRevolvedAreaSolid;
	class IfcSectionedSolidHorizontal;
	class IfcSectionedSpine;
	class IfcSolidModel;
	class IfcSurface;
	class IfcSweptAreaSolid;
	class IfcSweptDiskSolid;
	class IfcTessellatedItem;
}

/// \brief SolidModelConverter: converts solids, boolean operations and tessellated face sets
class IFCQUERY_EXPORT SolidModelConverter : public StatusCallback
{
public:
	SolidModelConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<PointConverter>& pc, const shared_ptr<CurveConverter>& cc, const shared_ptr<FaceConverter>& fc,
		const shared_ptr<ProfileCache>& pcache, const shared_ptr<Sweeper>& sw, const shared_ptr<StylesConverter>& styles_converter);
	virtual ~SolidModelConverter();

	void convertIfcSolidModel(const shared_ptr<IFC4X3::IfcSolidModel>& solid_model, shared_ptr<ItemShapeData> item_data);
	void convertIfcBooleanResult(const shared_ptr<IFC4X3::IfcBooleanResult>& bool_result, shared_ptr<ItemShapeData> item_data);
	void convertIfcCsgPrimitive3D(const shared_ptr<IFC4X3::IfcCsgPrimitive3D>& csg_primitive, shared_ptr<ItemShapeData> item_data);
	void convertIfcSectionedSpine(const shared_ptr<IFC4X3::IfcSectionedSpine>& spine, shared_ptr<ItemShapeData> item_data);
	void convertTesselatedItem(const shared_ptr<IFC4X3::IfcTessellatedItem>& tessellatedItem, shared_ptr<ItemShapeData>& item_data);

	/// Converts a half space to a solid that covers the other operand
	/// \param other_operand: operand from which the half space is subtracted. If it is null, the result has the size HALF_SPACE_BOX_SIZE
	void convertIfcHalfSpaceSolid(const shared_ptr<IFC4X3::IfcHalfSpaceSolid>& half_space_solid, shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& other_operand);

	/// Number of points for the circles of an IfcSweptDiskSolid
	static int getNumVerticesOfDisk(const GeometrySettings& settings, double radius);

private:
	using ProfileParts = std::vector<std::vector<std::vector<vec2> > >;		// parts of a profile with their boundaries, see ProfileConverter

	void convertIfcSweptAreaSolid(const shared_ptr<IFC4X3::IfcSweptAreaSolid>& solid, shared_ptr<ItemShapeData>& item_data);
	void extrudeProfile(const IFC4X3::IfcExtrudedAreaSolid& solid, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params);
	void revolveProfile(const IFC4X3::IfcRevolvedAreaSolid& solid, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params);
	void sweepProfileWithCant(const IFC4X3::IfcDirectrixCurveSweptAreaSolid& solid, const vec3& referenceDirection, const ProfileParts& profile, shared_ptr<ItemShapeData>& item_data, const GeomProcessingParams& params);
	shared_ptr<const ProfileParts> getEndProfile(const shared_ptr<IFC4X3::IfcProfileDef>& endProfile, const ProfileParts& profile, const GeomProcessingParams& params);
	std::vector<ProfileParts> getCrossSections(const std::vector<shared_ptr<IFC4X3::IfcProfileDef> >& crossSections, size_t numSections, const GeomProcessingParams& params);
	void connectCrossSections(const std::vector<ProfileParts>& crossSections, const std::vector<double>& sections, const std::vector<carve::math::Matrix>& positions, shared_ptr<ItemShapeData>& item_data,
		const GeomProcessingParams& params);
	void convertIfcSweptDiskSolid(const shared_ptr<IFC4X3::IfcSweptDiskSolid>& solid, shared_ptr<ItemShapeData>& item_data);
	void convertIfcManifoldSolidBrep(const shared_ptr<IFC4X3::IfcManifoldSolidBrep>& brep, shared_ptr<ItemShapeData>& item_data);
	void convertIfcSectionedSolidHorizontal(const shared_ptr<IFC4X3::IfcSectionedSolidHorizontal>& solid, shared_ptr<ItemShapeData>& item_data);
	void convertIfcBooleanOperand(const shared_ptr<IFC4X3::IfcBooleanOperand>& operand, shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& other_operand);
	void addOperandStyles(const shared_ptr<IFC4X3::IfcBooleanOperand>& operand, ItemShapeData& item_data);
	void computeBoolean(ItemShapeData& firstOperand, const ItemShapeData& secondOperand, MeshBoolean::Operation operation, const GeomProcessingParams& params);
	bool getReferenceDirection(const shared_ptr<IFC4X3::IfcSurface>& referenceSurface, vec3& direction) const;
	std::vector<double> getDirectrixDistances(const IFC4X3::IfcDirectrixCurveSweptAreaSolid& solid, const AlignmentCurve& curve, const GeomProcessingParams& params);
	std::vector<vec3> getDirectrixPoints(const IFC4X3::IfcDirectrixCurveSweptAreaSolid& solid, const GeomProcessingParams& params);
	std::vector<vec3> getDirectrixPoints(const shared_ptr<IFC4X3::IfcCurve>& directrix, const IFC4X3::IfcParameterValue* startParam, const IFC4X3::IfcParameterValue* endParam, const GeomProcessingParams& params);

	shared_ptr<GeometrySettings>	m_geom_settings;
	shared_ptr<PointConverter>		m_point_converter;
	shared_ptr<CurveConverter>		m_curve_converter;
	shared_ptr<FaceConverter>		m_face_converter;
	shared_ptr<ProfileCache>		m_profile_cache;
	shared_ptr<Sweeper>				m_sweeper;
	shared_ptr<StylesConverter>		m_styles_converter;
};
