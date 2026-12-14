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
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include "IfcPlusPlusSystem.h"
#include "ModelLoader.h"
#include "OpenFileWidget.h"

OpenFileWidget::OpenFileWidget( IfcPlusPlusSystem* system, QWidget* parent )
	: QWidget( parent ), m_system( system ), m_settings( QSettings::UserScope, "IfcPlusPlus" )
{
	setObjectName( "OpenFileWidget" );
	m_combo_recent_files = new QComboBox();
	m_combo_recent_files->setMaxVisibleItems( 40 );
	m_button_choose_file = new QPushButton( "Choose file" );
	m_button_load = new QPushButton( "Load" );
	m_button_load->setStyleSheet( "min-width: 50px;" );
	m_text_messages = new QPlainTextEdit();
	m_text_messages->setReadOnly( true );
	m_text_messages->setMaximumBlockCount( 10000 );
	setRecentFiles( m_settings.value( "recentFiles" ).toStringList() );

	connect( m_combo_recent_files, &QComboBox::activated, this, [this]()
	{
		emit signalProgressValue( 0.0 );
		m_button_load->setFocus();
	} );
	connect( m_button_choose_file, &QPushButton::clicked, this, &OpenFileWidget::slotChooseFile );
	connect( m_button_load, &QPushButton::clicked, this, &OpenFileWidget::slotLoadButtonClicked );

	// layout
	QHBoxLayout* file_layout = new QHBoxLayout();
	file_layout->addWidget( m_combo_recent_files, 1 );
	file_layout->addWidget( m_button_choose_file );
	file_layout->addWidget( m_button_load );

	QWidget* file_widget = new QWidget();
	QVBoxLayout* vertical_layout = new QVBoxLayout( file_widget );
	vertical_layout->setContentsMargins( 0, 0, 0, 0 );
	vertical_layout->addWidget( new QLabel( "Read IFC file" ) );
	vertical_layout->addLayout( file_layout );
	vertical_layout->addStretch( 1 );

	m_splitter = new QSplitter( Qt::Horizontal );
	m_splitter->addWidget( file_widget );
	m_splitter->addWidget( m_text_messages );
	m_splitter->restoreState( m_settings.value( "IOsplitterSizes" ).toByteArray() );

	QHBoxLayout* layout = new QHBoxLayout( this );
	layout->addWidget( m_splitter );
}

OpenFileWidget::~OpenFileWidget()
{
	m_settings.setValue( "IOsplitterSizes", m_splitter->saveState() );
}

void OpenFileWidget::paintEvent( QPaintEvent* event )
{
	QColor background_color = palette().light().color();
	background_color.setAlpha( 100 );
	QPainter( this ).fillRect( rect(), background_color );
	QWidget::paintEvent( event );
}

void OpenFileWidget::setRecentFiles( const QStringList& files )
{
	m_recent_files = files;
	m_settings.setValue( "recentFiles", m_recent_files );
	m_combo_recent_files->clear();
	for( const QString& path : m_recent_files )
	{
		m_combo_recent_files->addItem( path.size() > 100 ? "..." + path.right( 97 ) : path );
	}
}

void OpenFileWidget::slotChooseFile()
{
	const QString path = QFileDialog::getOpenFileName( this, "Choose IFC file", m_settings.value( "defaultDir" ).toString(), "IFC files (*.ifc *.ifczip)" );
	if( !path.isEmpty() )
	{
		m_settings.setValue( "defaultDir", QFileInfo( path ).absoluteFilePath() );
		loadIfcFile( path );
	}
}

void OpenFileWidget::slotLoadButtonClicked()
{
	if( m_loader )
	{
		m_button_load->setEnabled( false );
		m_loader->cancel();
		return;
	}
	const int index = m_combo_recent_files->currentIndex();
	if( index >= 0 && index < m_recent_files.size() )
	{
		loadIfcFile( QString( m_recent_files[index] ) );
	}
}

void OpenFileWidget::loadIfcFile( const QString& path )
{
	if( m_loader || ( m_check_before_loading && !m_check_before_loading() ) )
	{
		return;
	}
	m_text_messages->clear();
	QStringList recent_files = m_recent_files;
	if( !QFileInfo( path ).isFile() )
	{
		showMessage( StatusCallback::MESSAGE_TYPE_ERROR, "file " + path + " does not exist" );
		recent_files.removeIf( []( const QString& file ) { return !QFileInfo( file ).isFile(); } );
		setRecentFiles( recent_files );
		return;
	}
	recent_files.prepend( path );
	recent_files.removeDuplicates();
	setRecentFiles( recent_files );

	showMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, "loading file: " + path );
	m_combo_recent_files->setEnabled( false );
	m_button_choose_file->setEnabled( false );
	m_button_load->setText( "Cancel" );
	m_loading_time.start();
	m_loader = new ModelLoader( path, *m_system->getGeometrySettings(), m_system->takeModel(), this );
	connect( m_loader, &ModelLoader::signalMessage, this, &OpenFileWidget::showMessage );
	connect( m_loader, &ModelLoader::signalProgressValue, this, &OpenFileWidget::signalProgressValue );
	connect( m_loader, &ModelLoader::finished, this, &OpenFileWidget::slotLoadingFinished );
	m_loader->start();
}

void OpenFileWidget::slotLoadingFinished()
{
	std::unique_ptr<ViewerModel> model = m_loader->takeModel();
	const bool is_canceled = m_loader->isCanceled();
	m_loader->deleteLater();
	m_loader = nullptr;
	m_combo_recent_files->setEnabled( true );
	m_button_choose_file->setEnabled( true );
	m_button_load->setEnabled( true );
	m_button_load->setText( "Load" );

	if( !model )
	{
		emit signalProgressValue( 0.0 );
		showMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, is_canceled ? "Loading canceled" : "The file could not be loaded" );
		return;
	}
	const size_t num_entities = model->m_num_entities;
	m_system->setModel( std::move( model ) );
	emit signalProgressValue( 1.0 );
	showMessage( StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE, "File loaded: " + QString::number( num_entities ) + " entities in " + QString::number( 0.001*m_loading_time.elapsed(), 'f', 2 ) + " sec." );
	emit signalFileLoaded();
}

void OpenFileWidget::showMessage( StatusCallback::MessageType type, const QString& text )
{
	QString html = text.toHtmlEscaped().replace( "\n", "<br/>" );
	if( type == StatusCallback::MESSAGE_TYPE_ERROR )
	{
		html = "<span style=\"color:red;\">Error: " + html + "</span>";
	}
	else if( type != StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE )
	{
		html = "<span style=\"color:#dca103;\">Warning: " + html + "</span>";
	}
	m_text_messages->appendHtml( html );
}
