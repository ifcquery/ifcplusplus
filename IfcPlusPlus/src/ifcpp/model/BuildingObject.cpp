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

#include "ifcpp/model/BuildingException.h"
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/InverseAttributes.h"
#include "ifcpp/writer/StepStream.h"
#include "ifcpp/writer/WriterUtil.h"

void BuildingObject::getStepParameter( std::stringstream& stream, bool is_select_type, size_t precision ) const
{
	StepStream step_stream;
	writeStepParameter( step_stream, is_select_type, precision );
	stream << step_stream.m_buffer;
}

void BuildingEntity::writeStepLine( StepStream& stream, size_t precision ) const
{
	stream << '#' << m_tag << '=' << getStepClassName() << '(';
	writeAttributes( stream, precision );
	stream << ");";
}

void BuildingEntity::getStepLine( std::stringstream& stream, size_t precision ) const
{
	StepStream step_stream;
	writeStepLine( step_stream, precision );
	stream << step_stream.m_buffer;
}

void BuildingEntity::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	writeReference( stream, this );
}

void BuildingEntity::setInverseCounterparts( const shared_ptr<BuildingEntity>& ptr_self )
{
	InverseReferences references;
	collectInverseReferences( ptr_self, references );
	for( size_t group = 0; group < InverseReferences::NUM_GROUPS; ++group )
	{
		references.moveToAttributes( group );
	}
}

void BuildingEntity::readStepArguments( const std::vector<std::string_view>& args, StepReadContext& context )
{
	if( args.size() != getNumAttributes() )
	{
		throw BuildingException( "Wrong parameter count for entity " + std::string( getStepClassName() ) + ", expecting " + std::to_string( getNumAttributes() )
			+ ", having " + std::to_string( args.size() ) + ". Entity ID: " + std::to_string( m_tag ) );
	}
	readAttributes( args, context );
}
