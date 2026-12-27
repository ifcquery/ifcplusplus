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
#include "ViewerModel.h"
#include "MarkerBuilder.h"
#include "ViewController.h"

using carve::geom::VECTOR;

namespace
{
	// numbers of the objects in the scene of the markers
	enum Marker : uint32_t { MARKER_AXES, MARKER_ARROWS, MARKER_ROTATE_CENTER, MARKER_SNAP_POINT, NUM_MARKERS };

	constexpr double AXIS_LENGTH = 500.0;

	void createMarkers( SceneData& scene )
	{
		MarkerBuilder builder( scene, NUM_MARKERS );

		// lines from the origin along the axes, with the colors red, green and blue. The lines along the negative axes are dashed
		const MarkerBuilder::Color axis_colors[3] = { { 1.f, 0.f, 0.f, 0.5f }, { 0.f, 0.8f, 0.f, 0.5f }, { 0.f, 0.f, 1.f, 0.5f } };
		for( int axis = 0; axis < 3; ++axis )
		{
			vec3 end;
			end.v[axis] = AXIS_LENGTH;
			builder.setColor( MARKER_AXES, axis_colors[axis] );
			builder.addLine( vec3(), end, false );
			builder.addLine( vec3(), -end, true );
		}

		// arrows with the length 1 in the directions of the axes. The number of cones is 1 for the x axis, 2 for y and 3 for z
		const MarkerBuilder::Color arrow_colors[3] = { { 0.7f, 0.f, 0.f, 1.f }, { 0.f, 0.7f, 0.f, 1.f }, { 0.f, 0.f, 0.8f, 1.f } };
		constexpr double CONE_RADIUS = 0.06;
		constexpr double CONE_HEIGHT = 0.2;
		for( int axis = 0; axis < 3; ++axis )
		{
			MarkerBuilder::Color specular = { 0.4f, 0.4f, 0.4f, 1.f };
			( axis == 0 ? specular.m_red : axis == 1 ? specular.m_green : specular.m_blue ) = 1.f;
			builder.setMaterial( MARKER_ARROWS, arrow_colors[axis], specular, 30.f );
			builder.addCylinder( axis, 0.0, 0.2*CONE_RADIUS, 1.0, 0.2*CONE_RADIUS );
			for( int cone = 0; cone <= axis; ++cone )
			{
				builder.addCylinder( axis, 1.0 + ( cone - 0.5 )*CONE_HEIGHT, CONE_RADIUS, 1.0 + ( cone + 0.5 )*CONE_HEIGHT, 0.0 );
			}
		}

		// circle with a dashed vertical line
		builder.setColor( MARKER_ROTATE_CENTER, { 249.f/255.f, 129.f/255.f, 12.f/255.f, 1.f } );
		builder.addRing( 0.2, 0.01 );
		builder.addLine( VECTOR( 0, 0, -1 ), VECTOR( 0, 0, 1 ), true );

		builder.setColor( MARKER_SNAP_POINT, { 0.99f, 0.75f, 0.1f, 1.f }, -8.f );
		builder.addPoint();

		scene.setObjectState( MARKER_ROTATE_CENTER, NUM_MARKERS, OBJECT_HIDDEN, true );
	}
}

ViewController::ViewController()
{
	createMarkers( m_markers );
}

ViewController::~ViewController() = default;

void ViewController::addModelScene( const SceneData* scene )
{
	m_model_scenes.push_back( scene );
	updateAxes();
}

void ViewController::removeModelScenes()
{
	m_model_scenes.clear();
	hideRotateCenter();
	hideSnapPoint();
	updateAxes();
}

void ViewController::updateAxes()
{
	// If the models are far away from the origin, the axes are hidden. Otherwise the visible range of distances is so big that the parts of the models close to the camera are cut off
	AxisAlignedBox box;
	for( const SceneData* scene : m_model_scenes )
	{
		box.extend( scene->getBox() );
	}
	const vec3 center = box.isEmpty() ? vec3() : VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	const bool show_axes = box.isEmpty() || center.length() < std::max( 1000.0, box.diagonal() );
	m_markers.setObjectState( MARKER_AXES, MARKER_ARROWS + 1, OBJECT_HIDDEN, !show_axes );
	emit signalSceneChanged();
}

void ViewController::setCullFrontFaces( bool cull )
{
	m_settings.m_cull_front_faces = cull;
	emit signalSceneChanged();
}

void ViewController::setCullBackFaces( bool cull )
{
	m_settings.m_cull_back_faces = cull;
	emit signalSceneChanged();
}

void ViewController::setSunLightOn( bool light_on )
{
	m_settings.m_sun_light_on = light_on;
	emit signalSceneChanged();
}

void ViewController::setShowCurveRepresentation( bool show )
{
	m_settings.m_show_lines = show;
	emit signalSceneChanged();
}

void ViewController::setHighlighted( const ViewerObject* object, bool highlighted )
{
	if( object && object->m_range.m_scene )
	{
		object->m_range.m_scene->setObjectState( object->m_range.m_begin, object->m_range.m_end, OBJECT_SELECTED, highlighted );
		emit signalSceneChanged();
	}
}

void ViewController::setVisible( const ViewerObject* object, bool visible )
{
	if( object && object->m_range.m_scene )
	{
		object->m_range.m_scene->setObjectState( object->m_range.m_begin, object->m_range.m_end, OBJECT_HIDDEN, !visible );
		emit signalSceneChanged();
	}
}

bool ViewController::isVisible( const ViewerObject* object )
{
	const ObjectRange& range = object ? object->m_range : ObjectRange();
	return range.m_scene && range.m_begin < range.m_end && !( range.m_scene->getObjectState( range.m_begin ) & OBJECT_HIDDEN );
}

void ViewController::setMarker( uint32_t marker, bool visible, const vec3& position, double scale )
{
	SceneCell& cell = m_markers.m_cells[marker];
	const bool is_visible = !( m_markers.getObjectState( marker ) & OBJECT_HIDDEN );
	if( is_visible == visible && ( !visible || ( cell.m_origin == position && cell.m_scale == scale ) ) )
	{
		return;		// the picture is not changed
	}
	cell.m_origin = position;
	cell.m_scale = scale;
	m_markers.setObjectState( marker, marker + 1, OBJECT_HIDDEN, !visible );
	emit signalSceneChanged();
}

void ViewController::showRotateCenter( const vec3& point, double size )
{
	setMarker( MARKER_ROTATE_CENTER, true, point, size );
}

void ViewController::hideRotateCenter()
{
	setMarker( MARKER_ROTATE_CENTER, false, vec3(), 1.0 );
}

void ViewController::showSnapPoint( const vec3& point )
{
	setMarker( MARKER_SNAP_POINT, true, point, 1.0 );
}

void ViewController::hideSnapPoint()
{
	setMarker( MARKER_SNAP_POINT, false, vec3(), 1.0 );
}
