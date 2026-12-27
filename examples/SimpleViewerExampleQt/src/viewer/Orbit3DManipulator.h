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

#include <QElapsedTimer>
#include <ifcpp/geometry/IncludeCarveHeaders.h>

//\brief Class Orbit3DManipulator: position and view direction of the camera. The z axis is always vertical in the picture
class Orbit3DManipulator
{
public:
	const vec3& getEye() const { return m_eye; }

	//\brief Vectors with length 1, defined by the picture
	vec3 getViewDirection() const;
	vec3 getRightDirection() const;
	vec3 getUpDirection() const { return carve::geom::cross( getRightDirection(), getViewDirection() ); }

	//\brief Rotates the camera around a point, that remains at the same position in the picture
	//\param[in] yaw Angle around the z axis
	//\param[in] pitch Change of the angle between the view direction and the horizontal plane. It is limited, so that the model is never upside down
	void rotate( const vec3& center, double yaw, double pitch );
	void move( const vec3& translation );

	//\brief Moves the camera with an animation, so that the complete sphere is visible. The view direction remains the same
	//\param[in] view_angle Opening angle of the camera, the smaller one of the horizontal and the vertical angle
	void zoomToBoundingSphere( const vec3& center, double radius, double view_angle );

	//\brief Turns the camera with an animation around a point, that remains at the same position in the picture. From above and from below, the y axis points upwards in the picture
	void setViewDirection( const vec3& center, const vec3& direction );

	//\brief Moves the camera to the current position of the animation. Returns false if there is no animation, or if it is finished now
	bool updateAnimation();

private:
	//\brief Position of a point relative to the camera: right, up, and in the view direction
	vec3 getPositionInPicture( const vec3& point ) const;

	//\param[in] point Moves from its current position in the picture to end_position
	void startAnimation( const vec3& point, double end_yaw, double end_pitch, const vec3& end_position, double duration );

	vec3			m_eye = carve::geom::VECTOR( 10, 10, 10 );		// looks at the origin
	double			m_yaw = -2.356194490192345;						// angle between the x axis and the horizontal part of the view direction
	double			m_pitch = -0.6154797086703874;					// angle between the horizontal plane and the view direction

	bool			m_is_animating = false;
	QElapsedTimer	m_animation_timer;
	double			m_animation_duration = 0.0;						// milliseconds
	vec3			m_animation_point;
	double			m_animation_start_yaw = 0.0;
	double			m_animation_end_yaw = 0.0;
	double			m_animation_start_pitch = 0.0;
	double			m_animation_end_pitch = 0.0;
	vec3			m_animation_start_position;						// of m_animation_point in the picture
	vec3			m_animation_end_position;
};
