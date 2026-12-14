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
#include <QApplication>
#include <QMouseEvent>
#include <osg/GLObjects>
#include "IfcPlusPlusSystem.h"
#include "ViewController.h"
#include "ViewerWidget.h"

namespace
{
	constexpr double FIELD_OF_VIEW = 30.0/180.0*osg::PI;	// vertical
	constexpr double SNAP_DISTANCE = 8.0;					// pixels
}

ViewerWidget::ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent ) : QOpenGLWidget( parent ), m_system( system )
{
	QSurfaceFormat format = QSurfaceFormat::defaultFormat();
	format.setDepthBufferSize( 24 );
	format.setSamples( 4 );
	setFormat( format );
	setMinimumSize( 150, 150 );
	setMouseTracking( true );
	setFocusPolicy( Qt::StrongFocus );

	// the scene is only painted if something has changed, see paintGL. The mouse is handled in this class, so the event handlers of OpenSceneGraph are not used
	m_viewer = new osgViewer::Viewer();
	m_graphics_window = m_viewer->setUpViewerAsEmbeddedInWindow( 0, 0, width(), height() );
	m_viewer->getCamera()->setClearColor( osg::Vec4f( 0.92f, 0.93f, 0.94f, 1.f ) );
	m_viewer->setSceneData( m_system->getViewController()->getRootNode() );
	connect( m_system->getViewController(), &ViewController::signalSceneChanged, this, qOverload<>( &QWidget::update ) );
	connect( m_system, &IfcPlusPlusSystem::signalModelChanged, this, [this]()
	{
		// delete the data of the previous model in the memory of the graphics card
		if( isValid() )
		{
			makeCurrent();
			osg::flushAllDeletedGLObjects( m_graphics_window->getState()->getContextID() );
			doneCurrent();
		}
	} );

	m_snap_timer.setSingleShot( true );
	m_snap_timer.setInterval( 20 );
	connect( &m_snap_timer, &QTimer::timeout, this, &ViewerWidget::updateSnapPoint );
}

ViewerWidget::~ViewerWidget()
{
	makeCurrent();
	m_system->getViewController()->getRootNode()->releaseGLObjects();
	m_viewer = nullptr;		// this closes the graphics window, which deletes all OpenGL objects
	doneCurrent();
}

void ViewerWidget::paintGL()
{
	if( m_camera.updateAnimation() )
	{
		update();
	}
	osg::Camera* camera = m_viewer->getCamera();
	const double pixel_ratio = devicePixelRatioF();
	camera->setViewport( 0, 0, std::max( 1, qRound( width()*pixel_ratio ) ), std::max( 1, qRound( height()*pixel_ratio ) ) );
	camera->setProjectionMatrixAsPerspective( osg::RadiansToDegrees( FIELD_OF_VIEW ), getAspectRatio(), 1.0, 10000.0 );	// near and far plane are computed by OpenSceneGraph
	camera->setViewMatrix( m_camera.getViewMatrix() );
	m_graphics_window->setDefaultFboId( defaultFramebufferObject() );
	m_viewer->frame();
}

double ViewerWidget::getAspectRatio() const
{
	return std::max( 1, width() )/static_cast<double>( std::max( 1, height() ) );
}

void ViewerWidget::zoomToModel()
{
	zoomToNode( m_system->getViewController()->getModelNode() );
}

void ViewerWidget::zoomToNode( const osg::Node* node )
{
	if( node && node->getBound().valid() )
	{
		const double tan_angle = std::tan( 0.5*FIELD_OF_VIEW )*std::min( 1.0, getAspectRatio() );
		m_camera.zoomToBoundingSphere( node->getBound(), 2.0*std::atan( tan_angle ) );
		m_center = node->getBound().center();
		update();
	}
}

osg::Vec3d ViewerWidget::getRayDirection( const QPointF& position ) const
{
	const double pixel_size = 2.0*std::tan( 0.5*FIELD_OF_VIEW )/std::max( 1, height() );	// with the distance 1 to the camera
	osg::Vec3d direction = m_camera.getViewDirection()
		+ m_camera.getRightDirection()*( ( position.x() - 0.5*width() )*pixel_size )
		+ m_camera.getUpDirection()*( ( 0.5*height() - position.y() )*pixel_size );
	direction.normalize();
	return direction;
}

bool ViewerWidget::intersectModel( const QPointF& position, IntersectionHandler::Intersection& result )
{
	return IntersectionHandler::intersect( m_system->getViewController()->getModelNode(), m_camera.getEye(), getRayDirection( position ), result );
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
	m_pressed_node_path.clear();
	if( intersectModel( event->position(), intersection ) )
	{
		m_center = intersection.m_point;
		m_pressed_node_path = intersection.m_node_path;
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
		const double distance = ( m_center - m_camera.getEye() )*m_camera.getViewDirection();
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
	if( m_pressed_button == Qt::LeftButton )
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
	m_pressed_button = Qt::NoButton;
	m_pressed_node_path.clear();
}

void ViewerWidget::selectObject( bool add_to_selection )
{
	// the path to the geometry contains the node of the product and the nodes of all its parent objects
	ViewerObject* object = nullptr;
	if( ViewerModel* model = m_system->getModel() )
	{
		ViewerObject* parent = &model->m_root;
		for( const osg::Node* node : m_pressed_node_path )
		{
			const auto it_child = std::find_if( parent->m_children.begin(), parent->m_children.end(), [node]( const ViewerObject& child ) { return child.m_node == node; } );
			if( it_child != parent->m_children.end() )
			{
				parent = &*it_child;
			}
		}
		object = parent->m_ifc_object ? parent : nullptr;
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

	osg::Vec3d point = intersection.m_point;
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
	emit signalCursorCoordinates( point.x(), point.y(), point.z() );
}
