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

// A weld of the steel structure, as the design has chosen it (EN 1993-1-8 section 4). The model builds its welds from these values
struct WeldDesign
{
	enum Type
	{
		FILLET,		// fillet welds on both sides of a part, or all around a section
		BEVEL		// single bevel butt weld from the outer face of a flange, with a fillet weld at its root on the inner side: full penetration
	};
	static constexpr double BEVEL_ANGLE = 45;	// degrees, between the bevel and the plate (EN ISO 9692-1)
	static constexpr double ROOT_FACE = 2;		// mm, part of the flange that is not bevelled

	Type type = FILLET;
	double throat = 0;			// a of the fillet welds, mm
	double cap = 0;				// BEVEL: leg on the plate of the fillet weld that covers the butt weld
	double required = 0;		// throat that the design forces need, mm
	double utilisation = 0;
	std::string joint;			// "rafter, top flange to the end plate"
	std::string basis;			// design forces, for the report

	double leg() const { return throat * 1.4142135623730951; }
	double legOnPlate() const { return type == BEVEL ? cap : leg(); }	// on the outer side of a flange
	std::string text() const;	// "fillet weld a = 5 mm"
};

struct DesignResult
{
	std::vector<DesignCheck> checks;
	std::map<std::string, double> values;	// design forces and other results by name, for the property sets of the model
	std::map<std::string, WeldDesign> welds;
	std::string report;						// complete report in Markdown
	double maxUtilisation = 0;

	// highest utilisation of the checks whose name starts with the given text, 0 if there is none
	double utilisation(const std::string& name_begin) const;
	const WeldDesign& weld(const std::string& name) const;	// throws if there is no such weld
};

DesignResult runStructuralDesign(const HallParams& p);
