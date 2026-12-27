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

#include <istream>
#include <string>
#include <string_view>
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/BuildingModel.h"
#include "ifcpp/model/BuildingObject.h"
#include "ifcpp/model/StatusCallback.h"

class IFCQUERY_EXPORT ReaderSTEP : public StatusCallback
{
public:
	ReaderSTEP();
	~ReaderSTEP() override;

	/*\brief Opens the given file, reads the content, and adds the entities to targetModel. To read it into an empty model, call targetModel->clearIfcModel() before.
	  Errors are reported with messageCallback.
	  \param[in] filePath Absolute path of the file to read: .ifc, .ifcZIP or .zip. The path can be encoded in UTF-8, or in the encoding of the operating system.
	**/
	void loadModelFromFile( const std::string& filePath, shared_ptr<BuildingModel>& targetModel );

	/*\brief Same as loadModelFromFile, for a stream with the content of an .ifc file
	  \param[in] file_end_pos Position of the end in the stream. It is only used to allocate memory, so a wrong value is not an error.
	**/
	void loadModelFromStream( std::istream& content, std::streampos file_end_pos, shared_ptr<BuildingModel>& targetModel );

	//\brief Same as loadModelFromFile, for the content of an .ifc file in memory
	void loadModelFromBuffer( std::string_view content, shared_ptr<BuildingModel>& targetModel );

	//\brief Reads only the header section, for example to show the IFC version of a file without loading it
	void readHeader( std::istream& in, shared_ptr<BuildingModel>& target_model );

	//\brief Reads all entities, after the header section has been read
	void readData( std::istream& in, std::streampos file_end_pos, shared_ptr<BuildingModel>& model );

private:
	size_t readHeader( std::string_view content, BuildingModel& model );
	void readData( std::string_view data, BuildingModel& model );
	void readDataOrClear( std::string_view data, BuildingModel& model );
	bool isReadingCanceled( BuildingModel& model );
};
