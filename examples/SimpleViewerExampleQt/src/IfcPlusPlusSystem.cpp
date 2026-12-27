/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include "IfcPlusPlusSystem.h"
#include "viewer/ViewController.h"

IfcPlusPlusSystem::IfcPlusPlusSystem()
	: m_view_controller( std::make_unique<ViewController>() ), m_geom_settings( std::make_shared<GeometrySettings>() )
{
}

IfcPlusPlusSystem::~IfcPlusPlusSystem() = default;

void IfcPlusPlusSystem::addModel( std::unique_ptr<ViewerModel> model )
{
	m_view_controller->addModelScene( &model->m_scene );
	m_models.push_back( std::move( model ) );
	emit signalModelChanged();
}

std::vector<std::unique_ptr<ViewerModel> > IfcPlusPlusSystem::takeModels()
{
	setSelectedObjects( {} );
	m_undo_stack.clear();
	std::vector<std::unique_ptr<ViewerModel> > models = std::move( m_models );
	m_models.clear();
	if( !models.empty() )
	{
		m_view_controller->removeModelScenes();
		emit signalModelChanged();
	}
	return models;
}

void IfcPlusPlusSystem::setSelectedObjects( const std::vector<ViewerObject*>& objects )
{
	if( objects == m_selected_objects )
	{
		return;
	}
	for( const ViewerObject* object : m_selected_objects )
	{
		m_view_controller->setHighlighted( object, false );
	}
	m_selected_objects = objects;
	for( const ViewerObject* object : m_selected_objects )
	{
		m_view_controller->setHighlighted( object, true );
	}
	emit signalSelectionChanged();
}
