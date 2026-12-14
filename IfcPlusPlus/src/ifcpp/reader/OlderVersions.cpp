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
#include <unordered_map>
#include <utility>

#include "ifcpp/IFC4X3/EntityFactory.h"
#include "OlderVersions.h"
#include "ReaderUtil.h"

using namespace IFC4X3;

shared_ptr<BuildingEntity> createReplacedEntity( std::string_view keyword )
{
	// Most of these entities have the same attributes as their replacement, for the others see ArgumentConverter. Only attribute DistributionPointFunction of IfcElectricDistributionPoint,
	// and attributes FillStyleTarget and GlobalOrLocal of IfcAnnotationFillAreaOccurrence are lost
	static const std::unordered_map<std::string_view, std::string_view> map_replaced_entities = {
		{ "IFC2DCOMPOSITECURVE", "IFCCOMPOSITECURVE" },
		{ "IFCANNOTATIONCURVEOCCURRENCE", "IFCSTYLEDITEM" },
		{ "IFCANNOTATIONFILLAREAOCCURRENCE", "IFCSTYLEDITEM" },
		{ "IFCANNOTATIONSURFACEOCCURRENCE", "IFCSTYLEDITEM" },
		{ "IFCANNOTATIONSYMBOLOCCURRENCE", "IFCSTYLEDITEM" },
		{ "IFCANNOTATIONTEXTOCCURRENCE", "IFCSTYLEDITEM" },
		{ "IFCBEAMSTANDARDCASE", "IFCBEAM" },
		{ "IFCBUILDINGELEMENT", "IFCBUILTELEMENT" },
		{ "IFCCOLUMNSTANDARDCASE", "IFCCOLUMN" },
		{ "IFCDOORSTANDARDCASE", "IFCDOOR" },
		{ "IFCELECTRICALELEMENT", "IFCBUILDINGELEMENTPROXY" },
		{ "IFCELECTRICDISTRIBUTIONPOINT", "IFCFLOWCONTROLLER" },
		{ "IFCELECTRICHEATERTYPE", "IFCSPACEHEATERTYPE" },
		{ "IFCEQUIPMENTELEMENT", "IFCBUILDINGELEMENTPROXY" },
		{ "IFCEXTENDEDMATERIALPROPERTIES", "IFCMATERIALPROPERTIES" },
		{ "IFCMEMBERSTANDARDCASE", "IFCMEMBER" },
		{ "IFCOPENINGSTANDARDCASE", "IFCOPENINGELEMENT" },
		{ "IFCPLATESTANDARDCASE", "IFCPLATE" },
		{ "IFCPROXY", "IFCBUILDINGELEMENTPROXY" },
		{ "IFCRELOCCUPIESSPACES", "IFCRELASSIGNSTOACTOR" },
		{ "IFCSLABELEMENTEDCASE", "IFCSLAB" },
		{ "IFCSLABSTANDARDCASE", "IFCSLAB" },
		{ "IFCWALLELEMENTEDCASE", "IFCWALL" },
		{ "IFCWINDOWSTANDARDCASE", "IFCWINDOW" } };
	const auto it = findClassName( map_replaced_entities, keyword );
	return it == map_replaced_entities.end() ? shared_ptr<BuildingEntity>() : EntityFactory::createEntityObject( it->second );
}

// ------------------------------------------------ order of the attributes -----------------------------------

//\brief Order of the attributes in an older IFC version
struct AttributeOrder
{
	uint32_t m_class_id;
	size_t m_num_arguments;				// number of attributes in the older version
	size_t m_checked_argument;			// The order is only used if this argument ...
	const char* m_checked_text;			// ... begins with this text. This is necessary if the number of attributes is the same in other versions
	std::vector<int> m_order;			// for each attribute in the current version: index of the argument in the older version, or NONE
};

static const int NONE = -1;

static const AttributeOrder* findAttributeOrder( uint32_t class_id, const std::vector<std::string_view>& args )
{
	static const AttributeOrder orders[] = {
		// IFC2X3
		{ IFCAPPROVAL, 7, 0, "", { 6, 5, 0, NONE, 2, 3, 4 } },		// ApprovalDateTime was a reference
		{ IFCASYMMETRICISHAPEPROFILEDEF, 12, 0, "", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 } },
		{ IFCBLOBTEXTURE, 6, 0, "", { 0, 1, NONE, 3, NONE, 4, 5 } },
		{ IFCBUILDINGELEMENTPROXY, 9, 7, ".", { 0, 1, 2, 3, 4, 5, 6, 8 } },		// IfcProxy
		{ IFCCONSTRUCTIONEQUIPMENTRESOURCE, 9, 0, "", { 0, 1, 2, 3, 4, 5 } },
		{ IFCCONSTRUCTIONMATERIALRESOURCE, 11, 7, ".", { 0, 1, 2, 3, 4, 5 } },
		{ IFCCONSTRUCTIONPRODUCTRESOURCE, 9, 0, "", { 0, 1, 2, 3, 4, 5 } },
		{ IFCCOSTSCHEDULE, 13, 0, "", { 0, 1, 2, 3, 4, 11, 12, 8 } },
		{ IFCCREWRESOURCE, 9, 0, "", { 0, 1, 2, 3, 4, 5 } },
		{ IFCCURRENCYRELATIONSHIP, 5, 0, "", { NONE, NONE, 0, 1, 2, NONE, 4 } },
		{ IFCDOCUMENTINFORMATIONRELATIONSHIP, 3, 0, "", { NONE, NONE, 0, 1, 2 } },
		{ IFCIMAGETEXTURE, 5, 0, "", { 0, 1, NONE, 3, NONE, 4 } },
		{ IFCLABORRESOURCE, 10, 0, "", { 0, 1, 2, 3, 4, 5 } },
		{ IFCMATERIALPROPERTIES, 4, 0, "#", { 3, 2, 1, 0 } },		// IfcExtendedMaterialProperties
		{ IFCPERFORMANCEHISTORY, 6, 0, "", { 0, 1, 2, 3, 4, NONE, 5 } },
		{ IFCPIXELTEXTURE, 8, 0, "", { 0, 1, NONE, 3, NONE, 4, 5, 6, 7 } },
		{ IFCPROCEDURE, 8, 6, ".", { 0, 1, 2, 3, 4, 5, NONE, 6 } },
		{ IFCPROPERTYDEPENDENCYRELATIONSHIP, 5, 0, "#", { 2, 3, 0, 1, 4 } },
		{ IFCSTRUCTURALLINEARACTION, 12, 11, ".PROJECTED_LENGTH.", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11 } },
		{ IFCSTRUCTURALLINEARACTION, 12, 11, ".TRUE_LENGTH.", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11 } },
		{ IFCSTRUCTURALPLANARACTION, 12, 11, ".PROJECTED_LENGTH.", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11 } },
		{ IFCSTRUCTURALPLANARACTION, 12, 11, ".TRUE_LENGTH.", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11 } },
		{ IFCSUBCONTRACTRESOURCE, 11, 7, ".", { 0, 1, 2, 3, 4, 5 } },
		{ IFCTASK, 10, 0, "", { 0, 1, 2, 3, 4, 5, NONE, 6, 7, 8, 9 } },
		{ IFCTEXTURECOORDINATEGENERATOR, 2, 0, "", { NONE, 0, 1 } },
		// IFC2X3 and IFC4
		{ IFCGRIDPLACEMENT, 2, 0, "", { NONE, 0, 1 } },
		// IFC4X1 and IFC4X2
		{ IFCALIGNMENT, 9, 0, "", { 0, 1, 2, 3, 4, 5, 6, 8 } },
		{ IFCBRIDGEPART, 10, 0, "", { 0, 1, 2, 3, 4, 5, 6, 7, 8, NONE, 9 } },
		{ IFCLINEARPLACEMENT, 4, 0, "", { NONE, NONE, 3 } },
		{ IFCLINEARPLACEMENT, 5, 0, "", { 0, NONE, 4 } } };

	const AttributeOrder* const found = std::find_if( std::begin( orders ), std::end( orders ), [&]( const AttributeOrder& order )
		{
			const std::string_view checked_text = order.m_checked_text;
			return order.m_class_id == class_id && order.m_num_arguments == args.size() && args[order.m_checked_argument].substr( 0, checked_text.size() ) == checked_text;
		} );
	return found == std::end( orders ) ? nullptr : found;
}

void ArgumentConverter::changeOrder( uint32_t class_id, std::vector<std::string_view>& args )
{
	if( const AttributeOrder* order = findAttributeOrder( class_id, args ) )
	{
		m_args_in_file.swap( args );
		args.clear();
		for( const int index : order->m_order )
		{
			args.push_back( index == NONE ? "$" : m_args_in_file[index] );
		}
	}
}

// ------------------------------------------------ ArgumentConverter -----------------------------------------

//\brief Converts numbers to values with type name, for example 0.5 to IFCPARAMETERVALUE(0.5). In older IFC versions, only one type was possible for some attributes.
void ArgumentConverter::addTypeNames( const char* type_name, std::vector<std::string_view>& args, size_t begin, size_t end )
{
	for( size_t ii = begin; ii < std::min( end, args.size() ); ++ii )
	{
		if( !isNullArgument( args[ii] ) && args[ii].find( '(' ) == std::string_view::npos )
		{
			m_typed_values[ii].assign( type_name ).append( "(" ).append( args[ii] ).append( ")" );
			args[ii] = m_typed_values[ii];
		}
	}
}

void ArgumentConverter::convert( const BuildingEntity& entity, std::vector<std::string_view>& args )
{
	const size_t num_attributes = entity.getNumAttributes();
	const uint32_t class_id = entity.classID();
	switch( class_id )
	{
	case IFCCOLOURRGB:							// did not have a name in early versions
	case IFCPRESENTATIONSTYLEASSIGNMENT:		// The first attribute is the name, inherited from IfcPresentationStyle. The reader replaces these entities by their styles
		if( args.size() < num_attributes )
		{
			args.insert( args.begin(), "$" );
		}
		break;

	case IFCTRIANGULATEDFACESET:
	case IFCTRIANGULATEDIRREGULARNETWORK:
		// early versions of IFC4X3: Coordinates, Closed, Normals, CoordIndex. All other versions: Coordinates, Normals, Closed, CoordIndex
		if( args.size() > 2 && ( args[1].substr( 0, 1 ) == "." || args[2].substr( 0, 1 ) == "(" ) )
		{
			std::swap( args[1], args[2] );
		}
		// the first version of IFC4 had attribute NormalIndex, which is a list of lists, instead of PnIndex
		if( args.size() > 4 && args[4].substr( 0, 2 ) == "((" )
		{
			args[4] = "$";
		}
		break;

	case IFCRELASSIGNSTOACTOR:
	case IFCRELASSIGNSTOCONTROL:
	case IFCRELASSIGNSTOGROUP:
	case IFCRELASSIGNSTOGROUPBYFACTOR:
	case IFCRELASSIGNSTOPROCESS:
	case IFCRELASSIGNSTOPRODUCT:
	case IFCRELASSIGNSTORESOURCE:
		// RelatedObjectsType was an enumeration like .PRODUCT., it is not used any more since IFC4
		if( args.size() > 5 )
		{
			args[5] = "$";
		}
		break;

	case IFCFIXEDREFERENCESWEPTAREASOLID:
	case IFCSURFACECURVESWEPTAREASOLID:
		addTypeNames( "IFCPARAMETERVALUE", args, 3, 5 );								// StartParam, EndParam
		break;

	case IFCPOINTBYDISTANCEEXPRESSION:
		addTypeNames( "IFCLENGTHMEASURE", args, 0, 1 );									// DistanceAlong
		break;

	case IFCBOUNDARYNODECONDITION:
	case IFCBOUNDARYNODECONDITIONWARPING:
		addTypeNames( "IFCLINEARSTIFFNESSMEASURE", args, 1, 4 );						// LinearStiffnessX, Y, Z
		addTypeNames( "IFCROTATIONALSTIFFNESSMEASURE", args, 4, 7 );					// RotationalStiffnessX, Y, Z
		addTypeNames( "IFCWARPINGMOMENTMEASURE", args, 7, 8 );							// WarpingStiffness
		break;

	case IFCBOUNDARYEDGECONDITION:
		addTypeNames( "IFCMODULUSOFLINEARSUBGRADEREACTIONMEASURE", args, 1, 4 );		// LinearStiffnessByLengthX, Y, Z
		addTypeNames( "IFCMODULUSOFROTATIONALSUBGRADEREACTIONMEASURE", args, 4, 7 );	// RotationalStiffnessByLengthX, Y, Z
		break;

	case IFCBOUNDARYFACECONDITION:
		addTypeNames( "IFCMODULUSOFSUBGRADEREACTIONMEASURE", args, 1, 4 );				// LinearStiffnessByAreaX, Y, Z
		break;

	case IFCBUILDINGELEMENTPROXY:
	case IFCCONSTRUCTIONMATERIALRESOURCE:
	case IFCMATERIALPROPERTIES:
	case IFCPROCEDURE:
	case IFCPROPERTYDEPENDENCYRELATIONSHIP:
	case IFCSTRUCTURALLINEARACTION:
	case IFCSTRUCTURALPLANARACTION:
	case IFCSUBCONTRACTRESOURCE:
		// the number of attributes is the same in older versions
		changeOrder( class_id, args );
		break;

	default:
		if( args.size() != num_attributes )
		{
			changeOrder( class_id, args );
		}
		break;
	}

	// attributes that have been added at the end are not defined in older versions
	args.resize( num_attributes, "$" );
}
