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

#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include <ifcpp/model/UnitConverter.h>
#include <ifcpp/model/WeakPtrVector.h>
#include "GeometryInputData.h"

class CurveConverter;
class FaceConverter;
class ParallelProgress;
class PlacementConverter;
class PointConverter;
class MeshSetCache;
class ProfileCache;
class SolidModelConverter;
class SplineConverter;
class StylesConverter;
class Sweeper;
struct AxisAlignedBox;

namespace IFC4X3
{
	class IfcElement;
	class IfcFeatureElementSubtraction;
	class IfcGeometricRepresentationItem;
	class IfcMappedItem;
	class IfcPresentationLayerAssignment;
	class IfcProduct;
	class IfcProductRepresentation;
	class IfcRepresentationItem;
	class IfcTextLiteral;
	class IfcTopologicalRepresentationItem;
}

/*\brief Class RepresentationConverter: converts IfcRepresentation and all types of representation items. It owns the converters for the different types of geometry.
  Functions that convert something can be called from several threads at the same time.
*/
class IFCQUERY_EXPORT RepresentationConverter : public StatusCallback
{
public:
	RepresentationConverter( const shared_ptr<GeometrySettings>& geom_settings, const shared_ptr<UnitConverter>& unit_converter );
	~RepresentationConverter() override;

	const shared_ptr<GeometrySettings>&		getGeomSettings() const { return m_geom_settings; }
	const shared_ptr<UnitConverter>&		getUnitConverter() const { return m_unit_converter; }
	const shared_ptr<StylesConverter>&		getStylesConverter() const { return m_styles_converter; }
	const shared_ptr<PointConverter>&		getPointConverter() const { return m_point_converter; }
	const shared_ptr<SplineConverter>&		getSplineConverter() const { return m_spline_converter; }
	const shared_ptr<Sweeper>&				getSweeper() const { return m_sweeper; }
	const shared_ptr<PlacementConverter>&	getPlacementConverter() const { return m_placement_converter; }
	const shared_ptr<CurveConverter>&		getCurveConverter() const { return m_curve_converter; }
	const shared_ptr<ProfileCache>&			getProfileCache() const { return m_profile_cache; }
	const shared_ptr<FaceConverter>&		getFaceConverter() const { return m_face_converter; }
	const shared_ptr<SolidModelConverter>&	getSolidConverter() const { return m_solid_converter; }
	const shared_ptr<MeshSetCache>&			getMeshSetCache() const { return m_meshset_cache; }

	void setUnitConverter( const shared_ptr<UnitConverter>& unit_converter );

	/// Returns false for clearance volumes, and for a simplified shape if there is also an exact one
	static bool isPartOfShape( const IFC4X3::IfcRepresentation& representation, const IFC4X3::IfcProductRepresentation& product_representation );

	/// Adds a child item to representation_data for each item of the representation that has a geometry
	void convertIfcRepresentation( const shared_ptr<IFC4X3::IfcRepresentation>& representation, const shared_ptr<ItemShapeData>& representation_data );

	void convertIfcGeometricRepresentationItem( const shared_ptr<IFC4X3::IfcGeometricRepresentationItem>& geom_item, shared_ptr<ItemShapeData>& item_data );
	void convertTopologicalRepresentationItem( const shared_ptr<IFC4X3::IfcTopologicalRepresentationItem>& topological_item, shared_ptr<ItemShapeData>& item_data );

	/// Subtracts the openings of the element, and the openings of all elements it is a part of. Openings that are filled by the element, or by an assembly with the element, are not subtracted
	void subtractOpenings( const shared_ptr<IFC4X3::IfcElement>& element, const shared_ptr<ProductShapeData>& product_shape );

	/// Finds all items that are needed more than once to convert the products and their openings. Returns the number of these items
	size_t findSharedItems( const std::vector<shared_ptr<IFC4X3::IfcProduct> >& products );

	/// Converts the items found by findSharedItems. From then on these items are not converted again: all products use the same geometry objects. The conversion of the products has to
	/// be complete before clearCache is called
	void convertSharedItems( ParallelProgress& progress );
	void clearCache();

	/// Receives also the messages of all other converters. If there are several messages with the same text for the same entity, only the first one is passed on
	void messageCallback( shared_ptr<Message> message ) override;
	using StatusCallback::messageCallback;

private:
	struct SharedItem
	{
		shared_ptr<IFC4X3::IfcRepresentationItem>	m_item;
		shared_ptr<ItemShapeData>					m_item_data;			// null if the item has no geometry
		std::atomic<size_t>							m_num_uses{ 0 };		// Number of times the item is still needed. Then m_item_data is released
	};
	using RepresentationPath = std::vector<const IFC4X3::IfcRepresentation*>;	// the current representation, and the representations where it is used as mapped representation

	void convertRepresentation( const shared_ptr<IFC4X3::IfcRepresentation>& representation, const shared_ptr<ItemShapeData>& representation_data, RepresentationPath path );
	shared_ptr<ItemShapeData> getItemData( const shared_ptr<IFC4X3::IfcRepresentationItem>& representation_item, const RepresentationPath& path );
	shared_ptr<ItemShapeData> convertItem( const shared_ptr<IFC4X3::IfcRepresentationItem>& item, const RepresentationPath& path );
	void convertIfcMappedItem( const shared_ptr<IFC4X3::IfcMappedItem>& mapped_item, const shared_ptr<ItemShapeData>& item_data, const RepresentationPath& path );
	void convertIfcTextLiteral( const IFC4X3::IfcTextLiteral& text_literal, ItemShapeData& item_data );
	void addItemStyles( const shared_ptr<IFC4X3::IfcRepresentationItem>& item, ItemShapeData& item_data );
	void addLayerStyles( const WeakPtrVector<IFC4X3::IfcPresentationLayerAssignment>& layer_assignments, const IFC4X3::IfcRepresentationItem* item, ItemShapeData& item_data );
	void addOpeningMeshes( const shared_ptr<IFC4X3::IfcFeatureElementSubtraction>& opening, const shared_ptr<ProductShapeData>& product_shape, const AxisAlignedBox& product_box, std::vector<shared_ptr<carve::mesh::MeshSet<3> > >& meshes,
		std::vector<shared_ptr<carve::mesh::MeshSet<3> > >& excluded_meshes );

	shared_ptr<GeometrySettings>		m_geom_settings;
	shared_ptr<UnitConverter>			m_unit_converter;
	shared_ptr<StylesConverter>			m_styles_converter;
	shared_ptr<PointConverter>			m_point_converter;
	shared_ptr<SplineConverter>			m_spline_converter;
	shared_ptr<Sweeper>					m_sweeper;
	shared_ptr<PlacementConverter>		m_placement_converter;
	shared_ptr<CurveConverter>			m_curve_converter;
	shared_ptr<ProfileCache>			m_profile_cache;
	shared_ptr<FaceConverter>			m_face_converter;
	shared_ptr<SolidModelConverter>		m_solid_converter;
	shared_ptr<MeshSetCache>			m_meshset_cache;

	std::unordered_map<const IFC4X3::IfcRepresentationItem*, SharedItem>	m_shared_items;
	std::vector<std::vector<SharedItem*> >									m_shared_item_levels;	// Items of a level can depend on items of lower levels
	std::unordered_set<const IFC4X3::IfcMappedItem*>						m_skipped_items;		// Mapped items that would create too many items

	std::unordered_set<std::string>		m_entity_messages;		// tag of the entity and text
	std::mutex							m_mutex_messages;
};
