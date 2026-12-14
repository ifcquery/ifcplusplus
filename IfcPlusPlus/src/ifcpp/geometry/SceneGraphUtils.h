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

#include <string>
#include <osg/CullFace>
#include <osg/Geode>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/LineStipple>
#include <osg/Material>
#include <osg/MatrixTransform>
#include <osg/NodeVisitor>
#include <osg/PolygonMode>
#include <osg/ShapeDrawable>
#include <osgText/Text>

//\brief Functions for programs that show a scene graph created by ConverterOSG
namespace SceneGraphUtils
{
	/*\brief Checks if a node is below the node of an IFC object
	  \param[in] guid GlobalId of the object, it is the name of the node of the object
	*/
	inline bool inParentList( const std::string& guid, const osg::Node* node )
	{
		if( node )
		{
			for( const osg::Group* parent : node->getParents() )
			{
				if( parent->getName() == guid || inParentList( guid, parent ) )
				{
					return true;
				}
			}
		}
		return false;
	}

	//\brief Lines from the origin along the axes, with the colors red, green and blue. The lines along the negative axes are dotted
	inline osg::ref_ptr<osg::Geode> createCoordinateAxes( double length )
	{
		const osg::Vec4f axis_colors[3] = { osg::Vec4f( 1.f, 0.f, 0.f, 0.5f ), osg::Vec4f( 0.f, 0.8f, 0.f, 0.5f ), osg::Vec4f( 0.f, 0.f, 1.f, 0.5f ) };
		osg::ref_ptr<osg::Geode> geode = new osg::Geode();
		geode->getOrCreateStateSet()->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
		for( const double direction : { 1.0, -1.0 } )
		{
			osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array();
			osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array( osg::Array::BIND_PER_VERTEX );
			for( int axis = 0; axis < 3; ++axis )
			{
				osg::Vec3f end;
				end[axis] = static_cast<float>( direction*length );
				vertices->push_back( osg::Vec3f() );
				vertices->push_back( end );
				colors->insert( colors->end(), 2, axis_colors[axis] );
			}
			osg::ref_ptr<osg::Geometry> lines = new osg::Geometry();
			lines->setVertexArray( vertices );
			lines->setColorArray( colors );
			lines->addPrimitiveSet( new osg::DrawArrays( GL_LINES, 0, static_cast<GLsizei>( vertices->size() ) ) );
			if( direction < 0 )
			{
				lines->getOrCreateStateSet()->setAttributeAndModes( new osg::LineStipple( 2, 0xAAAA ), osg::StateAttribute::ON );
			}
			geode->addDrawable( lines );
		}
		return geode;
	}

	//\brief Arrows with the length 1 in the directions of the axes. The number of cones is 1 for the x axis, 2 for y and 3 for z
	inline osg::ref_ptr<osg::Group> createCoordinateAxesArrows()
	{
		const float cone_radius = 0.06f;
		const float cone_height = 0.2f;
		const osg::Vec4f axis_colors[3] = { osg::Vec4f( 0.7f, 0.f, 0.f, 0.7f ), osg::Vec4f( 0.f, 0.7f, 0.f, 0.7f ), osg::Vec4f( 0.f, 0.f, 0.8f, 0.7f ) };
		const osg::Matrixd axis_rotations[3] = { osg::Matrixd::rotate( osg::PI_2, osg::Vec3d( 0, 1, 0 ) ), osg::Matrixd::rotate( -osg::PI_2, osg::Vec3d( 1, 0, 0 ) ), osg::Matrixd() };

		osg::ref_ptr<osg::Group> group = new osg::Group();
		for( int axis = 0; axis < 3; ++axis )
		{
			osg::ref_ptr<osg::Geode> geode = new osg::Geode();
			for( int cone = 0; cone <= axis; ++cone )
			{
				geode->addDrawable( new osg::ShapeDrawable( new osg::Cone( osg::Vec3f( 0.f, 0.f, 1.f + cone*cone_height ), cone_radius, cone_height ) ) );
			}
			geode->addDrawable( new osg::ShapeDrawable( new osg::Cylinder( osg::Vec3f( 0.f, 0.f, 0.5f ), cone_radius*0.2f, 1.f ) ) );

			osg::Vec4f specular( 0.4f, 0.4f, 0.4f, 0.7f );
			specular[axis] = 1.f;
			osg::ref_ptr<osg::Material> material = new osg::Material();
			material->setAmbient( osg::Material::FRONT_AND_BACK, axis_colors[axis] );
			material->setDiffuse( osg::Material::FRONT_AND_BACK, axis_colors[axis] );
			material->setSpecular( osg::Material::FRONT_AND_BACK, specular );
			material->setShininess( osg::Material::FRONT_AND_BACK, 30.f );
			geode->getOrCreateStateSet()->setAttribute( material, osg::StateAttribute::ON );

			osg::ref_ptr<osg::MatrixTransform> transform = new osg::MatrixTransform( axis_rotations[axis] );
			transform->addChild( geode );
			group->addChild( transform );
		}
		return group;
	}

	//\brief Grid in the xy plane with a size of 20 x 20
	inline osg::ref_ptr<osg::Geode> createCoordinateGrid()
	{
		osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array();
		for( int ii = -10; ii <= 10; ++ii )
		{
			const float position = static_cast<float>( ii );
			vertices->push_back( osg::Vec3f( -10.f, position, 0.f ) );
			vertices->push_back( osg::Vec3f( 10.f, position, 0.f ) );
			vertices->push_back( osg::Vec3f( position, -10.f, 0.f ) );
			vertices->push_back( osg::Vec3f( position, 10.f, 0.f ) );
		}
		osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array( osg::Array::BIND_OVERALL );
		colors->push_back( osg::Vec4f( 0.7f, 0.7f, 0.7f, 0.5f ) );

		osg::ref_ptr<osg::Geometry> lines = new osg::Geometry();
		lines->setVertexArray( vertices );
		lines->setColorArray( colors );
		lines->addPrimitiveSet( new osg::DrawArrays( GL_LINES, 0, static_cast<GLsizei>( vertices->size() ) ) );
		osg::ref_ptr<osg::Geode> geode = new osg::Geode();
		geode->getOrCreateStateSet()->setMode( GL_LIGHTING, osg::StateAttribute::OFF );
		geode->addDrawable( lines );
		return geode;
	}

	inline void WireFrameModeOn( osg::StateSet* stateset )
	{
		stateset->setAttribute( new osg::PolygonMode( osg::PolygonMode::FRONT_AND_BACK, osg::PolygonMode::LINE ) );
	}

	inline void WireFrameModeOff( osg::StateSet* stateset )
	{
		stateset->setAttribute( new osg::PolygonMode( osg::PolygonMode::FRONT_AND_BACK, osg::PolygonMode::FILL ) );
	}

	//\brief The letters of a text consist of polygons and are not readable as wire frame
	inline void disableWireFrameOnText( osg::Node* node )
	{
		class TextVisitor : public osg::NodeVisitor
		{
		public:
			TextVisitor() : osg::NodeVisitor( osg::NodeVisitor::TRAVERSE_ALL_CHILDREN ) {}
			void apply( osg::Drawable& drawable ) override
			{
				if( dynamic_cast<osgText::TextBase*>( &drawable ) )
				{
					WireFrameModeOff( drawable.getOrCreateStateSet() );
				}
			}
		};
		if( node )
		{
			TextVisitor visitor;
			node->accept( visitor );
		}
	}

	inline void WireFrameModeOn( osg::Node* node )
	{
		if( node )
		{
			WireFrameModeOn( node->getOrCreateStateSet() );
			disableWireFrameOnText( node );
		}
	}

	inline void WireFrameModeOff( osg::Node* node )
	{
		if( node )
		{
			WireFrameModeOff( node->getOrCreateStateSet() );
		}
	}

	/*\brief Defines which sides of the surfaces are invisible
	  \param[in] front Front sides are invisible
	  \param[in] back Back sides are invisible
	*/
	inline void cullFrontBack( bool front, bool back, osg::StateSet* stateset )
	{
		const osg::CullFace::Mode mode = front && back ? osg::CullFace::FRONT_AND_BACK : front ? osg::CullFace::FRONT : osg::CullFace::BACK;
		stateset->setAttributeAndModes( new osg::CullFace( mode ), front || back ? osg::StateAttribute::ON : osg::StateAttribute::OFF );
	}

	inline void removeChildren( osg::Group* group )
	{
		if( group )
		{
			group->removeChildren( 0, group->getNumChildren() );
		}
	}

	//\brief Removes all child nodes and their data in the memory of the graphics card
	inline void clearAllChildNodes( osg::Group* group )
	{
		if( group )
		{
			group->releaseGLObjects();
			removeChildren( group );
		}
	}
}
