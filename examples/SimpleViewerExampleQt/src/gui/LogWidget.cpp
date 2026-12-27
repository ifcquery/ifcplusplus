/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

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
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include "LogWidget.h"

LogWidget::LogWidget( QWidget* parent )
	: QWidget( parent )
{
	m_text = new QPlainTextEdit();
	m_text->setReadOnly( true );
	m_text->setMaximumBlockCount( 10000 );
	QPushButton* button_clear = new QPushButton( "Clear" );
	QToolButton* button_close = new QToolButton();
	button_close->setIcon( style()->standardIcon( QStyle::SP_TitleBarCloseButton ) );
	button_close->setToolTip( "Close" );
	button_close->setAutoRaise( true );

	m_button = new QToolButton();
	m_button->setObjectName( "LogButton" );
	m_button->setCheckable( true );
	m_button->setToolTip( "Show the messages of the program" );
	connect( m_button, &QToolButton::toggled, this, [this]( bool is_open )
	{
		if( is_open )
		{
			m_num_new = 0;
			m_new_severity = 0;
		}
		updateButton();
	} );
	connect( button_clear, &QPushButton::clicked, m_text, &QPlainTextEdit::clear );
	connect( button_close, &QToolButton::clicked, this, [this]() { m_button->setChecked( false ); } );

	QLabel* label_title = new QLabel( "Log" );
	label_title->setStyleSheet( "font-weight: bold;" );
	QHBoxLayout* title_layout = new QHBoxLayout();
	title_layout->addWidget( label_title, 1 );
	title_layout->addWidget( button_clear );
	title_layout->addWidget( button_close );
	QVBoxLayout* layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->addLayout( title_layout );
	layout->addWidget( m_text, 1 );
	updateButton();
}

void LogWidget::addMessage( StatusCallback::MessageType type, const QString& text )
{
	QString html = text.toHtmlEscaped().replace( "\n", "<br/>" );
	int severity = 0;
	if( type == StatusCallback::MESSAGE_TYPE_ERROR )
	{
		html = "<span style=\"color:red;\">Error: " + html + "</span>";
		severity = 2;
	}
	else if( type != StatusCallback::MESSAGE_TYPE_GENERAL_MESSAGE )
	{
		html = "<span style=\"color:#dca103;\">Warning: " + html + "</span>";
		severity = 1;
	}
	m_text->appendHtml( html );
	if( !m_button->isChecked() )
	{
		++m_num_new;
		m_new_severity = std::max( m_new_severity, severity );
		updateButton();
	}
}

void LogWidget::updateButton()
{
	m_button->setText( m_num_new > 0 ? QString( "Log (%1)" ).arg( m_num_new ) : QString( "Log" ) );
	const char* colors[] = { "background: #1d4b5f; color: white;", "background: #dca103; color: black;", "background: #c42b1c; color: white;" };
	m_button->setStyleSheet( QString( "QToolButton#LogButton { border: none; padding: 0px 8px; " ) + ( m_num_new > 0 ? colors[m_new_severity] : "background: transparent;" ) + " }"
		"QToolButton#LogButton:hover { background: #9dbbc8; color: black; } QToolButton#LogButton:checked { background: #f0f0f0; color: black; }" );
}
