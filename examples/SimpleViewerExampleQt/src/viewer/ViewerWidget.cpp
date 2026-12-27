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
#include <cmath>
#include <functional>
#include <QApplication>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPainter>
#include "IfcPlusPlusSystem.h"
#include "ViewController.h"
#include "ViewerWidget.h"

namespace
{
	constexpr double FIELD_OF_VIEW = 30.0/180.0*3.14159265358979323846;	// vertical
	constexpr double SNAP_DISTANCE = 8.0;									// pixels
	constexpr int CUBE_MARGIN = 4;											// distance of the navigation cube to the border

	//\brief Picture on top of the 3D view. The mouse events go to the 3D view
	class PaintedWidget : public QWidget
	{
	public:
		PaintedWidget( QWidget* parent, const std::function<void( QPainter& )>& paint ) : QWidget( parent ), m_paint( paint )
		{
			setAttribute( Qt::WA_TransparentForMouseEvents );
		}

	protected:
		void paintEvent( QPaintEvent* ) override
		{
			QPainter painter( this );
			m_paint( painter );
		}

	private:
		std::function<void( QPainter& )> m_paint;
	};
}

ViewerWidget::ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent ) : QOpenGLWidget( parent ), m_system( system )
{
	QSurfaceFormat format = QSurfaceFormat::defaultFormat();
	format.setRenderableType( QSurfaceFormat::OpenGL );
	format.setVersion( 3, 3 );
	format.setProfile( QSurfaceFormat::CoreProfile );
	format.setOption( QSurfaceFormat::DeprecatedFunctions );	// otherwise some drivers draw no lines that are wider than one pixel
	format.setDepthBufferSize( 24 );
	format.setSamples( 4 );
	setFormat( format );
	setMinimumSize( 150, 150 );
	setMouseTracking( true );
	setFocusPolicy( Qt::StrongFocus );

	// the scene is only painted if something has changed. The OpenGL objects of models that are not shown any more are deleted when the next picture is painted
	connect( m_system->getViewController(), &ViewController::signalSceneChanged, this, qOverload<>( &QWidget::update ) );
	connect( m_system, &IfcPlusPlusSystem::signalModelChanged, this, qOverload<>( &QWidget::update ) );

	m_snap_timer.setSingleShot( true );
	m_snap_timer.setInterval( 20 );
	connect( &m_snap_timer, &QTimer::timeout, this, &ViewerWidget::updateSnapPoint );

	m_cube_widget = new PaintedWidget( this, [this]( QPainter& painter )
	{
		painter.setRenderHint( QPainter::SmoothPixmapTransform );
		painter.drawImage( QRectF( 0, 0, NavigationCube::SIZE, NavigationCube::SIZE ), m_cube.getImage() );
	} );

	// the sides of the selected area are dashed lines
	m_area_widget = new PaintedWidget( this, [this]( QPainter& painter )
	{
		const QRectF area = QRectF( m_pressed_position, m_last_position ).normalized().adjusted( 0.5, 0.5, -0.5, -0.5 );
		painter.setPen( QPen( Qt::white, 1.0 ) );
		painter.drawRect( area );
		QPen dashes( QColor( 0x30, 0x30, 0x30 ), 1.0 );
		dashes.setDashPattern( { 6.0, 6.0 } );
		painter.setPen( dashes );
		painter.drawRect( area );
	} );
	m_area_widget->hide();
}

ViewerWidget::~ViewerWidget()
{
	releaseRenderer();
	if( context() )
	{
		// the context is deleted by the base class, when the members of this class do not exist any more
		disconnect( context(), &QOpenGLContext::aboutToBeDestroyed, this, nullptr );
	}
}

void ViewerWidget::initializeGL()
{
	m_renderer.initialize();

	// the context is deleted for example if the widget is moved to another window
	connect( context(), &QOpenGLContext::aboutToBeDestroyed, this, &ViewerWidget::releaseRenderer, Qt::UniqueConnection );
}

void ViewerWidget::releaseRenderer()
{
	if( context() && isValid() )
	{
		makeCurrent();
		m_renderer.release();
		doneCurrent();
	}
}

void ViewerWidget::paintGL()
{
	if( m_camera.updateAnimation() )
	{
		update();
	}
	const double pixel_ratio = devicePixelRatioF();
	Renderer::Camera camera;
	camera.m_eye = m_camera.getEye();
	camera.m_view_direction = m_camera.getViewDirection();
	camera.m_right_direction = m_camera.getRightDirection();
	camera.m_up_direction = m_camera.getUpDirection();
	camera.m_field_of_view = FIELD_OF_VIEW;
	camera.m_width = std::max( 1, qRound( width()*pixel_ratio ) );
	camera.m_height = std::max( 1, qRound( height()*pixel_ratio ) );
	const ViewController* view_controller = m_system->getViewController();
	m_renderer.draw( view_controller->getModelScenes(), view_controller->getOtherScenes(), camera, view_controller->getSettings() );
	updateCube();
}

void ViewerWidget::resizeEvent( QResizeEvent* event )
{
	QOpenGLWidget::resizeEvent( event );
	m_cube_widget->setGeometry( CUBE_MARGIN, CUBE_MARGIN, NavigationCube::SIZE, NavigationCube::SIZE );
	m_area_widget->setGeometry( rect() );
}

//\brief Paints the cube again if the view direction or the highlighted part has changed
void ViewerWidget::updateCube()
{
	m_cube.update( m_camera.getRightDirection(), m_camera.getUpDirection(), m_pressed_cube_part >= 0 ? m_pressed_cube_part : m_hovered_cube_part, devicePixelRatioF() );
	if( m_cube.getImage().cacheKey() != m_cube_picture_key )
	{
		m_cube_picture_key = m_cube.getImage().cacheKey();
		m_cube_widget->update();
	}
}

int ViewerWidget::findCubePart( const QPointF& position ) const
{
	return m_cube.findPart( position - QPointF( CUBE_MARGIN, CUBE_MARGIN ) );
}

void ViewerWidget::setAreaSelection( bool is_on )
{
	m_is_area_selection_on = is_on;
	resetCursor();
}

void ViewerWidget::resetCursor()
{
	setCursor( m_is_area_selection_on ? Qt::CrossCursor : Qt::ArrowCursor );
}

double ViewerWidget::getAspectRatio() const
{
	return std::max( 1, width() )/static_cast<double>( std::max( 1, height() ) );
}

void ViewerWidget::zoomToModel()
{
	AxisAlignedBox box;
	for( const SceneData* scene : m_system->getViewController()->getModelScenes() )
	{
		box.extend( scene->getBox() );
	}
	zoomToBox( box );
}

void ViewerWidget::zoomToObject( const ViewerObject* object )
{
	if( object && object->m_range.m_scene )
	{
		zoomToBox( object->m_range.m_scene->getBox( object->m_range.m_begin, object->m_range.m_end ) );
	}
}

void ViewerWidget::zoomToBox( const AxisAlignedBox& box )
{
	if( box.isEmpty() )
	{
		return;
	}
	const double tan_angle = std::tan( 0.5*FIELD_OF_VIEW )*std::min( 1.0, getAspectRatio() );
	m_center = carve::geom::VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	m_camera.zoomToBoundingSphere( m_center, 0.5*box.diagonal(), 2.0*std::atan( tan_angle ) );
	update();
}

vec3 ViewerWidget::getRayDirection( const QPointF& position ) const
{
	const double pixel_size = 2.0*std::tan( 0.5*FIELD_OF_VIEW )/std::max( 1, height() );	// with the distance 1 to the camera
	vec3 direction = m_camera.getViewDirection()
		+ m_camera.getRightDirection()*( ( position.x() - 0.5*width() )*pixel_size )
		+ m_camera.getUpDirection()*( ( 0.5*height() - position.y() )*pixel_size );
	return direction.normalized();
}

bool ViewerWidget::intersectModel( const QPointF& position, IntersectionHandler::Intersection& result )
{
	return IntersectionHandler::intersect( m_system->getViewController()->getModelScenes(), m_camera.getEye(), getRayDirection( position ), result );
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

	// dragging the cube rotates the view around the point that has been used last
	m_has_pressed_intersection = false;
	m_pressed_cube_part = m_pressed_button == Qt::LeftButton ? findCubePart( event->position() ) : -1;
	m_is_selecting_area = m_is_area_selection_on && m_pressed_button == Qt::LeftButton && m_pressed_cube_part < 0;
	if( m_pressed_cube_part >= 0 )
	{
		updateCube();
		return;
	}
	m_has_pressed_intersection = intersectModel( event->position(), m_pressed_intersection );
	if( m_has_pressed_intersection )
	{
		m_center = m_pressed_intersection.m_point;
	}
	if( m_is_selecting_area )
	{
		return;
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
		const int cube_part = findCubePart( event->position() );
		if( cube_part != m_hovered_cube_part )
		{
			m_hovered_cube_part = cube_part;
			updateCube();
		}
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
	if( m_is_selecting_area )
	{
		m_area_widget->show();
		m_area_widget->update();
		return;
	}
	if( m_pressed_button == Qt::LeftButton )
	{
		m_camera.rotate( m_center, -10.4*movement.x()/width(), -4.4*movement.y()/height() );
	}
	else
	{
		// the point at the mouse pointer moves with it
		setCursor( Qt::ClosedHandCursor );
		const double distance = carve::geom::dot( m_center - m_camera.getEye(), m_camera.getViewDirection() );
		const double pixel_size = 2.0*std::tan( 0.5*FIELD_OF_VIEW )/height()*std::max( distance, 0.1 );
		m_camera.move( ( m_camera.getUpDirection()*movement.y() - m_camera.getRightDirection()*movement.x() )*pixel_size );
	}
	update();
}

void ViewerWidget::mouseReleaseEvent( QMouseEvent* event )
{
	if( event->button() != m_pressed_button )
	{
		return;
	}
	if( m_pressed_cube_part >= 0 )
	{
		if( !m_is_dragging )
		{
			m_camera.setViewDirection( m_center, NavigationCube::getViewDirection( m_pressed_cube_part ) );
			update();
		}
	}
	else if( m_is_selecting_area && m_is_dragging )
	{
		selectArea( QRectF( m_pressed_position, event->position() ).normalized() );
	}
	else if( m_pressed_button == Qt::LeftButton )
	{
		m_system->getViewController()->hideRotateCenter();
		if( !m_is_dragging )
		{
			selectObject( event->modifiers() & Qt::ControlModifier );
		}
	}
	resetCursor();
	m_pressed_button = Qt::NoButton;
	m_has_pressed_intersection = false;
	m_pressed_cube_part = -1;
	m_is_selecting_area = false;
	m_area_widget->hide();
	updateCube();
}

void ViewerWidget::selectObject( bool add_to_selection )
{
	ViewerObject* object = nullptr;
	for( const std::unique_ptr<ViewerModel>& model : m_system->getModels() )
	{
		if( m_has_pressed_intersection && m_pressed_intersection.m_scene == &model->m_scene )
		{
			object = model->findObject( m_pressed_intersection.m_object );
		}
	}
	if( object && !object->m_ifc_object )
	{
		object = nullptr;		// the group of the objects that are not in the spatial structure
	}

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

//\brief Selects all visible objects with a part in the pyramid of the area, in front of the camera
void ViewerWidget::selectArea( const QRectF& area )
{
	const vec3 eye = m_camera.getEye();
	const vec3 view_direction = m_camera.getViewDirection();
	const vec3 center_direction = getRayDirection( area.center() );
	const QPointF corners[4] = { area.topLeft(), area.topRight(), area.bottomRight(), area.bottomLeft() };
	std::vector<IntersectionHandler::HalfSpace> half_spaces = { { view_direction, carve::geom::dot( view_direction, eye ) } };
	for( int ii = 0; ii < 4; ++ii )
	{
		vec3 normal = carve::geom::cross( getRayDirection( corners[ii] ), getRayDirection( corners[( ii + 1 )%4] ) );
		if( carve::geom::dot( normal, center_direction ) < 0.0 )
		{
			normal = normal*-1.0;
		}
		half_spaces.push_back( { normal, carve::geom::dot( normal, eye ) } );
	}

	std::vector<ViewerObject*> selection;
	for( const std::unique_ptr<ViewerModel>& model : m_system->getModels() )
	{
		for( const uint32_t number : IntersectionHandler::findObjects( model->m_scene, half_spaces, m_system->getViewController()->getSettings().m_show_lines ) )
		{
			ViewerObject* object = model->findObject( number );
			if( object && object->m_ifc_object )
			{
				selection.push_back( object );
			}
		}
	}
	m_system->setSelectedObjects( selection );
}

void ViewerWidget::wheelEvent( QWheelEvent* event )
{
	const double steps = event->angleDelta().y()/120.0;
	if( steps == 0.0 )
	{
		event->ignore();
		return;
	}

	// the distance is reduced or increased by the same factor with each step, so the original position is reached again with the opposite direction
	IntersectionHandler::Intersection intersection;
	if( intersectModel( event->position(), intersection ) )
	{
		m_center = intersection.m_point;
	}
	const double distance = ( m_center - m_camera.getEye() ).length();
	m_camera.move( getRayDirection( event->position() )*( distance*( 1.0 - std::pow( 1.5, -steps ) ) ) );
	update();
}

void ViewerWidget::leaveEvent( QEvent* event )
{
	m_snap_timer.stop();
	m_system->getViewController()->hideSnapPoint();
	m_hovered_cube_part = -1;
	updateCube();
	QOpenGLWidget::leaveEvent( event );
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
	const double pixel_size = 2.0*std::tan( 0.5*FIELD_OF_VIEW )/height()*( point - m_camera.getEye() ).length();
	if( ( intersection.m_vertex - point ).length() < SNAP_DISTANCE*pixel_size )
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
