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

#include <algorithm>
#include <cmath>
#include <ostream>

namespace carve {
	namespace geom {

		// Box that is parallel to the axes
		// (std::min) with parentheses: windows.h defines macros with the names min and max
		template <unsigned ndim>
		struct aabb {
			typedef vector<ndim> vector_t;

			vector_t pos;     // the centre of the box
			vector_t extent;  // the vector from the centre to the corner with the highest coordinates

			aabb(const vector_t& _pos = vector_t::ZERO(), const vector_t& _extent = vector_t::ZERO()) : pos(_pos), extent(_extent) {}

			// box around points
			template <typename iter_t>
			aabb(iter_t begin, iter_t end) {
				fit(begin, end);
			}

			void empty() {
				pos.setZero();
				extent.setZero();
			}

			bool isEmpty() const { return extent.exactlyZero(); }

			void fit(const vector_t& v1, const vector_t& v2) {
				for (unsigned i = 0; i < ndim; ++i) {
					setRange(i, (std::min)(v1[i], v2[i]), (std::max)(v1[i], v2[i]));
				}
			}

			template <typename iter_t>
			void fit(iter_t begin, iter_t end) {
				if (begin == end) {
					empty();
					return;
				}
				vector_t min = *begin;
				vector_t max = min;
				for (++begin; begin != end; ++begin) {
					const vector_t& v = *begin;
					for (unsigned i = 0; i < ndim; ++i) {
						min[i] = (std::min)(min[i], v[i]);
						max[i] = (std::max)(max[i], v[i]);
					}
				}
				fit(min, max);
			}

			void unionAABB(const aabb& other) {
				for (unsigned i = 0; i < ndim; ++i) {
					setRange(i, (std::min)(pos[i] - extent[i], other.pos[i] - other.extent[i]), (std::max)(pos[i] + extent[i], other.pos[i] + other.extent[i]));
				}
			}

			void expand(double pad) {
				for (unsigned i = 0; i < ndim; ++i) {
					extent[i] += pad;
				}
			}

			// if eps is positive, the other box can be slightly bigger than this one. If it is negative, the other box has to be smaller
			bool completelyContains(const aabb& other, double eps = 0.0) const {
				for (unsigned i = 0; i < ndim; ++i) {
					if (std::fabs(other.pos[i] - pos[i]) + other.extent[i] > extent[i] + eps) {
						return false;
					}
				}
				return true;
			}

			bool containsPoint(const vector_t& v) const {
				for (unsigned i = 0; i < ndim; ++i) {
					if (std::fabs(v[i] - pos[i]) > extent[i]) {
						return false;
					}
				}
				return true;
			}

			bool intersects(const aabb& other, double eps) const {
				for (unsigned i = 0; i < ndim; ++i) {
					if (std::fabs(other.pos[i] - pos[i]) > extent[i] + other.extent[i] + eps) {
						return false;
					}
				}
				return true;
			}

			bool intersectsLineSegment(const vector_t& v1, const vector_t& v2) const {
				// range of the line segment that is inside of the box, between 0 (v1) and 1 (v2)
				double first = 0.0;
				double last = 1.0;
				for (unsigned i = 0; i < ndim; ++i) {
					const double direction = v2[i] - v1[i];
					const double distance = pos[i] - v1[i];
					if (direction == 0.0) {
						if (std::fabs(distance) > extent[i]) {
							return false;
						}
						continue;
					}
					const double t1 = (distance - extent[i]) / direction;
					const double t2 = (distance + extent[i]) / direction;
					first = (std::max)(first, (std::min)(t1, t2));
					last = (std::min)(last, (std::max)(t1, t2));
				}
				return first <= last;
			}

			// not min() and max(), because these can be defined as macros
			vector_t minPoint() const { return pos - extent; }
			vector_t midPoint() const { return pos; }
			vector_t maxPoint() const { return pos + extent; }

			double volume() const {
				double v = 1.0;
				for (unsigned i = 0; i < ndim; ++i) {
					v *= 2.0 * extent[i];
				}
				return v;
			}

		private:
			void setRange(unsigned axis, double min, double max) {
				pos[axis] = (min + max) / 2.0;
				extent[axis] = (std::max)(max - pos[axis], pos[axis] - min);
			}
		};

		template <unsigned ndim>
		bool operator==(const aabb<ndim>& a, const aabb<ndim>& b) {
			return a.pos == b.pos && a.extent == b.extent;
		}

		template <unsigned ndim>
		bool operator!=(const aabb<ndim>& a, const aabb<ndim>& b) {
			return !(a == b);
		}

		template <unsigned ndim>
		std::ostream& operator<<(std::ostream& o, const aabb<ndim>& a) {
			return o << a.minPoint() << "--" << a.maxPoint();
		}
	}  // namespace geom
}  // namespace carve

namespace carve {
	namespace geom3d {
		typedef carve::geom::aabb<3> AABB;
	}
}
