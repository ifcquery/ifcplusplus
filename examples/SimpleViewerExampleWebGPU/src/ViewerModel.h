/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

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
#include <vector>
#include <QString>
#include <ifcpp/model/BuildingModel.h>
#include <IfcObjectDefinition.h>
#include "viewer/SceneData.h"

//\brief An IFC object and its numbers in the 3D scene
struct ViewerObject
{
	ViewerObject() = default;
	ViewerObject( const ViewerObject& ) = delete;		// the child objects have a pointer to their parent
	ViewerObject& operator=( const ViewerObject& ) = delete;

	//\brief Position in the list of the parent object
	int getRow() const { return m_parent ? static_cast<int>( this - m_parent->m_children.data() ) : 0; }

	shared_ptr<IFC4X3::IfcObjectDefinition>	m_ifc_object;			// null for the group of the objects that are not in the spatial structure
	ObjectRange								m_range;				// contains also the child objects
	ViewerObject*							m_parent = nullptr;
	std::vector<ViewerObject>				m_children;
};

//\brief A loaded IFC model with its 3D scene
struct ViewerModel
{
	//\brief Returns the object with this number in the 3D scene. The result is the parent object if it is not in the tree of objects, for example an opening
	ViewerObject* findObject( uint32_t number )
	{
		ViewerObject* object = &m_root;
		while( true )
		{
			std::vector<ViewerObject>& children = object->m_children;
			const auto it_child = std::find_if( children.begin(), children.end(), [number]( const ViewerObject& child ) { return number >= child.m_range.m_begin && number < child.m_range.m_end; } );
			if( it_child == children.end() )
			{
				return object == &m_root ? nullptr : object;
			}
			object = &*it_child;
		}
	}

	QString									m_path;
	shared_ptr<BuildingModel>				m_ifc_model;
	SceneData								m_scene;
	std::vector<int>						m_object_tags;			// for each number in the 3D scene: tag of the IFC object, or -1
	ViewerObject							m_root;					// not visible, parent of the project and of the objects that are not in the spatial structure
	size_t									m_num_entities = 0;		// number of entities in the file
};
