#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include <ifcpp/geometry/ClashCheck.h>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/IFC4X3/EntityFactory.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/model/SchemaCheck.h>
#include <ifcpp/reader/ReaderSTEP.h>

// Loads an IFC file. Errors that the reader finds are written to the console
shared_ptr<BuildingModel> loadFile(const std::string& path)
{
	shared_ptr<BuildingModel> model = std::make_shared<BuildingModel>();
	ReaderSTEP reader;
	reader.setMessageCallBack([](const shared_ptr<StatusCallback::Message>& m)
	{
		if (m->m_message_type == StatusCallback::MESSAGE_TYPE_ERROR || m->m_message_type == StatusCallback::MESSAGE_TYPE_WARNING)
		{
			std::cout << m->m_message_text << "\n";
		}
	});
	reader.loadModelFromFile(path, model);
	return model;
}

struct ClashOfElements
{
	const IFC4X3::IfcElement* m_first;
	const IFC4X3::IfcElement* m_second;
	double m_depth;		// mm
	vec3 m_position;	// m
};

// True if the element is a part of the assembly, or a part of one of its parts
bool isPartOf(const IFC4X3::IfcObjectDefinition* element, const IFC4X3::IfcObjectDefinition* assembly)
{
	for (int level = 0; element && level < 20; ++level)
	{
		const shared_ptr<IFC4X3::IfcRelAggregates> aggregates = element->m_Decomposes_inverse.empty() ? nullptr : element->m_Decomposes_inverse[0].lock();
		element = aggregates ? aggregates->m_RelatingObject.get() : nullptr;
		if (element == assembly)
		{
			return true;
		}
	}
	return false;
}

// Clashes between the elements. Reinforcement lies in the concrete, and bolts fill their holes, so they are not checked. The tolerance is in mm
std::vector<ClashOfElements> findClashes(const shared_ptr<BuildingModel>& model, double tolerance, std::ostream& log)
{
	const shared_ptr<GeometrySettings> settings = std::make_shared<GeometrySettings>();
	settings->setKeepMappedItemTransforms(true);
	settings->setHandleStyledItems(false);
	ClashCheck::setCircleTolerance(*settings, tolerance / 2000);
	GeometryConverter converter(model, settings);
	converter.convertGeometry();

	std::vector<const IFC4X3::IfcElement*> elements;
	std::vector<shared_ptr<ProductShapeData> > shapes;
	for (const auto& entry : model->getMapIfcEntities())
	{
		using namespace IFC4X3;
		const IfcElement* element = dynamic_cast<const IfcElement*>(entry.second.get());
		if (element && element->m_Representation && !dynamic_cast<const IfcFeatureElement*>(element) && !dynamic_cast<const IfcVirtualElement*>(element) && !dynamic_cast<const IfcReinforcingElement*>(element)
			&& !dynamic_cast<const IfcMechanicalFastener*>(element) && !dynamic_cast<const IfcFastener*>(element))
		{
			const auto shape = converter.getShapeInputData().find(element->m_GlobalId->m_value);
			if (shape != converter.getShapeInputData().end())
			{
				elements.push_back(element);
				shapes.push_back(shape->second);
			}
		}
	}

	const ClashCheck::Result result = ClashCheck::compute(shapes, tolerance / 1000, [&](size_t a, size_t b) { return !isPartOf(elements[a], elements[b]) && !isPartOf(elements[b], elements[a]); });
	log << "Clash check: " << shapes.size() - result.numWithoutBody << " elements, " << result.numPairs << " pairs close to each other, " << result.clashes.size() << " clashes. "
		<< result.numWithoutBody << " elements without a closed body are not checked\n";
	std::vector<ClashOfElements> clashes;
	for (const ClashCheck::Clash& clash : result.clashes)
	{
		clashes.push_back({ elements[clash.first], elements[clash.second], clash.depth * 1000, clash.position });
	}
	return clashes;
}

// The files in the folder wrong_files contain a comment behind each wrong entity, with the names of all rules that are not fulfilled:
// #12=IFCDIRECTION((0.,0.,0.)); /* MagnitudeGreaterZero */
// An overlap with another element is written with its depth in mm: /* Clash#30=25 */
// Returns the number of differences between these comments and the errors that are found
size_t testFile(const std::filesystem::path& path)
{
	std::set<std::string> expected;
	std::ifstream file(path);
	for (std::string line; std::getline(file, line); )
	{
		const size_t comment = line.find("/*");
		if (line[0] == '#' && comment != std::string::npos)
		{
			std::istringstream rules(line.substr(comment + 2, line.rfind("*/") - comment - 2));
			for (std::string rule; rules >> rule; )
			{
				expected.insert(line.substr(0, line.find('=')) + " " + rule);
			}
		}
	}

	std::set<std::string> found;
	const shared_ptr<BuildingModel> model = loadFile(path.string());
	for (const SchemaError& error : checkSchema(*model))
	{
		found.insert("#" + std::to_string(error.m_tag) + " " + error.m_rule);
	}
	std::ostringstream log;
	for (const ClashOfElements& clash : findClashes(model, 1, log))
	{
		found.insert("#" + std::to_string(clash.m_first->m_tag) + " Clash#" + std::to_string(clash.m_second->m_tag) + "=" + std::to_string(std::lround(clash.m_depth)));
	}

	size_t numDifferences = 0;
	const auto compare = [&](const std::set<std::string>& a, const std::set<std::string>& b, const char* text)
	{
		for (const std::string& error : a)
		{
			if (b.count(error) == 0)
			{
				std::cout << "  " << text << error << "\n";
				++numDifferences;
			}
		}
	};
	compare(expected, found, "not found: ");
	compare(found, expected, "not expected: ");
	std::cout << path.filename().string() << ": " << expected.size() << " errors expected, " << numDifferences << " differences\n";
	return numDifferences;
}

int main(int argc, char** argv)
{
	const std::string argument = argc > 1 ? argv[1] : "";
	if (argument == "--test" && argc == 3)
	{
		size_t numDifferences = 0;
		for (const auto& file : std::filesystem::directory_iterator(argv[2]))
		{
			numDifferences += testFile(file.path());
		}
		return numDifferences == 0 ? 0 : 1;
	}
	if (argument.empty() || argc > 3)
	{
		std::cout << "Usage: CheckFile model.ifc                  rules of the schema\n"
			"       CheckFile model.ifc <tolerance in mm>  also overlaps of elements that are deeper than the tolerance\n"
			"       CheckFile --test folder" << std::endl;
		return 1;
	}

	const shared_ptr<BuildingModel> model = loadFile(argument);
	if (model->getMapIfcEntities().empty())
	{
		return 1;
	}
	const std::vector<SchemaError> errors = checkSchema(*model);
	writeSchemaErrors(errors, std::cout);
	std::vector<ClashOfElements> clashes;
	if (argc == 3)
	{
		clashes = findClashes(model, std::max(0.1, std::atof(argv[2])), std::cout);
		// the same parts can overlap at many places, so each kind of clash is listed once, with its deepest overlap
		std::map<std::string, std::pair<size_t, const ClashOfElements*> > kinds;
		const auto describe = [](const IFC4X3::IfcElement& element) { return element.getStepClassName() + (element.m_Name ? " '" + element.m_Name->m_value + "'" : ""); };
		for (const ClashOfElements& clash : clashes)
		{
			std::pair<size_t, const ClashOfElements*>& kind = kinds[describe(*clash.m_first) + " / " + describe(*clash.m_second)];
			if (kind.first++ == 0 || clash.m_depth > kind.second->m_depth)
			{
				kind.second = &clash;
			}
		}
		for (const auto& kind : kinds)
		{
			const ClashOfElements& clash = *kind.second.second;
			std::cout << "  " << kind.second.first << " x  " << kind.first << ": #" << clash.m_first->m_tag << " / #" << clash.m_second->m_tag << " overlap " << std::round(clash.m_depth * 10) / 10 << " mm at ("
				<< clash.m_position.x << ", " << clash.m_position.y << ", " << clash.m_position.z << ") m\n";
		}
	}
	return errors.empty() && clashes.empty() ? 0 : 1;
}
