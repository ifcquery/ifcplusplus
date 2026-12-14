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

#include <QTreeView>

class IfcPlusPlusSystem;
class IfcTreeModel;
struct ViewerObject;

//\brief Class IfcTreeWidget: shows the objects of the model as tree: project - site - building - storey - elements
class IfcTreeWidget : public QTreeView
{
	Q_OBJECT

public:
	explicit IfcTreeWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );
	~IfcTreeWidget() override;

signals:
	void signalZoomToObject( const ViewerObject* object );

protected:
	void selectionChanged( const QItemSelection& selected, const QItemSelection& deselected ) override;

private:
	void slotModelChanged();
	void slotObjectsSelected();

	IfcPlusPlusSystem*	m_system;
	IfcTreeModel*		m_tree_model;
	bool				m_is_updating = false;
};
