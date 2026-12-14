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

#include <QAction>
#include <QBoxLayout>
#include <QFile>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStatusBar>
#include <QToolButton>
#include "IfcPlusPlusSystem.h"
#include "cmd/CmdRemoveSelectedObjects.h"
#include "viewer/ViewerWidget.h"
#include "EntityAttributeWidget.h"
#include "IfcTreeWidget.h"
#include "MainWindow.h"
#include "OpenFileWidget.h"
#include "SettingsWidget.h"

MainWindow::MainWindow( IfcPlusPlusSystem* system, QWidget* parent )
	: QMainWindow( parent ), m_system( system ), m_settings( QSettings::UserScope, "IfcPlusPlus" )
{
	setWindowTitle( "IFC++ example application" );
	setWindowIcon( QIcon( ":img/IfcPlusPlusViewerWindowIcon.png" ) );
	QFile style_sheet( ":styles.css" );
	if( style_sheet.open( QFile::ReadOnly ) )
	{
		setStyleSheet( QString::fromUtf8( style_sheet.readAll() ) );
	}

	m_viewer_widget = new ViewerWidget( m_system );
	m_settings_widget = new SettingsWidget( m_system );
	m_open_file_widget = new OpenFileWidget( m_system );
	createViewerOverlays();

	QSplitter* main_splitter = new QSplitter( Qt::Horizontal );
	main_splitter->addWidget( m_viewer_widget );
	main_splitter->addWidget( createSideWidgets() );
	main_splitter->setStretchFactor( 0, 4 );
	main_splitter->setStretchFactor( 1, 1 );
	main_splitter->setSizes( { 400, 100 } );
	setCentralWidget( main_splitter );
	createStatusBar();
	createActions();
	connect( m_open_file_widget, &OpenFileWidget::signalFileLoaded, this, &MainWindow::slotFileLoaded );

	if( !restoreGeometry( m_settings.value( "MainWindowGeometry" ).toByteArray() ) )
	{
		setWindowState( Qt::WindowMaximized );
	}
	restoreState( m_settings.value( "mainWindowState" ).toByteArray() );
	m_viewer_widget->setFocus();
}

//\brief Tree with all objects, and the attributes of the selected object
QWidget* MainWindow::createSideWidgets()
{
	IfcTreeWidget* tree_widget = new IfcTreeWidget( m_system );
	EntityAttributeWidget* attribute_widget = new EntityAttributeWidget( m_system );
	connect( tree_widget, &IfcTreeWidget::signalZoomToObject, this, [this]( const ViewerObject* object ) { m_viewer_widget->zoomToNode( object->m_node ); } );
	connect( attribute_widget, &EntityAttributeWidget::signalValueChanged, tree_widget->viewport(), qOverload<>( &QWidget::update ) );

	QSplitter* splitter = new QSplitter( Qt::Vertical );
	splitter->addWidget( tree_widget );
	splitter->addWidget( attribute_widget );
	splitter->setSizes( { 300, 100 } );
	return splitter;
}

//\brief Widgets on top of the 3D view
void MainWindow::createViewerOverlays()
{
	m_label_about = new QLabel( "SimpleViewerExample based on IFC++, OpenSceneGraph (OSG) and Qt.<br>"
		"Source code is available on <a href=\"https://www.github.com/ifcquery/ifcplusplus\">https://www.github.com/ifcquery/ifcplusplus</a><br>"
		"For customized features like import, export to other file formats, please refer to <a href=\"https://www.ifcquery.com\">www.ifcquery.com</a><br>"
		"IFC++ can also be used in server applications without dependencies like Qt and OSG" );
	m_label_about->setTextFormat( Qt::RichText );
	m_label_about->setTextInteractionFlags( Qt::TextBrowserInteraction );
	m_label_about->setOpenExternalLinks( true );

	QToolButton* button_zoom = createToolButton( "ZoomToBounds", ":img/bounds32.png", "Zoom to boundings (Home)" );
	QToolButton* button_settings = createToolButton( "SettingsButton", ":img/settings32.png", "Settings" );
	QToolButton* button_about = createToolButton( "buttonAbout", ":img/IfcPlusPlus.png", "About" );
	connect( button_zoom, &QToolButton::clicked, m_viewer_widget, &ViewerWidget::zoomToModel );
	connect( button_settings, &QToolButton::clicked, this, [this]()
	{
		m_label_about->hide();
		m_settings_widget->setVisible( !m_settings_widget->isVisible() );
	} );
	connect( button_about, &QToolButton::clicked, this, [this]()
	{
		m_settings_widget->hide();
		m_label_about->setVisible( !m_label_about->isVisible() );
	} );

	m_button_toggle_open_file = new QPushButton();
	m_button_toggle_open_file->setFixedWidth( 30 );
	m_button_toggle_open_file->setMinimumHeight( 80 );
	m_button_toggle_open_file->setSizePolicy( QSizePolicy::Fixed, QSizePolicy::Expanding );
	connect( m_button_toggle_open_file, &QPushButton::clicked, this, [this]() { setOpenFileWidgetVisible( m_open_file_widget->isHidden() ); } );
	m_open_file_widget->setFixedHeight( 120 );

	QVBoxLayout* button_layout = new QVBoxLayout();
	button_layout->setContentsMargins( 3, 6, 13, 0 );
	button_layout->setSpacing( 10 );
	button_layout->addWidget( button_zoom );
	button_layout->addWidget( button_settings );
	button_layout->addWidget( button_about );
	button_layout->addStretch( 1 );

	QVBoxLayout* panel_layout = new QVBoxLayout();
	panel_layout->addWidget( m_settings_widget );
	panel_layout->addWidget( m_label_about );
	panel_layout->addStretch( 1 );

	QHBoxLayout* top_layout = new QHBoxLayout();
	top_layout->setSpacing( 0 );
	top_layout->addLayout( button_layout );
	top_layout->addLayout( panel_layout, 1 );

	QHBoxLayout* bottom_layout = new QHBoxLayout();
	bottom_layout->setSpacing( 0 );
	bottom_layout->addWidget( m_button_toggle_open_file );
	bottom_layout->addWidget( m_open_file_widget, 1 );
	bottom_layout->addStretch( 0 );

	QVBoxLayout* viewer_layout = new QVBoxLayout( m_viewer_widget );
	viewer_layout->setContentsMargins( 0, 0, 0, 0 );
	viewer_layout->addLayout( top_layout, 1 );
	viewer_layout->addLayout( bottom_layout );

	for( QWidget* widget : { static_cast<QWidget*>( m_settings_widget ), static_cast<QWidget*>( m_label_about ), static_cast<QWidget*>( m_open_file_widget ) } )
	{
		widget->setAttribute( Qt::WA_NoMousePropagation );		// otherwise the 3D view would get the mouse clicks, too
	}
	m_settings_widget->hide();
	m_label_about->hide();
	setOpenFileWidgetVisible( true );
}

QToolButton* MainWindow::createToolButton( const QString& object_name, const QString& icon_path, const QString& status_tip )
{
	QToolButton* button = new QToolButton();
	button->setObjectName( object_name );		// see styles.css
	button->setIcon( QIcon( icon_path ) );
	button->setIconSize( QSize( 24, 24 ) );
	button->setFixedSize( 24, 24 );
	button->setStatusTip( status_tip );
	button->setToolTip( status_tip );
	return button;
}

void MainWindow::createActions()
{
	QAction* undo_action = m_system->getUndoStack()->createUndoAction( this );
	undo_action->setShortcuts( QKeySequence::Undo );
	addAction( undo_action );
	QAction* redo_action = m_system->getUndoStack()->createRedoAction( this );
	redo_action->setShortcuts( QKeySequence::Redo );
	addAction( redo_action );
	new QShortcut( QKeySequence::Delete, this, [this]()
	{
		if( !m_system->getSelectedObjects().empty() )
		{
			m_system->getUndoStack()->push( new CmdRemoveSelectedObjects( m_system ) );
		}
	} );
	new QShortcut( Qt::Key_Home, m_viewer_widget, [this]() { m_viewer_widget->zoomToModel(); }, Qt::WidgetShortcut );		// the other widgets have their own function for this key
}

void MainWindow::createStatusBar()
{
	QLabel* label_coordinates = new QLabel( "0.000, 0.000, 0.000" );
	connect( m_viewer_widget, &ViewerWidget::signalCursorCoordinates, label_coordinates, [label_coordinates]( double x, double y, double z )
	{
		label_coordinates->setText( QString::number( x, 'f', 4 ) + ", " + QString::number( y, 'f', 4 ) + ", " + QString::number( z, 'f', 4 ) );
	} );

	QProgressBar* progress_bar = new QProgressBar();
	progress_bar->setRange( 0, 1000 );
	connect( m_open_file_widget, &OpenFileWidget::signalProgressValue, progress_bar, [progress_bar]( double progress ) { progress_bar->setValue( qRound( 1000*progress ) ); } );

	statusBar()->setStyleSheet( "QStatusBar{ background-color: #83a7b7; }" );
	statusBar()->addWidget( label_coordinates, 0 );
	statusBar()->addWidget( progress_bar, 1 );
	statusBar()->addWidget( new QLabel( " " ), 1 );
}

void MainWindow::setOpenFileWidgetVisible( bool visible )
{
	m_open_file_widget->setVisible( visible );
	m_button_toggle_open_file->setText( visible ? "<<" : ">>" );
}

void MainWindow::slotFileLoaded()
{
	m_viewer_widget->zoomToModel();
	if( m_settings_widget->isAutoHideFileWidget() )
	{
		setOpenFileWidgetVisible( false );
	}
}

void MainWindow::closeEvent( QCloseEvent* event )
{
	m_settings.setValue( "MainWindowGeometry", saveGeometry() );
	m_settings.setValue( "mainWindowState", saveState() );
	QMainWindow::closeEvent( event );
}
