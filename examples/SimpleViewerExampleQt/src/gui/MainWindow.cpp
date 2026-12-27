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
#include <QAction>
#include <QBoxLayout>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QLabel>
#include <QShortcut>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include "IfcPlusPlusSystem.h"
#include "cmd/CmdRemoveSelectedObjects.h"
#include "viewer/ViewerWidget.h"
#include "DropOverlay.h"
#include "EntityAttributeWidget.h"
#include "IfcTreeWidget.h"
#include "LogWidget.h"
#include "MainWindow.h"
#include "OpenFileWidget.h"
#include "SettingsWidget.h"
#include "ViewerOverlay.h"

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
	m_log = new LogWidget();
	connect( m_open_file_widget, &OpenFileWidget::signalMessage, m_log, &LogWidget::addMessage );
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
	setAcceptDrops( true );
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
	connect( tree_widget, &IfcTreeWidget::signalZoomToObject, this, [this]( const ViewerObject* object ) { m_viewer_widget->zoomToObject( object ); } );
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
	m_label_about = new QLabel( "SimpleViewerExample based on IFC++ and Qt.<br>"
		"Source code is available on <a href=\"https://www.github.com/ifcquery/ifcplusplus\">https://www.github.com/ifcquery/ifcplusplus</a><br>"
		"For customized features like import, export to other file formats, please refer to <a href=\"https://www.ifcquery.com\">www.ifcquery.com</a><br>"
		"IFC++ can also be used in server applications without dependencies like Qt" );
	m_label_about->setTextFormat( Qt::RichText );
	m_label_about->setTextInteractionFlags( Qt::TextBrowserInteraction );
	m_label_about->setOpenExternalLinks( true );

	// like in Tectonica: a column of buttons below the navigation cube, which is in the upper left corner
	m_button_open_file = createToolButton( style()->standardIcon( QStyle::SP_DialogOpenButton ), "Open files" );
	m_button_open_file->setCheckable( true );
	QToolButton* button_zoom = createToolButton( QIcon( ":img/bounds32.png" ), "Zoom to boundings (Home)" );
	QToolButton* button_area = createToolButton( QIcon( ":img/areaSelection.png" ), "Select all objects in a rectangle" );
	button_area->setCheckable( true );
	QToolButton* button_settings = createToolButton( QIcon( ":img/settings32.png" ), "Settings" );
	QToolButton* button_about = createToolButton( QIcon( ":img/IfcPlusPlus.png" ), "About" );
	connect( button_zoom, &QToolButton::clicked, m_viewer_widget, &ViewerWidget::zoomToModel );
	connect( button_area, &QToolButton::toggled, m_viewer_widget, &ViewerWidget::setAreaSelection );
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

	// the buttons are at the border of the 3D view. The column is a bit wider than the cube, so that the panels beside it do not cover the cube
	QVBoxLayout* button_layout = new QVBoxLayout();
	button_layout->setContentsMargins( 4, NavigationCube::SIZE + 10, NavigationCube::SIZE - 20, 0 );
	button_layout->setSpacing( 6 );
	for( QToolButton* button : { m_button_open_file, button_zoom, button_area, button_settings, button_about } )
	{
		button_layout->addWidget( button );
	}
	button_layout->addStretch( 1 );

	QVBoxLayout* panel_layout = new QVBoxLayout();
	panel_layout->addWidget( m_settings_widget );
	panel_layout->addWidget( m_label_about );
	panel_layout->addStretch( 1 );

	QHBoxLayout* top_layout = new QHBoxLayout();
	top_layout->setSpacing( 0 );
	top_layout->addLayout( button_layout );
	top_layout->addLayout( panel_layout, 1 );

	QVBoxLayout* viewer_layout = new QVBoxLayout( m_viewer_widget );
	viewer_layout->setContentsMargins( 0, 0, 0, 0 );
	viewer_layout->addLayout( top_layout, 1 );

	for( QWidget* widget : { static_cast<QWidget*>( m_settings_widget ), static_cast<QWidget*>( m_label_about ) } )
	{
		widget->setAttribute( Qt::WA_NoMousePropagation );		// otherwise the 3D view would get the mouse clicks, too
	}
	m_settings_widget->hide();
	m_label_about->hide();

	// panels like in Tectonica: loading files in the lower third, and the log at the bottom
	ViewerOverlay* load_overlay = new ViewerOverlay( m_open_file_widget, m_viewer_widget, []( const QSize& viewer_size, const QSize& size_hint )
	{
		const int width = std::min( 560, viewer_size.width()*85/100 );
		const int height = std::min( size_hint.height(), viewer_size.height() );
		return QRect( ( viewer_size.width() - width )/2, std::clamp( viewer_size.height()*2/3 - height/2, 0, std::max( 0, viewer_size.height() - height ) ), width, height );
	} );
	connect( m_button_open_file, &QToolButton::toggled, load_overlay, &ViewerOverlay::setOpen );
	const auto log_area = []( const QSize& viewer_size )
	{
		const int margin = 12;
		const int height = std::max( 0, std::min( std::max( 140, viewer_size.height()*35/100 ), viewer_size.height() - 2*margin ) );
		return QRect( margin, viewer_size.height() - height - margin, std::max( 0, viewer_size.width() - 2*margin ), height );
	};
	ViewerOverlay* log_overlay = new ViewerOverlay( m_log, m_viewer_widget, [log_area]( const QSize& viewer_size, const QSize& ) { return log_area( viewer_size ); } );
	connect( m_log->getButton(), &QToolButton::toggled, log_overlay, &ViewerOverlay::setOpen );

	// while files are loaded: at the bottom, above the log if it is open. It replaces the panel for loading files
	ViewerOverlay* progress_overlay = new ViewerOverlay( m_open_file_widget->getProgressWidget(), m_viewer_widget, [log_overlay, log_area]( const QSize& viewer_size, const QSize& size_hint )
	{
		const int width = std::min( 480, viewer_size.width()*85/100 );
		const int height = std::min( size_hint.height(), viewer_size.height() );
		const int bottom = log_overlay->isOpen() ? log_area( viewer_size ).top() - 8 : viewer_size.height() - 12;
		return QRect( ( viewer_size.width() - width )/2, std::max( 0, bottom - height ), width, height );
	} );
	connect( m_open_file_widget, &OpenFileWidget::signalLoading, progress_overlay, &ViewerOverlay::setOpen );
	connect( m_log->getButton(), &QToolButton::toggled, progress_overlay, [progress_overlay]() { progress_overlay->setOpen( progress_overlay->isOpen() ); } );		// places it again
	connect( m_open_file_widget, &OpenFileWidget::signalLoading, this, [this]( bool is_loading )
	{
		if( is_loading )
		{
			m_button_open_file->setChecked( false );
		}
	} );
	m_button_open_file->setChecked( true );
	m_drop_overlay = new DropOverlay( m_viewer_widget );
}

QToolButton* MainWindow::createToolButton( const QIcon& icon, const QString& status_tip )
{
	QToolButton* button = new QToolButton();
	button->setObjectName( "ViewerButton" );		// see styles.css
	button->setIcon( icon );
	button->setIconSize( QSize( 24, 24 ) );
	button->setFixedSize( 32, 32 );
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

	statusBar()->setStyleSheet( "QStatusBar{ background-color: #83a7b7; }" );
	statusBar()->addWidget( m_log->getButton() );
	statusBar()->addWidget( label_coordinates, 1 );
}

void MainWindow::slotFileLoaded( bool is_appended )
{
	if( !is_appended )
	{
		m_viewer_widget->zoomToModel();
	}
}

QStringList MainWindow::getDroppedFiles( const QMimeData* mime_data ) const
{
	QStringList paths;
	for( const QUrl& url : mime_data->urls() )
	{
		const QString suffix = QFileInfo( url.toLocalFile() ).suffix().toLower();
		if( url.isLocalFile() && ( suffix == "ifc" || suffix == "ifczip" ) )
		{
			paths.append( url.toLocalFile() );
		}
	}
	return paths;
}

void MainWindow::dragEnterEvent( QDragEnterEvent* event )
{
	if( m_open_file_widget->isLoading() || getDroppedFiles( event->mimeData() ).isEmpty() )
	{
		return;
	}
	event->acceptProposedAction();
	m_drop_overlay->showAreas( !m_system->getModels().empty() );
}

//\brief Files can only be dropped into the 3D view, where the areas for replacing and adding are visible
void MainWindow::dragMoveEvent( QDragMoveEvent* event )
{
	const QPoint position = m_drop_overlay->mapFrom( this, event->position().toPoint() );
	m_drop_overlay->setPosition( position );
	if( m_drop_overlay->rect().contains( position ) )
	{
		event->acceptProposedAction();
	}
	else
	{
		event->ignore();
	}
}

void MainWindow::dragLeaveEvent( QDragLeaveEvent* event )
{
	m_drop_overlay->hide();
	QMainWindow::dragLeaveEvent( event );
}

void MainWindow::dropEvent( QDropEvent* event )
{
	m_drop_overlay->hide();
	const QStringList paths = getDroppedFiles( event->mimeData() );
	const bool append = m_drop_overlay->isAppendPosition( m_drop_overlay->mapFrom( this, event->position().toPoint() ) );
	event->acceptProposedAction();
	QTimer::singleShot( 0, this, [this, paths, append]() { m_open_file_widget->loadIfcFiles( paths, append ); } );		// the other program does not wait until the files are loaded
}

void MainWindow::closeEvent( QCloseEvent* event )
{
	m_settings.setValue( "MainWindowGeometry", saveGeometry() );
	m_settings.setValue( "mainWindowState", saveState() );
	QMainWindow::closeEvent( event );
}
