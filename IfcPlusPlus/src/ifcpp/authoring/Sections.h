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
#include "ifcpp/model/GlobalDefines.h"

namespace ifcpp
{

// Steel sections: EN 10365 I and H sections and channels with parallel flanges, EN 10210 hollow sections, EN 10056 equal leg angles, flat bars.
// Dimensions are in mm, the section properties are computed from the dimensions
struct IFCQUERY_EXPORT SteelSection
{
	enum Kind { I_SHAPE, CHS, RHS, ANGLE, CHANNEL, FLAT };

	std::string name;
	Kind kind = I_SHAPE;
	double h = 0;	// depth (CHS: outer diameter, angle: leg length, flat: width)
	double b = 0;	// width
	double tw = 0;	// web thickness (hollow sections, angles and flats: wall thickness)
	double tf = 0;	// flange thickness
	double r = 0;	// root radius (hollow sections: outer corner radius)

	double A = 0;		// mm2
	double Iy = 0;		// mm4, strong axis
	double Iz = 0;		// mm4, weak axis
	double Wely = 0;	// mm3
	double Wply = 0;	// mm3
	double Wplz = 0;	// mm3
	double It = 0;		// mm4, torsion constant
	double Iw = 0;		// mm6, warping constant
	double Avz = 0;		// mm2, shear area for a force parallel to the web
	double mass = 0;	// kg/m
	double surface = 0;	// m2/m, painted surface

	double iy() const;	// mm, radius of gyration
	double iz() const;
};

// Throws std::runtime_error if the section is not known. Examples: "IPE600", "HEA500", "HEB300", "UPE160".
// Hollow sections, angles and flat bars can have any dimensions: "CHS168.3x6.3", "RHS140x80x5" (depth, width, thickness), "SHS100x5", "L90x9", "FL120x10"
IFCQUERY_EXPORT const SteelSection& steelSection(const std::string& name);

}
