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
#include <osg/Geometry>
#include <osg/Hint>
#include <osg/Light>
#include <osg/LightModel>
#include <osg/LightSource>
#include <osg/LineStipple>
#include <osg/LineWidth>
#include <osg/Material>
#include <osg/NodeVisitor>
#include <osg/Point>
#include <ifcpp/geometry/SceneGraphUtils.h>
#include "ViewController.h"

namespace
{
	constexpr GLenum SUN_LIGHT_MODE = GL_LIGHT6;

	osg::ref_ptr<osg::Material> createMaterial( const osg::Vec4f& ambient, const osg::Vec4f& diffuse, const osg::Vec4f& specular )
	{
		osg::ref_ptr<osg::Material> material = new osg::Material();
		material->setAmbient( osg::Material::FRONT_AND_BACK, ambient );
		material->setDiffuse( osg::Material::FRONT_AND_BACK, diffuse );
		material->setSpecular( osg::Material::FRONT_AND_BACK, specular );
		material->setShininess( osg::Material::FRONT_AND_BACK, 35.f );
		return material;
	}

	osg::ref_ptr<osg::LightSource> createSunLight()
	{
		osg::ref_ptr<osg::Light> light = new osg::Light( SUN_LIGHT_MODE - GL_LIGHT0 );
		light->setPosition( osg::Vec4f( 0.3f, -0.5f, 0.8f, 0.f ) );		// direction to the light, the last value 0 means that it is infinitely far away
		light->setAmbient( osg::Vec4f( 0.f, 0.f, 0.f, 1.f ) );
		light->setDiffuse( osg::Vec4f( 0.5f, 0.53f, 0.57f, 1.f ) );
		light->setSpecular( osg::Vec4f( 0.5f, 0.53f, 0.57f, 1.f ) );
		osg::ref_ptr<osg::LightSource> light_source = new osg::LightSource();
		light_source->setLight( light );
		return light_source;
	}

	osg::ref_ptr<osg::Geometry> createUnlitGeometry( const osg::ref_ptr<osg::Vec3Array>& vertices, GLenum mode, const osg::Vec4f& color )
	{
		osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array( osg::Array::BIND_OVERALL );
		colors->push_back( color );
		osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry();
		geometry->setVertexArray( vertices );
		geometry->setColorArray( colors );
		geometry->addPrimitiveSet( new osg::DrawArrays( mode, 0, static_cast<GLsizei>( vertices->size() ) ) );
		geometry->getOrCreateStateSet()->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
		return geometry;
	}

	//\brief Circle with a dotted vertical line
	osg::ref_ptr<osg::MatrixTransform> createRotateCenter()
	{
		const osg::Vec4f color( 249.f/255.f, 129.f/255.f, 12.f/255.f, 1.f );
		osg::ref_ptr<osg::Vec3Array> circle = new osg::Vec3Array();
		for( int ii = 0; ii < 40; ++ii )
		{
			const double angle = osg::PI*ii/20.0;
			circle->push_back( osg::Vec3d( 0.2*std::cos( angle ), 0.2*std::sin( angle ), 0.0 ) );
		}
		osg::ref_ptr<osg::Geometry> circle_geometry = createUnlitGeometry( circle, GL_LINE_LOOP, color );
		circle_geometry->getOrCreateStateSet()->setAttributeAndModes( new osg::LineWidth( 4.f ), osg::StateAttribute::ON );

		osg::ref_ptr<osg::Vec3Array> axis = new osg::Vec3Array();
		axis->push_back( osg::Vec3f( 0.f, 0.f, -1.f ) );
		axis->push_back( osg::Vec3f( 0.f, 0.f, 1.f ) );
		osg::ref_ptr<osg::Geometry> axis_geometry = createUnlitGeometry( axis, GL_LINES, color );
		axis_geometry->getOrCreateStateSet()->setAttributeAndModes( new osg::LineStipple( 4, 0xAAAA ), osg::StateAttribute::ON );

		osg::ref_ptr<osg::MatrixTransform> transform = new osg::MatrixTransform();
		transform->addChild( circle_geometry );
		transform->addChild( axis_geometry );
		return transform;
	}

	osg::ref_ptr<osg::MatrixTransform> createSnapPoint()
	{
		osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array( 1 );
		osg::ref_ptr<osg::Geometry> point = createUnlitGeometry( vertices, GL_POINTS, osg::Vec4f( 0.99f, 0.75f, 0.1f, 1.f ) );
		point->setCullingActive( false );		// a single point has no size, otherwise it would never be drawn
		point->getOrCreateStateSet()->setAttributeAndModes( new osg::Point( 8.f ), osg::StateAttribute::ON );
		point->getOrCreateStateSet()->setMode( GL_DEPTH_TEST, osg::StateAttribute::OFF );
		point->getOrCreateStateSet()->setRenderBinDetails( 20, "RenderBin" );	// after all surfaces
		osg::ref_ptr<osg::MatrixTransform> transform = new osg::MatrixTransform();
		transform->addChild( point );
		return transform;
	}

	//\brief Switches the lines of all objects, see ConverterOSG
	class CurveVisitor : public osg::NodeVisitor
	{
	public:
		explicit CurveVisitor( bool show ) : osg::NodeVisitor( osg::NodeVisitor::TRAVERSE_ALL_CHILDREN ), m_show( show ) {}

		void apply( osg::Switch& node ) override
		{
			if( node.getName() == "CurveRepresentation" )
			{
				m_show ? node.setAllChildrenOn() : node.setAllChildrenOff();
			}
			else
			{
				traverse( node );
			}
		}

	private:
		const bool m_show;
	};
}

ViewController::ViewController()
	: m_root_node( new osg::Group() ), m_model_node( new osg::Group() ), m_coordinate_axes( new osg::Group() ), m_stateset_selected( new osg::StateSet() ),
	m_rotate_center( createRotateCenter() ), m_snap_point( createSnapPoint() )
{
	// material for surfaces without own style
	const osg::Vec4f color( 0.518f, 0.521f, 0.481f, 1.f );
	m_model_node->getOrCreateStateSet()->setAttribute( createMaterial( color, color, color ) );

	osg::ref_ptr<osg::Material> material_selected = createMaterial( osg::Vec4f( 0.2f, 0.2f, 0.2f, 1.f ), osg::Vec4f( 0.98f, 0.98f, 0.22f, 1.f ), osg::Vec4f( 0.3f, 0.35f, 0.3f, 1.f ) );
	material_selected->setAlpha( osg::Material::FRONT_AND_BACK, 0.8f );
	m_stateset_selected->setAttribute( material_selected, osg::StateAttribute::ON | osg::StateAttribute::OVERRIDE );

	osg::ref_ptr<osg::LightModel> light_model = new osg::LightModel();
	light_model->setTwoSided( true );
	light_model->setAmbientIntensity( color );
	osg::StateSet* stateset = m_root_node->getOrCreateStateSet();
	stateset->setAttribute( light_model );
	stateset->setAttributeAndModes( new osg::Hint( GL_LINE_SMOOTH_HINT, GL_NICEST ) );
	stateset->setMode( GL_BLEND, osg::StateAttribute::ON );
	updateCulling();

	m_root_node->addChild( m_model_node );
	m_coordinate_axes->addChild( SceneGraphUtils::createCoordinateAxes( 500 ) );
	m_coordinate_axes->addChild( SceneGraphUtils::createCoordinateAxesArrows() );
	m_root_node->addChild( m_coordinate_axes );
	m_root_node->addChild( createSunLight() );
	m_root_node->addChild( m_rotate_center );
	m_root_node->addChild( m_snap_point );
	setSunLightOn( false );
	hideRotateCenter();
	hideSnapPoint();
}

ViewController::~ViewController() = default;

void ViewController::setModelNode( osg::Node* node )
{
	SceneGraphUtils::clearAllChildNodes( m_model_node );
	hideRotateCenter();
	hideSnapPoint();
	if( node )
	{
		m_model_node->addChild( node );
		setShowCurveRepresentation( m_show_curves );
	}

	// If the model is far away from the origin, the axes are hidden. Otherwise the visible range of distances is so big that the parts of the model close to the camera are cut off
	const osg::BoundingSphere& bound = m_model_node->getBound();
	const bool show_axes = !bound.valid() || bound.center().length() < std::max( 1000.0, 2.0*bound.radius() );
	m_coordinate_axes->setNodeMask( show_axes ? ~0u : 0 );
	emit signalSceneChanged();
}

void ViewController::setCullFrontFaces( bool cull )
{
	m_cull_front_faces = cull;
	updateCulling();
}

void ViewController::setCullBackFaces( bool cull )
{
	m_cull_back_faces = cull;
	updateCulling();
}

void ViewController::updateCulling()
{
	SceneGraphUtils::cullFrontBack( m_cull_front_faces, m_cull_back_faces, m_root_node->getOrCreateStateSet() );
	emit signalSceneChanged();
}

void ViewController::setSunLightOn( bool light_on )
{
	m_sun_light_on = light_on;
	m_root_node->getOrCreateStateSet()->setMode( SUN_LIGHT_MODE, light_on ? osg::StateAttribute::ON : osg::StateAttribute::OFF );
	emit signalSceneChanged();
}

void ViewController::setShowCurveRepresentation( bool show )
{
	m_show_curves = show;
	CurveVisitor visitor( show );
	m_model_node->accept( visitor );
	emit signalSceneChanged();
}

void ViewController::setHighlighted( osg::Node* node, bool highlighted )
{
	if( node )
	{
		node->setStateSet( highlighted ? m_stateset_selected.get() : nullptr );		// the nodes of IFC objects don't have an own state set
		emit signalSceneChanged();
	}
}

void ViewController::setVisible( osg::Switch* node, bool visible )
{
	if( node )
	{
		visible ? node->setAllChildrenOn() : node->setAllChildrenOff();
		emit signalSceneChanged();
	}
}

bool ViewController::isVisible( const osg::Switch* node )
{
	return node && node->getNumChildren() > 0 && node->getValue( 0 );
}

void ViewController::showRotateCenter( const osg::Vec3d& point, double size )
{
	m_rotate_center->setMatrix( osg::Matrixd::scale( size, size, size )*osg::Matrixd::translate( point ) );
	m_rotate_center->setNodeMask( ~0u );
	emit signalSceneChanged();
}

void ViewController::hideRotateCenter()
{
	m_rotate_center->setNodeMask( 0 );
	emit signalSceneChanged();
}

void ViewController::showSnapPoint( const osg::Vec3d& point )
{
	m_snap_point->setMatrix( osg::Matrixd::translate( point ) );
	m_snap_point->setNodeMask( ~0u );
	emit signalSceneChanged();
}

void ViewController::hideSnapPoint()
{
	if( m_snap_point->getNodeMask() != 0 )
	{
		m_snap_point->setNodeMask( 0 );
		emit signalSceneChanged();
	}
}
