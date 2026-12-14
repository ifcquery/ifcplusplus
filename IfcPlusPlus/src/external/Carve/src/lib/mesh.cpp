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

#include <carve/mesh.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <tuple>

namespace carve {
	namespace mesh {

		namespace {
			const uint32_t NO_INDEX = 0xffffffff;

			static_assert(sizeof(Edge<3>) <= 20 && sizeof(Face<3>) <= 48, "edges and faces need most of the memory of a MeshSet");

			// A polygon with a smaller area (more exactly: cross product), or which is thinner, has no reliable normal vector
			const double MIN_CROSS_PRODUCT = 1e-8;

			// Faces at an edge with a smaller angle between them are in the same direction. The difference is only a rounding error
			const double MIN_ANGLE = 1e-6;

			template <unsigned int ndim>
			class BoundsCollector {
				double m_min[ndim];
				double m_max[ndim];
				bool m_empty = true;

			public:
				BoundsCollector() {
					for (unsigned int i = 0; i < ndim; ++i) {
						m_min[i] = DBL_MAX;
						m_max[i] = -DBL_MAX;
					}
				}

				void add(const Face<ndim>* face) {
					const Edge<ndim>* e = face->edge;
					for (size_t i = 0; i < face->n_edges; ++i) {
						const double* v = e->vert->v.v;
						for (unsigned int j = 0; j < ndim; ++j) {
							m_min[j] = std::min(m_min[j], v[j]);
							m_max[j] = std::max(m_max[j], v[j]);
						}
						m_empty = false;
						e = e->next;
					}
				}

				carve::geom::aabb<ndim> getAABB() const {
					carve::geom::aabb<ndim> result;
					if (!m_empty) {
						for (unsigned int j = 0; j < ndim; ++j) {
							result.pos.v[j] = (m_min[j] + m_max[j]) / 2.0;
							result.extent.v[j] = std::max(m_max[j] - result.pos.v[j], result.pos.v[j] - m_min[j]);
						}
					}
					return result;
				}
			};

		}

		// ======================================================================== Edge
		template <unsigned int ndim>
		Edge<ndim>* Edge<ndim>::perimNext() const {
			if (rev) {
				return nullptr;
			}
			Edge* e = next;
			while (e->rev) {
				e = e->rev->next;
			}
			return e;
		}

		template <unsigned int ndim>
		Edge<ndim>* Edge<ndim>::perimPrev() const {
			if (rev) {
				return nullptr;
			}
			Edge* e = prev;
			while (e->rev) {
				e = e->rev->prev;
			}
			return e;
		}

		// ======================================================================== Face

		// The first three entries are for negative normal vectors (x, y, z), the others for positive ones. All projected polygons
		// are counter clockwise.
		template <unsigned int ndim>
		const unsigned char Face<ndim>::s_projectionAxes[6][2] = { {2, 1}, {0, 2}, {1, 0}, {1, 2}, {2, 0}, {0, 1} };

		template <unsigned int ndim>
		typename Face<ndim>::aabb_t Face<ndim>::getAABB() const {
			BoundsCollector<ndim> bounds;
			bounds.add(this);
			return bounds.getAABB();
		}

		// Returns false if the area of the polygon is too small
		template <unsigned int ndim>
		bool Face<ndim>::calcNormal(vector_t& normal) const
		{
			if (n_edges < 3) {
				return false;
			}

			// Newell's method, with coordinates relative to the first vertex. This is the area vector of the polygon, it is
			// correct also for concave polygons, and gives an average plane if the polygon is not exactly planar.
			const vector_t& origin = edge->vert->v;
			const edge_t* e = edge->next;
			vector_t a = e->vert->v - origin;
			vector_t sum;
			for (size_t i = 2; i < n_edges; ++i) {
				e = e->next;
				const vector_t b = e->vert->v - origin;
				sum += cross(a, b);
				a = b;
			}

			const double sum2 = sum.length2();
			const double min2 = MIN_CROSS_PRODUCT * MIN_CROSS_PRODUCT;
			if (!(sum2 <= DBL_MAX)) {
				return false;  // invalid coordinates
			}
			if (sum2 < min2) {
				// a small polygon has a useful normal vector if it is wide enough
				double longest2 = 0;
				e = edge;
				for (size_t i = 0; i < n_edges; ++i) {
					longest2 = std::max(longest2, e->length2());
					e = e->next;
				}
				if (!(sum2 > min2 * longest2)) {
					return false;
				}
			}
			normal = sum / std::sqrt(sum2);
			return true;
		}

		template <unsigned int ndim>
		typename Face<ndim>::vector_t Face<ndim>::computeNormal(double CARVE_EPSILON) const
		{
			vector_t normal;
			if (calcNormal(normal)) {
				return normal;
			}

			// The face has no area. If two adjacent faces are in the same plane, the face is most likely in that plane, too.
			// Otherwise, the adjacent face at the longest edge decides.
			const size_t max_normals = 8;
			vector_t normals[max_normals];
			size_t n_normals = 0;
			double longest2 = -1;
			const edge_t* e = edge;
			vector_t result = carve::geom::VECTOR(0, 0, 1);
			for (size_t i = 0; i < n_edges && n_normals < max_normals; ++i)
			{
				if (e->rev && e->rev->face && e->rev->face != this && e->rev->face->calcNormal(normal))
				{
					for (size_t j = 0; j < n_normals; ++j) {
						if (dot(normals[j], normal) > 1.0 - CARVE_EPSILON * 100) {
							return normal;
						}
					}
					normals[n_normals++] = normal;

					const double len2 = e->length2();
					if (len2 > longest2) {
						longest2 = len2;
						result = normal;
					}
				}
				e = e->next;
			}
			return result;
		}

		template <unsigned int ndim>
		void Face<ndim>::setPlane(const plane_t& _plane) {
			plane = _plane;
			const int axis = carve::geom::largestAxis(plane.N);
			m_projection = (uint32_t)(plane.N.v[axis] > 0 ? axis + 3 : axis);
		}

		template <unsigned int ndim>
		bool Face<ndim>::recalc(double CARVE_EPSILON)
		{
			if (n_edges < 2) {
				return false;
			}
			const vector_t normal = computeNormal(CARVE_EPSILON);
			setPlane(plane_t(normal, -dot(normal, centroid())));
			return true;
		}

		template <unsigned int ndim>
		bool Face<ndim>::containsPointInProjection(const vector_t& p) const
		{
			const projection_mapping mapping = projector();
			const carve::geom::vector<2> point = mapping(p);
			bool inside = false;
			const edge_t* e = edge;
			for (size_t i = 0; i < n_edges; ++i)
			{
				// count the edges that cross the horizontal line on the right hand side of the point
				const carve::geom::vector<2> p1 = mapping(e);
				const carve::geom::vector<2> p2 = mapping(e->next);
				if ((p1.y > point.y) != (p2.y > point.y))
				{
					// always from the lower to the upper end. Then both faces at an edge have exactly the same result
					const carve::geom::vector<2>& lower = p1.y < p2.y ? p1 : p2;
					const carve::geom::vector<2>& upper = p1.y < p2.y ? p2 : p1;
					if (cross(upper - lower, point - lower) > 0.0) {
						inside = !inside;
					}
				}
				e = e->next;
			}
			return inside;
		}

		template <unsigned int ndim>
		bool Face<ndim>::simpleLineSegmentIntersection(const carve::geom::linesegment<ndim>& line, vector_t& intersection, double CARVE_EPSILON) const
		{
			const vector_t direction = line.v2 - line.v1;
			const double slope = dot(plane.N, direction);
			if (std::fabs(slope) < CARVE_EPSILON) {
				return false;  // the line is parallel to the plane of the face
			}

			const double t = -distance(plane, line.v1) / slope;
			const vector_t p = line.v1 + direction * t;
			if ((t < 0.0 && !equal(p, line.v1, CARVE_EPSILON)) || (t > 1.0 && !equal(p, line.v2, CARVE_EPSILON)) || !containsPointInProjection(p)) {
				return false;
			}
			intersection = p;
			return true;
		}

		template <unsigned int ndim>
		void Face<ndim>::getVertices(std::vector<vertex_t*>& verts) const {
			verts.clear();
			verts.reserve(n_edges);
			const edge_t* e = edge;
			for (size_t i = 0; i < n_edges; ++i) {
				verts.push_back(e->vert);
				e = e->next;
			}
		}

		template <unsigned int ndim>
		typename Face<ndim>::vector_t Face<ndim>::centroid() const {
			vector_t v;
			if (n_edges == 0) {
				return v;
			}
			const edge_t* e = edge;
			for (size_t i = 0; i < n_edges; ++i) {
				v += e->vert->v;
				e = e->next;
			}
			v /= n_edges;
			return v;
		}

		template <unsigned int ndim>
		void Face<ndim>::invert() {
			if (!edge) {
				return;
			}

			// each edge starts at its former end vertex
			edge_t* e = edge;
			vertex_t* va = e->vert;
			do {
				e->vert = e->next->vert;
				e = e->next;
			} while (e != edge);
			edge->prev->vert = va;

			do {
				edge_t* n = e->next;
				e->next = e->prev;
				e->prev = n;
				e = n;
			} while (e != edge);

			setPlane(-plane);
		}

		// ======================================================================== FaceStitcher
		namespace detail {

			// Connects the faces of a MeshSet along their common edges, and creates one mesh for each connected part.
			// Everything is done in the order of the faces and vertices, so the result does not depend on memory addresses.
			class FaceStitcher {
				typedef Vertex<3> vertex_t;
				typedef Edge<3> edge_t;
				typedef Face<3> face_t;
				typedef Mesh<3> mesh_t;
				typedef carve::geom::vector<3> vector_t;
				typedef std::vector<std::vector<edge_t*> > edge_strips_t;

				// Edge with more than two faces. v1 < v2
				struct ComplexEdge {
					uint32_t v1, v2;
					std::vector<edge_t*> fwd;  // edges from v1 to v2
					std::vector<edge_t*> rev;  // edges from v2 to v1
					bool in_path = false;
				};

				// One of the faces around a complex edge
				struct OrderedFace {
					double angle;
					bool is_reversed;
					size_t group;      // index of the edge strip

					// If two faces are at the same place, they belong to two bodies that touch each other, and should not be connected.
					// Since each forward face is connected with the next reversed one, the reversed face has to come first
					bool operator<(const OrderedFace& other) const {
						return std::tie(angle, other.is_reversed, group) < std::tie(other.angle, is_reversed, other.group);
					}
				};

				MeshSet<3>& m_meshset;
				const vertex_t* const m_vertices;
				face_t* const m_faces;
				edge_t* const m_edges;
				const size_t m_n_faces;

				std::vector<uint32_t> m_parent;           // sets of connected faces, the root is always the face with the lowest index
				std::vector<uint32_t> m_open_faces;       // faces with an edge that has no counterpart
				std::vector<ComplexEdge> m_complex_edges; // sorted by v1 and v2
				std::vector<std::pair<uint32_t, uint32_t> > m_incident_edges;  // vertex, index of the complex edge

				uint32_t vertexIndex(const vertex_t* v) const { return (uint32_t)(v - m_vertices); }
				uint32_t faceIndex(const edge_t* e) const { return (uint32_t)(e->face - m_faces); }

				uint32_t findGroup(uint32_t face) {
					while (m_parent[face] != face) {
						m_parent[face] = m_parent[m_parent[face]];
						face = m_parent[face];
					}
					return face;
				}

				void connect(edge_t* a, edge_t* b) {
					a->rev = b;
					b->rev = a;
					const uint32_t ga = findGroup(faceIndex(a));
					const uint32_t gb = findGroup(faceIndex(b));
					if (ga < gb) {
						m_parent[gb] = ga;
					}
					else {
						m_parent[ga] = gb;
					}
				}

				// Connect all edges with exactly one counterpart, and collect the others
				void matchSimpleEdges()
				{
					const size_t n_edges = m_meshset.m_edges.size();
					const size_t n_vertices = m_meshset.vertex_storage.size();

					// sort the edges by their lower vertex index (counting sort)
					std::vector<uint32_t> sorted_edges(n_edges);
					std::vector<uint32_t> offsets(n_vertices + 2, 0);
					for (size_t i = 0; i < n_edges; ++i) {
						const uint32_t v1 = vertexIndex(m_edges[i].vert);
						const uint32_t v2 = vertexIndex(m_edges[i].next->vert);
						if (v1 != v2) {
							++offsets[std::min(v1, v2) + 2];
						}
					}
					for (size_t i = 2; i < offsets.size(); ++i) {
						offsets[i] += offsets[i - 1];
					}
					for (size_t i = 0; i < n_edges; ++i) {
						const uint32_t v1 = vertexIndex(m_edges[i].vert);
						const uint32_t v2 = vertexIndex(m_edges[i].next->vert);
						if (v1 != v2) {
							sorted_edges[offsets[std::min(v1, v2) + 1]++] = (uint32_t)i;
						}
					}

					std::vector<uint64_t> bucket;  // upper vertex index, edge index
					for (size_t v = 0; v < n_vertices; ++v)
					{
						const size_t n = offsets[v + 1] - offsets[v];
						if (n == 0) {
							continue;
						}

						bucket.resize(n);
						for (size_t i = 0; i < n; ++i) {
							const uint32_t edge_index = sorted_edges[offsets[v] + i];
							const uint32_t v1 = vertexIndex(m_edges[edge_index].vert);
							const uint32_t upper = v1 == v ? vertexIndex(m_edges[edge_index].next->vert) : v1;
							bucket[i] = ((uint64_t)upper << 32) | edge_index;
						}
						std::sort(bucket.begin(), bucket.end());

						for (size_t begin = 0, end = 0; begin < n; begin = end)
						{
							const uint32_t upper = (uint32_t)(bucket[begin] >> 32);
							size_t n_fwd = 0;
							for (end = begin; end < n && (uint32_t)(bucket[end] >> 32) == upper; ++end) {
								n_fwd += vertexIndex(m_edges[(uint32_t)bucket[end]].vert) == v ? 1 : 0;
							}

							if (n_fwd == 0 || n_fwd == end - begin) {
								for (size_t i = begin; i < end; ++i) {
									m_open_faces.push_back(faceIndex(m_edges + (uint32_t)bucket[i]));
								}
							}
							else if (end - begin == 2) {
								connect(m_edges + (uint32_t)bucket[begin], m_edges + (uint32_t)bucket[begin + 1]);
							}
							else {
								m_complex_edges.push_back(ComplexEdge());
								ComplexEdge& c = m_complex_edges.back();
								c.v1 = (uint32_t)v;
								c.v2 = upper;
								for (size_t i = begin; i < end; ++i) {
									edge_t* e = m_edges + (uint32_t)bucket[i];
									(vertexIndex(e->vert) == v ? c.fwd : c.rev).push_back(e);
								}
							}
						}
					}
				}

				// Remove the open parts (for example fins) from the complex edges. Edges that have only two faces left after that are
				// connected. If an edge loses all faces of one side, the other side is open too, so this has to be repeated.
				void resolveOpenEdges()
				{
					std::vector<char> is_open(m_n_faces, 0);
					std::vector<uint32_t> open_faces;
					open_faces.swap(m_open_faces);

					auto in_open_group = [&](const edge_t* e) { return is_open[findGroup(faceIndex(e))] != 0; };

					while (!open_faces.empty())
					{
						for (uint32_t face : open_faces) {
							is_open[findGroup(face)] = 1;
						}
						open_faces.clear();

						for (ComplexEdge& c : m_complex_edges)
						{
							const size_t n_before = c.fwd.size() + c.rev.size();
							c.fwd.erase(std::remove_if(c.fwd.begin(), c.fwd.end(), in_open_group), c.fwd.end());
							c.rev.erase(std::remove_if(c.rev.begin(), c.rev.end(), in_open_group), c.rev.end());
							if (c.fwd.size() + c.rev.size() == n_before) {
								continue;
							}

							if (c.fwd.empty() || c.rev.empty()) {
								for (const edge_t* e : c.fwd) {
									open_faces.push_back(faceIndex(e));
								}
								for (const edge_t* e : c.rev) {
									open_faces.push_back(faceIndex(e));
								}
								c.fwd.clear();
								c.rev.clear();
							}
							else if (c.fwd.size() == 1 && c.rev.size() == 1) {
								connect(c.fwd[0], c.rev[0]);
								c.fwd.clear();
								c.rev.clear();
							}
						}
					}

					m_complex_edges.erase(std::remove_if(m_complex_edges.begin(), m_complex_edges.end(),
						[](const ComplexEdge& c) { return c.fwd.empty(); }), m_complex_edges.end());
				}

				void buildEdgeGraph()
				{
					m_incident_edges.reserve(m_complex_edges.size() * 2);
					for (size_t i = 0; i < m_complex_edges.size(); ++i) {
						m_incident_edges.push_back(std::make_pair(m_complex_edges[i].v1, (uint32_t)i));
						m_incident_edges.push_back(std::make_pair(m_complex_edges[i].v2, (uint32_t)i));
					}
					std::sort(m_incident_edges.begin(), m_incident_edges.end());
				}

				// Number of complex edges at a vertex that are not yet part of a path. If there are two, next is the neighbour of
				// the vertex that is not prev.
				size_t countNeighbours(uint32_t vertex, uint32_t prev, uint32_t& next) const
				{
					size_t count = 0;
					auto it = std::lower_bound(m_incident_edges.begin(), m_incident_edges.end(), std::make_pair(vertex, (uint32_t)0));
					for (; it != m_incident_edges.end() && it->first == vertex; ++it) {
						const ComplexEdge& c = m_complex_edges[it->second];
						if (!c.in_path) {
							++count;
							const uint32_t neighbour = c.v1 == vertex ? c.v2 : c.v1;
							if (neighbour != prev) {
								next = neighbour;
							}
						}
					}
					return count;
				}

				ComplexEdge& findComplexEdge(uint32_t v1, uint32_t v2)
				{
					const std::pair<uint32_t, uint32_t> key(std::min(v1, v2), std::max(v1, v2));
					auto it = std::lower_bound(m_complex_edges.begin(), m_complex_edges.end(), key,
						[](const ComplexEdge& c, const std::pair<uint32_t, uint32_t>& k) { return std::make_pair(c.v1, c.v2) < k; });
					CARVE_ASSERT(it != m_complex_edges.end() && it->v1 == key.first && it->v2 == key.second);
					return *it;
				}

				// all edges from one vertex to another
				const std::vector<edge_t*>& findEdges(uint32_t from, uint32_t to)
				{
					const ComplexEdge& c = findComplexEdge(from, to);
					return c.v1 == from ? c.fwd : c.rev;
				}

				// Follow the open edges of all faces to the next vertex of the path
				bool advance(std::vector<edge_t*>& fwd, std::vector<edge_t*>& rev, uint32_t from, uint32_t to)
				{
					if (findEdges(from, to).size() != fwd.size() || findEdges(to, from).size() != rev.size()) {
						return false;
					}
					for (edge_t*& e : fwd) {
						e = e->perimNext();
						if (!e || vertexIndex(e->v1()) != from || vertexIndex(e->v2()) != to) {
							return false;
						}
					}
					for (edge_t*& e : rev) {
						e = e->perimPrev();
						if (!e || vertexIndex(e->v1()) != to || vertexIndex(e->v2()) != from) {
							return false;
						}
					}
					return true;
				}

				// Find a sequence of complex edges that contains the given edge. It ends where the faces branch.
				void extractPath(const ComplexEdge& start_edge, std::vector<uint32_t>& path)
				{
					path.clear();

					// go back to the begin of the path
					uint32_t next = start_edge.v2;
					uint32_t vert = start_edge.v1;
					uint32_t prev = 0;
					while (countNeighbours(vert, next, prev) == 2) {
						next = vert;
						vert = prev;
						if (vert == start_edge.v1) {
							break;
						}
					}

					const uint32_t path_begin = vert;
					std::vector<edge_t*> fwd(findEdges(vert, next));
					std::vector<edge_t*> rev(findEdges(next, vert));
					path.push_back(vert);
					path.push_back(next);

					prev = vert;
					vert = next;
					while (vert != path_begin && countNeighbours(vert, prev, next) == 2) {
						if (!advance(fwd, rev, vert, next)) {
							break;
						}
						prev = vert;
						vert = next;
						path.push_back(vert);
					}

					for (size_t i = 1; i < path.size(); ++i) {
						findComplexEdge(path[i - 1], path[i]).in_path = true;
					}
				}

				// Collect the edges along a path, beginning at path[path_pos]. Each strip belongs to one of the edges at the begin of
				// the path, and consists of the edges that follow it.
				void extractConnectedEdges(const std::vector<uint32_t>& path, size_t path_pos, edge_strips_t& fwd_strips, edge_strips_t& rev_strips)
				{
					std::vector<edge_t*> fwd(findEdges(path[path_pos], path[path_pos + 1]));
					std::vector<edge_t*> rev(findEdges(path[path_pos + 1], path[path_pos]));
					fwd_strips.assign(fwd.size(), std::vector<edge_t*>());
					rev_strips.assign(rev.size(), std::vector<edge_t*>());

					do {
						for (size_t i = 0; i < fwd.size(); ++i) {
							fwd_strips[i].push_back(fwd[i]);
						}
						for (size_t i = 0; i < rev.size(); ++i) {
							rev_strips[i].push_back(rev[i]);
						}
						++path_pos;
					} while (path_pos + 1 < path.size() && advance(fwd, rev, path[path_pos], path[path_pos + 1]));
				}

				// Sort the faces around each edge of the strips by their angle
				void orderFacesAroundEdges(const edge_strips_t& fwd_strips, const edge_strips_t& rev_strips, std::vector<std::vector<OrderedFace> >& result) const
				{
					result.resize(fwd_strips[0].size());
					for (size_t i = 0; i < result.size(); ++i)
					{
						// the angle of the first face is 0
						const edge_t* base = fwd_strips[0][i];
						const vector_t axis = (base->v2()->v - base->v1()->v).normalized();
						const vector_t& base_dir = base->face->plane.N;
						const vector_t x_axis = base_dir - axis * dot(base_dir, axis);
						const vector_t y_axis = cross(axis, x_axis);
						const auto add = [&](size_t group, bool is_reversed, const vector_t& dir)
						{
							double angle = std::atan2(dot(dir, y_axis), dot(dir, x_axis));
							if (angle < -MIN_ANGLE) {
								angle += 2.0 * M_PI;
							}
							result[i].push_back(OrderedFace{ angle < 10.0 ? angle : 0.0, is_reversed, group });  // 0 instead of NaN
						};

						result[i].reserve(fwd_strips.size() + rev_strips.size());
						for (size_t j = 0; j < fwd_strips.size(); ++j) {
							add(j, false, fwd_strips[j][i]->face->plane.N);
						}
						for (size_t j = 0; j < rev_strips.size(); ++j) {
							add(j, true, -(rev_strips[j][i]->face->plane.N));
						}

						// faces with nearly the same angle: the other criteria decide about the order
						std::sort(result[i].begin(), result[i].end());
						for (size_t j = 1; j < result[i].size(); ++j) {
							if (result[i][j].angle - result[i][j - 1].angle < MIN_ANGLE) {
								result[i][j].angle = result[i][j - 1].angle;
							}
						}
						std::sort(result[i].begin(), result[i].end());
					}
				}

				// Connect a forward strip with the reverse strip that follows most often in the order around the edges
				void matchOrderedFaces(std::vector<std::vector<OrderedFace> >& ordered_faces, edge_strips_t& fwd_strips, edge_strips_t& rev_strips)
				{
					for (;;)
					{
						std::map<std::pair<size_t, size_t>, size_t> pair_counts;
						for (const std::vector<OrderedFace>& faces : ordered_faces) {
							for (size_t j = 0; j < faces.size(); ++j) {
								const OrderedFace& next = faces[(j + 1) % faces.size()];
								if (!faces[j].is_reversed && next.is_reversed) {
									pair_counts[std::make_pair(faces[j].group, next.group)]++;
								}
							}
						}
						if (pair_counts.empty()) {
							break;
						}

						std::vector<std::pair<size_t, std::pair<size_t, size_t> > > counts;
						counts.reserve(pair_counts.size());
						for (const auto& pair_count : pair_counts) {
							counts.push_back(std::make_pair(pair_count.second, pair_count.first));
						}
						std::sort(counts.rbegin(), counts.rend());

						std::set<size_t> done_fwd, done_rev;
						for (const auto& count : counts)
						{
							const size_t fwd_group = count.second.first;
							const size_t rev_group = count.second.second;
							if (done_fwd.count(fwd_group) || done_rev.count(rev_group)) {
								continue;
							}
							done_fwd.insert(fwd_group);
							done_rev.insert(rev_group);

							for (size_t i = 0; i < fwd_strips[fwd_group].size(); ++i) {
								connect(fwd_strips[fwd_group][i], rev_strips[rev_group][i]);
							}
						}

						for (std::vector<OrderedFace>& faces : ordered_faces) {
							faces.erase(std::remove_if(faces.begin(), faces.end(), [&](const OrderedFace& f) {
								return f.is_reversed ? done_rev.count(f.group) > 0 : done_fwd.count(f.group) > 0; }), faces.end());
						}
					}
				}

				void matchComplexEdges()
				{
					resolveOpenEdges();
					if (m_complex_edges.empty()) {
						return;
					}
					buildEdgeGraph();

					std::vector<std::vector<uint32_t> > paths;
					for (const ComplexEdge& c : m_complex_edges) {
						// the path begins as far back as possible, and can end before it reaches this edge
						while (!c.in_path) {
							paths.push_back(std::vector<uint32_t>());
							extractPath(c, paths.back());
						}
					}

					edge_strips_t fwd_strips, rev_strips;
					for (const std::vector<uint32_t>& path : paths)
					{
						for (size_t path_pos = 0; path_pos + 1 < path.size(); path_pos += fwd_strips[0].size())
						{
							extractConnectedEdges(path, path_pos, fwd_strips, rev_strips);
							std::vector<std::vector<OrderedFace> > ordered_faces;
							orderFacesAroundEdges(fwd_strips, rev_strips, ordered_faces);
							matchOrderedFaces(ordered_faces, fwd_strips, rev_strips);
						}
					}
				}

				// One mesh for each set of connected faces, in the order of their first faces
				void buildMeshes()
				{
					std::vector<uint32_t> mesh_index(m_n_faces);
					std::vector<size_t> mesh_size;
					for (size_t i = 0; i < m_n_faces; ++i) {
						const uint32_t group = findGroup((uint32_t)i);
						if (group == i) {
							mesh_index[i] = (uint32_t)mesh_size.size();
							mesh_size.push_back(0);
						}
						else {
							mesh_index[i] = mesh_index[group];
						}
						++mesh_size[mesh_index[i]];
					}

					m_meshset.meshes.reserve(mesh_size.size());
					for (size_t i = 0; i < mesh_size.size(); ++i) {
						m_meshset.meshes.push_back(new mesh_t());
						m_meshset.meshes.back()->meshset = &m_meshset;
						m_meshset.meshes.back()->faces.reserve(mesh_size[i]);
					}
					for (size_t i = 0; i < m_n_faces; ++i) {
						mesh_t* mesh = m_meshset.meshes[mesh_index[i]];
						mesh->faces.push_back(m_faces + i);
						m_faces[i].mesh = mesh;
					}
					for (mesh_t* mesh : m_meshset.meshes) {
						mesh->cacheEdges();
					}
				}

			public:
				FaceStitcher(MeshSet<3>& meshset)
					: m_meshset(meshset), m_vertices(meshset.vertex_storage.data()), m_faces(meshset.m_faces.data()),
					m_edges(meshset.m_edges.data()), m_n_faces(meshset.m_faces.size())
				{
					CARVE_ASSERT(meshset.m_edges.size() < NO_INDEX && meshset.vertex_storage.size() < NO_INDEX - 2);
				}

				void createMeshes()
				{
					m_parent.resize(m_n_faces);
					for (size_t i = 0; i < m_n_faces; ++i) {
						m_parent[i] = (uint32_t)i;
					}
					matchSimpleEdges();
					if (!m_complex_edges.empty()) {
						matchComplexEdges();
					}
					buildMeshes();
				}
			};
		}  // namespace detail

		// ======================================================================== Mesh
		template <unsigned int ndim>
		typename Mesh<ndim>::aabb_t Mesh<ndim>::getAABB() const {
			BoundsCollector<ndim> bounds;
			for (const face_t* face : faces) {
				bounds.add(face);
			}
			return bounds.getAABB();
		}

		template <unsigned int ndim>
		double Mesh<ndim>::volume() const
		{
			if (faces.empty()) {
				return 0.0;
			}

			double vol = 0.0;
			const typename vertex_t::vector_t origin = faces[0]->edge->vert->v;
			for (const face_t* face : faces)
			{
				const edge_t* e1 = face->edge;
				for (const edge_t* e2 = e1->next; e2->next != e1; e2 = e2->next) {
					vol += carve::geom3d::tetrahedronVolume(e1->vert->v, e2->vert->v, e2->next->vert->v, origin);
				}
			}
			return vol;
		}

		template <unsigned int ndim>
		std::vector<Edge<ndim>*> Mesh<ndim>::getClosedEdges() const
		{
			std::vector<edge_t*> closed_edges;
			for (const face_t* face : faces)
			{
				edge_t* e = face->edge;
				for (size_t i = 0; i < face->n_edges; ++i) {
					if (e < e->rev.get()) {
						closed_edges.push_back(e);
					}
					e = e->next;
				}
			}
			return closed_edges;
		}

		template <unsigned int ndim>
		void Mesh<ndim>::cacheEdges()
		{
			open_edges.clear();
			for (const face_t* face : faces)
			{
				edge_t* e = face->edge;
				for (size_t i = 0; i < face->n_edges; ++i) {
					if (!e->rev) {
						open_edges.push_back(e);
					}
					e = e->next;
				}
			}
		}

		template <unsigned int ndim>
		void Mesh<ndim>::recalc(double CARVE_EPSILON) {
			for (face_t* face : faces) {
				face->recalc(CARVE_EPSILON);
			}
		}

		template <unsigned int ndim>
		void Mesh<ndim>::invert() {
			for (face_t* face : faces) {
				face->invert();
			}
		}

		// ======================================================================== MeshSet
		template <unsigned int ndim>
		void MeshSet<ndim>::allocate(size_t n_vertices, size_t n_faces, size_t n_edges)
		{
			// the objects with the biggest alignment come first, so there is no padding between them
			static_assert(alignof(vertex_t) >= alignof(face_t) && alignof(face_t) >= alignof(edge_t), "wrong order in the memory block");
			const size_t size = n_vertices * sizeof(vertex_t) + n_faces * sizeof(face_t) + n_edges * sizeof(edge_t);
			if (size / 4 > (size_t)std::numeric_limits<int32_t>::max()) {
				throw carve::exception("mesh set is too large");  // see OffsetPointer
			}

			m_memory.reset(new char[size]);
			char* begin = m_memory.get();
			vertex_storage.set(reinterpret_cast<vertex_t*>(begin), n_vertices);
			begin += n_vertices * sizeof(vertex_t);
			m_faces.set(reinterpret_cast<face_t*>(begin), n_faces);
			begin += n_faces * sizeof(face_t);
			m_edges.set(reinterpret_cast<edge_t*>(begin), n_edges);

			for (vertex_t& vertex : vertex_storage) {
				new (&vertex) vertex_t();
			}
		}

		template <unsigned int ndim>
		void MeshSet<ndim>::initFace(face_t* face, edge_t* first_edge, size_t n_edges)
		{
			new (face) face_t();
			face->edge = first_edge;
			face->n_edges = (uint32_t)n_edges;

			for (size_t i = 0; i < n_edges; ++i) {
				edge_t* e = new (first_edge + i) edge_t();
				e->face = face;
				e->prev = e - 1;
				e->next = e + 1;
			}
			first_edge->prev = first_edge + (n_edges - 1);
			first_edge[n_edges - 1].next = first_edge;
		}

		template <unsigned int ndim>
		MeshSet<ndim>::MeshSet(const std::vector<typename vertex_t::vector_t>& points, size_t n_faces, const std::vector<int>& face_indices, double CARVE_EPSILON)
			: MeshSet()
		{
			CARVE_ASSERT(face_indices.size() >= n_faces);
			allocate(points.size(), n_faces, face_indices.size() - n_faces);
			for (size_t i = 0; i < points.size(); ++i) {
				vertex_storage[i].v = points[i];
			}

			std::vector<face_t*> faces_without_area;
			edge_t* e = m_edges.data();
			const size_t n_vertices = vertex_storage.size();
			size_t pos = 0;
			for (size_t i = 0; i < n_faces; ++i)
			{
				CARVE_ASSERT(pos < face_indices.size() && face_indices[pos] > 1);
				const size_t n_edges = (size_t)face_indices[pos++];
				CARVE_ASSERT(n_edges <= face_indices.size() - pos);

				face_t* face = &m_faces[i];
				initFace(face, e, n_edges);
				for (size_t j = 0; j < n_edges; ++j) {
					const size_t vertex_index = (size_t)face_indices[pos++];
					CARVE_ASSERT(vertex_index < n_vertices);
					(e++)->vert = &vertex_storage[vertex_index];
				}

				typename vertex_t::vector_t normal;
				if (face->calcNormal(normal)) {
					face->setPlane(typename face_t::plane_t(normal, -dot(normal, face->centroid())));
				}
				else {
					face->recalc(CARVE_EPSILON);
					faces_without_area.push_back(face);
				}
			}
			CARVE_ASSERT(pos == face_indices.size());

			detail::FaceStitcher(*this).createMeshes();

			for (face_t* face : faces_without_area) {
				// now the adjacent faces are known
				face->recalc(CARVE_EPSILON);
			}
		}

		template <unsigned int ndim>
		MeshSet<ndim>::MeshSet(const std::vector<const mesh_t*>& source_meshes)
			: MeshSet()
		{
			// the meshes can belong to different mesh sets
			struct Source {
				const MeshSet* meshset;
				size_t vertex_offset;
				size_t edge_offset;
				size_t n_meshes;
			};
			std::vector<Source> sources;
			std::vector<size_t> source_of_mesh;
			size_t n_vertices = 0;
			size_t n_source_edges = 0;
			size_t n_faces = 0;
			size_t n_edges = 0;
			for (const mesh_t* mesh : source_meshes)
			{
				size_t s = 0;
				while (s < sources.size() && sources[s].meshset != mesh->meshset) {
					++s;
				}
				if (s == sources.size()) {
					sources.push_back(Source{ mesh->meshset, n_vertices, n_source_edges, 0 });
					n_vertices += mesh->meshset->vertex_storage.size();
					n_source_edges += mesh->meshset->m_edges.size();
				}
				++sources[s].n_meshes;
				source_of_mesh.push_back(s);
				n_faces += mesh->faces.size();
				for (const face_t* face : mesh->faces) {
					n_edges += face->n_edges;
				}
			}

			// if only some meshes of a source are copied, the vertices of the other meshes are not necessary
			std::vector<uint32_t> new_vertex_index(n_vertices, 0);
			for (const Source& source : sources) {
				if (source.n_meshes < source.meshset->meshes.size()) {
					std::fill_n(new_vertex_index.begin() + source.vertex_offset, source.meshset->vertex_storage.size(), NO_INDEX);
				}
			}
			for (size_t i = 0; i < source_meshes.size(); ++i)
			{
				const Source& source = sources[source_of_mesh[i]];
				if (source.n_meshes < source.meshset->meshes.size()) {
					for (const face_t* face : source_meshes[i]->faces) {
						const edge_t* e = face->edge;
						for (size_t j = 0; j < face->n_edges; ++j, e = e->next) {
							new_vertex_index[source.vertex_offset + source.meshset->vertexIndex(e->vert)] = 0;
						}
					}
				}
			}
			uint32_t n_new_vertices = 0;
			for (uint32_t& index : new_vertex_index) {
				if (index != NO_INDEX) {
					index = n_new_vertices++;
				}
			}

			allocate(n_new_vertices, n_faces, n_edges);
			for (const Source& source : sources) {
				for (size_t i = 0; i < source.meshset->vertex_storage.size(); ++i) {
					const uint32_t index = new_vertex_index[source.vertex_offset + i];
					if (index != NO_INDEX) {
						vertex_storage[index] = source.meshset->vertex_storage[i];
					}
				}
			}

			std::vector<uint32_t> new_edge_index(n_source_edges, NO_INDEX);
			std::vector<uint32_t> source_edge_index(n_edges);
			face_t* face = m_faces.data();
			size_t edge_index = 0;
			meshes.reserve(source_meshes.size());
			for (size_t i = 0; i < source_meshes.size(); ++i)
			{
				const mesh_t* source_mesh = source_meshes[i];
				const Source& source = sources[source_of_mesh[i]];
				mesh_t* mesh = new mesh_t();
				meshes.push_back(mesh);
				mesh->meshset = this;
				mesh->faces.reserve(source_mesh->faces.size());

				for (const face_t* source_face : source_mesh->faces)
				{
					initFace(face, m_edges.data() + edge_index, source_face->n_edges);
					face->mesh = mesh;
					face->setPlane(source_face->plane);
					mesh->faces.push_back(face);
					++face;

					const edge_t* source_edge = source_face->edge;
					for (size_t j = 0; j < source_face->n_edges; ++j)
					{
						const size_t source_index = source.edge_offset + source.meshset->edgeIndex(source_edge);
						const size_t vertex_index = source.meshset->vertexIndex(source_edge->vert);
						CARVE_ASSERT(vertex_index < source.meshset->vertex_storage.size());
						m_edges[edge_index].vert = &vertex_storage[new_vertex_index[source.vertex_offset + vertex_index]];
						new_edge_index[source_index] = (uint32_t)edge_index;
						source_edge_index[edge_index] = (uint32_t)source_index;
						++edge_index;
						source_edge = source_edge->next;
					}
				}
			}

			edge_index = 0;
			for (size_t i = 0; i < source_meshes.size(); ++i)
			{
				const Source& source = sources[source_of_mesh[i]];
				for (const face_t* source_face : source_meshes[i]->faces)
				{
					for (size_t j = 0; j < source_face->n_edges; ++j)
					{
						const edge_t& source_edge = source.meshset->m_edges[source_edge_index[edge_index] - source.edge_offset];
						if (source_edge.rev) {
							const uint32_t rev_index = new_edge_index[source.edge_offset + source.meshset->edgeIndex(source_edge.rev)];
							if (rev_index != NO_INDEX) {
								m_edges[edge_index].rev = &m_edges[rev_index];
							}
						}
						++edge_index;
					}
				}
				meshes[i]->cacheEdges();
			}
		}

		template <unsigned int ndim>
		MeshSet<ndim>* MeshSet<ndim>::clone() const {
			size_t n_faces = 0;
			size_t n_edges = 0;
			for (const mesh_t* mesh : meshes) {
				n_faces += mesh->faces.size();
				for (const face_t* face : mesh->faces) {
					n_edges += face->n_edges;
				}
			}
			if (n_faces != m_faces.size() || n_edges != m_edges.size()) {
				// copy only what is still in use
				return new MeshSet(std::vector<const mesh_t*>(meshes.begin(), meshes.end()));
			}

			// the pointers in the memory block do not depend on its address, except the pointers from the faces to their meshes
			std::unique_ptr<MeshSet> result(new MeshSet());
			result->allocate(vertex_storage.size(), n_faces, n_edges);
			const size_t size = (size_t)(reinterpret_cast<const char*>(m_edges.end()) - m_memory.get());
			std::memcpy(result->m_memory.get(), m_memory.get(), size);
			result->meshes.reserve(meshes.size());
			for (const mesh_t* mesh : meshes)
			{
				mesh_t* copy = new mesh_t();
				result->meshes.push_back(copy);
				copy->meshset = result.get();
				copy->faces.reserve(mesh->faces.size());
				for (const face_t* face : mesh->faces) {
					copy->faces.push_back(&result->m_faces[faceIndex(face)]);
					copy->faces.back()->mesh = copy;
				}
				copy->open_edges.reserve(mesh->open_edges.size());
				for (const edge_t* edge : mesh->open_edges) {
					copy->open_edges.push_back(&result->m_edges[edgeIndex(edge)]);
				}
			}
			return result.release();
		}

		template <unsigned int ndim>
		bool MeshSet<ndim>::isIdentical(const MeshSet& other) const
		{
			if (vertex_storage.size() != other.vertex_storage.size() || m_faces.size() != other.m_faces.size() ||
				m_edges.size() != other.m_edges.size() || meshes.size() != other.meshes.size()) {
				return false;
			}
			if (vertex_storage.empty()) {
				return true;
			}
			if (std::memcmp(vertex_storage.data(), other.vertex_storage.data(), vertex_storage.size() * sizeof(vertex_t)) != 0) {
				return false;
			}
			// edges consist only of offsets, which do not depend on the address of the memory block
			if (m_edges.size() > 0 && std::memcmp(m_edges.data(), other.m_edges.data(), m_edges.size() * sizeof(edge_t)) != 0) {
				return false;
			}
			for (size_t i = 0; i < meshes.size(); ++i)
			{
				const std::vector<face_t*>& faces = meshes[i]->faces;
				const std::vector<face_t*>& other_faces = other.meshes[i]->faces;
				if (faces.size() != other_faces.size()) {
					return false;
				}
				for (size_t j = 0; j < faces.size(); ++j) {
					if (faceIndex(faces[j]) != other.faceIndex(other_faces[j]) || !(faces[j]->plane.N == other_faces[j]->plane.N) || faces[j]->plane.d != other_faces[j]->plane.d) {
						return false;
					}
				}
			}
			return true;
		}

		template <unsigned int ndim>
		MeshSet<ndim>::~MeshSet() {
			for (size_t i = 0; i < meshes.size(); ++i) {
				delete meshes[i];
			}
		}

		template <unsigned int ndim>
		typename MeshSet<ndim>::aabb_t MeshSet<ndim>::getAABB() const {
			BoundsCollector<ndim> bounds;
			for (const mesh_t* mesh : meshes) {
				for (const face_t* face : mesh->faces) {
					bounds.add(face);
				}
			}
			return bounds.getAABB();
		}

		// explicit instantiation for the 3D case
		template class Vertex<3>;
		template class Edge<3>;
		template class Face<3>;
		template class Mesh<3>;
		template class MeshSet<3>;
	}  // namespace mesh
}  // namespace carve
