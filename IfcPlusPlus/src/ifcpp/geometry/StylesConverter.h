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

#include <array>
#include <cstdint>
#include <map>
#include <shared_mutex>
#include <unordered_map>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>

class StyleData;

namespace IFC4X3
{
	class IfcBlobTexture;
	class IfcElement;
	class IfcMaterial;
	class IfcObjectDefinition;
	class IfcPresentationStyle;
	class IfcProduct;
	class IfcPropertySetDefinition;
	class IfcRepresentationItem;
}

/*\class StylesConverter
  \brief Converts presentation styles, materials and colours. The same style always gives the same StyleData object, so objects with the same style can be drawn together.
  All functions can be called by several threads at the same time.
*/
class IFCQUERY_EXPORT StylesConverter
{
public:
	/// Returns null if the style has no supported attributes
	shared_ptr<StyleData> convertIfcPresentationStyle(const shared_ptr<IFC4X3::IfcPresentationStyle>& style);

	/// Adds the styles that can be used for an item: fill area styles are only for IfcAnnotationFillArea, they are not the colour of a solid or surface
	/// \param item		null for the styles of a material or a complete representation
	void convertIfcPresentationStyles(const std::vector<shared_ptr<IFC4X3::IfcPresentationStyle> >& presentationStyles, const IFC4X3::IfcRepresentationItem* item, std::vector<shared_ptr<StyleData> >& styles);

	/// Adds the styles that are assigned to an item. If there are none, the colour of its IfcIndexedColourMap is used, unless the faces have different colours
	void convertRepresentationStyle(const shared_ptr<IFC4X3::IfcRepresentationItem>& item, std::vector<shared_ptr<StyleData> >& styles);

	/// Adds the styles of the materials of an element. If it has no material, the materials of its type are used
	void convertElementStyle(const shared_ptr<IFC4X3::IfcElement>& element, std::vector<shared_ptr<StyleData> >& styles);

	/// Adds a style for each complex property with the name "Color" in the property sets of a product
	void convertPropertyStyle(const shared_ptr<IFC4X3::IfcProduct>& product, std::vector<shared_ptr<StyleData> >& styles);

	void clearStylesCache();

	/// Content of the image file, for example a PNG file. It is empty if the texture is not valid
	static std::vector<uint8_t> getImageFile(const IFC4X3::IfcBlobTexture& texture);

private:
	void convertIfcMaterial(const IFC4X3::IfcMaterial& material, std::vector<shared_ptr<StyleData> >& styles);
	void convertPropertySet(const IFC4X3::IfcPropertySetDefinition* propertySet, std::vector<shared_ptr<StyleData> >& styles);

	/// Adds the styles of all materials that are assigned to an object. Returns false if there are no materials
	bool convertAssociatedMaterials(const IFC4X3::IfcObjectDefinition& object, std::vector<shared_ptr<StyleData> >& styles);

	/// Returns a style without an IFC entity
	shared_ptr<StyleData> getColourStyle(const vec4& colour);

	std::unordered_map<shared_ptr<IFC4X3::IfcPresentationStyle>, shared_ptr<StyleData> > m_styles;
	std::map<std::array<float, 4>, shared_ptr<StyleData> > m_colour_styles;
	std::shared_mutex m_mutex_styles;
};
