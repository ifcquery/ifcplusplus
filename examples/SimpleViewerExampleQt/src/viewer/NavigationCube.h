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

#include <array>
#include <vector>
#include <QImage>
#include <QPolygonF>
#include <ifcpp/geometry/BoxTree.h>

//\brief Class NavigationCube: a small cube that shows the directions of the coordinate axes. A click on one of its faces or corners changes the view direction
class NavigationCube
{
public:
	static constexpr int SIZE = 80;			// width and height of the picture, for a screen with 100 % scale

	//\brief Paints the cube if something has changed
	//\param[in] right, up Directions in the picture of the 3D view
	//\param[in] highlighted_part See findPart
	void update( const vec3& right, const vec3& up, int highlighted_part, double pixel_ratio );

	//\brief Picture with premultiplied opacity
	const QImage& getImage() const { return m_image; }

	//\brief Number of the face or corner at a position in the picture, or -1
	//\param[in] position For a screen with 100 % scale
	int findPart( const QPointF& position ) const;

	//\brief Direction for the camera to look at the part
	static vec3 getViewDirection( int part );

private:
	struct VisiblePart
	{
		int			m_part;
		QPolygonF	m_polygon;
	};

	QImage						m_image;
	std::vector<VisiblePart>	m_visible_parts;
	vec3						m_right;
	vec3						m_up;
	int							m_highlighted_part = -1;
};
