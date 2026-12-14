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

#include <QBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QPainter>
#include <QSpinBox>
#include "IfcPlusPlusSystem.h"
#include "viewer/ViewController.h"
#include "SettingsWidget.h"

SettingsWidget::SettingsWidget( IfcPlusPlusSystem* system, QWidget* parent )
	: QWidget( parent ), m_settings( QSettings::UserScope, "IfcPlusPlus" )
{
	setObjectName( "SettingsWidget" );
	ViewController* view_controller = system->getViewController();
	const shared_ptr<GeometrySettings> geom_settings = system->getGeometrySettings();

	m_check_auto_hide = createCheckBox( "Auto hide file open widget after file is loaded", "AutoHideFileWidget", true, []( bool ) {} );

	QCheckBox* check_light = createCheckBox( "Light on/off", "SunLight", view_controller->isSunLightOn(), [view_controller]( bool on ) { view_controller->setSunLightOn( on ); } );
	QCheckBox* check_cull_front = createCheckBox( "Cull front faces", "cullFrontFaces", false, [view_controller]( bool cull ) { view_controller->setCullFrontFaces( cull ); } );
	QCheckBox* check_cull_back = createCheckBox( "Cull back faces", "cullBackFaces", true, [view_controller]( bool cull ) { view_controller->setCullBackFaces( cull ); } );
	QCheckBox* check_curves = createCheckBox( "Show curve representations", "ShowCurveRepresentations", true, [view_controller]( bool show ) { view_controller->setShowCurveRepresentation( show ); } );

	QSpinBox* spinbox_circle_vertices = new QSpinBox();
	spinbox_circle_vertices->setRange( 6, 48 );
	spinbox_circle_vertices->setMinimumSize( 70, 28 );
	spinbox_circle_vertices->setValue( m_settings.value( "NumVerticesPerCircle", geom_settings->getNumVerticesPerCircle() ).toInt() );
	geom_settings->setNumVerticesPerCircle( spinbox_circle_vertices->value() );
	connect( spinbox_circle_vertices, &QSpinBox::valueChanged, this, [this, geom_settings]( int num_vertices )
	{
		m_settings.setValue( "NumVerticesPerCircle", num_vertices );
		geom_settings->setNumVerticesPerCircle( num_vertices );
	} );
	QCheckBox* check_ignore_radius = createCheckBox( "Ignore profile radius", "IgnoreProfileRadius", geom_settings->isIgnoreProfileRadius(), [geom_settings]( bool ignore ) { geom_settings->setIgnoreProfileRadius( ignore ); } );

	// layout
	QVBoxLayout* layout = new QVBoxLayout( this );
	layout->setContentsMargins( 4, 4, 4, 4 );
	const auto addGroup = [layout]( const QString& title, const std::vector<QWidget*>& widgets )
	{
		QHBoxLayout* group_layout = new QHBoxLayout();
		for( QWidget* widget : widgets )
		{
			group_layout->addWidget( widget );
		}
		group_layout->addStretch( 1 );
		layout->addWidget( new QLabel( "<b>" + title + "</b>" ) );
		layout->addLayout( group_layout );
		layout->addSpacing( 15 );
	};
	addGroup( "Application settings:", { m_check_auto_hide } );
	addGroup( "Visualization settings:", { check_light, check_cull_front, check_cull_back, check_curves } );
	addGroup( "Model settings that require a re-load:", { spinbox_circle_vertices, new QLabel( "Number of vertices per circle" ), check_ignore_radius } );
}

//\brief Creates a check box for a value that is saved in the settings
//\param[in] apply Is called with the saved value now, and each time the value is changed
QCheckBox* SettingsWidget::createCheckBox( const QString& text, const QString& settings_key, bool default_value, const std::function<void( bool )>& apply )
{
	QCheckBox* check_box = new QCheckBox( text );
	check_box->setChecked( m_settings.value( settings_key, default_value ).toBool() );
	apply( check_box->isChecked() );
	connect( check_box, &QCheckBox::toggled, this, [this, settings_key, apply]( bool checked )
	{
		m_settings.setValue( settings_key, checked );
		apply( checked );
	} );
	return check_box;
}

bool SettingsWidget::isAutoHideFileWidget() const
{
	return m_check_auto_hide->isChecked();
}

void SettingsWidget::paintEvent( QPaintEvent* event )
{
	QColor background_color = palette().light().color();
	background_color.setAlpha( 100 );
	QPainter( this ).fillRect( rect(), background_color );
	QWidget::paintEvent( event );
}
