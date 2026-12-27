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
	else
	{
		// a file without schema can not be read by most programs
		header.insert( std::min( header.rfind( "ENDSEC" ), header.size() ), "FILE_SCHEMA(('" + model.getFileSchemaName() + "'));\n" );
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
	// While the chunks are converted, another thread writes the previous chunks into the stream
	const size_t num_entities_per_chunk = 500;
	const size_t num_chunks = 256;
	std::vector<StepStream> chunks( std::min( num_chunks, entities.size()/num_entities_per_chunk + 1 ) );
	std::vector<StepStream> previous_chunks( chunks.size() );
	if( model->hasRemovedEntities() )
	{
		for( size_t ii = 0; ii < chunks.size(); ++ii )
		{
			chunks[ii].m_map_entities = &model->getMapIfcEntities();
			previous_chunks[ii].m_map_entities = &model->getMapIfcEntities();
		}
	}
	const auto writePreviousChunks = [&]()
		{
			const size_t max_unused_memory = 4*1024*1024;
			for( StepStream& chunk : previous_chunks )
			{
				stream.write( chunk.m_buffer.data(), chunk.m_buffer.size() );
				chunk.m_buffer.clear();
				if( chunk.m_buffer.capacity() > max_unused_memory )
				{
					chunk.m_buffer = std::string();
				}
			}
		};

	ParallelProgress progress( *this, "parse", 0.1, 0.9, entities.size() );
	for( size_t entities_begin = 0; entities_begin < entities.size() && stream; entities_begin += chunks.size()*num_entities_per_chunk )
	{
		if( isCanceled() )
		{
			canceledCallback();
			return;
		}
		parallelFor( chunks.size() + 1, 1, [&]( size_t item )
			{
				if( item == 0 )
				{
					writePreviousChunks();
					return;
				}
				const size_t begin = std::min( entities_begin + ( item - 1 )*num_entities_per_chunk, entities.size() );
				const size_t end = std::min( begin + num_entities_per_chunk, entities.size() );
				StepStream& chunk = chunks[item - 1];
				for( size_t ii = begin; ii < end; ++ii )
				{
					entities[ii].second->writeStepLine( chunk, m_writeNumberPrecision );
					chunk << '\n';
				}
				progress.add( end - begin );
			} );
		chunks.swap( previous_chunks );
	}
	writePreviousChunks();

	size_t num_invalid_references = 0;
	for( size_t ii = 0; ii < chunks.size(); ++ii )
	{
		num_invalid_references += chunks[ii].m_num_invalid_references + previous_chunks[ii].m_num_invalid_references;
	}
	if( num_invalid_references > 0 )
	{
		messageCallback( std::to_string( num_invalid_references ) + " references to entities that are not in the model have been written as $", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
	}

	stream << "ENDSEC;\n" << "END-ISO-10303-21;\n";
	stream.flush();		// otherwise, an error could occur later when the stream is closed, for example if the disk is full
	if( !stream )
	{
		messageCallback( "Could not write the complete model", StatusCallback::MESSAGE_TYPE_ERROR, __FUNC__ );
	}
	progressValueCallback( 1.0, "parse" );
}
