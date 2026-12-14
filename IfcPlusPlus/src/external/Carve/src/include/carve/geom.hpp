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

#include <carve/carve.hpp>

#include <cmath>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <string>

namespace carve {
	namespace geom {

		template <unsigned ndim>
		struct base {
			double v[ndim];
		};

		template <>
		struct base<2> {
			union {
				double v[2];
				struct {
					double x, y;
				};
			};
		};
		template <>
		struct base<3> {
			union {
				double v[3];
				struct {
					double x, y, z;
				};
			};
		};
		template <>
		struct base<4> {
			union {
				double v[4];
				struct {
					double x, y, z, w;
				};
			};
		};

		// ======================================================================== vector
		template <unsigned ndim>
		struct vector : public base<ndim> {
			enum { __ndim = ndim };

			vector() { setZero(); }
			explicit vector(noinit_t) {}

			static vector ZERO() { return vector(); }

			double& operator[](size_t i) { return this->v[i]; }
			const double& operator[](size_t i) const { return this->v[i]; }

			double length2() const { return dot(*this, *this); }
			double length() const { return std::sqrt(length2()); }

			// the result for a zero vector is a zero vector
			vector normalized() const { return length2() == 0.0 ? *this : *this / length(); }
			vector& normalize() { return *this = normalized(); }

			void setZero() {
				for (unsigned i = 0; i < ndim; ++i) {
					this->v[i] = 0.0;
				}
			}

			bool exactlyZero() const {
				for (unsigned i = 0; i < ndim; ++i) {
					if (this->v[i] != 0.0) {
						return false;
					}
				}
				return true;
			}

			bool isZero(double epsilon) const { return length2() < epsilon * epsilon; }

			std::string asStr() const {
				std::ostringstream out;
				out << '<' << std::setprecision(24);
				for (unsigned i = 0; i < ndim; ++i) {
					out << (i > 0 ? "," : "") << this->v[i];
				}
				out << '>';
				return out.str();
			}
		};

		static inline vector<2> VECTOR(double x, double y) {
			vector<2> r(NOINIT);
			r.x = x;
			r.y = y;
			return r;
		}
		static inline vector<3> VECTOR(double x, double y, double z) {
			vector<3> r(NOINIT);
			r.x = x;
			r.y = y;
			r.z = z;
			return r;
		}
		static inline vector<4> VECTOR(double x, double y, double z, double w) {
			vector<4> r(NOINIT);
			r.x = x;
			r.y = y;
			r.z = z;
			r.w = w;
			return r;
		}

		template <unsigned ndim>
		vector<ndim> operator+(const vector<ndim>& a, const vector<ndim>& b) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = a[i] + b[i];
			}
			return c;
		}

		template <unsigned ndim>
		vector<ndim>& operator+=(vector<ndim>& a, const vector<ndim>& b) {
			for (unsigned i = 0; i < ndim; ++i) {
				a[i] += b[i];
			}
			return a;
		}

		template <unsigned ndim>
		vector<ndim> operator-(const vector<ndim>& a) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = -a[i];
			}
			return c;
		}

		template <unsigned ndim>
		vector<ndim> operator-(const vector<ndim>& a, const vector<ndim>& b) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = a[i] - b[i];
			}
			return c;
		}

		template <unsigned ndim>
		vector<ndim>& operator-=(vector<ndim>& a, const vector<ndim>& b) {
			for (unsigned i = 0; i < ndim; ++i) {
				a[i] -= b[i];
			}
			return a;
		}

		template <unsigned ndim>
		vector<ndim> operator*(const vector<ndim>& a, double s) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = a[i] * s;
			}
			return c;
		}

		template <unsigned ndim>
		vector<ndim> operator*(double s, const vector<ndim>& a) {
			return a * s;
		}

		template <unsigned ndim>
		vector<ndim>& operator*=(vector<ndim>& a, double s) {
			for (unsigned i = 0; i < ndim; ++i) {
				a[i] *= s;
			}
			return a;
		}

		template <unsigned ndim>
		vector<ndim> operator/(const vector<ndim>& a, double s) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = a[i] / s;
			}
			return c;
		}

		template <unsigned ndim>
		vector<ndim>& operator/=(vector<ndim>& a, double s) {
			for (unsigned i = 0; i < ndim; ++i) {
				a[i] /= s;
			}
			return a;
		}

		template <unsigned ndim>
		bool operator==(const vector<ndim>& a, const vector<ndim>& b) {
			for (unsigned i = 0; i < ndim; ++i) {
				if (a[i] != b[i]) {
					return false;
				}
			}
			return true;
		}

		template <unsigned ndim>
		bool operator!=(const vector<ndim>& a, const vector<ndim>& b) {
			return !(a == b);
		}

		// lexicographic order
		template <unsigned ndim>
		bool operator<(const vector<ndim>& a, const vector<ndim>& b) {
			for (unsigned i = 0; i < ndim; ++i) {
				if (a[i] != b[i]) {
					return a[i] < b[i];
				}
			}
			return false;
		}

		template <unsigned ndim>
		std::ostream& operator<<(std::ostream& o, const vector<ndim>& v) {
			return o << v.asStr();
		}

		template <unsigned ndim>
		vector<ndim> abs(const vector<ndim>& a) {
			vector<ndim> c(NOINIT);
			for (unsigned i = 0; i < ndim; ++i) {
				c[i] = std::fabs(a[i]);
			}
			return c;
		}

		template <unsigned ndim>
		double distance2(const vector<ndim>& a, const vector<ndim>& b) {
			return (b - a).length2();
		}

		template <unsigned ndim>
		double distance(const vector<ndim>& a, const vector<ndim>& b) {
			return (b - a).length();
		}

		template <unsigned ndim>
		bool equal(const vector<ndim>& a, const vector<ndim>& b, double CARVE_EPSILON) {
			return (b - a).isZero(CARVE_EPSILON);
		}

		template <unsigned ndim>
		int largestAxis(const vector<ndim>& a) {
			int idx = 0;
			for (unsigned i = 1; i < ndim; ++i) {
				if (std::fabs(a[i]) > std::fabs(a[idx])) {
					idx = (int)i;
				}
			}
			return idx;
		}

		template <unsigned ndim>
		double dot(const vector<ndim>& a, const vector<ndim>& b) {
			double r = 0.0;
			for (unsigned i = 0; i < ndim; ++i) {
				r += a[i] * b[i];
			}
			return r;
		}

		static inline vector<3> cross(const vector<3>& a, const vector<3>& b) {
			return VECTOR(+(a.y * b.z - a.z * b.y), -(a.x * b.z - a.z * b.x), +(a.x * b.y - a.y * b.x));
		}

		static inline double cross(const vector<2>& a, const vector<2>& b) {
			return a.x * b.y - b.x * a.y;
		}

		// a . (b x c)
		static inline double dotcross(const vector<3>& a, const vector<3>& b, const vector<3>& c) {
			return (a.x * b.y * c.z + a.y * b.z * c.x + a.z * b.x * c.y) - (a.x * c.y * b.z + a.y * c.z * b.x + a.z * c.x * b.y);
		}

		// ======================================================================== linesegment
		template <unsigned ndim>
		struct linesegment {
			typedef vector<ndim> vector_t;

			vector_t v1;
			vector_t v2;

			linesegment(const vector_t& _v1, const vector_t& _v2) : v1(_v1), v2(_v2) {}
		};

		// ======================================================================== plane
		// All points p with dot(N, p) + d == 0
		template <unsigned ndim>
		struct plane {
			typedef vector<ndim> vector_t;

			vector_t N;
			double d;

			plane() : d(0.0) { N[0] = 1.0; }
			plane(const vector_t& _N, const vector_t& _p) : N(_N), d(-dot(_p, _N)) {}
			plane(const vector_t& _N, double _d) : N(_N), d(_d) {}
		};

		template <unsigned ndim>
		plane<ndim> operator-(const plane<ndim>& p) {
			return plane<ndim>(-p.N, -p.d);
		}

		// positive on the side of the normal vector
		template <unsigned ndim>
		double distance(const plane<ndim>& p, const vector<ndim>& point) {
			return dot(p.N, point) + p.d;
		}

		template <unsigned ndim>
		std::ostream& operator<<(std::ostream& o, const plane<ndim>& p) {
			return o << p.N << ";" << p.d;
		}
	}  // namespace geom
}  // namespace carve
