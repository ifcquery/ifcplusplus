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

#include <QPainter>
#include "DropOverlay.h"

DropOverlay::DropOverlay( QWidget* parent ) : QWidget( parent )
{
	setAttribute( Qt::WA_TransparentForMouseEvents );
	hide();
}

void DropOverlay::showAreas( bool has_two_areas )
{
	m_has_two_areas = has_two_areas;
	m_highlighted_area = -1;
	setGeometry( parentWidget()->rect() );
	raise();
	show();
	update();
}

void DropOverlay::setPosition( const QPoint& position )
{
	const int area = findArea( position );
	if( area != m_highlighted_area )
	{
		m_highlighted_area = area;
		update();
	}
}

QRect DropOverlay::getArea( int index ) const
{
	constexpr int MARGIN = 8;
	const QRect area = rect().adjusted( MARGIN, MARGIN, -MARGIN, -MARGIN );
	if( !m_has_two_areas )
	{
		return area;
	}
	const int half_height = ( area.height() - MARGIN )/2;
	return index == 0 ? QRect( area.left(), area.top(), area.width(), half_height ) : QRect( area.left(), area.bottom() + 1 - half_height, area.width(), half_height );
}

int DropOverlay::findArea( const QPoint& position ) const
{
	if( !rect().contains( position ) )
	{
		return -1;
	}
	return m_has_two_areas && position.y() >= height()/2 ? 1 : 0;
}

void DropOverlay::paintEvent( QPaintEvent* )
{
	const QString texts[3] = { "Open the dropped files", "Close the loaded files and open the dropped files", "Add the dropped files to the loaded files" };
	QPainter painter( this );
	painter.setRenderHint( QPainter::Antialiasing );
	QFont font = painter.font();
	font.setPointSizeF( 18.0 );
	font.setBold( true );
	painter.setFont( font );
	for( int ii = 0; ii < ( m_has_two_areas ? 2 : 1 ); ++ii )
	{
		const bool is_highlighted = ii == m_highlighted_area;
		QColor color = ii == 1 ? QColor( 168, 214, 184 ) : QColor( 176, 200, 232 );
		color.setAlpha( is_highlighted ? 215 : 120 );
		painter.setBrush( color );
		painter.setPen( QPen( is_highlighted ? QColor( 61, 122, 214 ) : QColor( 120, 140, 150 ), is_highlighted ? 2.0 : 1.0, is_highlighted ? Qt::SolidLine : Qt::DotLine ) );
		const QRectF area = QRectF( getArea( ii ) ).adjusted( 1.0, 1.0, -1.0, -1.0 );
		painter.drawRoundedRect( area, 6.0, 6.0 );
		painter.setPen( QColor( 44, 108, 184 ) );
		painter.drawText( area.adjusted( 12.0, 12.0, -12.0, -12.0 ), Qt::AlignCenter | Qt::TextWordWrap, texts[m_has_two_areas ? ii + 1 : 0] );
	}
}
