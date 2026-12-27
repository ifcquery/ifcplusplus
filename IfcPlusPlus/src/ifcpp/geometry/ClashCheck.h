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

#include <functional>
#include <vector>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include "IncludeCarveHeaders.h"

class ProductShapeData;

/// \brief ClashCheck: finds products whose bodies overlap, with their meshes from GeometryConverter.
///
/// Openings are already subtracted from these meshes, so a duct in an opening of a wall is not a clash. Only closed meshes are checked, because a surface has no inside.
/// With GeometrySettings::setKeepMappedItemTransforms, products with the same shape have a common mesh, which is faster. Round holes and bars are polygons in the meshes. If the distance between
/// them is small, use enough points per circle, see setCircleTolerance.
class IFCQUERY_EXPORT ClashCheck
{
public:
	struct Clash
	{
		size_t first;		// indices of the products
		size_t second;
		double depth;		// how far one of the products has to be moved, so that they do not overlap any more [m]. For bodies with recesses and for thin layers around a corner, it is an estimate
		vec3 position;		// center of the overlap, in global coordinates
	};

	struct Result
	{
		std::vector<Clash> clashes;
		size_t numPairs = 0;			// products that are close to each other
		size_t numWithoutBody = 0;		// products without a closed mesh, they are not checked
	};

	/// \param tolerance: products that overlap less than this distance do not clash [m]
	/// \param isChecked: returns false for pairs of products that can overlap. It is called with the indices of the products, from several threads at the same time
	static Result compute(const std::vector<shared_ptr<ProductShapeData> >& products, double tolerance, const std::function<bool(size_t, size_t)>& isChecked = nullptr);

	/// Sets the number of points per circle, so that the distance between a circle and its polygon is not greater than the tolerance [m]
	static void setCircleTolerance(class GeometrySettings& settings, double tolerance);
};
