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
#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QStringList>
#include "PolygonFill.h"
#include "TextGeometry.h"

namespace
{
	constexpr int FONT_SIZE = 32;		// arcs are replaced by lines that are exact enough for this size
}

TextTriangles createTextTriangles( const std::string& text )
{
	QFont font( "Arial" );
	font.setPixelSize( FONT_SIZE );
	font.setHintingPreference( QFont::PreferNoHinting );
	const QFontMetricsF metrics( font );
	TextTriangles result;
	double y = 0.0;
	for( const QString& line : QString::fromStdString( text ).split( '\n' ) )
	{
		QPainterPath path;
		path.addText( 0.0, y, font, line );
		std::vector<FillEdge> edges;
		const auto get_point = []( const QPointF& point ) { return carve::geom::VECTOR( point.x()/FONT_SIZE, -point.y()/FONT_SIZE ); };		// y points downwards in the path
		for( const QPolygonF& polygon : path.toSubpathPolygons() )
		{
			for( qsizetype ii = 1; ii < polygon.size(); ++ii )
			{
				edges.push_back( { get_point( polygon[ii - 1] ), get_point( polygon[ii] ) } );
			}
		}
		fillPolygons( edges, FillRule::NON_ZERO, result.m_points );
		result.m_width = std::max( result.m_width, metrics.horizontalAdvance( line )/FONT_SIZE );
		y += metrics.lineSpacing();
	}
	return result;
}
