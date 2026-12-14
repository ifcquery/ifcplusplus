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
#include <QApplication>
#include <QBoxLayout>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QToolButton>
#include "IfcPlusPlusSystem.h"
#include "ModelWriter.h"
#include "cmd/CmdRemoveSelectedObjects.h"
#include "viewer/ViewController.h"
#include "viewer/ViewerWidget.h"
#include "gui/EntityAttributeWidget.h"
#include "gui/IfcTreeWidget.h"
#include "MainWindow.h"
#include "gui/OpenFileWidget.h"
#include "gui/SettingsWidget.h"

MainWindow::MainWindow( IfcPlusPlusSystem* system, QWidget* parent )
	: QMainWindow( parent ), m_system( system ), m_settings( QSettings::UserScope, "IfcPlusPlus" )
{
	setWindowIcon( QIcon( ":img/IfcPlusPlusViewerWindowIcon.png" ) );
	QFile style_sheet( ":styles.css" );
	if( style_sheet.open( QFile::ReadOnly ) )
	{
		setStyleSheet( QString::fromUtf8( style_sheet.readAll() ) );
	}

	m_viewer_widget = new ViewerWidget( m_system );
	m_settings_widget = new SettingsWidget( m_system );
	m_open_file_widget = new OpenFileWidget( m_system );

	QSplitter* main_splitter = new QSplitter( Qt::Horizontal );
	main_splitter->addWidget( createViewerWidgets() );
	main_splitter->addWidget( createSideWidgets() );
	main_splitter->setStretchFactor( 0, 4 );
	main_splitter->setStretchFactor( 1, 1 );
	main_splitter->setSizes( { 400, 100 } );
	setCentralWidget( main_splitter );
	createStatusBar();
	createActions();
	connect( m_open_file_widget, &OpenFileWidget::signalFileLoaded, this, &MainWindow::slotFileLoaded );
	m_open_file_widget->setCheckBeforeLoading( [this]() { return confirmDiscardChanges(); } );
	connect( m_system->getUndoStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateModifiedState );
	connect( m_system, &IfcPlusPlusSystem::signalModelChanged, this, [this]()
	{
		m_is_attribute_changed = false;
		updateModifiedState();
	} );
	updateModifiedState();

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
	connect( tree_widget, &IfcTreeWidget::signalZoomToObject, this, [this]( const ViewerObject* object ) { m_viewer_widget->zoomToObjects( object->m_range ); } );
	connect( attribute_widget, &EntityAttributeWidget::signalValueChanged, this, [this, tree_widget]()
	{
		m_is_attribute_changed = true;
		updateModifiedState();
		tree_widget->viewport()->update();
	} );

	QSplitter* splitter = new QSplitter( Qt::Vertical );
	splitter->addWidget( tree_widget );
	splitter->addWidget( attribute_widget );
	splitter->setSizes( { 300, 100 } );
	return splitter;
}

//\brief The 3D view, with the buttons beside it, and the other widgets above and below. WebGPU draws directly into the window of the 3D view, so they can't be on top of it
QWidget* MainWindow::createViewerWidgets()
{
	m_label_about = new QLabel( "SimpleViewerExample based on IFC++, WebGPU and Qt.<br>"
		"Source code is available on <a href=\"https://www.github.com/ifcquery/ifcplusplus\">https://www.github.com/ifcquery/ifcplusplus</a><br>"
		"For customized features like import, export to other file formats, please refer to <a href=\"https://www.ifcquery.com\">www.ifcquery.com</a><br>"
		"IFC++ can also be used in server applications without dependencies like Qt and WebGPU" );
	m_label_about->setTextFormat( Qt::RichText );
	m_label_about->setTextInteractionFlags( Qt::TextBrowserInteraction );
	m_label_about->setOpenExternalLinks( true );
	m_label_about->setMargin( 6 );
	m_label_error = new QLabel();
	m_label_error->setTextFormat( Qt::PlainText );
	m_label_error->setWordWrap( true );
	m_label_error->setMargin( 6 );
	m_label_error->setStyleSheet( "color: red;" );
	connect( m_viewer_widget, &ViewerWidget::signalError, m_label_error, [this]( const QString& text )
	{
		m_label_error->setText( "The 3D view can't be shown. " + text );
		m_label_error->setVisible( !text.isEmpty() );
	}, Qt::QueuedConnection );		// the layout must not change while the 3D view is painted

	QToolButton* button_zoom = createToolButton( "ZoomToBounds", ":img/bounds32.png", "Zoom to boundings (Home)" );
	QToolButton* button_save = createToolButton( "SaveButton", QString(), "Save as IFC file (Ctrl+S)" );
	button_save->setIcon( style()->standardIcon( QStyle::SP_DialogSaveButton ) );
	QToolButton* button_settings = createToolButton( "SettingsButton", ":img/settings32.png", "Settings" );
	QToolButton* button_about = createToolButton( "buttonAbout", ":img/IfcPlusPlus.png", "About" );
	connect( button_zoom, &QToolButton::clicked, m_viewer_widget, &ViewerWidget::zoomToModel );
	connect( button_save, &QToolButton::clicked, this, &MainWindow::saveModel );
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
	connect( m_button_toggle_open_file, &QPushButton::clicked, this, [this]() { setOpenFileWidgetVisible( m_open_file_widget->isHidden() ); } );
	m_open_file_widget->setFixedHeight( 120 );

	QVBoxLayout* button_layout = new QVBoxLayout();
	button_layout->setContentsMargins( 3, 6, 3, 3 );
	button_layout->setSpacing( 10 );
	button_layout->addWidget( button_zoom, 0, Qt::AlignHCenter );
	button_layout->addWidget( button_save, 0, Qt::AlignHCenter );
	button_layout->addWidget( button_settings, 0, Qt::AlignHCenter );
	button_layout->addWidget( button_about, 0, Qt::AlignHCenter );
	button_layout->addStretch( 1 );
	button_layout->addWidget( m_button_toggle_open_file );

	QVBoxLayout* viewer_layout = new QVBoxLayout();
	viewer_layout->setSpacing( 0 );
	viewer_layout->addWidget( m_settings_widget );
	viewer_layout->addWidget( m_label_about );
	viewer_layout->addWidget( m_label_error );
	viewer_layout->addWidget( m_viewer_widget, 1 );
	viewer_layout->addWidget( m_open_file_widget );

	QWidget* widget = new QWidget();
	QHBoxLayout* layout = new QHBoxLayout( widget );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 0 );
	layout->addLayout( button_layout );
	layout->addLayout( viewer_layout, 1 );

	m_settings_widget->hide();
	m_label_about->hide();
	m_label_error->hide();
	setOpenFileWidgetVisible( true );
	return widget;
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
	new QShortcut( QKeySequence::Save, this, [this]() { saveModel(); } );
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

void MainWindow::updateModifiedState()
{
	const ViewerModel* model = m_system->getModel();
	setWindowTitle( ( model ? QFileInfo( model->m_path ).fileName() + "[*] - " : QString( "[*]" ) ) + "IFC++ example application" );
	setWindowModified( m_is_attribute_changed || !m_system->getUndoStack()->isClean() );
}

//\brief Saves the model as a new file, without the objects that have been removed. Returns false if it is not saved
bool MainWindow::saveModel()
{
	const ViewerModel* model = m_system->getModel();
	if( !model )
	{
		return false;
	}
	const QFileInfo original_file( model->m_path );
	const QString path = QFileDialog::getSaveFileName( this, "Save as IFC file", original_file.dir().filePath( original_file.completeBaseName() + "_changed.ifc" ), "IFC files (*.ifc)" );
	if( path.isEmpty() )
	{
		return false;
	}

	std::vector<int> removed_objects;
	for( uint32_t object = 0; object < model->m_object_tags.size(); ++object )
	{
		if( !m_system->getViewController()->isVisible( object ) )
		{
			removed_objects.push_back( model->m_object_tags[object] );
		}
	}
	QString error;
	size_t num_removed_objects = 0;
	QApplication::setOverrideCursor( Qt::WaitCursor );
	try
	{
		num_removed_objects = ModelWriter::writeModel( model->m_ifc_model, removed_objects, std::filesystem::path( path.toStdWString() ) );
	}
	catch( const std::exception& e )
	{
		error = QString::fromLocal8Bit( e.what() );
	}
	QApplication::restoreOverrideCursor();
	if( !error.isEmpty() )
	{
		QMessageBox::critical( this, "Save as IFC file", "The file has not been saved:\n" + path + "\n\n" + error );
		return false;
	}

	m_is_attribute_changed = false;
	m_system->getUndoStack()->setClean();
	updateModifiedState();
	const QString removed_text = num_removed_objects > 0 ? QString::number( num_removed_objects ) + " removed objects are not in the file.\n" : QString();
	QMessageBox::information( this, "Save as IFC file", "Saved as " + QString::fromStdString( model->m_ifc_model->getFileSchemaName() ) + " file:\n" + QDir::toNativeSeparators( path ) + "\n" + removed_text );
	return true;
}

//\brief Asks what to do if there are changes that are not saved. Returns false if the model must not be closed
bool MainWindow::confirmDiscardChanges()
{
	if( !isWindowModified() )
	{
		return true;
	}
	const QMessageBox::StandardButton answer = QMessageBox::question( this, "Save changes", "The model has been changed. Save it as a new IFC file?", QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save );
	return answer == QMessageBox::Discard || ( answer == QMessageBox::Save && saveModel() );
}

void MainWindow::closeEvent( QCloseEvent* event )
{
	if( !confirmDiscardChanges() )
	{
		event->ignore();
		return;
	}
	m_settings.setValue( "MainWindowGeometry", saveGeometry() );
	m_settings.setValue( "mainWindowState", saveState() );
	QMainWindow::closeEvent( event );
}
