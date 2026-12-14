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

#include <QTreeWidget>

class IfcPlusPlusSystem;

/*\brief Class EntityAttributeWidget: shows the attributes and properties of the object that has been selected last.
  Items with a blue type name are lists or references to other entities. They can be expanded, their child items are created at that time.
*/
class EntityAttributeWidget : public QTreeWidget
{
	Q_OBJECT

public:
	explicit EntityAttributeWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );

signals:
	//\brief The user has changed a value
	void signalValueChanged();

protected:
	bool edit( const QModelIndex& index, EditTrigger trigger, QEvent* event ) override;

private:
	void slotObjectsSelected();
	void slotItemExpanded( QTreeWidgetItem* item );
	void slotItemChanged( QTreeWidgetItem* item, int column );

	IfcPlusPlusSystem* m_system;
};
