#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/geometry/GeometryInputData.h>
#include <ifcpp/geometry/MeshOps.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/reader/ReaderSTEP.h>
#include <IfcFeatureElementSubtraction.h>
#include <IfcGloballyUniqueId.h>
#include <IfcLabel.h>
#include <IfcObjectDefinition.h>
#include <IfcProduct.h>
#include <IfcProject.h>
#include <IfcRelAggregates.h>
#include <IfcRelContainedInSpatialStructure.h>
#include <IfcSpatialElement.h>
#include <IfcText.h>

using namespace IFC4X3;

// Deeper levels of the tree are ignored, because a file with errors can contain an endless chain of objects
constexpr size_t MAX_TREE_LEVELS = 200;

// Item in the tree structure of the model: project - site - building - storey - elements
struct MyIfcTreeItem
{
	std::string m_name;
	std::string m_description;
	std::string m_entity_guid;
	std::string m_ifc_class_name;
	std::vector<shared_ptr<MyIfcTreeItem> > m_children;
};

// Writes messages and the progress to the console. Log file etc. can be implemented here
void showMessage(const shared_ptr<StatusCallback::Message>& m)
{
	if (m->m_message_type == StatusCallback::MESSAGE_TYPE_PROGRESS_VALUE)
	{
		std::cout << '\r' << m->m_progress_type << ": " << int(m->m_progress_value * 100) << "%   " << std::flush;
	}
	else if (!m->m_message_text.empty())
	{
		const char* type = m->m_message_type == StatusCallback::MESSAGE_TYPE_ERROR ? "Error: " : "";
		std::cout << '\r' << type << m->m_message_text << std::endl;
	}
}

shared_ptr<MyIfcTreeItem> resolveTreeItems(const shared_ptr<IfcObjectDefinition>& obj_def, size_t level, std::unordered_set<int>& set_visited)
{
	if (!obj_def || level > MAX_TREE_LEVELS || !set_visited.insert(obj_def->m_tag).second)
	{
		return nullptr;
	}

	shared_ptr<MyIfcTreeItem> item = std::make_shared<MyIfcTreeItem>();
	item->m_ifc_class_name = EntityFactory::getStringForClassID(obj_def->classID());

	// access some attributes of IfcObjectDefinition
	if (obj_def->m_GlobalId)
	{
		item->m_entity_guid = obj_def->m_GlobalId->m_value;
	}
	if (obj_def->m_Name)
	{
		item->m_name = obj_def->m_Name->m_value;
	}
	if (obj_def->m_Description)
	{
		item->m_description = obj_def->m_Description->m_value;
	}

	const auto addChild = [&](const shared_ptr<IfcObjectDefinition>& child)
	{
		if (shared_ptr<MyIfcTreeItem> child_tree_item = resolveTreeItems(child, level + 1, set_visited))
		{
			item->m_children.push_back(child_tree_item);
		}
	};

	// child elements can be related to the current IfcObjectDefinition either by IfcRelAggregates, or IfcRelContainedInSpatialStructure, see IFC doc.
	// Use inverse attributes to navigate to the child elements:
	for (const weak_ptr<IfcRelAggregates>& rel : obj_def->m_IsDecomposedBy_inverse)
	{
		if (shared_ptr<IfcRelAggregates> rel_aggregates = rel.lock())
		{
			for (const shared_ptr<IfcObjectDefinition>& child : rel_aggregates->m_RelatedObjects)
			{
				addChild(child);
			}
		}
	}

	if (shared_ptr<IfcSpatialElement> spatial_element = dynamic_pointer_cast<IfcSpatialElement>(obj_def))
	{
		for (const weak_ptr<IfcRelContainedInSpatialStructure>& rel : spatial_element->m_ContainsElements_inverse)
		{
			if (shared_ptr<IfcRelContainedInSpatialStructure> rel_contained = rel.lock())
			{
				for (const shared_ptr<IfcProduct>& child : rel_contained->m_RelatedElements)
				{
					addChild(child);
				}
			}
		}
	}
	return item;
}

void printTreeItem(const MyIfcTreeItem& item, size_t level)
{
	std::cout << std::string(2 * level, ' ') << item.m_ifc_class_name << " '" << item.m_name << "' " << item.m_entity_guid << '\n';
	for (const shared_ptr<MyIfcTreeItem>& child : item.m_children)
	{
		printTreeItem(*child, level + 1);
	}
}

// Triangles in global coordinates, each point has three coordinates, and each triangle three point indices
struct TriangleMesh
{
	std::vector<double> m_coordinates;
	std::vector<uint32_t> m_triangles;
};

void addMeshSet(const carve::mesh::MeshSet<3>& meshset, const carve::math::Matrix& transform, TriangleMesh& target)
{
	const uint32_t firstIndex = static_cast<uint32_t>(target.m_coordinates.size() / 3);
	for (const carve::mesh::Vertex<3>& vertex : meshset.vertex_storage)
	{
		const vec3 point = transform * vertex.v;
		target.m_coordinates.insert(target.m_coordinates.end(), { point.x, point.y, point.z });
	}

	// Faces are polygons with three or more corners. They can be used directly:
	// for (const carve::mesh::Mesh<3>* mesh : meshset.meshes)
	// {
	// 	for (const carve::mesh::Face<3>* face : mesh->faces)
	// 	{
	// 		const carve::mesh::Edge<3>* edge = face->edge;
	// 		for (size_t ii = 0; ii < face->n_edges; ++ii, edge = edge->next)
	// 		{
	// 			const vec3 point = transform * edge->vert->v;
	// 		}
	// 	}
	// }

	// or converted to triangles:
	std::vector<uint32_t> triangles;
	MeshOps::triangulateMeshSet(meshset, triangles);
	for (uint32_t index : triangles)
	{
		target.m_triangles.push_back(firstIndex + index);
	}
}

void resolveGeometricItems(const ItemShapeData& geometricItem, const carve::math::Matrix& transform, TriangleMesh& target)
{
	for (const auto& meshset : geometricItem.m_meshsets)
	{
		// closed meshes
		addMeshSet(*meshset, transform, target);
	}
	for (const auto& meshset : geometricItem.m_meshsets_open)
	{
		// open meshes, for example surfaces
		addMeshSet(*meshset, transform, target);
	}

	// geometric items can have child items too
	for (const shared_ptr<ItemShapeData>& childItem : geometricItem.m_child_items)
	{
		resolveGeometricItems(*childItem, transform, target);
	}
}

void printShapeData(const ProductShapeData& shapeData)
{
	const carve::math::Matrix transform = shapeData.getTransform();
	TriangleMesh mesh;
	for (const shared_ptr<ItemShapeData>& geometricItem : shapeData.getGeometricItems())
	{
		resolveGeometricItems(*geometricItem, transform, mesh);
	}

	const shared_ptr<IfcObjectDefinition> object = shapeData.m_ifc_object_definition.lock();
	if (object && !mesh.m_triangles.empty())
	{
		std::cout << EntityFactory::getStringForClassID(object->classID()) << " #" << object->m_tag << ": " << mesh.m_coordinates.size() / 3 << " points, " << mesh.m_triangles.size() / 3 << " triangles\n";
	}
}

int main(int argc, char** argv)
{
	const std::string filePath = argc > 1 ? argv[1] : "example.ifc";

	// 1: create an IFC model and a reader for IFC files in STEP format, and load the model:
	shared_ptr<BuildingModel> ifc_model = std::make_shared<BuildingModel>();
	ReaderSTEP step_reader;
	step_reader.setMessageCallBack(showMessage);
	step_reader.loadModelFromFile(filePath, ifc_model);
	std::cout << "\nNumber of entities: " << ifc_model->getMapIfcEntities().size() << std::endl;
	if (ifc_model->getMapIfcEntities().empty())
	{
		return 1;
	}

	// 2: convert IFC geometry representations to meshes
	shared_ptr<GeometrySettings> geom_settings = std::make_shared<GeometrySettings>();
	geom_settings->setNumVerticesPerCircle(14);		// 14 is the default value
	GeometryConverter geometry_converter(ifc_model, geom_settings);
	geometry_converter.setMessageCallBack(showMessage);
	geometry_converter.convertGeometry();
	std::cout << std::endl;

	// 3: getShapeInputData returns a flat map of all objects with their geometry, the key is the GlobalId of the object.
	// The objects are also connected with their parent and child elements (ProductShapeData::getChildElements)
	for (const auto& [guid, shapeData] : geometry_converter.getShapeInputData())
	{
		// openings have geometry too, but they are already subtracted from the walls, slabs etc.
		if (!dynamic_pointer_cast<IfcFeatureElementSubtraction>(shapeData->m_ifc_object_definition.lock()))
		{
			printShapeData(*shapeData);
		}
	}

	// 4: traverse the tree structure of the model, starting at the root object (IfcProject)
	const shared_ptr<IfcProject> ifc_project = ifc_model->getIfcProject();
	std::unordered_set<int> set_visited;
	if (const shared_ptr<MyIfcTreeItem> root_item = resolveTreeItems(ifc_project, 0, set_visited))
	{
		printTreeItem(*root_item, 0);
	}
	return 0;
}
