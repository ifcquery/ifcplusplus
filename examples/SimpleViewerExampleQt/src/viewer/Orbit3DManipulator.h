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
#include <osg/BoundingSphere>
#include <osg/Matrixd>
#include <osg/Vec3d>

//\brief Class Orbit3DManipulator: position and view direction of the camera. The z axis is always vertical in the picture
class Orbit3DManipulator
{
public:
	const osg::Vec3d& getEye() const { return m_eye; }

	//\brief Vectors with length 1, defined by the picture
	osg::Vec3d getViewDirection() const;
	osg::Vec3d getRightDirection() const;
	osg::Vec3d getUpDirection() const { return getRightDirection()^getViewDirection(); }
	osg::Matrixd getViewMatrix() const;

	//\brief Rotates the camera around a point, that remains at the same position in the picture
	//\param[in] yaw Angle around the z axis
	//\param[in] pitch Change of the angle between the view direction and the horizontal plane. It is limited, so that the model is never upside down
	void rotate( const osg::Vec3d& center, double yaw, double pitch );
	void move( const osg::Vec3d& translation );

	//\brief Moves the camera with an animation, so that the complete sphere is visible. The view direction remains the same
	//\param[in] view_angle Opening angle of the camera, the smaller one of the horizontal and the vertical angle
	void zoomToBoundingSphere( const osg::BoundingSphere& sphere, double view_angle );

	//\brief Moves the camera to the current position of the animation. Returns false if there is no animation, or if it is finished now
	bool updateAnimation();

private:
	osg::Vec3d		m_eye = osg::Vec3d( 10, 10, 10 );		// looks at the origin
	double			m_yaw = -2.356194490192345;				// angle between the x axis and the horizontal part of the view direction
	double			m_pitch = -0.6154797086703874;			// angle between the horizontal plane and the view direction

	bool			m_is_animating = false;
	QElapsedTimer	m_animation_timer;
	osg::Vec3d		m_animation_start;
	osg::Vec3d		m_animation_end;
};
