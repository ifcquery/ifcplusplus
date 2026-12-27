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

#include <QBoxLayout>
#include <QEvent>
#include <QPainter>
#include "ViewerOverlay.h"

ViewerOverlay::ViewerOverlay( QWidget* content, QWidget* viewer, const Placement& placement )
	: QWidget( viewer ), m_viewer( viewer ), m_placement( placement )
{
	setAttribute( Qt::WA_NoMousePropagation );		// otherwise the 3D view would get the mouse clicks, too
	QVBoxLayout* layout = new QVBoxLayout( this );
	layout->setContentsMargins( 14, 12, 14, 12 );
	layout->addWidget( content );
	m_viewer->installEventFilter( this );
	hide();
}

void ViewerOverlay::setOpen( bool is_open )
{
	m_is_open = is_open;
	updatePlacement();
}

void ViewerOverlay::updatePlacement()
{
	if( m_is_open )
	{
		setGeometry( m_placement( m_viewer->size(), sizeHint() ) );
		raise();
	}
	setVisible( m_is_open );
}

bool ViewerOverlay::eventFilter( QObject* object, QEvent* event )
{
	if( object == m_viewer && event->type() == QEvent::Resize && m_is_open )
	{
		updatePlacement();
	}
	return QWidget::eventFilter( object, event );
}

void ViewerOverlay::paintEvent( QPaintEvent* )
{
	QPainter painter( this );
	painter.setRenderHint( QPainter::Antialiasing );
	painter.setPen( QColor( 55, 68, 93, 60 ) );
	painter.setBrush( QColor( 231, 233, 237, 220 ) );
	painter.drawRoundedRect( QRectF( rect() ).adjusted( 0.5, 0.5, -0.5, -0.5 ), 10.0, 10.0 );
}
