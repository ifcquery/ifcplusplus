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

#include "ifcpp/model/AttributeObject.h"
#include "ifcpp/writer/WriterUtil.h"

void AttributeObjectVector::writeStepParameter( StepStream& stream, bool is_select_type, size_t precision ) const
{
	stream << '(';
	for( size_t ii = 0; ii < m_vec.size(); ++ii )
	{
		if( ii > 0 )
		{
			stream << ',';
		}
		writeAttribute( stream, m_vec[ii], is_select_type, precision );
	}
	stream << ')';
}

void BoolAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	writeBool( stream, m_value );
}

void LogicalAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	writeLogical( stream, m_value );
}

void IntegerAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	stream << m_value;
}

void RealAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t precision ) const
{
	writeReal( stream, m_value, precision );
}

void StringAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	writeString( stream, m_value );
}

void BinaryAttribute::writeStepParameter( StepStream& stream, bool /*is_select_type*/, size_t /*precision*/ ) const
{
	writeBinary( stream, m_value );
}
