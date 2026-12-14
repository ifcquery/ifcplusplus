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

#pragma once

#include <QOpenGLWidget>
#include <QTimer>
#include <osgViewer/GraphicsWindow>
#include <osgViewer/Viewer>
#include "IntersectionHandler.h"
#include "Orbit3DManipulator.h"

class IfcPlusPlusSystem;

/*\brief Class ViewerWidget: shows the 3D scene of class ViewController, and handles the mouse:
  left button: rotate around the point at the mouse pointer, or select an object with a click (with the Ctrl key: several objects)
  middle and right button: move
  wheel: zoom to the point at the mouse pointer
*/
class ViewerWidget : public QOpenGLWidget
{
	Q_OBJECT

public:
	explicit ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );
	~ViewerWidget() override;

	//\brief Zoom to the complete model, or to a part of it
	void zoomToModel();
	void zoomToNode( const osg::Node* node );

signals:
	//\brief Point of the model at the mouse pointer. If a corner is close to the pointer, it is exactly the position of the corner
	void signalCursorCoordinates( double x, double y, double z );

protected:
	void paintGL() override;
	void mousePressEvent( QMouseEvent* event ) override;
	void mouseMoveEvent( QMouseEvent* event ) override;
	void mouseReleaseEvent( QMouseEvent* event ) override;
	void wheelEvent( QWheelEvent* event ) override;
	void leaveEvent( QEvent* event ) override;

private:
	double getAspectRatio() const;
	osg::Vec3d getRayDirection( const QPointF& position ) const;
	bool intersectModel( const QPointF& position, IntersectionHandler::Intersection& result );
	void selectObject( bool add_to_selection );
	void updateSnapPoint();

	IfcPlusPlusSystem*							m_system;
	osg::ref_ptr<osgViewer::Viewer>				m_viewer;
	osg::ref_ptr<osgViewer::GraphicsWindow>		m_graphics_window;
	Orbit3DManipulator							m_camera;
	osg::Vec3d									m_center;				// point of the model where the mouse has been used last

	// while a mouse button is pressed
	Qt::MouseButton								m_pressed_button = Qt::NoButton;
	QPointF										m_pressed_position;
	QPointF										m_last_position;
	osg::NodePath								m_pressed_node_path;	// empty if there is no surface
	bool										m_is_dragging = false;

	// the mouse is moved, and no button is pressed
	QTimer										m_snap_timer;
	QPointF										m_snap_position;
};
