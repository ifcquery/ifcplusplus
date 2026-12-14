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

#include <cstdint>
#include <vector>
#include <QObject>
#include "Renderer.h"
#include "SceneData.h"

//\brief Class ViewController: the 3D scene with the loaded model, coordinate axes, and markers for the mouse pointer
class ViewController : public QObject
{
	Q_OBJECT

public:
	ViewController();

	//\brief Shows a model instead of the current one. It must exist as long as it is shown. Can be null
	void setScene( const SceneData* scene );
	const SceneData* getScene() const { return m_scene; }

	//\brief See Renderer::setObjectStates
	const std::vector<uint32_t>& getObjectStates() const { return m_object_states; }

	//\brief Coordinate axes, rotate center, and snap point
	const SceneData& getMarkers() const { return m_markers; }
	const std::vector<uint32_t>& getMarkerStates() const { return m_marker_states; }

	const RenderSettings& getRenderSettings() const { return m_settings; }

	//\brief Makes one side of the surfaces invisible
	void setCullFrontFaces( bool cull );
	void setCullBackFaces( bool cull );

	//\brief Additional light from above. Without it, there is only the light at the camera
	bool isSunLightOn() const { return m_settings.m_sun_light_on; }
	void setSunLightOn( bool light_on );

	//\brief Shows or hides all lines of the model, for example axes of walls, grids and alignments
	void setShowCurveRepresentation( bool show );

	//\brief Changes an object and its child objects. If it is called several times with true, the same number of calls with false is necessary to undo it
	void setHighlighted( const ObjectRange& objects, bool highlighted );

	//\brief Changes an object and its child objects. Objects are visible if neither they nor one of their parent objects are hidden
	void setVisible( const ObjectRange& objects, bool visible );
	bool isVisible( uint32_t object ) const { return m_num_hidden[object] == 0; }

	//\brief Box around everything that is visible. It is empty if nothing is visible
	AxisAlignedBox getVisibleBox( const ObjectRange& objects ) const;
	AxisAlignedBox getVisibleBox() const;

	//\brief Marker for the point around which the model is rotated
	void showRotateCenter( const vec3& point, double size );
	void hideRotateCenter();

	//\brief Marker for a vertex of the model at the mouse pointer
	void showSnapPoint( const vec3& point );
	void hideSnapPoint();

signals:
	//\brief setScene has been called
	void signalSceneReplaced();

	//\brief The picture needs to be drawn again
	void signalSceneChanged();

private:
	void updateObjectStates( const ObjectRange& objects );
	void setMarkerVisible( uint32_t marker, bool visible );

	const SceneData*		m_scene = nullptr;
	std::vector<uint32_t>	m_object_states;
	std::vector<uint16_t>	m_num_hidden;			// for each object: number of calls of setVisible( false ) for the object and its parent objects
	std::vector<uint16_t>	m_num_highlighted;
	SceneData				m_markers;
	std::vector<uint32_t>	m_marker_states;
	RenderSettings			m_settings;
};
