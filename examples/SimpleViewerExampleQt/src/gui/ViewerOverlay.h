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

#include <functional>
#include <QWidget>

//\brief Class ViewerOverlay: panel with rounded corners over the 3D view. It is a child widget of the 3D view, and follows its size
class ViewerOverlay : public QWidget
{
	Q_OBJECT

public:
	//\brief Returns the area of the panel in coordinates of the 3D view
	using Placement = std::function<QRect( const QSize& viewer_size, const QSize& size_hint )>;

	ViewerOverlay( QWidget* content, QWidget* viewer, const Placement& placement );

	void setOpen( bool is_open );
	bool isOpen() const { return m_is_open; }

protected:
	bool eventFilter( QObject* object, QEvent* event ) override;
	void paintEvent( QPaintEvent* event ) override;

private:
	void updatePlacement();

	QWidget*	m_viewer;
	Placement	m_placement;
	bool		m_is_open = false;
};
