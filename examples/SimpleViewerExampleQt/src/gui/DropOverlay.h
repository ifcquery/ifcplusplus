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

#include <QWidget>

/*\brief Class DropOverlay: areas on top of the 3D view while files are dragged over it.
  If there are loaded models, files that are dropped into the upper area replace them, and files in the lower area are added to them
*/
class DropOverlay : public QWidget
{
public:
	explicit DropOverlay( QWidget* parent );

	//\param[in] has_two_areas False if there is no loaded model
	void showAreas( bool has_two_areas );

	//\brief Highlights the area at the position. Nothing is highlighted if the position is outside of this widget
	void setPosition( const QPoint& position );

	//\brief The files are added to the loaded models
	bool isAppendPosition( const QPoint& position ) const { return findArea( position ) == 1; }

protected:
	void paintEvent( QPaintEvent* event ) override;

private:
	QRect getArea( int index ) const;
	int findArea( const QPoint& position ) const;		// -1 if there is no area

	bool	m_has_two_areas = false;
	int		m_highlighted_area = -1;
};
