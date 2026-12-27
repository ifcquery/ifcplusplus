#pragma once

#include <map>
#include <string>
#include <vector>
#include "Params.h"

// Preliminary structural design of the hall according to the Eurocodes with the German national annexes:
// loads (EN 1991-1-1, -1-3, -1-4), analysis of the frame as a plane frame with second order effects (EN 1993-1-1, 5.2),
// members, connections (EN 1993-1-8), bracing and foundations (EN 1992-1-1, EN 1997-1).
//
// It shows that the sections and connections of the model are reasonable. It does not replace the structural analysis
// and the independent check that are required for a building permit.

struct DesignCheck
{
	std::string group;			// for example "Frame", "Connections"
	std::string name;
	std::string detail;			// design forces and resistances
	double utilisation = 0;		// design value of the action / design value of the resistance
};

struct DesignResult
{
	std::vector<DesignCheck> checks;
	std::map<std::string, double> values;	// design forces and other results by name, for the property sets of the model
	std::string report;						// complete report in Markdown
	double maxUtilisation = 0;

	// highest utilisation of the checks whose name starts with the given text, 0 if there is none
	double utilisation(const std::string& name_begin) const;
};

DesignResult runStructuralDesign(const HallParams& p);
