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
#include <osg/Math>
#include <osg/Quat>
#include "Orbit3DManipulator.h"

osg::Vec3d Orbit3DManipulator::getViewDirection() const
{
	return osg::Vec3d( std::cos( m_pitch )*std::cos( m_yaw ), std::cos( m_pitch )*std::sin( m_yaw ), std::sin( m_pitch ) );
}

osg::Vec3d Orbit3DManipulator::getRightDirection() const
{
	return osg::Vec3d( std::sin( m_yaw ), -std::cos( m_yaw ), 0.0 );
}

osg::Matrixd Orbit3DManipulator::getViewMatrix() const
{
	return osg::Matrixd::lookAt( m_eye, m_eye + getViewDirection(), getUpDirection() );
}

void Orbit3DManipulator::rotate( const osg::Vec3d& center, double yaw, double pitch )
{
	m_is_animating = false;
	const double max_pitch = osg::PI_2 - 0.001;
	const double new_pitch = std::clamp( m_pitch + pitch, -max_pitch, max_pitch );
	const osg::Quat pitch_rotation( new_pitch - m_pitch, getRightDirection() );
	const osg::Quat yaw_rotation( yaw, osg::Vec3d( 0, 0, 1 ) );
	m_eye = center + yaw_rotation*( pitch_rotation*( m_eye - center ) );
	m_pitch = new_pitch;
	m_yaw = std::remainder( m_yaw + yaw, 2.0*osg::PI );
}

void Orbit3DManipulator::move( const osg::Vec3d& translation )
{
	m_is_animating = false;
	m_eye += translation;
}

void Orbit3DManipulator::zoomToBoundingSphere( const osg::BoundingSphere& sphere, double view_angle )
{
	if( !sphere.valid() )
	{
		return;
	}
	const double radius = std::max( static_cast<double>( sphere.radius() ), 0.5 );
	m_animation_start = m_eye;
	m_animation_end = osg::Vec3d( sphere.center() ) - getViewDirection()*( radius/std::sin( 0.5*view_angle ) );
	m_animation_timer.start();
	m_is_animating = true;
}

bool Orbit3DManipulator::updateAnimation()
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
