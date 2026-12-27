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
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include "GeometryInputData.h"
#include "GeometrySettings.h"
#include "RepresentationConverter.h"

namespace IFC4X3
{
	class IfcObjectDefinition;
	class IfcObjectPlacement;
	class IfcRelAssignsToGroup;
	class IfcSite;
}

/*\brief Class GeometryConverter: creates the geometry for all products of a model.
  The result is a ProductShapeData object for each IfcObjectDefinition. After convertGeometry, the objects of the spatial structure are connected: project, site, building, storey, elements.
  Assemblies that are not in the spatial structure are connected with their parts, and storeys, spaces etc. that are not connected with the project are connected with their elements.
*/
class IFCQUERY_EXPORT GeometryConverter : public StatusCallback
{
public:
	GeometryConverter( const shared_ptr<BuildingModel>& ifc_model, const shared_ptr<GeometrySettings>& geom_settings );
	~GeometryConverter() override;

	const shared_ptr<BuildingModel>& getBuildingModel() const { return m_ifc_model; }
	const shared_ptr<RepresentationConverter>& getRepresentationConverter() const { return m_representation_converter; }
	const shared_ptr<GeometrySettings>& getGeomSettings() const { return m_geom_settings; }

	/// Product shapes with the GlobalId as key
	std::unordered_map<std::string, shared_ptr<ProductShapeData> >& getShapeInputData() { return m_product_shape_data; }

	/// Objects that are neither in the spatial structure of the project nor a type object, with the GlobalId as key
	std::unordered_map<std::string, shared_ptr<BuildingObject> >& getObjectsOutsideSpatialStructure() { return m_map_outside_spatial_structure; }

	void setModel( const shared_ptr<BuildingModel>& model );
	void setGeomSettings( const shared_ptr<GeometrySettings>& settings );
	void resetNumVerticesPerCircle() { m_geom_settings->resetNumVerticesPerCircle(); }
	void setCsgEps( double eps ) { m_geom_settings->setEpsilonMergePoints( eps ); }

	/// Creates the geometry of all products. Some errors in the model are corrected: GlobalIds that are missing or not unique are replaced, and buildings and sites that are not connected with
	/// the project are added to it
	void convertGeometry();

	/// Creates the geometry of product_shape->m_ifc_object_definition, and replaces existing geometry of product_shape. Can be called from several threads at the same time.
	/// Profiles and styles are stored for the next calls. If entities or settings have changed since then, call getRepresentationConverter()->clearCache() before
	void convertIfcProductShape( const shared_ptr<ProductShapeData>& product_shape );

	/// Adds the objects that are part of product_data, and the objects that are contained in it, up to 200 levels. With resolveSecondaryStructure, also nested objects, objects in systems that serve a building,
	/// and the ports of distribution elements are added, if they are not in the spatial structure yet
	void resolveProjectStructure( const shared_ptr<ProductShapeData>& product_data, bool resolveSecondaryStructure );

	/// Removes the entities of geometric representations and placements from the model: representations with all items and contexts, profiles, placements, connection geometry, and space boundaries
	/// (IfcRelSpaceBoundary). After that, the model is not suitable for writing a file with geometry
	/// \param resetRepresentationInProducts: remove also the references from products and product types, otherwise the entities still exist until the products are deleted
	/// \param clearStyles: remove styles and colors, also those of materials
	/// \param clearIfcElements: remove all entities of type IfcElement
	void clearIfcRepresentationsInModel( bool resetRepresentationInProducts, bool clearStyles, bool clearIfcElements );

	/// Deletes the geometry
	void clearInputCache();

	/// Deletes the geometry and all entities of the model
	void resetModel();

	/// Returns also true if the model has been canceled, see BuildingModel::cancelLoading
	bool isCanceled() override;

	/// If the position of a site is more than 1000 m away from the origin, convertGeometry changes it to (0,0,0)
	bool m_set_model_to_origin = false;

private:
	void collectObjects( std::vector<shared_ptr<IFC4X3::IfcObjectDefinition> >& object_definitions, std::vector<shared_ptr<IFC4X3::IfcObjectPlacement> >& object_placements );
	void setIfcSiteToOrigin( const IFC4X3::IfcSite& ifc_site );
	void fixModelHierarchy( const std::vector<shared_ptr<IFC4X3::IfcObjectDefinition> >& object_definitions, const shared_ptr<IFC4X3::IfcObjectDefinition>& project );
	void createStructure( const shared_ptr<IFC4X3::IfcObjectDefinition>& project, const std::vector<shared_ptr<IFC4X3::IfcObjectDefinition> >& objects, const std::vector<shared_ptr<ProductShapeData> >& product_shapes );
	/// Groups whose members are already in the structure
	using ResolvedGroups = std::unordered_set<const IFC4X3::IfcRelAssignsToGroup*>;

	void resolveStructure( const shared_ptr<ProductShapeData>& product_data, ResolvedGroups* resolved_groups );
	void addSecondaryStructure( const shared_ptr<ProductShapeData>& product_data, const IFC4X3::IfcObjectDefinition& object, ResolvedGroups& resolved_groups );
	void addParts( const shared_ptr<ProductShapeData>& product_data, const IFC4X3::IfcObjectDefinition& object, int level );
	bool isPartOfProduct( const IFC4X3::IfcObjectDefinition& object ) const;
	bool isInContainedAssembly( const IFC4X3::IfcObjectDefinition& object ) const;
	template<typename T>
	void addToStructure( const std::vector<shared_ptr<T> >& objects, const shared_ptr<ProductShapeData>& parent, ResolvedGroups* resolved_groups );

	shared_ptr<BuildingModel>				m_ifc_model;
	shared_ptr<GeometrySettings>			m_geom_settings;
	shared_ptr<RepresentationConverter>		m_representation_converter;

	std::unordered_map<std::string, shared_ptr<ProductShapeData> >	m_product_shape_data;
	std::unordered_map<std::string, shared_ptr<BuildingObject> >	m_map_outside_spatial_structure;
	std::atomic<bool>												m_is_canceled{ false };	// a request is valid for the complete conversion, also if the callback function returns it only once
};
