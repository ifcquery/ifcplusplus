/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <filesystem>
#include <vector>
#include <ifcpp/model/BuildingModel.h>

/*\brief Class ModelWriter: saves a model as IFC file. It does not depend on Qt.
  Objects can be left out. The model itself is not changed in this case, they are only removed from a copy of it.
*/
class ModelWriter
{
public:
	/*
	  \param[in] model
	  \param[in] removed_objects Tags of the objects that are not written. The following entities are also left out: their parts and openings, relationships that have lost one of their sides,
	    and everything that is not used any more, for example geometry and properties. The project is always written
	  \param[in] path An existing file is only replaced if the new one is complete
	  \return Number of objects that have not been written. Throws an exception after an error
	*/
	static size_t writeModel( const shared_ptr<BuildingModel>& model, const std::vector<int>& removed_objects, const std::filesystem::path& path );

	//\brief Removes objects from the model, see writeModel. Returns the number of removed objects
	static size_t removeObjects( BuildingModel& model, const std::vector<int>& object_tags );
};
