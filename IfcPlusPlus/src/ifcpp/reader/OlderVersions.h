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
#include <string_view>
#include <vector>
#include "ifcpp/model/BasicTypes.h"
#include "ifcpp/model/BuildingObject.h"

// The generated classes correspond to the current IFC version. Entities of older versions are converted when they are read.

//\brief Creates an object for an entity that does not exist any more in the current IFC version, for example IfcWall for IFCWALLSTANDARDCASE. The result is nullptr if there is no replacement.
shared_ptr<BuildingEntity> createReplacedEntity( std::string_view keyword );

/*\class ArgumentConverter
  \brief Converts the arguments of an entity, so that there is one for each attribute in the current IFC version. Attributes could be added, removed or moved to another position between
  the versions. If entities are read in parallel, each thread needs its own converter.
*/
class ArgumentConverter
{
public:
	//\param[in,out] args Arguments as they are in the file. After the conversion, they can refer to text in this object, so they are only valid until the next call.
	void convert( const BuildingEntity& entity, std::vector<std::string_view>& args );

private:
	void changeOrder( uint32_t class_id, std::vector<std::string_view>& args );
	void addBezierKnots( std::vector<std::string_view>& args );
	void addTypeNames( const char* type_name, std::vector<std::string_view>& args, size_t begin, size_t end );

	std::vector<std::string_view> m_args_in_file;
	std::string m_typed_values[8];			// for each argument
};
