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
#include <cmath>
#include <mutex>
#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/IFC4X3/Entities.h>

#include <ifcpp/reader/ReaderUtil.h>
#include "GeometryInputData.h"
#include "StylesConverter.h"

using namespace IFC4X3;

namespace
{
	constexpr double DEFAULT_SHININESS = 35.0;
	constexpr double MAX_SHININESS = 128.0;		// limit of OpenGL
	constexpr float DEFAULT_SPECULAR_FACTOR = 0.1f;

	void convertIfcColourRgb(const IfcColourRgb& colourRgb, vec4& colour)
	{
		if (colourRgb.m_Red)	colour.r = static_cast<float>(colourRgb.m_Red->m_value);
		if (colourRgb.m_Green)	colour.g = static_cast<float>(colourRgb.m_Green->m_value);
		if (colourRgb.m_Blue)	colour.b = static_cast<float>(colourRgb.m_Blue->m_value);
	}

	vec4 scaleColour(const vec4& colour, float factor)
	{
		return vec4(colour.r * factor, colour.g * factor, colour.b * factor, colour.a);
	}

	void convertIfcColourOrFactor(const shared_ptr<IfcColourOrFactor>& colourOrFactor, const vec4& surfaceColour, vec4& colour)
	{
		// TYPE IfcColourOrFactor = SELECT ( IfcNormalisedRatioMeasure, IfcColourRgb);
		if (const IfcColourRgb* colourRgb = fastDynamicCast<IfcColourRgb>(colourOrFactor.get()))
		{
			convertIfcColourRgb(*colourRgb, colour);
		}
		else if (const IfcNormalisedRatioMeasure* factor = fastDynamicCast<IfcNormalisedRatioMeasure>(colourOrFactor.get()))
		{
			colour = scaleColour(surfaceColour, static_cast<float>(factor->m_value));
		}
	}

	/// Returns false if the colour is not known
	bool convertIfcColour(const shared_ptr<IfcColour>& ifcColour, vec4& colour)
	{
		// TYPE IfcColour = SELECT ( IfcColourSpecification, IfcPreDefinedColour );
		if (const IfcColourRgb* colourRgb = fastDynamicCast<IfcColourRgb>(ifcColour.get()))
		{
			convertIfcColourRgb(*colourRgb, colour);
			return true;
		}

		static const std::pair<const char*, vec4> PREDEFINED_COLOURS[] = {
			{ "black", { 0, 0, 0, 1 } }, { "red", { 1, 0, 0, 1 } }, { "green", { 0, 1, 0, 1 } }, { "blue", { 0, 0, 1, 1 } },
			{ "yellow", { 1, 1, 0, 1 } }, { "magenta", { 1, 0, 1, 1 } }, { "cyan", { 0, 1, 1, 1 } }, { "white", { 1, 1, 1, 1 } } };
		const IfcDraughtingPreDefinedColour* predefinedColour = fastDynamicCast<IfcDraughtingPreDefinedColour>(ifcColour.get());
		if (predefinedColour && predefinedColour->m_Name)
		{
			for (const auto& [name, value] : PREDEFINED_COLOURS)
			{
				if (std_iequal(predefinedColour->m_Name->m_value, name))
				{
					colour = value;
					return true;
				}
			}
		}
		return false;
	}

	/// Black is changed to a dark grey, because the edges of a black object are not visible
	void avoidBlack(vec4& colour)
	{
		if (colour.r < 0.05f && colour.g < 0.05f && colour.b < 0.05f)
		{
			colour = vec4(0.11f, 0.12f, 0.13f, colour.a);
		}
	}

	shared_ptr<StyleData> createStyle(int tag, StyleData::GeometryTypeEnum geometryType, vec4 colour, float specularFactor)
	{
		avoidBlack(colour);
		const shared_ptr<StyleData> styleData = std::make_shared<StyleData>(tag);
		styleData->m_apply_to_geometry_type = geometryType;
		styleData->m_color_ambient = colour;
		styleData->m_color_diffuse = colour;
		styleData->m_color_specular = scaleColour(colour, specularFactor);
		styleData->m_shininess = DEFAULT_SHININESS;
		styleData->m_transparency = 1.0 - colour.a;
		return styleData;
	}

	void convertHighlight(const shared_ptr<IfcSpecularHighlightSelect>& highlight, StyleData& styleData)
	{
		// TYPE IfcSpecularHighlightSelect = SELECT ( IfcSpecularExponent, IfcSpecularRoughness);
		if (const IfcSpecularExponent* exponent = fastDynamicCast<IfcSpecularExponent>(highlight.get()))
		{
			styleData.m_specular_exponent = exponent->m_value;
			styleData.m_shininess = exponent->m_value;
		}
		else if (const IfcSpecularRoughness* roughness = fastDynamicCast<IfcSpecularRoughness>(highlight.get()))
		{
			// usual conversion to an exponent: 0 is a mirror, and 1 is completely matt
			styleData.m_specular_roughness = roughness->m_value;
			styleData.m_shininess = 2.0 / std::max(std::pow(roughness->m_value, 4), 1e-6) - 2.0;
		}
		styleData.m_shininess = std::max(1.0, std::min(styleData.m_shininess, MAX_SHININESS));
	}

	/// \return value between 0 (opaque) and 1
	double getTransparency(const IfcSurfaceStyleShading& shading)
	{
		double transparency = shading.m_Transparency ? shading.m_Transparency->m_value : 0.0;
		if (transparency > 5.0)
		{
			transparency /= 255.0;	// some files have values between 0 and 255
		}
		return std::max(0.0, std::min(transparency, 1.0));
	}

	/// Returns null if there is no embedded image of the surface colour
	shared_ptr<IfcBlobTexture> getColourTexture(const IfcSurfaceStyle& surfaceStyle)
	{
		for (const shared_ptr<IfcSurfaceStyleElementSelect>& element : surfaceStyle.m_Styles)
		{
			const IfcSurfaceStyleWithTextures* styleWithTextures = fastDynamicCast<IfcSurfaceStyleWithTextures>(element.get());
			if (!styleWithTextures)
			{
				continue;
			}
			for (const shared_ptr<IfcSurfaceTexture>& texture : styleWithTextures->m_Textures)
			{
				const shared_ptr<IfcBlobTexture> blobTexture = fastDynamicPointerCast<IfcBlobTexture>(texture);
				if (!blobTexture || blobTexture->m_TextureTransform)
				{
					continue;	// not supported
				}
				const char* const otherModes[] = { "AMBIENT", "NORMAL", "EMISSIVE", "METALLICROUGHNESS", "OCCLUSION", "SHININESS", "SPECULAR" };
				if (!blobTexture->m_Mode || std::find(std::begin(otherModes), std::end(otherModes), blobTexture->m_Mode->m_value) == std::end(otherModes))
				{
					return blobTexture;
				}
			}
		}
		return shared_ptr<IfcBlobTexture>();
	}

	shared_ptr<StyleData> convertIfcSurfaceStyle(const IfcSurfaceStyle& surfaceStyle)
	{
		// TYPE IfcSurfaceStyleElementSelect = SELECT (IfcExternallyDefinedSurfaceStyle, IfcSurfaceStyleLighting, IfcSurfaceStyleRefraction, IfcSurfaceStyleShading, IfcSurfaceStyleWithTextures);
		for (const shared_ptr<IfcSurfaceStyleElementSelect>& element : surfaceStyle.m_Styles)
		{
			const IfcSurfaceStyleShading* shading = fastDynamicCast<IfcSurfaceStyleShading>(element.get());
			if (!shading)
			{
				continue;	// not supported
			}

			vec4 surfaceColour(0.8f, 0.82f, 0.84f, 1.f);
			if (shading->m_SurfaceColour)
			{
				convertIfcColourRgb(*shading->m_SurfaceColour, surfaceColour);
			}
			surfaceColour.a = static_cast<float>(1.0 - getTransparency(*shading));
			const shared_ptr<StyleData> styleData = createStyle(surfaceStyle.m_tag, StyleData::GEOM_TYPE_SURFACE, surfaceColour, 1.f);
			if (const IfcSurfaceStyleRendering* rendering = fastDynamicCast<const IfcSurfaceStyleRendering>(shading))
			{
				convertIfcColourOrFactor(rendering->m_DiffuseColour, styleData->m_color_ambient, styleData->m_color_diffuse);
				convertIfcColourOrFactor(rendering->m_SpecularColour, styleData->m_color_ambient, styleData->m_color_specular);
				if (rendering->m_SpecularHighlight)
				{
					convertHighlight(rendering->m_SpecularHighlight, *styleData);
				}
				styleData->m_reflectance_method = rendering->m_ReflectanceMethod;
			}
			styleData->m_texture = getColourTexture(surfaceStyle);
			return styleData;
		}
		return shared_ptr<StyleData>();
	}

	/// Returns null if the curve style has no colour
	shared_ptr<StyleData> convertIfcCurveStyle(const IfcCurveStyle* curveStyle, int tag, StyleData::GeometryTypeEnum geometryType)
	{
		vec4 colour(0, 0, 0, 1);
		return curveStyle && convertIfcColour(curveStyle->m_CurveColour, colour) ? createStyle(tag, geometryType, colour, DEFAULT_SPECULAR_FACTOR) : shared_ptr<StyleData>();
	}

	shared_ptr<StyleData> convertIfcFillAreaStyle(const IfcFillAreaStyle& fillAreaStyle)
	{
		// TYPE IfcFillStyleSelect = SELECT ( IfcColour, IfcExternallyDefinedHatchStyle, IfcFillAreaStyleHatching, IfcFillAreaStyleTiles);
		shared_ptr<StyleData> hatchingStyle;
		for (const shared_ptr<IfcFillStyleSelect>& fillStyle : fillAreaStyle.m_FillStyles)
		{
			vec4 colour(0, 0, 0, 1);
			if (convertIfcColour(fastDynamicPointerCast<IfcColour>(fillStyle), colour))
			{
				return createStyle(fillAreaStyle.m_tag, StyleData::GEOM_TYPE_SURFACE, colour, DEFAULT_SPECULAR_FACTOR);
			}
			if (const IfcFillAreaStyleHatching* hatching = fastDynamicCast<IfcFillAreaStyleHatching>(fillStyle.get()))
			{
				// hatchings are not supported, but their colour is used if there is no other one
				hatchingStyle = convertIfcCurveStyle(hatching->m_HatchLineAppearance.get(), fillAreaStyle.m_tag, StyleData::GEOM_TYPE_SURFACE);
			}
		}
		return hatchingStyle;
	}

	shared_ptr<StyleData> convertIfcTextStyle(const shared_ptr<IfcTextStyle>& textStyle)
	{
		vec4 colour(0, 0, 0, 1);
		if (textStyle->m_TextCharacterAppearance)
		{
			convertIfcColour(textStyle->m_TextCharacterAppearance->m_Colour, colour);
		}
		const shared_ptr<StyleData> styleData = createStyle(textStyle->m_tag, StyleData::GEOM_TYPE_TEXT, colour, DEFAULT_SPECULAR_FACTOR);
		styleData->m_text_style = textStyle;
		return styleData;
	}

	/// Adds all materials of an IfcMaterialSelect
	void collectMaterials(const IfcMaterialSelect* select, std::vector<const IfcMaterial*>& materials)
	{
		// TYPE IfcMaterialSelect = SELECT (IfcMaterialDefinition, IfcMaterialList, IfcMaterialUsageDefinition);
		const auto addParts = [&materials](const auto& parts)
		{
			for (const auto& part : parts)
			{
				if (part && part->m_Material)
				{
					materials.push_back(part->m_Material.get());
				}
			}
		};

		if (const IfcMaterial* material = fastDynamicCast<const IfcMaterial>(select))
		{
			materials.push_back(material);
		}
		else if (const IfcMaterialList* materialList = fastDynamicCast<const IfcMaterialList>(select))
		{
			for (const shared_ptr<IfcMaterial>& listMaterial : materialList->m_Materials)
			{
				if (listMaterial)
				{
					materials.push_back(listMaterial.get());
				}
			}
		}
		else if (const IfcMaterialLayerSetUsage* layerSetUsage = fastDynamicCast<const IfcMaterialLayerSetUsage>(select))
		{
			collectMaterials(layerSetUsage->m_ForLayerSet.get(), materials);
		}
		else if (const IfcMaterialLayerSet* layerSet = fastDynamicCast<const IfcMaterialLayerSet>(select))
		{
			addParts(layerSet->m_MaterialLayers);
		}
		else if (const IfcMaterialConstituentSet* constituentSet = fastDynamicCast<const IfcMaterialConstituentSet>(select))
		{
			addParts(constituentSet->m_MaterialConstituents);
		}
		else if (const IfcMaterialProfileSetUsage* profileSetUsage = fastDynamicCast<const IfcMaterialProfileSetUsage>(select))
		{
			collectMaterials(profileSetUsage->m_ForProfileSet.get(), materials);
		}
		else if (const IfcMaterialProfileSet* profileSet = fastDynamicCast<const IfcMaterialProfileSet>(select))
		{
			addParts(profileSet->m_MaterialProfiles);
		}
		else if (const IfcMaterialLayer* layer = fastDynamicCast<const IfcMaterialLayer>(select))
		{
			collectMaterials(layer->m_Material.get(), materials);
		}
		else if (const IfcMaterialConstituent* constituent = fastDynamicCast<const IfcMaterialConstituent>(select))
		{
			collectMaterials(constituent->m_Material.get(), materials);
		}
		else if (const IfcMaterialProfile* profile = fastDynamicCast<const IfcMaterialProfile>(select))
		{
			collectMaterials(profile->m_Material.get(), materials);
		}
	}

	bool isTransparent(const std::vector<shared_ptr<StyleData> >& styles)
	{
		return std::any_of(styles.begin(), styles.end(), [](const shared_ptr<StyleData>& style) { return style->m_transparency > 0.01; });
	}

	/// Returns false if the map has several colours or if it is not valid
	bool getSingleColour(const IfcIndexedColourMap& colourMap, vec4& colour)
	{
		if (!colourMap.m_Colours || colourMap.m_ColourIndex.empty())
		{
			return false;
		}
		const List2D<double>& colours = colourMap.m_Colours->m_ColourList;
		const int index = colourMap.m_ColourIndex.front();
		const bool isSingleColour = std::all_of(colourMap.m_ColourIndex.begin(), colourMap.m_ColourIndex.end(), [index](int otherIndex) { return otherIndex == index; });
		if (!isSingleColour || index < 1 || static_cast<size_t>(index) > colours.size() || colours[index - 1].size() < 3)
		{
			return false;
		}
		const List2DRow<const double> rgb = colours[index - 1];
		colour = vec4(static_cast<float>(rgb[0]), static_cast<float>(rgb[1]), static_cast<float>(rgb[2]), colourMap.m_Opacity ? static_cast<float>(colourMap.m_Opacity->m_value) : 1.f);
		return true;
	}
}

std::vector<uint8_t> StylesConverter::getImageFile(const IfcBlobTexture& texture)
{
	// the first digit is the number of unused bits
	std::vector<uint8_t> file;
	const std::string code = texture.m_RasterCode ? texture.m_RasterCode->m_value : "";
	const auto getDigit = [](char digit) { return digit >= '0' && digit <= '9' ? digit - '0' : digit >= 'A' && digit <= 'F' ? digit - 'A' + 10 : digit >= 'a' && digit <= 'f' ? digit - 'a' + 10 : -1; };
	file.reserve(code.size() / 2);
	for (size_t ii = 1; ii + 1 < code.size(); ii += 2)
	{
		const int high = getDigit(code[ii]);
		const int low = getDigit(code[ii + 1]);
		if (high < 0 || low < 0)
		{
			return std::vector<uint8_t>();
		}
		file.push_back(static_cast<uint8_t>(high * 16 + low));
	}
	return file;
}

void StylesConverter::clearStylesCache()
{
	const std::unique_lock<std::shared_mutex> lock(m_mutex_styles);
	m_styles.clear();
	m_colour_styles.clear();
}

shared_ptr<StyleData> StylesConverter::convertIfcPresentationStyle(const shared_ptr<IfcPresentationStyle>& style)
{
	{
		const std::shared_lock<std::shared_mutex> lock(m_mutex_styles);
		const auto it = m_styles.find(style);
		if (it != m_styles.end())
		{
			return it->second;
		}
	}

	// ENTITY IfcPresentationStyle ABSTRACT SUPERTYPE OF(ONEOF(IfcCurveStyle, IfcFillAreaStyle, IfcSurfaceStyle, IfcTextStyle));
	shared_ptr<StyleData> styleData;
	if (const IfcSurfaceStyle* surfaceStyle = fastDynamicCast<IfcSurfaceStyle>(style.get()))
	{
		styleData = convertIfcSurfaceStyle(*surfaceStyle);
	}
	else if (const IfcCurveStyle* curveStyle = fastDynamicCast<IfcCurveStyle>(style.get()))
	{
		styleData = convertIfcCurveStyle(curveStyle, curveStyle->m_tag, StyleData::GEOM_TYPE_CURVE);
	}
	else if (const IfcFillAreaStyle* fillAreaStyle = fastDynamicCast<IfcFillAreaStyle>(style.get()))
	{
		styleData = convertIfcFillAreaStyle(*fillAreaStyle);
	}
	else if (const shared_ptr<IfcTextStyle> textStyle = fastDynamicPointerCast<IfcTextStyle>(style))
	{
		styleData = convertIfcTextStyle(textStyle);
	}
	const std::unique_lock<std::shared_mutex> lock(m_mutex_styles);
	return m_styles.emplace(style, styleData).first->second;
}

shared_ptr<StyleData> StylesConverter::getColourStyle(const vec4& colour)
{
	const std::unique_lock<std::shared_mutex> lock(m_mutex_styles);
	shared_ptr<StyleData>& styleData = m_colour_styles[{ colour.r, colour.g, colour.b, colour.a }];
	if (!styleData)
	{
		styleData = createStyle(-1, StyleData::GEOM_TYPE_ANY, colour, 1.f);
	}
	return styleData;
}

void StylesConverter::convertIfcPresentationStyles(const std::vector<shared_ptr<IfcPresentationStyle> >& presentationStyles, const IfcRepresentationItem* item, std::vector<shared_ptr<StyleData> >& styles)
{
	const bool isFillArea = item && item->classID() == IFCANNOTATIONFILLAREA;
	for (const shared_ptr<IfcPresentationStyle>& style : presentationStyles)
	{
		if (!style || (!isFillArea && style->classID() == IFCFILLAREASTYLE))
		{
			continue;
		}
		if (const shared_ptr<StyleData> styleData = convertIfcPresentationStyle(style))
		{
			styles.push_back(styleData);
		}
	}
}

void StylesConverter::convertRepresentationStyle(const shared_ptr<IfcRepresentationItem>& item, std::vector<shared_ptr<StyleData> >& styles)
{
	const size_t numStylesBefore = styles.size();
	for (const weak_ptr<IfcStyledItem>& styledItemWeak : item->m_StyledByItem_inverse)
	{
		if (const shared_ptr<IfcStyledItem> styledItem = styledItemWeak.lock())
		{
			convertIfcPresentationStyles(styledItem->m_Styles, item.get(), styles);
		}
	}

	if (styles.size() > numStylesBefore)
	{
		return;
	}
	if (const IfcTessellatedFaceSet* faceSet = fastDynamicCast<IfcTessellatedFaceSet>(item.get()))
	{
		for (const weak_ptr<IfcIndexedColourMap>& colourMapWeak : faceSet->m_HasColours_inverse)
		{
			const shared_ptr<IfcIndexedColourMap> colourMap = colourMapWeak.lock();
			vec4 colour;
			if (colourMap && getSingleColour(*colourMap, colour))
			{
				styles.push_back(getColourStyle(colour));
			}
		}
	}
}

void StylesConverter::convertIfcMaterial(const IfcMaterial& material, std::vector<shared_ptr<StyleData> >& styles)
{
	for (const weak_ptr<IfcMaterialDefinitionRepresentation>& definitionWeak : material.m_HasRepresentation_inverse)
	{
		const shared_ptr<IfcMaterialDefinitionRepresentation> definition = definitionWeak.lock();
		if (!definition)
		{
			continue;
		}
		for (const shared_ptr<IfcRepresentation>& representation : definition->m_Representations)
		{
			if (!representation)
			{
				continue;
			}
			for (const shared_ptr<IfcRepresentationItem>& item : representation->m_Items)
			{
				if (const IfcStyledItem* styledItem = fastDynamicCast<IfcStyledItem>(item.get()))
				{
					convertIfcPresentationStyles(styledItem->m_Styles, nullptr, styles);
				}
			}
		}
	}
}

bool StylesConverter::convertAssociatedMaterials(const IfcObjectDefinition& object, std::vector<shared_ptr<StyleData> >& styles)
{
	bool hasMaterials = false;
	for (const weak_ptr<IfcRelAssociates>& associationWeak : object.m_HasAssociations_inverse)
	{
		const shared_ptr<IfcRelAssociates> association = associationWeak.lock();
		const IfcRelAssociatesMaterial* materialAssociation = fastDynamicCast<IfcRelAssociatesMaterial>(association.get());
		if (!materialAssociation)
		{
			continue;
		}
		const IfcMaterialSelect* select = materialAssociation->m_RelatingMaterial.get();
		std::vector<const IfcMaterial*> materials;
		collectMaterials(select, materials);
		hasMaterials |= !materials.empty();

		// The complete element is drawn with the last style. Transparent layers (for example an air gap or a membrane) come first, so that they don't make a wall transparent
		const bool isLayered = materials.size() > 1 && (fastDynamicCast<const IfcMaterialLayerSetUsage>(select) || fastDynamicCast<const IfcMaterialLayerSet>(select));
		const size_t begin = styles.size();
		size_t numTransparent = begin;
		for (const IfcMaterial* material : materials)
		{
			std::vector<shared_ptr<StyleData> > materialStyles;
			convertIfcMaterial(*material, materialStyles);
			if (isLayered && isTransparent(materialStyles))
			{
				styles.insert(styles.begin() + numTransparent, materialStyles.begin(), materialStyles.end());
				numTransparent += materialStyles.size();
			}
			else
			{
				styles.insert(styles.end(), materialStyles.begin(), materialStyles.end());
			}
		}
		if (numTransparent > begin && styles.size() > numTransparent)
		{
			// addStyle ignores a style that is already in the list, so keep only the last one. Otherwise a wall with tiles on both sides would get the colour of an inner layer
			const shared_ptr<StyleData> lastStyle = styles.back();
			styles.erase(std::remove(styles.begin() + numTransparent, styles.end() - 1, lastStyle), styles.end() - 1);
		}
	}
	return hasMaterials;
}

void StylesConverter::convertElementStyle(const shared_ptr<IfcElement>& element, std::vector<shared_ptr<StyleData> >& styles)
{
	if (convertAssociatedMaterials(*element, styles))
	{
		return;
	}
	for (const weak_ptr<IfcRelDefinesByType>& typeRelationWeak : element->m_IsTypedBy_inverse)
	{
		const shared_ptr<IfcRelDefinesByType> typeRelation = typeRelationWeak.lock();
		if (typeRelation && typeRelation->m_RelatingType)
		{
			convertAssociatedMaterials(*typeRelation->m_RelatingType, styles);
		}
	}
}

void StylesConverter::convertPropertyStyle(const shared_ptr<IfcProduct>& product, std::vector<shared_ptr<StyleData> >& styles)
{
	for (const weak_ptr<IfcRelDefinesByProperties>& relationWeak : product->m_IsDefinedBy_inverse)
	{
		const shared_ptr<IfcRelDefinesByProperties> relation = relationWeak.lock();
		if (!relation)
		{
			continue;
		}

		// TYPE IfcPropertySetDefinitionSelect = SELECT (IfcPropertySetDefinition, IfcPropertySetDefinitionSet);
		const IfcPropertySetDefinitionSelect* definition = relation->m_RelatingPropertyDefinition.get();
		if (const IfcPropertySetDefinitionSet* definitionSet = fastDynamicCast<const IfcPropertySetDefinitionSet>(definition))
		{
			for (const shared_ptr<IfcPropertySetDefinition>& propertySet : definitionSet->m_vec)
			{
				convertPropertySet(propertySet.get(), styles);
			}
		}
		else
		{
			convertPropertySet(fastDynamicCast<const IfcPropertySetDefinition>(definition), styles);
		}
	}
}

void StylesConverter::convertPropertySet(const IfcPropertySetDefinition* propertySet, std::vector<shared_ptr<StyleData> >& styles)
{
	const IfcPropertySet* simplePropertySet = fastDynamicCast<const IfcPropertySet>(propertySet);
	if (!simplePropertySet)
	{
		return;
	}
	for (const shared_ptr<IfcProperty>& property : simplePropertySet->m_HasProperties)
	{
		if (!property || property->classID() != IFCCOMPLEXPROPERTY)
		{
			continue;
		}
		const IfcComplexProperty& complexProperty = static_cast<const IfcComplexProperty&>(*property);
		if (!complexProperty.m_UsageName || !std_iequal(complexProperty.m_UsageName->m_value, "Color") || complexProperty.m_HasProperties.size() < 3)
		{
			continue;
		}

		// red, green and blue as values between 0 and 255
		float rgb[3];
		bool isValid = true;
		for (size_t ii = 0; ii < 3; ++ii)
		{
			const IfcPropertySingleValue* component = fastDynamicCast<IfcPropertySingleValue>(complexProperty.m_HasProperties[ii].get());
			const IfcInteger* value = component ? fastDynamicCast<IfcInteger>(component->m_NominalValue.get()) : nullptr;
			isValid = isValid && value;
			rgb[ii] = value ? static_cast<float>(value->m_value) / 255.f : 0.f;
		}
		if (isValid)
		{
			styles.push_back(getColourStyle(vec4(rgb[0], rgb[1], rgb[2], 1.f)));
		}
	}
}
