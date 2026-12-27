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

#include <vector>
#include <QUndoCommand>
#include "viewer/SceneData.h"

class IfcPlusPlusSystem;
struct ViewerObject;

//\brief Class CmdRemoveSelectedObjects: hides the selected objects in the 3D scene. The IFC model is not changed
class CmdRemoveSelectedObjects : public QUndoCommand
{
public:
	explicit CmdRemoveSelectedObjects( IfcPlusPlusSystem* system );

	void redo() override;		// is also called when the command is added to the undo stack
	void undo() override;

private:
	IfcPlusPlusSystem*			m_system;
	std::vector<ViewerObject*>	m_objects;
	std::vector<ObjectRange>	m_hidden_children;		// child objects of m_objects that have been removed before
};
