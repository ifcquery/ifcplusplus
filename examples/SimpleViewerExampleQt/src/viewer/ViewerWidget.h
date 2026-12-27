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
#include "IntersectionHandler.h"
#include "NavigationCube.h"
#include "Orbit3DManipulator.h"
#include "Renderer.h"

class IfcPlusPlusSystem;
struct ViewerObject;

/*\brief Class ViewerWidget: shows the 3D scenes of class ViewController, and handles the mouse:
  left button: rotate around the point at the mouse pointer, or select an object with a click (with the Ctrl key: several objects).
    With area selection: select all objects in a rectangle
  middle and right button: move
  wheel: zoom to the point at the mouse pointer
  navigation cube in the upper left corner: a click on a face or corner changes the view direction
*/
class ViewerWidget : public QOpenGLWidget
{
	Q_OBJECT

public:
	explicit ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );
	~ViewerWidget() override;

	//\brief Zoom to the complete model, or to a part of it
	void zoomToModel();
	void zoomToObject( const ViewerObject* object );

	//\brief With the left mouse button, a rectangle is drawn, instead of rotating the view
	void setAreaSelection( bool is_on );

signals:
	//\brief Point of the model at the mouse pointer. If a corner is close to the pointer, it is exactly the position of the corner
	void signalCursorCoordinates( double x, double y, double z );

protected:
	void initializeGL() override;
	void paintGL() override;
	void mousePressEvent( QMouseEvent* event ) override;
	void mouseMoveEvent( QMouseEvent* event ) override;
	void mouseReleaseEvent( QMouseEvent* event ) override;
	void wheelEvent( QWheelEvent* event ) override;
	void leaveEvent( QEvent* event ) override;
	void resizeEvent( QResizeEvent* event ) override;

private:
	double getAspectRatio() const;
	void zoomToBox( const AxisAlignedBox& box );
	vec3 getRayDirection( const QPointF& position ) const;
	bool intersectModel( const QPointF& position, IntersectionHandler::Intersection& result );
	void selectObject( bool add_to_selection );
	void selectArea( const QRectF& area );
	void updateSnapPoint();
	void releaseRenderer();
	void resetCursor();
	int findCubePart( const QPointF& position ) const;
	void updateCube();

	IfcPlusPlusSystem*							m_system;
	Renderer									m_renderer;
	Orbit3DManipulator							m_camera;
	vec3										m_center = carve::geom::VECTOR( 0, 0, 0 );		// point of the model where the mouse has been used last
	NavigationCube								m_cube;
	QWidget*									m_cube_widget;			// shows the picture of m_cube
	qint64										m_cube_picture_key = 0;	// of the picture that m_cube_widget shows
	int											m_hovered_cube_part = -1;
	QWidget*									m_area_widget;			// shows the rectangle of the area selection
	bool										m_is_area_selection_on = false;

	// while a mouse button is pressed
	Qt::MouseButton								m_pressed_button = Qt::NoButton;
	QPointF										m_pressed_position;
	QPointF										m_last_position;
	IntersectionHandler::Intersection			m_pressed_intersection;
	bool										m_has_pressed_intersection = false;
	bool										m_is_dragging = false;
	int											m_pressed_cube_part = -1;
	bool										m_is_selecting_area = false;

	// the mouse is moved, and no button is pressed
	QTimer										m_snap_timer;
	QPointF										m_snap_position;
};
