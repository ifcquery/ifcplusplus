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

#include <algorithm>
#include <cmath>
#include <sstream>
#include <QHeaderView>
#include <QSignalBlocker>

#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/model/AttributeObject.h>
#include <ifcpp/reader/ReaderUtil.h>
#include <IfcCartesianPoint.h>
#include <IfcDirection.h>
#include <IfcIdentifier.h>
#include <IfcLabel.h>
#include <IfcObject.h>
#include <IfcPositiveLengthMeasure.h>
#include <IfcPropertyEnumeratedValue.h>
#include <IfcPropertyListValue.h>
#include <IfcPropertySet.h>
#include <IfcPropertySingleValue.h>
#include <IfcRelDefinesByProperties.h>
#include "IfcPlusPlusSystem.h"
#include "EntityAttributeWidget.h"

using namespace IFC4X3;

namespace
{
	QString getNumberText( double number )
	{
		return QString::number( number, 'g', 15 );
	}

	QString getCoordinatesText( const double( &coordinates )[3] )
	{
		QStringList numbers;
		for( const double coordinate : coordinates )
		{
			if( !std::isnan( coordinate ) )
			{
				numbers.append( getNumberText( coordinate ) );
			}
		}
		return "(" + numbers.join( ", " ) + ")";
	}

	QString getClassName( const BuildingObject& value )
	{
		// lists and numbers without IFC type
		if( dynamic_cast<const AttributeObjectVector*>( &value ) )
		{
			return "List";
		}
		if( dynamic_cast<const IntegerAttribute*>( &value ) )
		{
			return "Integer";
		}
		if( dynamic_cast<const RealAttribute*>( &value ) )
		{
			return "Real";
		}
		return EntityFactory::getStringForClassID( value.classID() );
	}

	//\brief Text for all types of values except entities and lists
	QString getValueText( const BuildingObject& value )
	{
		std::stringstream stream;
		value.getStepParameter( stream, false, 15 );
		const std::string step_text = stream.str();
		if( step_text.size() >= 2 && step_text.front() == '\'' )
		{
			std::string text;
			decodeStepString( std::string_view( step_text ).substr( 1, step_text.size() - 2 ), text );
			return QString::fromStdString( text );
		}

		const QString text = QString::fromStdString( step_text );
		if( text.size() >= 3 && text.startsWith( '.' ) && text.endsWith( '.' ) )
		{
			const QString name = text.mid( 1, text.size() - 2 );
			return name == "T" ? "True" : name == "F" ? "False" : name == "U" ? "Unknown" : name;
		}
		bool is_number = false;
		const double number = text.toDouble( &is_number );
		return is_number ? getNumberText( number ) : text;
	}

	QString getListText( const std::vector<shared_ptr<IfcValue> >& values )
	{
		QStringList texts;
		for( const shared_ptr<IfcValue>& value : values )
		{
			texts.append( value ? getValueText( *value ) : "-" );
		}
		return texts.join( ", " );
	}

	//\brief Item for an attribute of an entity, an element of a list, or a property
	class ValueItem : public QTreeWidgetItem
	{
	public:
		ValueItem( const QString& name, const shared_ptr<BuildingObject>& value ) : m_value( value )
		{
			setText( 0, name );
			if( !value )
			{
				setText( 1, "-" );
				return;
			}

			const QString class_name = getClassName( *value );
			setToolTip( 1, class_name );
			if( const AttributeObjectVector* list = dynamic_cast<const AttributeObjectVector*>( value.get() ) )
			{
				if( list->m_vec.empty() )
				{
					setText( 1, "[-]" );
				}
				else
				{
					const shared_ptr<BuildingObject>& first_element = list->m_vec[0];
					setExpandable( ( first_element ? getClassName( *first_element ) : QString() ) + "[" + QString::number( list->m_vec.size() ) + "]" );
				}
			}
			else if( const IfcCartesianPoint* point = dynamic_cast<const IfcCartesianPoint*>( value.get() ) )
			{
				setText( 1, getCoordinatesText( point->m_Coordinates ) );
			}
			else if( const IfcDirection* direction = dynamic_cast<const IfcDirection*>( value.get() ) )
			{
				setText( 1, getCoordinatesText( direction->m_DirectionRatios ) );
			}
			else if( dynamic_cast<const BuildingEntity*>( value.get() ) )
			{
				setExpandable( class_name );
			}
			else
			{
				setText( 1, getValueText( *value ) );
			}
		}

		//\brief The value can be null
		const shared_ptr<BuildingObject>& getValue() const { return m_value; }

		void createChildItems()
		{
			QList<QTreeWidgetItem*> items;
			if( const AttributeObjectVector* list = dynamic_cast<const AttributeObjectVector*>( m_value.get() ) )
			{
				for( size_t ii = 0; ii < list->m_vec.size(); ++ii )
				{
					items.append( new ValueItem( "[" + QString::number( ii ) + "]", list->m_vec[ii] ) );
				}
			}
			else if( const BuildingEntity* entity = dynamic_cast<const BuildingEntity*>( m_value.get() ) )
			{
				std::vector<std::pair<std::string, shared_ptr<BuildingObject> > > attributes;
				entity->getAttributes( attributes );
				const size_t num_attributes = attributes.size();
				entity->getAttributesInverse( attributes );
				for( size_t ii = 0; ii < attributes.size(); ++ii )
				{
					ValueItem* item = new ValueItem( QString::fromStdString( attributes[ii].first ), attributes[ii].second );
					if( ii >= num_attributes )
					{
						item->setForeground( 0, Qt::gray );
					}
					if( item->isValueEditable() )
					{
						item->setFlags( item->flags() | Qt::ItemIsEditable );
					}
					items.append( item );
				}
			}
			addChildren( items );
		}

		/*\brief Changes the value of the attribute in the model
		  \return false if the text is not valid for this type of attribute. The value is not changed in this case
		*/
		bool setValue( const QString& text )
		{
			if( IfcLabel* label = dynamic_cast<IfcLabel*>( m_value.get() ) )
			{
				label->m_value = text.toStdString();
				return true;
			}
			if( IfcIdentifier* identifier = dynamic_cast<IfcIdentifier*>( m_value.get() ) )
			{
				identifier->m_value = text.toStdString();
				return true;
			}
			if( IfcPositiveLengthMeasure* length = dynamic_cast<IfcPositiveLengthMeasure*>( m_value.get() ) )
			{
				const double number = text.toDouble();		// 0 if the text is not a number
				if( number > 0.0 && std::isfinite( number ) )
				{
					length->m_value = number;
					return true;
				}
			}
			return false;
		}

	private:
		void setExpandable( const QString& class_name )
		{
			setText( 1, class_name );
			setForeground( 1, Qt::blue );
			setChildIndicatorPolicy( QTreeWidgetItem::ShowIndicator );
		}

		bool isValueEditable() const
		{
			return dynamic_cast<const IfcLabel*>( m_value.get() ) || dynamic_cast<const IfcIdentifier*>( m_value.get() ) || dynamic_cast<const IfcPositiveLengthMeasure*>( m_value.get() );
		}

		const shared_ptr<BuildingObject> m_value;
	};

	QTreeWidgetItem* createPropertyItem( const shared_ptr<IfcProperty>& property )
	{
		const QString name = property->m_Name ? QString::fromStdString( property->m_Name->m_value ) : QString();
		QTreeWidgetItem* item = nullptr;
		if( const IfcPropertySingleValue* single_value = dynamic_cast<const IfcPropertySingleValue*>( property.get() ) )
		{
			item = new ValueItem( name, single_value->m_NominalValue );
		}
		else if( const IfcPropertyListValue* list_value = dynamic_cast<const IfcPropertyListValue*>( property.get() ) )
		{
			item = new QTreeWidgetItem( QStringList{ name, getListText( list_value->m_ListValues ) } );
		}
		else if( const IfcPropertyEnumeratedValue* enumerated_value = dynamic_cast<const IfcPropertyEnumeratedValue*>( property.get() ) )
		{
			item = new QTreeWidgetItem( QStringList{ name, getListText( enumerated_value->m_EnumerationValues ) } );
		}
		else
		{
			item = new ValueItem( name, property );
		}
		item->setForeground( 0, Qt::darkGray );
		return item;
	}

	QTreeWidgetItem* createPropertySetItem( const IfcPropertySet& property_set )
	{
		QTreeWidgetItem* item = new QTreeWidgetItem( QStringList{ property_set.m_Name ? QString::fromStdString( property_set.m_Name->m_value ) : "PropertySet" } );
		item->setForeground( 0, Qt::darkGray );
		for( const shared_ptr<IfcProperty>& property : property_set.m_HasProperties )
		{
			if( property )
			{
				item->addChild( createPropertyItem( property ) );
			}
		}
		return item;
	}
}

EntityAttributeWidget::EntityAttributeWidget( IfcPlusPlusSystem* system, QWidget* parent ) : QTreeWidget( parent ), m_system( system )
{
	setHeaderLabels( { "Name", "Value/Type(blue)" } );
	header()->setFixedHeight( 22 );
	setColumnWidth( 0, 100 );
	setColumnWidth( 1, 100 );
	setIndentation( 6 );
	setUniformRowHeights( true );

	connect( this, &QTreeWidget::itemExpanded, this, &EntityAttributeWidget::slotItemExpanded );
	connect( this, &QTreeWidget::itemChanged, this, &EntityAttributeWidget::slotItemChanged );
	connect( m_system, &IfcPlusPlusSystem::signalSelectionChanged, this, &EntityAttributeWidget::slotObjectsSelected );
}

void EntityAttributeWidget::slotObjectsSelected()
{
	clear();
	const std::vector<ViewerObject*>& objects = m_system->getSelectedObjects();
	if( objects.empty() || !objects.back()->m_ifc_object )
	{
		return;
	}

	const shared_ptr<IfcObjectDefinition>& ifc_object = objects.back()->m_ifc_object;
	ValueItem* root_item = new ValueItem( EntityFactory::getStringForClassID( ifc_object->classID() ), ifc_object );
	root_item->setText( 1, "" );
	root_item->createChildItems();
	addTopLevelItem( root_item );
	root_item->setExpanded( true );

	if( const IfcObject* object = dynamic_cast<const IfcObject*>( ifc_object.get() ) )
	{
		for( const weak_ptr<IfcRelDefinesByProperties>& weak_relation : object->m_IsDefinedBy_inverse )
		{
			const shared_ptr<IfcRelDefinesByProperties> relation = weak_relation.lock();
			if( const shared_ptr<IfcPropertySet> property_set = relation ? dynamic_pointer_cast<IfcPropertySet>( relation->m_RelatingPropertyDefinition ) : nullptr )
			{
				QTreeWidgetItem* item = createPropertySetItem( *property_set );
				addTopLevelItem( item );
				item->setExpanded( true );
			}
		}
	}
	resizeColumnToContents( 1 );
}

void EntityAttributeWidget::slotItemExpanded( QTreeWidgetItem* item )
{
	ValueItem* value_item = dynamic_cast<ValueItem*>( item );
	if( value_item && value_item->childCount() == 0 )
	{
		value_item->createChildItems();
	}
}

bool EntityAttributeWidget::edit( const QModelIndex& index, EditTrigger trigger, QEvent* event )
{
	return index.column() == 1 && QTreeWidget::edit( index, trigger, event );	// the names can't be changed
}

void EntityAttributeWidget::slotItemChanged( QTreeWidgetItem* item, int column )
{
	ValueItem* value_item = dynamic_cast<ValueItem*>( item );
	if( !value_item || column != 1 )
	{
		return;
	}
	const bool is_changed = value_item->setValue( item->text( 1 ) );
	{
		const QSignalBlocker block( this );
		item->setText( 1, getValueText( *value_item->getValue() ) );	// shows the previous value if the new one is not valid
	}
	if( is_changed )
	{
		emit signalValueChanged();
	}
}
