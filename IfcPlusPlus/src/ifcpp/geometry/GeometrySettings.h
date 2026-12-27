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
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/BuildingObject.h>
#include <ifcpp/IFC4X3/EntityFactory.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

#define EPS_M16 1e-16
#define EPS_M14 1e-14
#define EPS_M12 1e-12
#define EPS_M9 1e-9
#define EPS_M8 1e-8
#define EPS_M7 1e-7
#define EPS_M6 1e-6
#define EPS_M5 1e-5
#define EPS_M4 1e-4
#define EPS_RANDOM_FACTOR 1.51634527
#define EPS_DEFAULT (EPS_RANDOM_FACTOR*EPS_M8)
#define HALF_SPACE_BOX_SIZE 100

class StatusCallback;

//\brief Central class to hold settings that influence geometry processing.
class GeometrySettings
{
public:
	GeometrySettings() = default;
	GeometrySettings(const GeometrySettings& other) = default;
	GeometrySettings(const shared_ptr<GeometrySettings>& other) : GeometrySettings(*other) {}

	// Number of discretization points per circle
	int getNumVerticesPerCircleWithRadius(double radius) const
	{
		if (m_num_vertices_per_circle_given_radius)
		{
			return m_num_vertices_per_circle_given_radius(radius);
		}
		double factor = radius > 0.5 ? 1.5 : 1.0;
		if (radius > 0.9)
		{
			// The distance between the arc and its lines is constant: 1 cm with 14 vertices per circle. The maximum is only reached with a radius of more than 2 km
			factor = (std::min)(1.6 * std::sqrt(radius), 75.0);
		}
		return static_cast<int>(m_num_vertices_per_circle * factor);
	}
	int getNumVerticesPerCircle() const { return m_num_vertices_per_circle; }
	void setNumVerticesPerCircle(int num) { m_num_vertices_per_circle = num; }
	void resetNumVerticesPerCircle() { m_num_vertices_per_circle = NUM_VERTICES_PER_CIRCLE_DEFAULT; }

	// Function that returns the number of points per circle. It is called from several threads at the same time
	void setNumVerticesPerCircleGivenRadius(std::function<int(double)> f) { m_num_vertices_per_circle_given_radius = f; }

	// Minimum number of discretization points per arc
	int getMinNumVerticesPerArc() const { return m_min_num_vertices_per_arc; }
	void resetMinNumVerticesPerArc() { m_min_num_vertices_per_arc = MIN_NUM_VERTICES_PER_ARC_DEFAULT; }
	void setMinNumVerticesPerArc(int num) { m_min_num_vertices_per_arc = num; }

	int getNumVerticesPerControlPoint() const { return m_num_vertices_per_control_point; }
	void setNumVerticesPerControlPoint(int num) { m_num_vertices_per_control_point = num; }
	void resetNumVerticesPerControlPoint() { m_num_vertices_per_control_point = NUM_VERTICES_PER_CONTROL_POINT_DEFAULT; }

	void setHandleLayerAssignments(bool handle) { m_handle_layer_assignments = handle; }
	bool handleLayerAssignments() const { return m_handle_layer_assignments; }

	void setHandleStyledItems(bool handle) { m_handle_styled_items = handle; }
	bool handleStyledItems() const { return m_handle_styled_items; }

	bool isShowTextLiterals() const { return m_show_text_literals; }
	void setShowTextLiterals(bool show) { m_show_text_literals = show; }
	bool isIgnoreProfileRadius() const { return m_ignore_profile_radius; }
	void setIgnoreProfileRadius(bool ignore_radius) { m_ignore_profile_radius = ignore_radius; }

	/**\brief If true, the position of an IfcMappedItem is stored in ItemShapeData::m_transform, and its geometry is not changed. All mapped items with the same source use the same mesh sets then,
	which needs much less memory. It is only possible in programs that use ItemShapeData::m_transform */
	void setKeepMappedItemTransforms(bool keep) { m_keep_mapped_item_transforms = keep; }
	bool isKeepMappedItemTransforms() const { return m_keep_mapped_item_transforms; }

	/**\brief Points with a distance lower than this value are merged [m] */
	void setEpsilonMergePoints(double eps) { m_epsilonMergePoints = eps; }
	double getEpsilonMergePoints() const { return m_epsilonMergePoints; }

	bool skipRenderObject(uint32_t classID) const
	{
		if (m_excludeIfcTypes.find(classID) != m_excludeIfcTypes.end())
		{
			return true;
		}
		return m_renderOnlyIfcTypes.size() > 0 && m_renderOnlyIfcTypes.find(classID) == m_renderOnlyIfcTypes.end();
	}

	// Class ids of types that will not be converted, for example IFCOPENINGELEMENT. Openings are subtracted from the elements anyway, their own geometry is only necessary to show it separately
	std::unordered_set<uint32_t> m_excludeIfcTypes;
	std::unordered_set<uint32_t> m_renderOnlyIfcTypes;	// if set, only these types will be converted

protected:
	static constexpr int NUM_VERTICES_PER_CIRCLE_DEFAULT = 14;
	static constexpr int MIN_NUM_VERTICES_PER_ARC_DEFAULT = 5;
	static constexpr int NUM_VERTICES_PER_CONTROL_POINT_DEFAULT = 1;

	int	m_num_vertices_per_circle = NUM_VERTICES_PER_CIRCLE_DEFAULT;
	int m_min_num_vertices_per_arc = MIN_NUM_VERTICES_PER_ARC_DEFAULT;
	int m_num_vertices_per_control_point = NUM_VERTICES_PER_CONTROL_POINT_DEFAULT;
	bool m_show_text_literals = false;
	bool m_ignore_profile_radius = false;
	bool m_handle_styled_items = true;
	bool m_handle_layer_assignments = true;
	bool m_keep_mapped_item_transforms = false;
	double m_epsilonMergePoints = EPS_DEFAULT;
	std::function<int(double)> m_num_vertices_per_circle_given_radius;
};

//\brief Settings for the conversion of one entity, and the receiver of messages
struct GeomProcessingParams
{
	GeomProcessingParams(const shared_ptr<GeometrySettings>& settings, BuildingEntity* entity = nullptr, StatusCallback* callback = nullptr)
		: generalSettings(settings), ifc_entity(entity), callbackFunc(callback), epsMergePoints(settings->getEpsilonMergePoints())
	{
	}

	shared_ptr<GeometrySettings> generalSettings;
	BuildingEntity* ifc_entity = nullptr;
	StatusCallback* callbackFunc = nullptr;
	double epsMergePoints = EPS_DEFAULT;
};
