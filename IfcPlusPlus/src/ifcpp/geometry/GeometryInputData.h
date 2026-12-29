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

#include <string>
#include <unordered_set>
#include <vector>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/BuildingException.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "IncludeCarveHeaders.h"

class ProductShapeData;

class TextItemData
{
public:
	std::string m_text;
	carve::math::Matrix m_text_position;
};

/**
*\brief Class TransformData: holds a matrix of a coordinate system and a pointer to the corresponding IFC placement entity
*/
class TransformData
{
public:
	TransformData() {}
	TransformData(const carve::math::Matrix& matrix, const weak_ptr<BuildingEntity>& placement_entity, int placement_id) : m_matrix(matrix), m_placement_entity(placement_entity), m_placement_tag(placement_id) {}

	carve::math::Matrix			m_matrix;
	weak_ptr<BuildingEntity>	m_placement_entity;
	int							m_placement_tag = -1;
};

/// Position of a texture at the corner of a triangle. The width and the height of the image are 1, and (0, 0) is its lower left corner
struct TextureCorner
{
	uint32_t m_vertex;		// index in MeshSet::vertex_storage
	float m_u;
	float m_v;
};

class StyleData
{
public:
	enum GeometryTypeEnum { GEOM_TYPE_UNDEFINED, GEOM_TYPE_TEXT, GEOM_TYPE_CURVE, GEOM_TYPE_SURFACE, GEOM_TYPE_VOLUME, GEOM_TYPE_ANY };
	StyleData(int step_style_id) : m_step_style_id(step_style_id)
	{
	}
	vec4 m_color_ambient;
	vec4 m_color_diffuse;
	vec4 m_color_specular;
	int m_step_style_id;
	double m_shininess = 10.0;
	double m_transparency = 0.0;   // 0 = opaque, 1 = fully transparent
	double m_specular_exponent = 0.0;
	double m_specular_roughness = 0.0;
	shared_ptr<IFC4X3::IfcReflectanceMethodEnum> m_reflectance_method;	// for example METAL or GLASS. Null if the style is no IfcSurfaceStyleRendering
	shared_ptr<IFC4X3::IfcTextStyle> m_text_style;
	shared_ptr<IFC4X3::IfcBlobTexture> m_texture;							// null if there is no image of the surface colour, see StylesConverter::getImageFile
	shared_ptr<const std::vector<TextureCorner> > m_texture_corners;		// three for each triangle of the mesh set, see MeshOps::getTextureCoordinates. Only the style of a face set with texture coordinates has them
	GeometryTypeEnum m_apply_to_geometry_type = GEOM_TYPE_UNDEFINED;
};

/**
*\brief Class ItemShapeData: geometry of a representation, with one child item for each of its representation items.
* Geometry objects (mesh sets, polylines, points, texts) can be used by several items, for example if several products have the same representation. Therefore they must not be changed in place:
* use applyTransformToItem, or replace the pointer in this item by a changed copy.
*/
class IFCQUERY_EXPORT ItemShapeData
{
public:
	weak_ptr<ProductShapeData>					m_product;		// IFC product to which the item belongs
	weak_ptr<ItemShapeData>						m_parentItem;	// in case the current item is a child item of another item
	std::vector<shared_ptr<ItemShapeData> >		m_child_items;
	weak_ptr<IFC4X3::IfcRepresentation>			m_ifc_representation;

	std::vector<shared_ptr<carve::input::PolylineSetData> > m_polylines;
	std::vector<shared_ptr<carve::mesh::MeshSet<3> > >		m_meshsets;			// closed mesh sets
	std::vector<shared_ptr<carve::mesh::MeshSet<3> > >		m_meshsets_open;
	std::vector<shared_ptr<TextItemData> >					m_text_literals;
	std::vector<shared_ptr<carve::input::VertexData> >		m_vertex_points;
	std::vector<shared_ptr<StyleData> >						m_styles;

	/// Position of the geometry and the child items of this item in the coordinate system of the parent item, or of the product. Null if it is the same coordinate system.
	/// Only used with GeometrySettings::setKeepMappedItemTransforms. It is a rotation, a translation and a scale that is the same in all directions, without mirroring
	shared_ptr<const carve::math::Matrix>					m_transform;

	const std::vector<shared_ptr<StyleData> >& getStyles() const { return m_styles; }
	const std::vector<shared_ptr<carve::input::VertexData> >& getVertexPoints() const { return m_vertex_points; }

	/// true if the item itself has no geometry. Child items are not checked
	bool isItemShapeEmpty() const;
	bool hasItemDataGeometricRepresentation(bool includeChildren, bool includeLinesPointsAndText) const;
	bool hasItemDataGeometricStyles(bool includeChildren) const;

	void addPoint(const vec3& point);
	void addStyle(const shared_ptr<StyleData>& newStyle);

	/// Adds a mesh set that is not expected to be closed
	void addOpenPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params);

	/// Adds a mesh set to the closed or to the open mesh sets, depending on its edges
	void addOpenOrClosedPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params);

	/// Adds a mesh set that should be closed. If it has open edges, it is repaired if possible. Returns false if it is still open, then it is added to the open mesh sets
	bool addClosedPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params);

	/// Adds the geometry and the styles of the other item, without its child items
	void addItemData(const shared_ptr<ItemShapeData>& other);
	void addGeometricChildItem(const shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& ptr_self);

	/// Creates a copy of the item and its child items, that uses the same geometry objects
	shared_ptr<ItemShapeData> createSharedCopy() const;

	/// Transforms the geometry of the item and its child items. Geometry objects that are also used elsewhere are copied before. If the item has an own m_transform, only this is changed
	void applyTransformToItem(const carve::math::Matrix& mat, double eps, bool matrix_identity_checked);

	/// Applies m_transform of the item and its child items to their geometry. Afterwards, everything has the coordinate system of the parent item
	void bakeTransform(double eps);

	void clearItemMeshGeometry();
	void releaseIfcObjects();

	void getAllMeshPoints(std::vector<vec3>& points) const;
	void computeItemBoundingBox(carve::geom::aabb<3>& bbox, std::unordered_set<ItemShapeData*>& setVisited) const;
};

/**
*\brief Class ProductShapeData: holds input data of one IFC element, its representations, and the gometric items of that representation.
* Typical hierarchy of IFC geometric shapes, stored by ProductShapeData:
*        ...
*          |-> ProductShapeData [1...n]                 logical element like IfcBuildingStorey
*                   |-> ProductShapeData [1...n]              physical element like IfcWall
*                           |-> ItemShapeData [1...n]               representation
*                                     |-> ItemShapeData [1...n]          geometric item
*/
class IFCQUERY_EXPORT ProductShapeData
{
protected:
	std::vector<shared_ptr<ItemShapeData> >		m_geometric_items;		// Items of geometric representations
	std::vector<shared_ptr<ProductShapeData> >	m_child_products;	// IfcElementAssembly for example can have child products
	std::vector<shared_ptr<StyleData> >			m_styles;			// styles can be attached to Products, as well as to geometric items

public:
	std::string										m_entity_guid;
	bool											m_added_to_spatial_structure = false;
	weak_ptr<IFC4X3::IfcObjectDefinition>			m_ifc_object_definition;
	weak_ptr<IFC4X3::IfcObjectPlacement>			m_object_placement;

	weak_ptr<ProductShapeData>						m_parent;
	std::vector<shared_ptr<TransformData> >			m_transforms;	// own placement first, then the placements it is relative to. The objects are shared with other products

	ProductShapeData() {}
	ProductShapeData(const std::string& entity_guid) : m_entity_guid(entity_guid) {}

	const std::vector<shared_ptr<ProductShapeData> >& getChildElements() const { return m_child_products; }
	const std::vector<shared_ptr<ItemShapeData> >& getGeometricItems() const { return m_geometric_items; }
	const std::vector<shared_ptr<StyleData> >& getStyles() const { return m_styles; }

	void addGeometricItem(const shared_ptr<ItemShapeData>& item, const shared_ptr<ProductShapeData>& ptr_self);
	void addGeometricChildItem(const shared_ptr<ItemShapeData>& item_data, const shared_ptr<ProductShapeData>& ptr_self) { addGeometricItem(item_data, ptr_self); }
	void addChildProduct(const shared_ptr<ProductShapeData>& add_child, const shared_ptr<ProductShapeData>& ptr_self);
	bool isContainedInParentsList(const shared_ptr<ProductShapeData>& product_data_check) const;
	void addStyle(const shared_ptr<StyleData>& newStyle);

	void clearGeometricChildItems() { m_geometric_items.clear(); }
	void clearStyleData() { m_styles.clear(); }
	void clearMeshGeometry(bool clearChildElements);
	void clearAll();
	void releaseIfcObjects();

	bool isShapeDataEmpty(bool check_also_children) const;
	bool hasGeometricRepresentation(bool includeChildProducts, bool includeGeometricChildItems, const std::unordered_set<uint32_t>& setIgnoreTypes, bool includeLinesPointsAndText) const;

	/**
	* \brief method getTransform: Computes the transformation matrix, that puts the geometry of this product into global coordinates
	* All transformation matrices of all parent coordinate systems are multiplied.
	*/
	carve::math::Matrix getTransform() const;

	/**
	* \brief method getRelativeTransform: Computes the transformation matrix from the coordinate system of this product to the coordinate system of the other product.
	* Placements that are the same at both products are not used, to avoid unnecessary multiplications and numerical inaccuracies
	*/
	carve::math::Matrix getRelativeTransform(const shared_ptr<ProductShapeData>& other) const;

	void applyTransformToProduct(const carve::math::Matrix& matrix, double eps, bool matrix_identity_checked, bool applyToChildren);
	void applyTransformToItem(const shared_ptr<TransformData>& transform, double eps, bool matrix_identity_checked);
	void getAllMeshPoints(std::vector<vec3>& points, bool includeChildren, bool globalCoords) const;
};

IFCQUERY_EXPORT carve::geom::aabb<3> computeBoundingBox(const shared_ptr<ProductShapeData>& productData, bool includeChildren, bool applyTransformToGlobalCoordinates);
