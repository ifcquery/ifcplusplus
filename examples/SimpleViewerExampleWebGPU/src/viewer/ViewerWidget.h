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

#pragma once

#include <memory>
#include <QTimer>
#include <QWidget>
#include "Camera.h"
#include "IntersectionHandler.h"
#include "Renderer.h"

class IfcPlusPlusSystem;

/*\brief Class ViewerWidget: shows the 3D scene of class ViewController, and handles the mouse:
  left button: rotate around the point at the mouse pointer, or select an object with a click (with the Ctrl key: several objects)
  other buttons: move
  wheel: zoom to the point at the mouse pointer
  WebGPU draws directly into the window of this widget, so it must not have child widgets
*/
class ViewerWidget : public QWidget
{
	Q_OBJECT

public:
	explicit ViewerWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );
	~ViewerWidget() override;

	//\brief Zoom to the complete model, or to a part of it
	void zoomToModel();
	void zoomToObjects( const ObjectRange& objects );

	QPaintEngine* paintEngine() const override { return nullptr; }		// this widget is not painted by Qt

signals:
	//\brief Point of the model at the mouse pointer. If a corner is close to the pointer, it is exactly the position of the corner
	void signalCursorCoordinates( double x, double y, double z );

	//\brief There is a problem with WebGPU. An empty text means that it is solved
	void signalError( const QString& text );

protected:
	void paintEvent( QPaintEvent* event ) override;
	void mousePressEvent( QMouseEvent* event ) override;
	void mouseMoveEvent( QMouseEvent* event ) override;
	void mouseReleaseEvent( QMouseEvent* event ) override;
	void wheelEvent( QWheelEvent* event ) override;
	void leaveEvent( QEvent* event ) override;

private:
	void draw();
	void slotSceneReplaced();
	void zoomToBox( const AxisAlignedBox& box );
	double getPixelSize( double distance ) const;
	vec3 getRayDirection( const QPointF& position ) const;
	bool intersectModel( const QPointF& position, IntersectionHandler::Intersection& result ) const;
	void selectObject( bool add_to_selection );
	void updateSnapPoint();

	IfcPlusPlusSystem*			m_system;
	std::unique_ptr<Renderer>	m_renderer;						// is created when the widget is painted for the first time
	bool						m_is_scene_replaced = true;		// the scene has not been sent to the renderer yet
	bool						m_has_error = false;
	Camera						m_camera;
	vec3						m_center;						// point of the model where the mouse has been used last

	// while a mouse button is pressed
	Qt::MouseButton				m_pressed_button = Qt::NoButton;
	QPointF						m_pressed_position;
	QPointF						m_last_position;
	int64_t						m_pressed_object = -1;			// number of the object, -1 if there is no surface
	bool						m_is_dragging = false;

	// the mouse is moved, and no button is pressed
	QTimer						m_snap_timer;
	QPointF						m_snap_position;
};
