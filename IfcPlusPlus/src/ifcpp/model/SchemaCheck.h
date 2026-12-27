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

#include <iosfwd>
#include <string>
#include <vector>
#include "ifcpp/model/GlobalDefines.h"

class BuildingModel;

//\brief Place in a model that does not correspond to the rules of the IFC schema
struct SchemaError
{
	int m_tag;					// number of the entity, for example 12 for #12
	const char* m_class_name;	// class of the entity, for example IfcWall
	const char* m_rule;			// name of the attribute, or name of the rule in the schema
	std::string m_text;			// what is wrong
};

/*\brief Checks a model with the rules of the schema IFC4X3_ADD2:
  - Attributes: mandatory attributes, sizes of lists, lists with the same item twice, types of select attributes, and values that are not allowed, for example a negative IfcPositiveLengthMeasure.
  - Inverse attributes: for example, an element can be contained in one spatial element only, and it can have one type only.
  - WHERE rules: predefined types and type objects of all classes, and about 240 other rules for relationships, properties, representations, profiles and geometry.
    Rules that are not checked are mostly those of structural analysis, textures, tables, and the lining of doors and windows.
  - GlobalId: each one has 22 valid characters, and exists only once. There is only one project.
  - Moreover, each element has to be in the spatial structure, directly or as a part of another element. This is not a rule of the schema, but such an element is not found in most applications.

  The model can be loaded from a file or created by an application, see also Author::finish. The inverse attributes have to be set, see BuildingModel::resolveInverseAttributes.
  Files of older IFC versions are converted when they are loaded, and checked with the same rules, except those that did not exist in IFC2X3.
  Text that the reader can not assign to an attribute is not part of the model, for example a reference to an entity of the wrong class. ReaderSTEP sends an error message in this case.
  \return All errors, in the order of the entities in the model
*/
IFCQUERY_EXPORT std::vector<SchemaError> checkSchema( BuildingModel& model );

//\brief Writes a summary: one line for each kind of error, with the number of entities and the first one of them
IFCQUERY_EXPORT void writeSchemaErrors( const std::vector<SchemaError>& errors, std::ostream& stream );
