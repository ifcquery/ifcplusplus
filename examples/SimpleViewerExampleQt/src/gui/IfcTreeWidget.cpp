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
#include <QAbstractItemModel>
#include <QHeaderView>
#include <QScopedValueRollback>
#include <ifcpp/IFC4X3/EntityFactory.h>
#include <IfcLabel.h>
#include "IfcPlusPlusSystem.h"
#include "IfcTreeWidget.h"

using namespace IFC4X3;

//\brief Gives access to the objects of class ViewerModel. The texts are only created for items that are visible
class IfcTreeModel : public QAbstractItemModel
{
public:
	using QAbstractItemModel::QAbstractItemModel;

	enum Column { LABEL, OBJECT_ID, CLASS_NAME, NUM_COLUMNS };

	//\param[in] root Its children are the top level items. Can be null
	void setRoot( const ViewerObject* root )
	{
		beginResetModel();
		m_root = root;
		endResetModel();
	}

	static ViewerObject* getObject( const QModelIndex& index ) { return static_cast<ViewerObject*>( index.internalPointer() ); }

	QModelIndex getIndex( const ViewerObject* object, int column = 0 ) const
	{
		return object && object != m_root ? createIndex( object->getRow(), column, object ) : QModelIndex();
	}

	QModelIndex index( int row, int column, const QModelIndex& parent = QModelIndex() ) const override
	{
		return hasIndex( row, column, parent ) ? getIndex( &getParentObject( parent )->m_children[row], column ) : QModelIndex();
	}

	QModelIndex parent( const QModelIndex& index ) const override
	{
		return index.isValid() ? getIndex( getObject( index )->m_parent ) : QModelIndex();
	}

	int rowCount( const QModelIndex& parent = QModelIndex() ) const override
	{
		const ViewerObject* object = getParentObject( parent );
		return object && parent.column() <= 0 ? static_cast<int>( object->m_children.size() ) : 0;
	}

	int columnCount( const QModelIndex& = QModelIndex() ) const override { return NUM_COLUMNS; }

	QVariant headerData( int section, Qt::Orientation orientation, int role ) const override
	{
		static const char* const names[NUM_COLUMNS] = { "Label", "Object id", "Class name" };
		return role == Qt::DisplayRole && orientation == Qt::Horizontal && section < NUM_COLUMNS ? names[section] : QVariant();
	}

	QVariant data( const QModelIndex& index, int role ) const override
	{
		if( role != Qt::DisplayRole || !index.isValid() )
		{
			return QVariant();
		}
		const shared_ptr<IfcObjectDefinition>& ifc_object = getObject( index )->m_ifc_object;
		if( !ifc_object )
		{
			return index.column() == LABEL ? "OutsideSpatialStructure" : QVariant();
		}
		switch( index.column() )
		{
		case LABEL:
			return ifc_object->m_Name ? QString::fromStdString( ifc_object->m_Name->m_value ) : QString();
		case OBJECT_ID:
			return ifc_object->m_tag;
		default:
			return EntityFactory::getStringForClassID( ifc_object->classID() );
		}
	}

private:
	const ViewerObject* getParentObject( const QModelIndex& parent ) const { return parent.isValid() ? getObject( parent ) : m_root; }

	const ViewerObject* m_root = nullptr;
};

IfcTreeWidget::IfcTreeWidget( IfcPlusPlusSystem* system, QWidget* parent ) : QTreeView( parent ), m_system( system ), m_tree_model( new IfcTreeModel( this ) )
{
	setModel( m_tree_model );
	setUniformRowHeights( true );
	setSelectionMode( QAbstractItemView::ExtendedSelection );
	setIndentation( 12 );
	header()->setStretchLastSection( false );
	header()->setSectionResizeMode( IfcTreeModel::LABEL, QHeaderView::Stretch );
	header()->resizeSection( IfcTreeModel::OBJECT_ID, 60 );
	header()->resizeSection( IfcTreeModel::CLASS_NAME, 110 );

	connect( this, &QTreeView::doubleClicked, this, [this]( const QModelIndex& index ) { emit signalZoomToObject( IfcTreeModel::getObject( index ) ); } );
	connect( m_system, &IfcPlusPlusSystem::signalModelChanged, this, &IfcTreeWidget::slotModelChanged );
	connect( m_system, &IfcPlusPlusSystem::signalSelectionChanged, this, &IfcTreeWidget::slotObjectsSelected );
}

IfcTreeWidget::~IfcTreeWidget() = default;

void IfcTreeWidget::slotModelChanged()
{
	const ViewerModel* model = m_system->getModel();
	m_tree_model->setRoot( model ? &model->m_root : nullptr );
	expandToDepth( 3 );
}

//\brief The selection has been changed in this widget
void IfcTreeWidget::selectionChanged( const QItemSelection& selected, const QItemSelection& deselected )
{
	QTreeView::selectionChanged( selected, deselected );
	if( m_is_updating )
	{
		return;
	}
	std::vector<ViewerObject*> objects;
	for( const QModelIndex& index : selectionModel()->selectedRows() )
	{
		objects.push_back( IfcTreeModel::getObject( index ) );
	}
	const auto it_current = std::find( objects.begin(), objects.end(), IfcTreeModel::getObject( currentIndex() ) );
	if( it_current != objects.end() )
	{
		std::rotate( it_current, it_current + 1, objects.end() );	// last selected object
	}
	const QScopedValueRollback<bool> block( m_is_updating, true );
	m_system->setSelectedObjects( objects );
}

//\brief The selection has been changed somewhere else
void IfcTreeWidget::slotObjectsSelected()
{
	if( m_is_updating )
	{
		return;
	}
	const QScopedValueRollback<bool> block( m_is_updating, true );
	QItemSelection selection;
	for( const ViewerObject* object : m_system->getSelectedObjects() )
	{
		const QModelIndex index = m_tree_model->getIndex( object );
		selection.select( index, index );
	}
	selectionModel()->select( selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows );
	if( !selection.isEmpty() )
	{
		const QModelIndex last_index = m_tree_model->getIndex( m_system->getSelectedObjects().back() );
		selectionModel()->setCurrentIndex( last_index, QItemSelectionModel::NoUpdate );
		scrollTo( last_index );
	}
}
