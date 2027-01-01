// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#pragma once

#include <map>
#include <string>
#include <vector>

// Preliminary structural design of the steel structure according to the Eurocodes: analysis as a frame in space with the loads of the analysis of 2005,
// members (EN 1993-1-1), bolted joints of the site and welds of the workshop (EN 1993-1-8, for stainless steel with EN 1993-1-4).
//
// It shows that the sections and joints of the model are reasonable. It does not replace the structural analysis and the independent check that are required for a building permit.

struct DesignCheck
{
	std::string group, name, detail;
	double utilisation = 0;			// design value of the action / design value of the resistance
};

// A weld as the design has chosen it. The model builds its welds from these values
struct WeldDesign
{
	enum Type
	{
		FILLET,		// on both sides of a plate, or all around a section
		SINGLE,		// fillet weld on one side only
		BUTT,		// V weld through the whole thickness, between two pieces of the same section
		BEVEL		// single bevel butt weld. 'throat' is its depth
	};
	Type type = FILLET;
	double throat = 0;				// a, mm. BUTT: thickness of the thickest part of the section
	double required = 0;			// throat that the design forces need, mm
	double utilisation = 0;
	std::string joint;				// "gusset plate to the column"
	std::string basis;				// design forces, for the report
	bool stainless = false;

	double leg() const { return throat * 1.4142135623730951; }
	std::string text() const;		// "fillet weld a = 5 mm"
};

struct TowerDesign
{
	std::vector<DesignCheck> checks;
	std::map<std::string, WeldDesign> welds;
	std::string report;				// in Markdown
	double maxUtilisation = 0;

	const WeldDesign& weld(const std::string& name) const;		// throws if there is no such weld
};

TowerDesign designTower();
