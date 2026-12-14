// Copyright 2006-2015 Tobias Sargeant (tobias.sargeant@gmail.com).
//
// This file is part of the Carve CSG Library (http://carve-csg.com/)
//
// Permission is hereby granted, free of charge, to any person
// obtaining a copy of this software and associated documentation
// files (the "Software"), to deal in the Software without
// restriction, including without limitation the rights to use, copy,
// modify, merge, publish, distribute, sublicense, and/or sell copies
// of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be
// included in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
// EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
// MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
// NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
// BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
// ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once

#include <carve/geom.hpp>
#include <carve/math_constants.hpp>

namespace carve {
	namespace geom3d {

		typedef carve::geom::plane<3> Plane;
		typedef carve::geom::linesegment<3> LineSegment;
		typedef carve::geom::vector<3> Vector;

		// Volume of a tetrahedron described by 4 points. Will be positive if the anticlockwise normal of a,b,c is oriented out of
		// the tetrahedron.
		// see: http://mathworld.wolfram.com/Tetrahedron.html
		inline double tetrahedronVolume(const Vector& a, const Vector& b, const Vector& c, const Vector& d) {
			return dotcross((a - d), (b - d), (c - d)) / 6.0;
		}
	}  // namespace geom3d
}  // namespace carve
