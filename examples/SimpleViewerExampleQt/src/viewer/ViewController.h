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

#include <vector>
#include <QObject>
#include "Renderer.h"
#include "SceneData.h"

struct ViewerObject;

//\brief Class ViewController: the scenes of the loaded models, the coordinate axes, the settings of the picture, and markers for the mouse pointer
class ViewController : public QObject
{
	Q_OBJECT

public:
	ViewController();
	~ViewController() override;

	//\brief Scenes of the models, they can have transparent surfaces
	const std::vector<const SceneData*>& getModelScenes() const { return m_model_scenes; }

	//\brief Coordinate axes and markers
	std::vector<const SceneData*> getOtherScenes() const { return { &m_markers }; }

	//\brief Shows a model in addition to the current ones. The scene must exist until removeModelScenes is called
	void addModelScene( const SceneData* scene );
	void removeModelScenes();

	const Renderer::Settings& getSettings() const { return m_settings; }

	//\brief Makes one side of the surfaces invisible
	void setCullFrontFaces( bool cull );
	void setCullBackFaces( bool cull );

	//\brief Additional light from above. Without it, there is only the light at the camera
	bool isSunLightOn() const { return m_settings.m_sun_light_on; }
	void setSunLightOn( bool light_on );

	//\brief Shows or hides all lines of the models, for example axes of walls, grids and alignments
	void setShowCurveRepresentation( bool show );

	//\brief Changes an object and its child objects. Nothing happens if object is null
	void setHighlighted( const ViewerObject* object, bool highlighted );
	void setVisible( const ViewerObject* object, bool visible );
	static bool isVisible( const ViewerObject* object );

	//\brief Marker for the point around which the model is rotated
	void showRotateCenter( const vec3& point, double size );
	void hideRotateCenter();

	//\brief Marker for a vertex of the model at the mouse pointer
	void showSnapPoint( const vec3& point );
	void hideSnapPoint();

signals:
	void signalSceneChanged();

private:
	void setMarker( uint32_t marker, bool visible, const vec3& position, double scale );
	void updateAxes();

	std::vector<const SceneData*>	m_model_scenes;
	SceneData						m_markers;			// coordinate axes, rotate center and snap point
	Renderer::Settings				m_settings;
};
