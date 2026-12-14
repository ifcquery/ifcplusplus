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
#include "Camera.h"

using carve::geom::VECTOR;
using carve::geom::cross;
using carve::geom::dot;

namespace
{
	constexpr double PI = 3.14159265358979323846;

	//\param[in] axis Vector with length 1
	vec3 rotateVector( const vec3& vector, const vec3& axis, double angle )
	{
		return vector*std::cos( angle ) + cross( axis, vector )*std::sin( angle ) + axis*( dot( axis, vector )*( 1.0 - std::cos( angle ) ) );
	}
}

vec3 Camera::getViewDirection() const
{
	return VECTOR( std::cos( m_pitch )*std::cos( m_yaw ), std::cos( m_pitch )*std::sin( m_yaw ), std::sin( m_pitch ) );
}

vec3 Camera::getRightDirection() const
{
	return VECTOR( std::sin( m_yaw ), -std::cos( m_yaw ), 0.0 );
}

vec3 Camera::getUpDirection() const
{
	return cross( getRightDirection(), getViewDirection() );
}

CameraView Camera::getView() const
{
	return { m_eye, getViewDirection(), getRightDirection(), getUpDirection(), FIELD_OF_VIEW };
}

void Camera::rotate( const vec3& center, double yaw, double pitch )
{
	m_is_animating = false;
	const double max_pitch = 0.5*PI - 0.001;
	const double new_pitch = std::clamp( m_pitch + pitch, -max_pitch, max_pitch );
	m_eye = center + rotateVector( rotateVector( m_eye - center, getRightDirection(), new_pitch - m_pitch ), VECTOR( 0, 0, 1 ), yaw );
	m_pitch = new_pitch;
	m_yaw = std::remainder( m_yaw + yaw, 2.0*PI );
}

void Camera::move( const vec3& translation )
{
	m_is_animating = false;
	m_eye += translation;
}

void Camera::zoomToBox( const AxisAlignedBox& box, double aspect_ratio )
{
	const double half_view_angle = std::atan( std::tan( 0.5*FIELD_OF_VIEW )*std::min( 1.0, aspect_ratio ) );
	const double radius = std::max( 0.5*box.diagonal(), 0.5 );
	const vec3 center = VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	m_animation_start = m_eye;
	m_animation_end = center - getViewDirection()*( radius/std::sin( half_view_angle ) );
	m_animation_timer.start();
	m_is_animating = true;
}

bool Camera::updateAnimation()
{
	if( m_is_animating )
	{
		const double duration = 400.0;	// milliseconds
		const double progress = std::min( m_animation_timer.elapsed()/duration, 1.0 );
		m_eye = m_animation_start + ( m_animation_end - m_animation_start )*progress;
		m_is_animating = progress < 1.0;
	}
	return m_is_animating;
}
