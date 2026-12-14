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

#include <QObject>
#include <osg/Group>
#include <osg/MatrixTransform>
#include <osg/StateSet>
#include <osg/Switch>
#include <osg/Vec3d>

//\brief Class ViewController: the 3D scene with the loaded model, coordinate axes, lights, and markers for the mouse pointer
class ViewController : public QObject
{
	Q_OBJECT

public:
	ViewController();
	~ViewController() override;

	osg::Group* getRootNode() { return m_root_node; }
	osg::Group* getModelNode() { return m_model_node; }

	//\brief Shows a model instead of the current one. Can be null
	void setModelNode( osg::Node* node );

	//\brief Makes one side of the surfaces invisible
	void setCullFrontFaces( bool cull );
	void setCullBackFaces( bool cull );

	//\brief Additional light from above. Without it, there is only the light at the camera
	bool isSunLightOn() const { return m_sun_light_on; }
	void setSunLightOn( bool light_on );

	//\brief Shows or hides all lines of the model, for example axes of walls, grids and alignments
	void setShowCurveRepresentation( bool show );

	//\brief Changes a single object. Nothing happens if node is null
	void setHighlighted( osg::Node* node, bool highlighted );
	void setVisible( osg::Switch* node, bool visible );
	static bool isVisible( const osg::Switch* node );

	//\brief Marker for the point around which the model is rotated
	void showRotateCenter( const osg::Vec3d& point, double size );
	void hideRotateCenter();

	//\brief Marker for a vertex of the model at the mouse pointer
	void showSnapPoint( const osg::Vec3d& point );
	void hideSnapPoint();

signals:
	void signalSceneChanged();

private:
	void updateCulling();

	osg::ref_ptr<osg::Group>			m_root_node;
	osg::ref_ptr<osg::Group>			m_model_node;
	osg::ref_ptr<osg::Group>			m_coordinate_axes;
	osg::ref_ptr<osg::StateSet>			m_stateset_selected;
	osg::ref_ptr<osg::MatrixTransform>	m_rotate_center;
	osg::ref_ptr<osg::MatrixTransform>	m_snap_point;
	bool								m_cull_front_faces = false;
	bool								m_cull_back_faces = true;
	bool								m_sun_light_on = false;
	bool								m_show_curves = true;
};
