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

#include <iterator>
#include <utility>
#include <vector>

#include <carve/geom3d.hpp>
#include <carve/matrix.hpp>
#include <carve/mesh.hpp>

namespace carve {
	namespace input {

		struct VertexData {
			std::vector<carve::geom3d::Vector> points;

			void transform(const carve::math::Matrix& matrix) {
				for (carve::geom3d::Vector& point : points) {
					point *= matrix;
				}
			}

			// returns the index of the point
			size_t addVertex(const carve::geom3d::Vector& point) {
				points.push_back(point);
				return points.size() - 1;
			}

			void reserveVertices(size_t count) { points.reserve(count); }

			size_t getVertexCount() const { return points.size(); }

			const carve::geom3d::Vector& getVertex(size_t index) const { return points[index]; }
		};

		struct PolyhedronData : public VertexData {
			std::vector<int> faceIndices;  // for each face, the number of vertices, followed by the indices of the vertices
			int faceCount = 0;

			void reserveFaces(size_t count, size_t avgFaceSize) { faceIndices.reserve(faceIndices.size() + count * (1 + avgFaceSize)); }

			int getFaceCount() const { return faceCount; }

			template <typename Iter>
			void addFace(Iter begin, Iter end) {
				faceIndices.push_back((int)std::distance(begin, end));
				faceIndices.insert(faceIndices.end(), begin, end);
				++faceCount;
			}

			void addFace(int a, int b, int c) {
				faceIndices.insert(faceIndices.end(), { 3, a, b, c });
				++faceCount;
			}

			void addFace(int a, int b, int c, int d) {
				faceIndices.insert(faceIndices.end(), { 4, a, b, c, d });
				++faceCount;
			}

			void clearFaces() {
				faceIndices.clear();
				faceCount = 0;
			}

			carve::mesh::MeshSet<3>* createMesh(double CARVE_EPSILON) const {
				return new carve::mesh::MeshSet<3>(points, faceCount, faceIndices, CARVE_EPSILON);
			}
		};

		struct PolylineSetData : public VertexData {
			typedef std::pair<bool, std::vector<int> > polyline_data_t;  // true if the polyline is closed, and the indices of its points
			std::vector<polyline_data_t> polylines;

			void beginPolyline(bool closed = false) { polylines.emplace_back(closed, std::vector<int>()); }

			void reservePolyline(size_t len) { polylines.back().second.reserve(len); }

			void addPolylineIndex(int idx) { polylines.back().second.push_back(idx); }
		};
	}  // namespace input
}  // namespace carve
