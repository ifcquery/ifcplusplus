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
#include <atomic>

#include <ifcpp/model/StatusCallback.h>

#include "BoxTree.h"
#include "GeometryInputData.h"
#include "GeomUtils.h"
#include "MeshRepair.h"

using namespace IFC4X3;

namespace
{
	using MeshSet3 = carve::mesh::MeshSet<3>;

	MeshSet3* copyGeometryObject(const MeshSet3& meshset) { return meshset.clone(); }

	template<typename T>
	T* copyGeometryObject(const T& object) { return new T(object); }

	bool isShared(const shared_ptr<MeshSet3>& meshset) { return meshset->is_shared || meshset.use_count() > 1; }

	template<typename T>
	bool isShared(const shared_ptr<T>& object) { return object.use_count() > 1; }

	/// \brief makeUnique: replaces an object that is also used elsewhere by a copy, so that it can be changed
	template<typename T>
	void makeUnique(shared_ptr<T>& object)
	{
		if (isShared(object))
		{
			object.reset(copyGeometryObject(*object));
		}
		else
		{
			// another thread could have released its reference just before, so make sure that all its read accesses are finished
			std::atomic_thread_fence(std::memory_order_acquire);
		}
	}

	template<typename T>
	void append(std::vector<shared_ptr<T> >& target, const std::vector<shared_ptr<T> >& source)
	{
		target.insert(target.end(), source.begin(), source.end());
	}

	void addStyleToList(std::vector<shared_ptr<StyleData> >& styles, const shared_ptr<StyleData>& newStyle)
	{
		if (newStyle && std::find(styles.begin(), styles.end(), newStyle) == styles.end())
		{
			styles.push_back(newStyle);
		}
	}

	/// \brief removeInvalidFaces: removes the faces that have points with invalid coordinates
	void removeInvalidFaces(carve::input::PolyhedronData& polyhedron, const GeomProcessingParams& params)
	{
		if (std::none_of(polyhedron.points.begin(), polyhedron.points.end(), GeomUtils::isOutOfRange))
		{
			return;
		}
		const std::vector<int> faceIndices = polyhedron.faceIndices;
		polyhedron.clearFaces();
		for (size_t ii = 0; ii < faceIndices.size(); ii += 1 + faceIndices[ii])
		{
			const int* begin = faceIndices.data() + ii + 1;
			const int* end = begin + faceIndices[ii];
			if (std::none_of(begin, end, [&](int index) { return GeomUtils::isOutOfRange(polyhedron.points[index]); }))
			{
				polyhedron.addFace(begin, end);
			}
		}
		if (params.callbackFunc)
		{
			params.callbackFunc->messageCallback("Coordinates are out of range, the faces are ignored", StatusCallback::MESSAGE_TYPE_WARNING, __FUNC__, params.ifc_entity);
		}
	}

	bool hasFaces(const shared_ptr<carve::input::PolyhedronData>& polyhedron, const GeomProcessingParams& params)
	{
		if (polyhedron)
		{
			removeInvalidFaces(*polyhedron, params);
		}
		return polyhedron && polyhedron->getFaceCount() > 0;
	}

	void extendBox(AxisAlignedBox& box, const carve::geom::aabb<3>& other)
	{
		box.extend(other.pos - other.extent);
		box.extend(other.pos + other.extent);
	}

	/// \param parentTransform: can be null
	void computeItemBox(const ItemShapeData& item, const carve::math::Matrix* parentTransform, AxisAlignedBox& box, std::unordered_set<ItemShapeData*>& setVisited)
	{
		carve::math::Matrix combined;
		const carve::math::Matrix* transform = item.m_transform ? item.m_transform.get() : parentTransform;
		if (item.m_transform && parentTransform)
		{
			combined = *parentTransform * *item.m_transform;
			transform = &combined;
		}
		const auto extend = [&box, transform](const vec3& point) { box.extend(transform ? *transform * point : point); };
		for (const shared_ptr<carve::input::VertexData>& vertexData : item.m_vertex_points)
		{
			std::for_each(vertexData->points.begin(), vertexData->points.end(), extend);
		}
		for (const shared_ptr<carve::input::PolylineSetData>& polyline : item.m_polylines)
		{
			std::for_each(polyline->points.begin(), polyline->points.end(), extend);
		}
		for (const std::vector<shared_ptr<MeshSet3> >* meshsets : { &item.m_meshsets_open, &item.m_meshsets })
		{
			for (const shared_ptr<MeshSet3>& meshset : *meshsets)
			{
				if (meshset && meshset->meshes.size() > 0)
				{
					if (transform)
					{
						for (const carve::mesh::Vertex<3>& vertex : meshset->vertex_storage)
						{
							extend(vertex.v);
						}
					}
					else
					{
						extendBox(box, meshset->getAABB());
					}
				}
			}
		}
		for (const shared_ptr<TextItemData>& text : item.m_text_literals)
		{
			const carve::math::Matrix& mat = text->m_text_position;
			extend(carve::geom::VECTOR(mat._41, mat._42, mat._43));
		}
		for (const shared_ptr<ItemShapeData>& child : item.m_child_items)
		{
			if (setVisited.insert(child.get()).second)
			{
				computeItemBox(*child, transform, box, setVisited);
			}
		}
	}
}

bool ItemShapeData::isItemShapeEmpty() const
{
	return m_vertex_points.empty() && m_polylines.empty() && m_meshsets.empty() && m_meshsets_open.empty() && m_text_literals.empty();
}

bool ItemShapeData::hasItemDataGeometricRepresentation(bool includeChildren, bool includeLinesPointsAndText) const
{
	if (m_meshsets.size() > 0 || m_meshsets_open.size() > 0)
	{
		return true;
	}
	if (includeLinesPointsAndText && !isItemShapeEmpty())
	{
		return true;
	}
	return includeChildren && std::any_of(m_child_items.begin(), m_child_items.end(), [&](const shared_ptr<ItemShapeData>& child)
	{
		return child->hasItemDataGeometricRepresentation(includeChildren, includeLinesPointsAndText);
	});
}

bool ItemShapeData::hasItemDataGeometricStyles(bool includeChildren) const
{
	if (m_styles.size() > 0)
	{
		return true;
	}
	return includeChildren && std::any_of(m_child_items.begin(), m_child_items.end(), [](const shared_ptr<ItemShapeData>& child) { return child->hasItemDataGeometricStyles(true); });
}

void ItemShapeData::addPoint(const vec3& point)
{
	if (m_vertex_points.empty())
	{
		m_vertex_points.push_back(std::make_shared<carve::input::VertexData>());
	}
	makeUnique(m_vertex_points[0]);
	m_vertex_points[0]->points.push_back(point);
}

void ItemShapeData::addStyle(const shared_ptr<StyleData>& newStyle)
{
	addStyleToList(m_styles, newStyle);
}

void ItemShapeData::addOpenPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params)
{
	if (hasFaces(poly_data, params))
	{
		m_meshsets_open.emplace_back(poly_data->createMesh(params.epsMergePoints));
	}
}

void ItemShapeData::addOpenOrClosedPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params)
{
	if (!hasFaces(poly_data, params))
	{
		return;
	}
	shared_ptr<MeshSet3> meshset(poly_data->createMesh(params.epsMergePoints));
	if (meshset->isClosed())
	{
		MeshRepair::orientClosedMeshes(*meshset);
		m_meshsets.push_back(meshset);
	}
	else
	{
		m_meshsets_open.push_back(meshset);
	}
}

bool ItemShapeData::addClosedPolyhedron(const shared_ptr<carve::input::PolyhedronData>& poly_data, const GeomProcessingParams& params)
{
	if (!hasFaces(poly_data, params))
	{
		return false;
	}
	shared_ptr<MeshSet3> meshset = MeshRepair::createClosedMeshSet(*poly_data, params.epsMergePoints);
	if (!meshset->isClosed())
	{
		m_meshsets_open.push_back(meshset);
		return false;
	}
	m_meshsets.push_back(meshset);
	return true;
}

void ItemShapeData::addItemData(const shared_ptr<ItemShapeData>& other)
{
	append(m_vertex_points, other->m_vertex_points);
	append(m_polylines, other->m_polylines);
	append(m_meshsets, other->m_meshsets);
	append(m_meshsets_open, other->m_meshsets_open);
	append(m_text_literals, other->m_text_literals);
	for (const shared_ptr<StyleData>& style : other->m_styles)
	{
		addStyle(style);
	}
}

void ItemShapeData::addGeometricChildItem(const shared_ptr<ItemShapeData>& item_data, const shared_ptr<ItemShapeData>& ptr_self)
{
	m_child_items.push_back(item_data);
	item_data->m_parentItem = ptr_self;
}

shared_ptr<ItemShapeData> ItemShapeData::createSharedCopy() const
{
	shared_ptr<ItemShapeData> copy = std::make_shared<ItemShapeData>(*this);
	copy->m_parentItem.reset();
	for (shared_ptr<ItemShapeData>& child : copy->m_child_items)
	{
		child = child->createSharedCopy();
		child->m_parentItem = copy;
	}
	return copy;
}

void ItemShapeData::applyTransformToItem(const carve::math::Matrix& mat, double eps, bool matrix_identity_checked)
{
	if (!matrix_identity_checked && GeomUtils::isMatrixIdentity(mat))
	{
		return;
	}
	if (m_transform)
	{
		m_transform = std::make_shared<const carve::math::Matrix>(mat * *m_transform);
		return;
	}

	for (shared_ptr<carve::input::VertexData>& vertexData : m_vertex_points)
	{
		makeUnique(vertexData);
		for (vec3& point : vertexData->points)
		{
			point = mat * point;
		}
	}
	for (shared_ptr<carve::input::PolylineSetData>& polyline : m_polylines)
	{
		makeUnique(polyline);
		for (vec3& point : polyline->points)
		{
			point = mat * point;
		}
	}

	// The determinant is negative if the coordinate system changes handedness (for example as result of mirroring).
	// In this case invert the meshes, otherwise their normal vectors point to the inside
	const bool invertMeshes = 0 > carve::geom::dotcross(carve::geom::VECTOR(mat._11, mat._12, mat._13), carve::geom::VECTOR(mat._21, mat._22, mat._23), carve::geom::VECTOR(mat._31, mat._32, mat._33));
	for (std::vector<shared_ptr<MeshSet3> >* meshsets : { &m_meshsets_open, &m_meshsets })
	{
		for (shared_ptr<MeshSet3>& meshset : *meshsets)
		{
			if (meshset)
			{
				makeUnique(meshset);
				meshset->transform([&mat](const vec3& point) { return mat * point; }, eps);
				if (invertMeshes)
				{
					meshset->invert();
				}
			}
		}
	}
	for (shared_ptr<TextItemData>& text : m_text_literals)
	{
		makeUnique(text);
		text->m_text_position = mat * text->m_text_position;
	}
	for (const shared_ptr<ItemShapeData>& child : m_child_items)
	{
		child->applyTransformToItem(mat, eps, true);
	}
}

void ItemShapeData::bakeTransform(double eps)
{
	for (const shared_ptr<ItemShapeData>& child : m_child_items)
	{
		child->bakeTransform(eps);
	}
	if (const shared_ptr<const carve::math::Matrix> transform = std::move(m_transform))
	{
		m_transform.reset();
		applyTransformToItem(*transform, eps, true);
	}
}

void ItemShapeData::clearItemMeshGeometry()
{
	m_transform.reset();
	m_meshsets.clear();
	m_meshsets_open.clear();
	m_text_literals.clear();
	m_styles.clear();
	m_vertex_points.clear();
	m_polylines.clear();
	for (const shared_ptr<ItemShapeData>& child : m_child_items)
	{
		child->clearItemMeshGeometry();
	}
}

void ItemShapeData::releaseIfcObjects()
{
	m_ifc_representation.reset();
	for (const shared_ptr<ItemShapeData>& child : m_child_items)
	{
		child->releaseIfcObjects();
	}
}

void ItemShapeData::getAllMeshPoints(std::vector<vec3>& points) const
{
	const size_t firstPoint = points.size();
	for (const shared_ptr<carve::input::VertexData>& vertexData : m_vertex_points)
	{
		points.insert(points.end(), vertexData->points.begin(), vertexData->points.end());
	}
	for (const shared_ptr<carve::input::PolylineSetData>& polyline : m_polylines)
	{
		points.insert(points.end(), polyline->points.begin(), polyline->points.end());
	}
	for (const std::vector<shared_ptr<MeshSet3> >* meshsets : { &m_meshsets_open, &m_meshsets })
	{
		for (const shared_ptr<MeshSet3>& meshset : *meshsets)
		{
			if (meshset)
			{
				for (const carve::mesh::Vertex<3>& vertex : meshset->vertex_storage)
				{
					points.push_back(vertex.v);
				}
			}
		}
	}
	for (const shared_ptr<ItemShapeData>& child : m_child_items)
	{
		child->getAllMeshPoints(points);
	}
	if (m_transform)
	{
		std::transform(points.begin() + firstPoint, points.end(), points.begin() + firstPoint, [this](const vec3& point) { return *m_transform * point; });
	}
}

/// \brief computeItemBoundingBox: enlarges the box, so that the item and its child items are inside
void ItemShapeData::computeItemBoundingBox(carve::geom::aabb<3>& bbox, std::unordered_set<ItemShapeData*>& setVisited) const
{
	AxisAlignedBox box;
	if (!bbox.isEmpty())
	{
		extendBox(box, bbox);
	}
	computeItemBox(*this, nullptr, box, setVisited);
	if (!box.isEmpty())
	{
		const vec3 min = carve::geom::VECTOR(box.min[0], box.min[1], box.min[2]);
		const vec3 max = carve::geom::VECTOR(box.max[0], box.max[1], box.max[2]);
		bbox = carve::geom::aabb<3>((min + max) * 0.5, (max - min) * 0.5);
	}
}

void ProductShapeData::addGeometricItem(const shared_ptr<ItemShapeData>& item, const shared_ptr<ProductShapeData>& ptr_self)
{
	m_geometric_items.push_back(item);
	item->m_product = ptr_self;
}

void ProductShapeData::addChildProduct(const shared_ptr<ProductShapeData>& add_child, const shared_ptr<ProductShapeData>& ptr_self)
{
	if (add_child == ptr_self || isContainedInParentsList(add_child))
	{
		return;
	}

	// products without parent can not be in the list yet
	const shared_ptr<ProductShapeData> parent = add_child->m_parent.lock();
	if (parent && (parent == ptr_self || std::find(m_child_products.begin(), m_child_products.end(), add_child) != m_child_products.end()))
	{
		return;
	}
	m_child_products.push_back(add_child);
	add_child->m_parent = ptr_self;
}

bool ProductShapeData::isContainedInParentsList(const shared_ptr<ProductShapeData>& product_data_check) const
{
	for (shared_ptr<ProductShapeData> parent = m_parent.lock(); parent; parent = parent->m_parent.lock())
	{
		if (parent == product_data_check)
		{
			return true;
		}
	}
	return false;
}

void ProductShapeData::addStyle(const shared_ptr<StyleData>& newStyle)
{
	addStyleToList(m_styles, newStyle);
}

void ProductShapeData::clearMeshGeometry(bool clearChildElements)
{
	m_styles.clear();
	m_object_placement.reset();
	for (const shared_ptr<ItemShapeData>& item : m_geometric_items)
	{
		item->clearItemMeshGeometry();
	}
	if (clearChildElements)
	{
		for (const shared_ptr<ProductShapeData>& child : m_child_products)
		{
			child->clearMeshGeometry(clearChildElements);
		}
	}
}

void ProductShapeData::clearAll()
{
	clearMeshGeometry(true);
	m_ifc_object_definition.reset();
	for (const shared_ptr<ProductShapeData>& child : m_child_products)
	{
		child->m_parent.reset();
	}
	m_child_products.clear();
	m_geometric_items.clear();
	m_transforms.clear();
}

void ProductShapeData::releaseIfcObjects()
{
	for (const shared_ptr<ProductShapeData>& child : m_child_products)
	{
		child->releaseIfcObjects();
	}
	for (const shared_ptr<ItemShapeData>& item : m_geometric_items)
	{
		item->releaseIfcObjects();
	}
}

bool ProductShapeData::isShapeDataEmpty(bool check_also_children) const
{
	if (m_geometric_items.size() > 0)
	{
		return false;
	}
	return !check_also_children || std::all_of(m_child_products.begin(), m_child_products.end(), [](const shared_ptr<ProductShapeData>& child) { return child->isShapeDataEmpty(true); });
}

bool ProductShapeData::hasGeometricRepresentation(bool includeChildProducts, bool includeGeometricChildItems, const std::unordered_set<uint32_t>& setIgnoreTypes, bool includeLinesPointsAndText) const
{
	if (includeChildProducts)
	{
		for (const shared_ptr<ProductShapeData>& child : m_child_products)
		{
			const shared_ptr<IfcObjectDefinition> objectDefinition = child->m_ifc_object_definition.lock();
			if (objectDefinition && setIgnoreTypes.find(objectDefinition->classID()) != setIgnoreTypes.end())
			{
				continue;
			}
			if (child->hasGeometricRepresentation(includeChildProducts, includeGeometricChildItems, setIgnoreTypes, includeLinesPointsAndText))
			{
				return true;
			}
		}
	}
	return std::any_of(m_geometric_items.begin(), m_geometric_items.end(), [&](const shared_ptr<ItemShapeData>& item)
	{
		return item->hasItemDataGeometricRepresentation(includeGeometricChildItems, includeLinesPointsAndText);
	});
}

carve::math::Matrix ProductShapeData::getTransform() const
{
	carve::math::Matrix matrix;
	for (const shared_ptr<TransformData>& transform : m_transforms)
	{
		matrix = transform->m_matrix * matrix;
	}
	return matrix;
}

carve::math::Matrix ProductShapeData::getRelativeTransform(const shared_ptr<ProductShapeData>& other) const
{
	if (!other)
	{
		return getTransform();
	}

	// the last transforms are the outermost ones, skip those that are the same at both products
	size_t numTransforms = m_transforms.size();
	size_t numTransformsOther = other->m_transforms.size();
	while (numTransforms > 0 && numTransformsOther > 0)
	{
		const shared_ptr<TransformData>& transform = m_transforms[numTransforms - 1];
		const shared_ptr<TransformData>& transformOther = other->m_transforms[numTransformsOther - 1];
		if (transform != transformOther && (transform->m_placement_tag < 0 || transform->m_placement_tag != transformOther->m_placement_tag))
		{
			break;
		}
		--numTransforms;
		--numTransformsOther;
	}

	carve::math::Matrix matrix;
	for (size_t ii = 0; ii < numTransforms; ++ii)
	{
		matrix = m_transforms[ii]->m_matrix * matrix;
	}
	if (numTransformsOther > 0)
	{
		carve::math::Matrix matrixOther;
		for (size_t ii = 0; ii < numTransformsOther; ++ii)
		{
			matrixOther = other->m_transforms[ii]->m_matrix * matrixOther;
		}
		carve::math::Matrix inverseOther;
		if (!GeomUtils::computeInverse(matrixOther, inverseOther))
		{
			throw BuildingException("placement can not be inverted", __FUNCTION__);
		}
		matrix = inverseOther * matrix;
	}
	return matrix;
}

void ProductShapeData::applyTransformToProduct(const carve::math::Matrix& matrix, double eps, bool matrix_identity_checked, bool applyToChildren)
{
	if (!matrix_identity_checked && GeomUtils::isMatrixIdentity(matrix))
	{
		return;
	}
	for (const shared_ptr<ItemShapeData>& item : m_geometric_items)
	{
		item->applyTransformToItem(matrix, eps, true);
	}
	if (applyToChildren)
	{
		for (const shared_ptr<ProductShapeData>& child : m_child_products)
		{
			child->applyTransformToProduct(matrix, eps, true, applyToChildren);
		}
	}
}

void ProductShapeData::applyTransformToItem(const shared_ptr<TransformData>& transform, double eps, bool matrix_identity_checked)
{
	if (transform)
	{
		applyTransformToProduct(transform->m_matrix, eps, matrix_identity_checked, false);
	}
}

void ProductShapeData::getAllMeshPoints(std::vector<vec3>& points, bool includeChildren, bool globalCoords) const
{
	const size_t firstPoint = points.size();
	for (const shared_ptr<ItemShapeData>& item : m_geometric_items)
	{
		item->getAllMeshPoints(points);
	}
	if (globalCoords && points.size() > firstPoint)
	{
		const carve::math::Matrix transform = getTransform();
		for (size_t ii = firstPoint; ii < points.size(); ++ii)
		{
			points[ii] = transform * points[ii];
		}
	}
	if (includeChildren)
	{
		for (const shared_ptr<ProductShapeData>& child : m_child_products)
		{
			child->getAllMeshPoints(points, includeChildren, globalCoords);
		}
	}
}

carve::geom::aabb<3> computeBoundingBox(const shared_ptr<ProductShapeData>& productData, bool includeChildren, bool applyTransformToGlobalCoordinates)
{
	if (!productData)
	{
		return carve::geom::aabb<3>();
	}
	std::vector<vec3> points;
	productData->getAllMeshPoints(points, includeChildren, applyTransformToGlobalCoordinates);
	return carve::geom::aabb<3>(points.begin(), points.end());
}
