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
#include <string>
#include <utility>
#include <vector>

#include "ifcpp/model/BuildingException.h"
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/ParallelLoop.h"
#include "ifcpp/model/ParallelProgress.h"
#include "ifcpp/writer/StepStream.h"
#include "ifcpp/writer/WriterSTEP.h"

//\brief Returns the header section. The entities are always written in the current IFC version, although the header can come from a file with an older version
static std::string getHeader( BuildingModel& model )
{
	std::string header = model.getFileHeader();
	const size_t schema_begin = header.find( "FILE_SCHEMA" );
	const size_t schema_end = header.find( ';', schema_begin );
	if( schema_end != std::string::npos )
	{
		header.replace( schema_begin, schema_end - schema_begin, "FILE_SCHEMA(('" + model.getFileSchemaName() + "'))" );
	}
	return header;
}

void WriterSTEP::writeModelToStream( std::ostream& stream, shared_ptr<BuildingModel> model )
{
	if( !model )
	{
		throw BuildingException( "Model not set.", __FUNC__ );
	}
	if( model->getFileHeader().empty() )
	{
		model->initFileHeader( "fileName.ifc", "IfcPlusPlus" );
	}
	stream << "ISO-10303-21;\n" << getHeader( *model ) << "DATA;\n";

	// sort the entities by their tag
	using TagAndEntity = std::pair<int, const BuildingEntity*>;
	std::vector<TagAndEntity> entities;
	entities.reserve( model->getMapIfcEntities().size() );
	for( const auto& it : model->getMapIfcEntities() )
	{
		if( it.second )
		{
			entities.emplace_back( it.first, it.second.get() );
		}
	}
	const auto isLowerTag = []( const TagAndEntity& a, const TagAndEntity& b ) { return a.first < b.first; };
	if( !std::is_sorted( entities.begin(), entities.end(), isLowerTag ) )
	{
		parallelSort( entities, isLowerTag );
	}

	// Convert the entities to text in parallel. Only a limited number of chunks is converted at the same time, so that it is not necessary to keep the complete text in memory
	const size_t num_entities_per_chunk = 500;
	const size_t num_chunks = 256;
	std::vector<StepStream> chunks( std::min( num_chunks, entities.size()/num_entities_per_chunk + 1 ) );
	ParallelProgress progress( *this, "parse", 0.1, 0.9, entities.size() );
	for( size_t entities_begin = 0; entities_begin < entities.size(); entities_begin += chunks.size()*num_entities_per_chunk )
	{
		parallelFor( chunks.size(), 1, [&]( size_t chunk_index )
			{
				const size_t begin = std::min( entities_begin + chunk_index*num_entities_per_chunk, entities.size() );
				const size_t end = std::min( begin + num_entities_per_chunk, entities.size() );
				StepStream& chunk = chunks[chunk_index];
				chunk.m_buffer.clear();
				for( size_t ii = begin; ii < end; ++ii )
				{
					entities[ii].second->writeStepLine( chunk, m_writeNumberPrecision );
					chunk << '\n';
				}
				progress.add( end - begin );
			} );

		for( const StepStream& chunk : chunks )
		{
			stream.write( chunk.m_buffer.data(), chunk.m_buffer.size() );
		}
	}

	stream << "ENDSEC;\n" << "END-ISO-10303-21;\n";
	if( !stream )
	{
		messageCallback( "Could not write the complete model", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
	}
	progressValueCallback( 1.0, "parse" );
}
