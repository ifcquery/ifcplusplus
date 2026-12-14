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

#include <QElapsedTimer>
#include "Renderer.h"

//\brief Class Camera: position and view direction. The z axis is always vertical in the picture
class Camera
{
public:
	static constexpr double FIELD_OF_VIEW = 30.0/180.0*3.14159265358979323846;		// vertical

	const vec3& getEye() const { return m_eye; }

	//\brief Vectors with length 1, defined by the picture
	vec3 getViewDirection() const;
	vec3 getRightDirection() const;
	vec3 getUpDirection() const;
	CameraView getView() const;

	//\brief Rotates the camera around a point, that remains at the same position in the picture
	//\param[in] yaw Angle around the z axis
	//\param[in] pitch Change of the angle between the view direction and the horizontal plane. It is limited, so that the model is never upside down
	void rotate( const vec3& center, double yaw, double pitch );
	void move( const vec3& translation );

	//\brief Moves the camera with an animation, so that the complete box is visible. The view direction remains the same
	//\param[in] aspect_ratio Width of the picture divided by its height
	void zoomToBox( const AxisAlignedBox& box, double aspect_ratio );

	//\brief Moves the camera to the current position of the animation. Returns false if there is no animation, or if it is finished now
	bool updateAnimation();

private:
	vec3			m_eye = carve::geom::VECTOR( 10, 10, 10 );		// looks at the origin
	double			m_yaw = -2.356194490192345;						// angle between the x axis and the horizontal part of the view direction
	double			m_pitch = -0.6154797086703874;					// angle between the horizontal plane and the view direction

	bool			m_is_animating = false;
	QElapsedTimer	m_animation_timer;
	vec3			m_animation_start;
	vec3			m_animation_end;
};
