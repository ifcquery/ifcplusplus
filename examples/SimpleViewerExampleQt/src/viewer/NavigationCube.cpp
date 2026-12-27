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
#include <QPainter>
#include "NavigationCube.h"

using carve::geom::VECTOR;
using carve::geom::cross;
using carve::geom::dot;

namespace
{
	constexpr int NUM_FACES = 6;			// +X, -X, +Y, -Y, +Z, -Z
	constexpr int NUM_PARTS = 14;			// faces and corners
	constexpr double CORNER_SIZE = 0.5;		// the cube has the size 2
	constexpr double SCALE = NavigationCube::SIZE/3.15;

	//\brief Vector from the center of the cube to the center of a face or corner
	vec3 getOutwardDirection( int part )
	{
		vec3 direction = VECTOR( 0, 0, 0 );
		if( part < NUM_FACES )
		{
			direction.v[part/2] = part%2 == 0 ? 1.0 : -1.0;
			return direction;
		}
		const int corner = part - NUM_FACES;
		return VECTOR( corner & 1 ? 1 : -1, corner & 2 ? 1 : -1, corner & 4 ? 1 : -1 );
	}

	//\brief Faces are octagons, because the corners of the cube are cut off
	std::vector<vec3> getCorners( int part )
	{
		const vec3 direction = getOutwardDirection( part );
		std::vector<vec3> corners;
		if( part >= NUM_FACES )
		{
			for( int axis = 0; axis < 3; ++axis )
			{
				corners.push_back( direction );
				corners.back().v[axis] *= 1.0 - CORNER_SIZE;
			}
			return corners;
		}
		const int axis1 = ( part/2 + 1 )%3;
		const int axis2 = ( part/2 + 2 )%3;
		const double size = 1.0 - CORNER_SIZE;
		for( const auto& [x, y] : { std::pair( 1.0, -size ), std::pair( 1.0, size ), std::pair( size, 1.0 ), std::pair( -size, 1.0 ), std::pair( -1.0, size ), std::pair( -1.0, -size ), std::pair( -size, -1.0 ), std::pair( size, -1.0 ) } )
		{
			corners.push_back( direction );
			corners.back().v[axis1] = x;
			corners.back().v[axis2] = y;
		}
		return corners;
	}
}

vec3 NavigationCube::getViewDirection( int part )
{
	return getOutwardDirection( part ).normalized()*-1.0;
}

void NavigationCube::update( const vec3& right, const vec3& up, int highlighted_part, double pixel_ratio )
{
	const int image_size = qRound( SIZE*pixel_ratio );
	if( m_image.width() == image_size && m_highlighted_part == highlighted_part && ( m_right - right ).length2() + ( m_up - up ).length2() < 1.0e-12 )
	{
		return;
	}
	m_right = right;
	m_up = up;
	m_highlighted_part = highlighted_part;
	m_image = QImage( image_size, image_size, QImage::Format_RGBA8888_Premultiplied );
	m_image.fill( Qt::transparent );
	QPainter painter( &m_image );
	painter.setRenderHint( QPainter::Antialiasing );
	const double scale = image_size/static_cast<double>( SIZE );
	painter.scale( scale, scale );
	const QTransform image_transform = painter.transform();

	const auto getVector = [&]( const vec3& vector ) { return QPointF( SCALE*dot( vector, right ), -SCALE*dot( vector, up ) ); };
	const QPointF center( 0.5*SIZE, 0.5*SIZE );
	const vec3 to_camera = cross( right, up );
	m_visible_parts.clear();
	for( int part = 0; part < NUM_PARTS; ++part )
	{
		const vec3 direction = getOutwardDirection( part );
		const double cos_angle = dot( direction.normalized(), to_camera );
		if( cos_angle < 0.01 )
		{
			continue;		// at the back side
		}
		QPolygonF polygon;
		for( const vec3& corner : getCorners( part ) )
		{
			polygon.append( center + getVector( corner ) );
		}
		const int brightness = 205 + qRound( 45*cos_angle );
		painter.setPen( QPen( QColor( 110, 120, 130, 220 ), 1.0 ) );
		painter.setBrush( part == highlighted_part ? QColor( 255, 214, 92, 240 ) : QColor( brightness, brightness, brightness, 215 ) );
		painter.drawPolygon( polygon );
		m_visible_parts.push_back( { part, polygon } );

		if( part < NUM_FACES )
		{
			// the text is in the plane of the face
			static const char* const names[NUM_FACES] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
			static const QColor colors[3] = { QColor( 200, 40, 40 ), QColor( 20, 135, 40 ), QColor( 40, 70, 210 ) };
			constexpr double TEXT_SIZE = 40.0;		// the text is scaled, so that it is exact for each direction
			const vec3 text_up = part/2 == 2 ? VECTOR( 0, 1, 0 ) : VECTOR( 0, 0, 1 );
			const QPointF x_axis = getVector( cross( text_up, direction ) )*( 0.85/TEXT_SIZE );
			const QPointF y_axis = getVector( text_up )*( -0.85/TEXT_SIZE );
			const QPointF face_center = center + getVector( direction );
			painter.setTransform( QTransform( x_axis.x(), x_axis.y(), y_axis.x(), y_axis.y(), face_center.x(), face_center.y() )*image_transform );
			QFont font( "Segoe UI" );
			font.setPixelSize( qRound( TEXT_SIZE ) );
			font.setBold( true );
			painter.setFont( font );
			painter.setPen( colors[part/2] );
			painter.drawText( QRectF( -60, -30, 120, 60 ), Qt::AlignCenter, names[part] );
			painter.setTransform( image_transform );
		}
	}
}

int NavigationCube::findPart( const QPointF& position ) const
{
	const auto it_part = std::find_if( m_visible_parts.begin(), m_visible_parts.end(), [&]( const VisiblePart& part ) { return part.m_polygon.containsPoint( position, Qt::OddEvenFill ); } );
	return it_part == m_visible_parts.end() ? -1 : it_part->m_part;
}
