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
#include "Orbit3DManipulator.h"

using carve::geom::VECTOR;

namespace
{
	constexpr double PI = 3.14159265358979323846;

	//\brief Rotation of a vector around an axis with length 1 (formula of Rodrigues)
	vec3 rotateVector( const vec3& vector, const vec3& axis, double angle )
	{
		const double cos_angle = std::cos( angle );
		return vector*cos_angle + carve::geom::cross( axis, vector )*std::sin( angle ) + axis*( carve::geom::dot( axis, vector )*( 1.0 - cos_angle ) );
	}
}

vec3 Orbit3DManipulator::getViewDirection() const
{
	return VECTOR( std::cos( m_pitch )*std::cos( m_yaw ), std::cos( m_pitch )*std::sin( m_yaw ), std::sin( m_pitch ) );
}

vec3 Orbit3DManipulator::getRightDirection() const
{
	return VECTOR( std::sin( m_yaw ), -std::cos( m_yaw ), 0.0 );
}

void Orbit3DManipulator::rotate( const vec3& center, double yaw, double pitch )
{
	m_is_animating = false;
	const double max_pitch = 0.5*PI - 0.001;
	const double new_pitch = std::clamp( m_pitch + pitch, -max_pitch, max_pitch );
	const vec3 pitched = rotateVector( m_eye - center, getRightDirection(), new_pitch - m_pitch );
	m_eye = center + rotateVector( pitched, VECTOR( 0, 0, 1 ), yaw );
	m_pitch = new_pitch;
	m_yaw = std::remainder( m_yaw + yaw, 2.0*PI );
}

void Orbit3DManipulator::move( const vec3& translation )
{
	m_is_animating = false;
	m_eye += translation;
}

void Orbit3DManipulator::zoomToBoundingSphere( const vec3& center, double radius, double view_angle )
{
	radius = std::max( radius, 0.5 );
	startAnimation( center, m_yaw, m_pitch, VECTOR( 0, 0, radius/std::sin( 0.5*view_angle ) ), 400.0 );
}

void Orbit3DManipulator::setViewDirection( const vec3& center, const vec3& direction )
{
	const double horizontal = std::hypot( direction.x, direction.y );
	const double max_pitch = 0.5*PI - 0.001;
	const double pitch = std::clamp( std::atan2( direction.z, horizontal ), -max_pitch, max_pitch );
	const double yaw = horizontal > 1.0e-6 ? std::atan2( direction.y, direction.x ) : 0.5*PI;
	startAnimation( center, m_yaw + std::remainder( yaw - m_yaw, 2.0*PI ), pitch, getPositionInPicture( center ), 600.0 );
}

vec3 Orbit3DManipulator::getPositionInPicture( const vec3& point ) const
{
	const vec3 to_point = point - m_eye;
	return VECTOR( carve::geom::dot( to_point, getRightDirection() ), carve::geom::dot( to_point, getUpDirection() ), carve::geom::dot( to_point, getViewDirection() ) );
}

void Orbit3DManipulator::startAnimation( const vec3& point, double end_yaw, double end_pitch, const vec3& end_position, double duration )
{
	m_animation_point = point;
	m_animation_start_yaw = m_yaw;
	m_animation_end_yaw = end_yaw;
	m_animation_start_pitch = m_pitch;
	m_animation_end_pitch = end_pitch;
	m_animation_start_position = getPositionInPicture( point );
	m_animation_end_position = end_position;
	m_animation_duration = duration;
	m_animation_timer.start();
	m_is_animating = true;
}

bool Orbit3DManipulator::updateAnimation()
{
	if( !m_is_animating )
	{
		return false;
	}
	const double time = std::min( m_animation_timer.elapsed()/m_animation_duration, 1.0 );
	const double progress = time*time*( 3.0 - 2.0*time );		// slow at the start and at the end
	m_yaw = m_animation_start_yaw + ( m_animation_end_yaw - m_animation_start_yaw )*progress;
	m_pitch = m_animation_start_pitch + ( m_animation_end_pitch - m_animation_start_pitch )*progress;
	const vec3 position = m_animation_start_position + ( m_animation_end_position - m_animation_start_position )*progress;
	m_eye = m_animation_point - getRightDirection()*position.x - getUpDirection()*position.y - getViewDirection()*position.z;
	if( time >= 1.0 )
	{
		m_is_animating = false;
		m_yaw = std::remainder( m_yaw, 2.0*PI );
	}
	return m_is_animating;
}
