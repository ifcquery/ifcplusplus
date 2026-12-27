/* -*-c++-*- IFC++ www.ifcquery.com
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

#include "IfcPlusPlusSystem.h"
#include "viewer/ViewController.h"
#include "CmdRemoveSelectedObjects.h"

CmdRemoveSelectedObjects::CmdRemoveSelectedObjects( IfcPlusPlusSystem* system ) : QUndoCommand( "Remove selected objects" ), m_system( system )
{
	for( ViewerObject* object : system->getSelectedObjects() )
	{
		// objects that are hidden already must not become visible with undo
		if( ViewController::isVisible( object ) )
		{
			m_objects.push_back( object );
			const ObjectRange& range = object->m_range;
			for( uint32_t number = range.m_begin; number < range.m_end; ++number )
			{
				if( range.m_scene->getObjectState( number ) & OBJECT_HIDDEN )
				{
					m_hidden_children.push_back( { range.m_scene, number, number + 1 } );
				}
			}
		}
	}
}

void CmdRemoveSelectedObjects::redo()
{
	m_system->setSelectedObjects( {} );
	for( const ViewerObject* object : m_objects )
	{
		m_system->getViewController()->setVisible( object, false );
	}
}

void CmdRemoveSelectedObjects::undo()
{
	for( const ViewerObject* object : m_objects )
	{
		m_system->getViewController()->setVisible( object, true );
	}
	for( const ObjectRange& range : m_hidden_children )
	{
		range.m_scene->setObjectState( range.m_begin, range.m_end, OBJECT_HIDDEN, true );
	}
	m_system->setSelectedObjects( m_objects );
}
