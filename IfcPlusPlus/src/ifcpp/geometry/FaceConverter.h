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

#include <memory>
#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/model/UnitConverter.h>
#include "CurveConverter.h"
#include "GeometryInputData.h"
#include "ProfileCache.h"
#include "SurfaceMapping.h"
#include "Sweeper.h"

namespace IFC4X3
{
	class IfcAxis2Placement3D;
	class IfcBSplineSurface;
	class IfcCurveBoundedPlane;
	class IfcCurveBoundedSurface;
	class IfcCylindricalSurface;
	class IfcElementarySurface;
	class IfcFace;
	class IfcRectangularTrimmedSurface;
	class IfcSurface;
	class IfcSurfaceOfRevolution;
	class IfcSweptSurface;
}

class FaceBuilder;

/// \brief FaceConverter: converts faces and surfaces
class IFCQUERY_EXPORT FaceConverter : public StatusCallback
{
public:
	enum ShellType { SHELL_TYPE_UNKONWN, OPEN_SHELL, CLOSED_SHELL };

	shared_ptr<GeometrySettings>	m_geom_settings;
	shared_ptr<UnitConverter>		m_unit_converter;
	shared_ptr<CurveConverter>		m_curve_converter;
	shared_ptr<Sweeper>				m_sweeper;
	shared_ptr<ProfileCache>		m_profile_cache;

	FaceConverter(const shared_ptr<GeometrySettings>& gs, const shared_ptr<UnitConverter>& uc, const shared_ptr<CurveConverter>& cc, const shared_ptr<Sweeper>& sw, const shared_ptr<ProfileCache>& profile_cache);
	virtual ~FaceConverter();

	/// Converts a surface that is not part of a face.
	/// \param plane_span_default: half size of the rectangle that represents an unlimited plane
	void convertIfcSurface(const shared_ptr<IFC4X3::IfcSurface>& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default = -1);

	/// Creates one mesh set with all faces. A face that can't be converted is skipped with a message
	void convertIfcFaceList(const std::vector<shared_ptr<IFC4X3::IfcFace> >& vec_faces, shared_ptr<ItemShapeData> item_data, ShellType st);

	/// Returns null if the surface is not curved, not supported or not valid
	/// \param boundary: points on this surface. Some programs write the curve of a swept surface relative to its position, others don't. The points are used to find out
	/// \param isNotUsable: if given, it is set to true if the surface is not supported or not valid. It is not changed if the surface is only not curved
	std::unique_ptr<SurfaceMapping> createSurfaceMapping(const shared_ptr<IFC4X3::IfcSurface>& surface, const std::vector<vec3>& boundary, bool* isNotUsable = nullptr);

	void setMessageTarget(StatusCallback* other) override;
	void clearCache();

private:
	carve::math::Matrix getPosition(const shared_ptr<IFC4X3::IfcAxis2Placement3D>& placement) const;
	void addUnlimitedSurface(const IFC4X3::IfcElementarySurface& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default) const;
	void convertCurveBoundedPlane(const IFC4X3::IfcCurveBoundedPlane& surface, shared_ptr<ItemShapeData>& item_data);
	void convertCurveBoundedSurface(IFC4X3::IfcCurveBoundedSurface& surface, shared_ptr<ItemShapeData>& item_data, double plane_span_default);
	void convertRectangularTrimmedSurface(IFC4X3::IfcRectangularTrimmedSurface& surface, shared_ptr<ItemShapeData>& item_data);
	bool convertUnboundedSurface(const shared_ptr<IFC4X3::IfcSurface>& surface, shared_ptr<ItemShapeData>& item_data);
	void convertSweptSurface(const shared_ptr<IFC4X3::IfcSweptSurface>& surface, shared_ptr<ItemShapeData>& item_data);
	void getAxis(const IFC4X3::IfcSurfaceOfRevolution& surface, vec3& location, vec3& direction) const;
	bool convertIfcFace(const IFC4X3::IfcFace& face, FaceBuilder& faceBuilder, std::vector<vec3>& loop, bool& isSurfaceNotUsable);
	std::unique_ptr<SurfaceMapping> createSweptSurfaceMapping(const IFC4X3::IfcSweptSurface& surface, const std::vector<vec3>& boundary, bool& isNotUsable);
	std::unique_ptr<SurfaceMapping> createSplineMapping(const IFC4X3::IfcBSplineSurface& surface, bool isCurvedOnly, bool& isNotUsable) const;

	shared_ptr<CurveConverter> m_surface_curve_converter;	// for the profiles of curved surfaces, with a high resolution
};
