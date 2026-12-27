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

#include <vector>
#include "SceneData.h"

//\brief Class MarkerBuilder: adds simple shapes to a scene. Each marker has its own cell and its own object, so it can be moved, scaled and hidden
class MarkerBuilder
{
public:
	struct Color
	{
		float m_red;
		float m_green;
		float m_blue;
		float m_alpha;
	};

	MarkerBuilder( SceneData& scene, uint32_t num_markers );

	//\brief The following shapes belong to this marker and have this color. It is not changed by lights
	//\param[in] point_size [pixels]. If it is negative, points and lines are in front of everything else
	void setColor( uint32_t marker, const Color& color, float point_size = 0.f );

	//\brief Same as setColor, for surfaces with lights
	void setMaterial( uint32_t marker, const Color& color, const Color& specular, float shininess );

	//\brief Directions of the coordinate axes for the following shapes. They have the length 1
	void setAxes( const vec3& x_axis, const vec3& y_axis, const vec3& z_axis );

	void addLine( const vec3& start, const vec3& end, bool is_dashed ) { addLines( { start, end }, is_dashed ); }

	//\param[in] points Two for each line
	void addLines( const std::vector<vec3>& points, bool is_dashed );
	void addPoint( const vec3& point = vec3() );

	//\brief Cylinder or cone. Its center line is one of the coordinate axes
	void addCylinder( int axis, double start, double start_radius, double end, double end_radius );

	//\brief Ring around the z axis
	void addRing( double ring_radius, double tube_radius );

private:
	uint32_t addVertex( const vec3& point, const vec3& normal );
	uint32_t addPlainVertex( const vec3& point, const vec3& values );
	void addBatch( SceneItemType type, const std::vector<uint32_t>& indices );

	SceneData&	m_scene;
	uint32_t	m_marker = 0;
	vec3		m_axes[3];
};
