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

#include <algorithm>
#include <cstring>

#include <carve/geom.hpp>

namespace carve {
	namespace math {

		// The columns are the axes of a coordinate system, and the last one is its origin (_41, _42, _43). A * B applies B first.
		struct Matrix {
			// access: .m[col][row], .v[col * 4 + row], ._cr
			union {
				double m[4][4];
				double v[16];
				struct {
					// transposed
					double _11, _12, _13, _14;
					double _21, _22, _23, _24;
					double _31, _32, _33, _34;
					double _41, _42, _43, _44;
				};
			};

			// nb, args are row major, storage is column major.
			Matrix(double __11, double __21, double __31, double __41,
				double __12, double __22, double __32, double __42,
				double __13, double __23, double __33, double __43,
				double __14, double __24, double __34, double __44) {
				_11 = __11;
				_12 = __12;
				_13 = __13;
				_14 = __14;
				_21 = __21;
				_22 = __22;
				_23 = __23;
				_24 = __24;
				_31 = __31;
				_32 = __32;
				_33 = __33;
				_34 = __34;
				_41 = __41;
				_42 = __42;
				_43 = __43;
				_44 = __44;
			}
			Matrix(double _m[4][4]) { std::memcpy(m, _m, sizeof(m)); }
			Matrix(const double _v[16]) { std::memcpy(v, _v, sizeof(v)); }

			// identity
			Matrix() : Matrix(1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0) {}

			static Matrix IDENT() { return Matrix(); }

			static Matrix TRANS(double x, double y, double z) {
				return Matrix(1.0, 0.0, 0.0, x, 0.0, 1.0, 0.0, y, 0.0, 0.0, 1.0, z, 0.0, 0.0, 0.0, 1.0);
			}
			static Matrix TRANS(const carve::geom::vector<3>& v) { return TRANS(v.x, v.y, v.z); }

			static Matrix SCALE(double x, double y, double z) {
				return Matrix(x, 0.0, 0.0, 0.0, 0.0, y, 0.0, 0.0, 0.0, 0.0, z, 0.0, 0.0, 0.0, 0.0, 1.0);
			}
			static Matrix SCALE(const carve::geom::vector<3>& v) { return SCALE(v.x, v.y, v.z); }
		};

		static inline bool operator==(const Matrix& A, const Matrix& B) { return std::equal(A.v, A.v + 16, B.v); }
		static inline bool operator!=(const Matrix& A, const Matrix& B) { return !(A == B); }

		static inline carve::geom::vector<3> operator*(const Matrix& A, const carve::geom::vector<3>& b) {
			return carve::geom::VECTOR(A._11 * b.x + A._21 * b.y + A._31 * b.z + A._41,
				A._12 * b.x + A._22 * b.y + A._32 * b.z + A._42,
				A._13 * b.x + A._23 * b.y + A._33 * b.z + A._43);
		}

		static inline carve::geom::vector<3>& operator*=(carve::geom::vector<3>& b, const Matrix& A) { return b = A * b; }

		static inline Matrix operator*(const Matrix& A, const Matrix& B) {
			Matrix c;
			for (int i = 0; i < 4; i++) {
				for (int j = 0; j < 4; j++) {
					c.m[i][j] = 0.0;
					for (int k = 0; k < 4; k++) {
						c.m[i][j] += A.m[k][j] * B.m[i][k];
					}
				}
			}
			return c;
		}
	}  // namespace math
}  // namespace carve
