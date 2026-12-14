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
#include <cmath>
#include <QApplication>
#include <QFile>
#include <QMouseEvent>
#include "IfcPlusPlusSystem.h"
#include "ViewController.h"
#include "ViewerWidget.h"

namespace
{
	constexpr double SNAP_DISTANCE = 8.0;		// pixels

	std::string readShaderCode()
	{
		QFile file( ":shaders.wgsl" );
		return file.open( QFile::ReadOnly ) ? file.readAll().toStdString() : std::string();
	}
}

ViewerWidget::ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent ) : QWidget( parent ), m_system( system )
{
	// own window for WebGPU, that is not painted by Qt
	setAttribute( Qt::WA_DontCreateNativeAncestors );
	setAttribute( Qt::WA_NativeWindow );
	setAttribute( Qt::WA_PaintOnScreen );
	setAttribute( Qt::WA_NoSystemBackground );
	setMinimumSize( 150, 150 );
	setMouseTracking( true );
	setFocusPolicy( Qt::StrongFocus );

	// the scene is only drawn if something has changed
	const ViewController* view_controller = m_system->getViewController();
	connect( view_controller, &ViewController::signalSceneChanged, this, qOverload<>( &QWidget::update ) );
	connect( view_controller, &ViewController::signalSceneReplaced, this, &ViewerWidget::slotSceneReplaced );

	m_snap_timer.setSingleShot( true );
	m_snap_timer.setInterval( 20 );
	connect( &m_snap_timer, &QTimer::timeout, this, &ViewerWidget::updateSnapPoint );
}

ViewerWidget::~ViewerWidget() = default;

void ViewerWidget::slotSceneReplaced()
{
	m_is_scene_replaced = true;
	if( m_renderer && !m_system->getViewController()->getScene() )
	{
		m_renderer->setScene( Renderer::MODEL_LAYER, nullptr );		// frees the memory of the graphics card before the next model is loaded
	}
}

void ViewerWidget::paintEvent( QPaintEvent* )
{
	try
	{
		draw();
		if( m_has_error )
		{
			m_has_error = false;
			emit signalError( QString() );
		}
	}
	catch( const std::exception& e )
	{
		// try it again when the widget is painted the next time
		m_renderer.reset();
		m_has_error = true;
		emit signalError( QString::fromStdString( e.what() ) );
	}
}

void ViewerWidget::draw()
{
	const double pixel_ratio = devicePixelRatioF();
	const uint32_t width_pixels = static_cast<uint32_t>( std::max( 1, qRound( width()*pixel_ratio ) ) );
	const uint32_t height_pixels = static_cast<uint32_t>( std::max( 1, qRound( height()*pixel_ratio ) ) );

	const ViewController* view_controller = m_system->getViewController();
	if( !m_renderer || m_renderer->isDeviceLost() )
	{
		m_renderer.reset();		// there can only be one for each window
		m_renderer = std::make_unique<Renderer>( readShaderCode(), reinterpret_cast<void*>( winId() ) );
		m_renderer->setScene( Renderer::MARKER_LAYER, &view_controller->getMarkers() );
		m_is_scene_replaced = true;
	}
	if( m_is_scene_replaced )
	{
		m_renderer->setScene( Renderer::MODEL_LAYER, view_controller->getScene() );
		m_is_scene_replaced = false;
	}
	m_renderer->setObjectStates( Renderer::MODEL_LAYER, view_controller->getObjectStates() );
	m_renderer->setObjectStates( Renderer::MARKER_LAYER, view_controller->getMarkerStates() );

	const bool is_animating = m_camera.updateAnimation();
	const bool is_drawn = m_renderer->drawToWindow( m_camera.getView(), view_controller->getRenderSettings(), width_pixels, height_pixels );
	if( !is_drawn )
	{
		QTimer::singleShot( 50, this, qOverload<>( &QWidget::update ) );
	}
	else if( is_animating )
	{
		update();
	}
}

//\brief Size of a pixel in the model
double ViewerWidget::getPixelSize( double distance ) const
{
	return 2.0*std::tan( 0.5*Camera::FIELD_OF_VIEW )/height()*distance;
}

void ViewerWidget::zoomToModel()
{
	zoomToBox( m_system->getViewController()->getVisibleBox() );
}

void ViewerWidget::zoomToObjects( const ObjectRange& objects )
{
	zoomToBox( m_system->getViewController()->getVisibleBox( objects ) );
}

void ViewerWidget::zoomToBox( const AxisAlignedBox& box )
{
	if( !box.isEmpty() )
	{
		m_camera.zoomToBox( box, width()/static_cast<double>( height() ) );
		m_center = carve::geom::VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
		update();
	}
}

vec3 ViewerWidget::getRayDirection( const QPointF& position ) const
{
	const double pixel_size = getPixelSize( 1.0 );
	const vec3 direction = m_camera.getViewDirection()
		+ m_camera.getRightDirection()*( ( position.x() - 0.5*width() )*pixel_size )
		+ m_camera.getUpDirection()*( ( 0.5*height() - position.y() )*pixel_size );
	return direction.normalized();
}

bool ViewerWidget::intersectModel( const QPointF& position, IntersectionHandler::Intersection& result ) const
{
	const ViewController* view_controller = m_system->getViewController();
	const SceneData* scene = view_controller->getScene();
	const auto is_visible = [view_controller]( uint32_t object ) { return view_controller->isVisible( object ); };
	return scene && IntersectionHandler::intersect( *scene, is_visible, m_camera.getEye(), getRayDirection( position ), result );
}

void ViewerWidget::mousePressEvent( QMouseEvent* event )
{
	if( m_pressed_button != Qt::NoButton )
	{
		return;
	}
	m_pressed_button = event->button();
	m_pressed_position = event->position();
	m_last_position = event->position();
	m_is_dragging = false;
	m_snap_timer.stop();
	m_system->getViewController()->hideSnapPoint();

	IntersectionHandler::Intersection intersection;
	m_pressed_object = -1;
	if( intersectModel( event->position(), intersection ) )
	{
		m_center = intersection.m_point;
		m_pressed_object = intersection.m_object;
	}
	if( m_pressed_button == Qt::LeftButton )
	{
		m_system->getViewController()->showRotateCenter( m_center, 0.1*( m_center - m_camera.getEye() ).length() );
	}
	else
	{
		setCursor( Qt::OpenHandCursor );
	}
}

void ViewerWidget::mouseMoveEvent( QMouseEvent* event )
{
	if( m_pressed_button == Qt::NoButton )
	{
		m_snap_position = event->position();
		if( !m_snap_timer.isActive() )
		{
			m_snap_timer.start();
		}
		return;
	}

	if( !m_is_dragging && ( event->position() - m_pressed_position ).manhattanLength() < QApplication::startDragDistance()*0.5 )
	{
		return;		// small movements are possible during a click
	}
	m_is_dragging = true;
	const QPointF movement = event->position() - m_last_position;
	m_last_position = event->position();
	if( m_pressed_button == Qt::LeftButton )
	{
		m_camera.rotate( m_center, -10.4*movement.x()/width(), -4.4*movement.y()/height() );
	}
	else
	{
		// the point at the mouse pointer moves with it
		setCursor( Qt::ClosedHandCursor );
		const double distance = carve::geom::dot( m_center - m_camera.getEye(), m_camera.getViewDirection() );
		m_camera.move( ( m_camera.getUpDirection()*movement.y() - m_camera.getRightDirection()*movement.x() )*getPixelSize( std::max( distance, 0.1 ) ) );
	}
	update();
}

void ViewerWidget::mouseReleaseEvent( QMouseEvent* event )
{
	if( event->button() != m_pressed_button )
	{
		return;
	}
	m_pressed_button = Qt::NoButton;
	if( event->button() == Qt::LeftButton )
	{
		m_system->getViewController()->hideRotateCenter();
		if( !m_is_dragging )
		{
			selectObject( event->modifiers() & Qt::ControlModifier );
		}
	}
	else
	{
		unsetCursor();
	}
}

void ViewerWidget::selectObject( bool add_to_selection )
{
	ViewerModel* model = m_system->getModel();
	ViewerObject* object = model && m_pressed_object >= 0 ? model->findObject( static_cast<uint32_t>( m_pressed_object ) ) : nullptr;
	std::vector<ViewerObject*> selection;
	if( add_to_selection )
	{
		selection = m_system->getSelectedObjects();
	}
	const auto it_object = std::find( selection.begin(), selection.end(), object );
	if( it_object != selection.end() )
	{
		selection.erase( it_object );
	}
	else if( object )
	{
		selection.push_back( object );
	}
	m_system->setSelectedObjects( selection );
}

void ViewerWidget::wheelEvent( QWheelEvent* event )
{
	const double steps = event->angleDelta().y()/120.0;
	IntersectionHandler::Intersection intersection;
	if( intersectModel( event->position(), intersection ) )
	{
		m_center = intersection.m_point;
	}

	// the distance is changed by the same factor with each step, so a step in the opposite direction leads back to the original position
	const double distance = ( m_center - m_camera.getEye() ).length();
	m_camera.move( getRayDirection( event->position() )*( distance*( 1.0 - std::pow( 1.5, -steps ) ) ) );
	update();
}

void ViewerWidget::leaveEvent( QEvent* event )
{
	m_snap_timer.stop();
	m_system->getViewController()->hideSnapPoint();
	QWidget::leaveEvent( event );
}

void ViewerWidget::updateSnapPoint()
{
	IntersectionHandler::Intersection intersection;
	if( !intersectModel( m_snap_position, intersection ) )
	{
		m_system->getViewController()->hideSnapPoint();
		return;
	}

	vec3 point = intersection.m_point;
	if( ( intersection.m_vertex - point ).length() < SNAP_DISTANCE*getPixelSize( ( point - m_camera.getEye() ).length() ) )
	{
		point = intersection.m_vertex;
		m_system->getViewController()->showSnapPoint( point );
	}
	else
	{
		m_system->getViewController()->hideSnapPoint();
	}
	emit signalCursorCoordinates( point.x, point.y, point.z );
}
