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

#include <memory>
#include <vector>
#include <QObject>
#include <QUndoStack>
#include <ifcpp/geometry/GeometrySettings.h>
#include "ViewerModel.h"

class ViewController;

/*\brief Class IfcPlusPlusSystem: holds the loaded models, the selected objects, and the actions that can be undone.
  The widgets don't know each other, they only change the data of this class and react to its signals.
*/
class IfcPlusPlusSystem : public QObject
{
	Q_OBJECT

public:
	IfcPlusPlusSystem();
	~IfcPlusPlusSystem() override;

	ViewController* getViewController() { return m_view_controller.get(); }
	QUndoStack* getUndoStack() { return &m_undo_stack; }

	//\brief Settings for the next model that is loaded
	const shared_ptr<GeometrySettings>& getGeometrySettings() const { return m_geom_settings; }

	//\brief The loaded models, in the order in which they have been loaded
	const std::vector<std::unique_ptr<ViewerModel> >& getModels() const { return m_models; }
	void addModel( std::unique_ptr<ViewerModel> model );

	//\brief Removes all models
	std::vector<std::unique_ptr<ViewerModel> > takeModels();

	//\brief The object that has been selected last is at the end of the list
	const std::vector<ViewerObject*>& getSelectedObjects() const { return m_selected_objects; }
	void setSelectedObjects( const std::vector<ViewerObject*>& objects );

signals:
	void signalModelChanged();
	void signalSelectionChanged();

private:
	std::unique_ptr<ViewController>		m_view_controller;
	shared_ptr<GeometrySettings>		m_geom_settings;
	std::vector<std::unique_ptr<ViewerModel> >	m_models;
	std::vector<ViewerObject*>			m_selected_objects;
	QUndoStack							m_undo_stack;
};
