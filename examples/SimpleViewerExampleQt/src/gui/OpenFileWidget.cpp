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
#include <QBoxLayout>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include "IfcPlusPlusSystem.h"
#include "ModelLoader.h"
#include "OpenFileWidget.h"

OpenFileWidget::OpenFileWidget( IfcPlusPlusSystem* system, QWidget* parent )
	: QWidget( parent ), m_system( system ), m_settings( QSettings::UserScope, "IfcPlusPlus" )
{
	setObjectName( "OpenFileWidget" );
	m_combo_recent_files = new QComboBox();
	m_combo_recent_files->setMaxVisibleItems( 40 );
	m_combo_recent_files->setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );		// long paths must not make the panel wider
	m_combo_recent_files->setMinimumContentsLength( 20 );
	m_combo_recent_files->setPlaceholderText( "Recent files" );
	m_combo_recent_files->setToolTip( "Recent files" );
	m_button_choose_file = new QPushButton( "Open file" );
	m_button_choose_file->setObjectName( "OpenFileButton" );
	m_button_load = new QPushButton( "Load" );
	m_button_load->setToolTip( "Closes the current models, and loads the recent file" );
	m_button_append = new QPushButton( "Append" );
	m_button_append->setToolTip( "Loads the recent file in addition to the current models" );
	m_button_cancel = new QPushButton( "Cancel" );
	m_button_cancel->setToolTip( "Stops loading the current file" );
	setRecentFiles( m_settings.value( "recentFiles" ).toStringList() );

	// while files are loaded: the name of the current file, and its progress
	m_label_progress = new QLabel();
	m_label_progress->setObjectName( "LoadingText" );
	m_label_progress->setTextFormat( Qt::PlainText );
	m_label_progress->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Preferred );		// a long name must not make the panel wider
	m_progress_bar = new QProgressBar();
	m_progress_bar->setRange( 0, 1000 );
	m_progress_bar->setTextVisible( false );
	connect( this, &OpenFileWidget::signalProgressValue, m_progress_bar, [this]( double progress ) { m_progress_bar->setValue( qRound( std::clamp( progress, 0.0, 1.0 )*1000.0 ) ); } );
	m_progress_widget = new QWidget();
	QHBoxLayout* progress_layout = new QHBoxLayout();
	progress_layout->addWidget( m_progress_bar, 1 );
	progress_layout->addWidget( m_button_cancel );
	QVBoxLayout* progress_widget_layout = new QVBoxLayout( m_progress_widget );
	progress_widget_layout->setContentsMargins( 0, 0, 0, 0 );
	progress_widget_layout->addWidget( m_label_progress );
	progress_widget_layout->addLayout( progress_layout );

	connect( m_combo_recent_files, &QComboBox::activated, this, [this]()
	{
		emit signalProgressValue( 0.0 );
		m_button_load->setFocus();
	} );
	connect( m_button_choose_file, &QPushButton::clicked, this, &OpenFileWidget::slotChooseFile );
	connect( m_button_load, &QPushButton::clicked, this, [this]() { loadRecentFile( false ); } );
	connect( m_button_append, &QPushButton::clicked, this, [this]() { loadRecentFile( true ); } );
	connect( m_button_cancel, &QPushButton::clicked, this, [this]()
	{
		m_button_cancel->setEnabled( false );
		m_loader->cancel();
	} );
	connect( m_system, &IfcPlusPlusSystem::signalModelChanged, this, &OpenFileWidget::updateButtons );

	// layout
	QLabel* label_title = new QLabel( "IFC++" );
	label_title->setObjectName( "OpenFileTitle" );
	label_title->setAlignment( Qt::AlignCenter );
	QFrame* line = new QFrame();
	line->setFrameShape( QFrame::HLine );
	line->setObjectName( "OpenFileLine" );
	QHBoxLayout* recent_layout = new QHBoxLayout();
	recent_layout->addWidget( m_combo_recent_files, 1 );
	recent_layout->addWidget( m_button_load );
	recent_layout->addWidget( m_button_append );
	QLabel* label_hint = new QLabel( "or drop files on the 3D view" );
	label_hint->setObjectName( "OpenFileHint" );
	label_hint->setAlignment( Qt::AlignCenter );

	QVBoxLayout* layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 10 );
	layout->addWidget( label_title );
	layout->addWidget( line );
	layout->addWidget( m_button_choose_file );
	layout->addLayout( recent_layout );
	layout->addWidget( label_hint );
	updateButtons();
}

void OpenFileWidget::updateButtons()
{
	m_combo_recent_files->setEnabled( !m_loader && !m_recent_files.isEmpty() );
	m_button_choose_file->setEnabled( !m_loader );
	m_button_load->setVisible( !m_loader );
	m_button_append->setVisible( !m_loader && !m_system->getModels().empty() );
	m_button_cancel->setEnabled( m_loader != nullptr );
}

void OpenFileWidget::setRecentFiles( const QStringList& files )
{
	m_recent_files = files;
	m_settings.setValue( "recentFiles", m_recent_files );
	m_combo_recent_files->clear();
	for( const QString& path : m_recent_files )
	{
		// the name first: the end of a long text is cut off
		const QFileInfo file( path );
		m_combo_recent_files->addItem( file.fileName() + "   " + QDir::toNativeSeparators( file.path() ) );
		m_combo_recent_files->setItemData( m_combo_recent_files->count() - 1, QDir::toNativeSeparators( path ), Qt::ToolTipRole );
	}
	m_combo_recent_files->setCurrentIndex( m_recent_files.isEmpty() ? -1 : 0 );		// with the placeholder text, no item is selected otherwise
	m_combo_recent_files->setEnabled( !m_loader && !m_recent_files.isEmpty() );
	m_button_load->setEnabled( !m_recent_files.isEmpty() );
	m_button_append->setEnabled( !m_recent_files.isEmpty() );
}

void OpenFileWidget::slotChooseFile()
{
	const QStringList paths = QFileDialog::getOpenFileNames( this, "Choose IFC files", m_settings.value( "defaultDir" ).toString(), "IFC files (*.ifc *.ifczip)" );
	if( paths.isEmpty() )
	{
		return;
	}
	m_settings.setValue( "defaultDir", QFileInfo( paths[0] ).absoluteFilePath() );
	bool append = false;
	if( !m_system->getModels().empty() )
	{
		QMessageBox question( QMessageBox::Question, "Open files", "Close the current models first, or load the new files in addition to them?", QMessageBox::Cancel, this );
		question.addButton( "Close and open", QMessageBox::AcceptRole );
		const QAbstractButton* button_append = question.addButton( "Append", QMessageBox::YesRole );
		if( question.exec() == QMessageBox::Cancel )
		{
			return;
		}
		append = question.clickedButton() == button_append;
	}
	loadIfcFiles( paths, append );
}

void OpenFileWidget::loadRecentFile( bool append )
{
	const int index = m_combo_recent_files->currentIndex();
	if( index >= 0 && index < m_recent_files.size() )
	{
		loadIfcFiles( { m_recent_files[index] }, append );
	}
}

void OpenFileWidget::loadIfcFiles( const QStringList& paths, bool append )
{
	if( m_loader || paths.isEmpty() )
	{
		return;
	}
	m_is_appending = append && !m_system->getModels().empty();
	m_waiting_files = paths;
	m_num_files = static_cast<int>( paths.size() );
	m_total_time.start();
	m_num_loaded = 0;
	m_num_failed = 0;
	m_num_canceled = 0;
	emit signalLoading( true );
	loadNextFile();
}

void OpenFileWidget::loadNextFile()
{
	while( !m_waiting_files.isEmpty() )
	{
		const QString path = m_waiting_files.takeFirst();
		QStringList recent_files = m_recent_files;
		if( !QFileInfo( path ).isFile() )
		{
			emit signalMessage( StatusCallback::MESSAGE_TYPE_ERROR, "file " + path + " does not exist" );
			recent_files.removeIf( []( const QString& file ) { return !QFileInfo( file ).isFile(); } );
			setRecentFiles( recent_files );
			++m_num_failed;
			continue;
		}
		recent_files.prepend( path );
		recent_files.removeDuplicates();
		setRecentFiles( recent_files );

		emit signalMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, "loading file: " + path );
		const int file_number = m_num_loaded + m_num_failed + m_num_canceled + 1;
		const QString file_name = QFileInfo( path ).fileName();
		m_label_progress->setText( m_num_files > 1 ? QString( "Loading %1 of %2: %3" ).arg( file_number ).arg( m_num_files ).arg( file_name ) : "Loading " + file_name );
		m_label_progress->setToolTip( QDir::toNativeSeparators( path ) );
		emit signalProgressValue( 0.0 );
		m_loading_time.start();

		// the first file replaces the current models
		const bool is_replacing = !m_is_appending && m_num_loaded == 0;
		m_loader = new ModelLoader( path, *m_system->getGeometrySettings(), is_replacing ? m_system->takeModels() : std::vector<std::unique_ptr<ViewerModel> >(), this );
		connect( m_loader, &ModelLoader::signalMessage, this, &OpenFileWidget::signalMessage );
		connect( m_loader, &ModelLoader::signalProgressValue, this, &OpenFileWidget::signalProgressValue );
		connect( m_loader, &ModelLoader::finished, this, &OpenFileWidget::slotLoadingFinished );
		updateButtons();
		m_loader->start();
		return;
	}

	updateButtons();
	if( m_num_files > 1 )
	{
		emit signalMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, QString( "%1 files loaded, %2 failed, %3 canceled, in %4 sec. altogether" ).arg( m_num_loaded ).arg( m_num_failed )
			.arg( m_num_canceled ).arg( QString::number( 0.001*m_total_time.elapsed(), 'f', 2 ) ) );
	}
	emit signalLoading( false );
}

void OpenFileWidget::slotLoadingFinished()
{
	std::unique_ptr<ViewerModel> model = m_loader->takeModel();
	const bool is_canceled = m_loader->isCanceled();
	m_loader->deleteLater();
	m_loader = nullptr;
	if( model )
	{
		const size_t num_entities = model->m_num_entities;
		m_system->addModel( std::move( model ) );
		++m_num_loaded;
		emit signalProgressValue( 1.0 );
		emit signalMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, "File loaded: " + QString::number( num_entities ) + " entities in " + QString::number( 0.001*m_loading_time.elapsed(), 'f', 2 ) + " sec." );
		emit signalFileLoaded( m_is_appending );
	}
	else
	{
		++( is_canceled ? m_num_canceled : m_num_failed );
		emit signalProgressValue( 0.0 );
		emit signalMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, is_canceled ? "Loading canceled" : "The file could not be loaded" );
	}
	loadNextFile();
}
