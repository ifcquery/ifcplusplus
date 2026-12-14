/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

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
#include <osg/Switch>
#include <ifcpp/model/BuildingModel.h>
#include <IfcObjectDefinition.h>

//\brief An IFC object and its node in the 3D scene
struct ViewerObject
{
	ViewerObject() = default;
	ViewerObject( const ViewerObject& ) = delete;		// the child objects have a pointer to their parent
	ViewerObject& operator=( const ViewerObject& ) = delete;

	//\brief Position in the list of the parent object
	int getRow() const { return m_parent ? static_cast<int>( this - m_parent->m_children.data() ) : 0; }

	shared_ptr<IFC4X3::IfcObjectDefinition>	m_ifc_object;			// null for the group of the objects that are not in the spatial structure
	osg::ref_ptr<osg::Switch>				m_node;					// contains also the nodes of the child objects
	ViewerObject*							m_parent = nullptr;
	std::vector<ViewerObject>				m_children;
};

//\brief A loaded IFC model with its 3D scene
struct ViewerModel
{
	shared_ptr<BuildingModel>				m_ifc_model;
	osg::ref_ptr<osg::Switch>				m_node;					// 3D scene with all objects
	ViewerObject							m_root;					// not visible, parent of the project and of the objects that are not in the spatial structure
	size_t									m_num_entities = 0;		// number of entities in the file
};
