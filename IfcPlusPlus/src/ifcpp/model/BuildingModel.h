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
#include <vector>
#include "BasicTypes.h"
#include "StatusCallback.h"

class BuildingObject;
class BuildingEntity;
class UnitConverter;
namespace IFC4X3
{
	class IfcProject;
	class IfcGeometricRepresentationContext;
}

class IFCQUERY_EXPORT BuildingModel : public StatusCallback
{
public:
	BuildingModel();
	~BuildingModel() override;

	enum SchemaVersionEnum { IFC_VERSION_UNDEFINED, IFC_VERSION_UNKNOWN, IFC2X, IFC2X2, IFC2X3, IFC2X4, IFC4, IFC4X1, IFC4X3 };

	/*! \brief Method getMapIfcEntities. Returns all entities with their tag as key. After loading a file, the entities have the same order as in the file. */
	BuildingModelMapType<int, shared_ptr<BuildingEntity> >& getMapIfcEntities() { return m_map_entities; }

	/*! \brief Method setMapIfcEntities. Removes everything from the model, then takes over all entities from map. */
	void setMapIfcEntities(BuildingModelMapType<int, shared_ptr<BuildingEntity> > map);
	void setMapIfcEntities(const std::unordered_map<int, shared_ptr<BuildingEntity> >& map);

	/*! \brief Method insertEntity. If the entity does not have a tag yet, it gets an unused one.
	  \return false if there is already another entity with the same tag, and if overwrite_existing is false */
	bool insertEntity(shared_ptr<BuildingEntity> e, bool overwrite_existing = false, bool warn_on_existing_entities = true);

	/*! \brief Method insertEntities. Moves many entities into the model. The first value of each element is the tag of the entity.
	  If there is already an entity with the same tag, the new one is not inserted, and remains in the list. */
	void insertEntities(std::vector<std::pair<int, shared_ptr<BuildingEntity> > >& entities);

	/*! \brief Method removeEntity. Removes the entity from the model, and from the attributes of other entities, if these attributes have a corresponding inverse attribute. */
	void removeEntity(shared_ptr<BuildingEntity> e);
	void removeEntity(int tag);

	/*! \brief Method removeUnreferencedEntities. Removes entities that are not used by any other entity. Entities that have a meaning without being referenced, for example products, relationships or styled items, are not removed.
	  The inverse attributes of the remaining entities are set again. */
	void removeUnreferencedEntities();

	/*! \brief Method getLowestUnusedEntityTagSlow. Return the lowest tag that is not in the model. Look for gaps in existing map */
	int getLowestUnusedEntityTagSlow();

	/*! \brief Method getNextUnusedEntityTagFast. Return a tag that is not in the model. Do not look for gaps in existing map. */
	int getNextUnusedEntityTagFast();
	shared_ptr<IFC4X3::IfcProject> getIfcProject();
	shared_ptr<IFC4X3::IfcGeometricRepresentationContext> getIfcGeometricRepresentationContext3D();
	shared_ptr<UnitConverter>& getUnitConverter() { return m_unit_converter; }

	/*! \brief Method getIfcSchemaVersion. Returns the IFC version of the loaded file */
	SchemaVersionEnum& getIfcSchemaVersionEnumOfLoadedFile() { return m_ifc_schema_version_loaded_file; }
	void setIfcSchemaVersionEnumOfLoadedFile(SchemaVersionEnum schema) { m_ifc_schema_version_loaded_file = schema; }
	std::string getIfcSchemaVersionOfLoadedFile();

	/*! \brief Method getIfcSchemaVersionCurrent. Returns the IFC version after loading. It is the newest implemented IFC version. IFC version of the loaded file may be older */
	SchemaVersionEnum& getIfcSchemaVersionEnumCurrent() { return m_ifc_schema_version_current; }
	void setIfcSchemaVersionEnumCurrent(SchemaVersionEnum schema) { m_ifc_schema_version_current = schema; }
	std::string getIfcSchemaVersionCurrent();

	/*! \brief Method getFileSchemaName. Returns the name of the current IFC version, as it is written in the header of STEP files */
	std::string getFileSchemaName();

	/*! \brief Method getFileHeader. Returns the header section in STEP format, from HEADER to ENDSEC */
	const std::string& getFileHeader() { return m_file_header; }
	const std::string& getFileDescription() { return m_IFC_FILE_DESCRIPTION; }
	const std::string& getFileName() { return m_IFC_FILE_NAME; }

	void setFileHeader(const std::string& header);
	void setFileDescription(const std::string& description);
	void setFileName(const std::string& name);
	void setIfcProject(shared_ptr<IFC4X3::IfcProject> project);
	void setUnitConverter(shared_ptr<UnitConverter>& uc);
	void setIfcGeometricRepresentationContext3D(shared_ptr<IFC4X3::IfcGeometricRepresentationContext>& context);

	/*! \brief Method resolveInverseAttributes. Sets the inverse attributes of all entities. It can be called again after entities have been changed. */
	void resolveInverseAttributes();
	void unsetInverseAttributes();

	/*! \brief Method clearIfcModel. Removes everything from the model, for example before another file is loaded. */
	void clearIfcModel();

	/*! \brief Method initIfcModel. Removes everything from the model, then creates a default project with units, site and building. */
	void initIfcModel();

	/*! \brief Method initCopyIfcModel. Removes everything from the model, then inserts the project of another model with its units and representation contexts, for example to add
	  some of the products of the other model. The entities are not copied, they belong to both models. */
	void initCopyIfcModel(const shared_ptr<BuildingModel>& other);
	void resetIfcModel();

	/*! \brief Method updateCache. Finds the project and the geometric representation context, and sets the units of the project. */
	void updateCache();
	void clearCache();
	void initFileHeader(const std::string& fileName, const std::string& generatingApplication);

	/*! \brief Method collectDependentEntities. Adds entity to target_map, and all entities that are directly or indirectly used as its attributes. */
	static void collectDependentEntities(shared_ptr<BuildingObject> entity, std::unordered_map<BuildingObject*, shared_ptr<BuildingObject> >& target_map, bool resolveInverseAttributes);

	/*! \brief Method cancelLoading. Cancels loading a file or creating geometry, can be called from another thread. */
	void cancelLoading()
	{
		m_cancelLoading = true;
	}
	bool isLoadingCancelled()
	{
		return m_cancelLoading;
	}
	void resetLoadingCancelled()
	{
		m_cancelLoading = false;
	}

private:
	void removeAllEntities();

	BuildingModelMapType<int, shared_ptr<BuildingEntity> >	m_map_entities;
	int														m_max_entity_id = 0;
	shared_ptr<IFC4X3::IfcProject>							m_ifc_project;
	shared_ptr<IFC4X3::IfcGeometricRepresentationContext>	m_geom_context_3d;
	shared_ptr<UnitConverter>							m_unit_converter;
	std::string											m_file_header;
	std::string											m_IFC_FILE_DESCRIPTION;
	std::string											m_IFC_FILE_NAME;
	SchemaVersionEnum									m_ifc_schema_version_loaded_file = IFC_VERSION_UNDEFINED;
	SchemaVersionEnum									m_ifc_schema_version_current = IFC4X3;
	std::atomic<bool>									m_cancelLoading{ false };
};
