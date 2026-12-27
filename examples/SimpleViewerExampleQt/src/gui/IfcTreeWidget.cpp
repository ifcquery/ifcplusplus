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
#include <unordered_set>
#include <QAbstractItemModel>
#include <QHeaderView>
#include <QScopedValueRollback>
#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/IFC4X3/Entities.h>
#include "IfcPlusPlusSystem.h"
#include "IfcTreeWidget.h"

using namespace IFC4X3;

//\brief Gives access to the objects of class ViewerModel. The texts are only created for items that are visible.
//  The child items of an object are only added when it is expanded the first time
class IfcTreeModel : public QAbstractItemModel
{
public:
	using QAbstractItemModel::QAbstractItemModel;

	enum Column { LABEL, OBJECT_ID, CLASS_NAME, NUM_COLUMNS };

	//\param[in] models The roots of the models are the top level items
	void setModels( std::vector<const ViewerModel*> models )
	{
		beginResetModel();
		m_models = std::move( models );
		m_fetched_objects.clear();
		endResetModel();
	}

	//\brief Adds the items of the parent objects, so that the object has an item
	void fetchParents( const ViewerObject* object )
	{
		std::vector<const ViewerObject*> parents;
		for( const ViewerObject* parent = object ? object->m_parent : nullptr; parent; parent = parent->m_parent )
		{
			parents.push_back( parent );
		}
		for( auto it = parents.rbegin(); it != parents.rend(); ++it )
		{
			const QModelIndex index = getIndex( *it );
			if( canFetchMore( index ) )
			{
				fetchMore( index );
			}
		}
	}

	static ViewerObject* getObject( const QModelIndex& index ) { return static_cast<ViewerObject*>( index.internalPointer() ); }

	QModelIndex getIndex( const ViewerObject* object, int column = 0 ) const
	{
		if( !object )
		{
			return QModelIndex();
		}
		if( object->m_parent )
		{
			return createIndex( object->getRow(), column, object );
		}
		const auto it_model = std::find_if( m_models.begin(), m_models.end(), [object]( const ViewerModel* model ) { return &model->m_root == object; } );
		return it_model != m_models.end() ? createIndex( static_cast<int>( it_model - m_models.begin() ), column, object ) : QModelIndex();
	}

	QModelIndex index( int row, int column, const QModelIndex& parent = QModelIndex() ) const override
	{
		if( !hasIndex( row, column, parent ) )
		{
			return QModelIndex();
		}
		return getIndex( parent.isValid() ? &getObject( parent )->m_children[row] : &m_models[row]->m_root, column );
	}

	QModelIndex parent( const QModelIndex& index ) const override
	{
		return index.isValid() ? getIndex( getObject( index )->m_parent ) : QModelIndex();
	}

	int rowCount( const QModelIndex& parent = QModelIndex() ) const override
	{
		if( parent.column() > 0 )
		{
			return 0;
		}
		if( !parent.isValid() )
		{
			return static_cast<int>( m_models.size() );
		}
		const ViewerObject* object = getObject( parent );
		return m_fetched_objects.count( object ) ? static_cast<int>( object->m_children.size() ) : 0;
	}

	bool hasChildren( const QModelIndex& parent = QModelIndex() ) const override
	{
		if( parent.column() > 0 )
		{
			return false;
		}
		return parent.isValid() ? !getObject( parent )->m_children.empty() : !m_models.empty();
	}

	bool canFetchMore( const QModelIndex& parent ) const override
	{
		return parent.isValid() && parent.column() == 0 && !getObject( parent )->m_children.empty() && !m_fetched_objects.count( getObject( parent ) );
	}

	void fetchMore( const QModelIndex& parent ) override
	{
		if( !canFetchMore( parent ) )
		{
			return;
		}
		const ViewerObject* object = getObject( parent );
		beginInsertRows( parent, 0, static_cast<int>( object->m_children.size() ) - 1 );
		m_fetched_objects.insert( object );
		endInsertRows();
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
		const ViewerObject* object = getObject( index );
		const shared_ptr<IfcObjectDefinition>& ifc_object = object->m_ifc_object;
		if( !ifc_object )
		{
			if( index.column() != LABEL )
			{
				return QVariant();
			}
			return object->m_parent ? QString( "OutsideSpatialStructure" ) : QString::fromStdString( m_models[index.row()]->m_file_name );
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
	std::vector<const ViewerModel*>			m_models;
	std::unordered_set<const ViewerObject*>	m_fetched_objects;		// objects whose child items exist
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
	std::vector<const ViewerModel*> models;
	for( const std::unique_ptr<ViewerModel>& model : m_system->getModels() )
	{
		models.push_back( model.get() );
	}
	m_tree_model->setModels( std::move( models ) );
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
		m_tree_model->fetchParents( object );		// for example if the object has been selected in the 3D view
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
