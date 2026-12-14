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

#include <carve/aabb.hpp>
#include <carve/geom3d.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

namespace carve {
	namespace mesh {

		template <unsigned int ndim>
		class Edge;
		template <unsigned int ndim>
		class Face;
		template <unsigned int ndim>
		class Mesh;
		template <unsigned int ndim>
		class MeshSet;

		// Ownership: a MeshSet owns everything that belongs to it. Its vertices (MeshSet::vertex_storage), faces and edges are
		// next to each other in one memory block. They are therefore never allocated or deleted one by one, and the pointers
		// between them need only 4 bytes (detail::OffsetPointer):
		// - MeshSets are constructed from points and indices, or from meshes of other MeshSets
		// - a face that is removed from Mesh::faces is only taken out of the structure, its memory is released together with the
		//   MeshSet. MeshSet::clone() copies only what is still in use.

		// A vertex can be shared by several meshes of a MeshSet. There is no pointer from a vertex to its edges.
		template <unsigned int ndim>
		class Vertex {
		public:
			typedef carve::geom::vector<ndim> vector_t;

			vector_t v;

			Vertex(const vector_t& _v) : v(_v) {}

			Vertex() : v() {}
		};

		namespace detail {
			// Array in the memory block of a MeshSet. It is used like a std::vector, but the number of objects is fixed.
			template <typename T>
			class Array {
				static_assert(std::is_trivially_destructible<T>::value, "objects in the memory block are not destroyed one by one");
				T* m_begin = nullptr;
				size_t m_size = 0;

			public:
				typedef T value_type;
				typedef T* iterator;
				typedef const T* const_iterator;

				Array() {}
				Array(const Array&) = delete;
				Array& operator=(const Array&) = delete;

				void set(T* begin, size_t size) {
					m_begin = begin;
					m_size = size;
				}

				T* data() { return m_begin; }
				const T* data() const { return m_begin; }
				size_t size() const { return m_size; }
				bool empty() const { return m_size == 0; }

				T& operator[](size_t index) { return m_begin[index]; }
				const T& operator[](size_t index) const { return m_begin[index]; }

				iterator begin() { return m_begin; }
				iterator end() { return m_begin + m_size; }
				const_iterator begin() const { return m_begin; }
				const_iterator end() const { return m_begin + m_size; }

				size_t indexOf(const T* object) const { return (size_t)(object - m_begin); }
			};

			// Pointer to an object in the same memory block, stored as the distance to the pointer itself. It is used like a T*.
			// A copy somewhere else would point to another address, so variables have to be declared as T*, and not as auto.
			template <typename T>
			class OffsetPointer {
				int32_t m_offset = 0;  // in units of 4 bytes, 0 is the null pointer

				T* resolve() const {
					return reinterpret_cast<T*>(reinterpret_cast<char*>(const_cast<OffsetPointer*>(this)) + (ptrdiff_t)m_offset * 4);
				}

			public:
				OffsetPointer() {}
				OffsetPointer(const OffsetPointer&) = delete;
				OffsetPointer& operator=(const OffsetPointer& other) { return *this = other.get(); }
				OffsetPointer& operator=(const T* object) {
					m_offset = object ? (int32_t)((reinterpret_cast<const char*>(object) - reinterpret_cast<const char*>(this)) / 4) : 0;
					return *this;
				}

				T* get() const { return m_offset != 0 ? resolve() : nullptr; }
				operator T*() const { return get(); }
				T* operator->() const { return resolve(); }
				T& operator*() const { return *resolve(); }
			};

			class FaceStitcher;
		}

		// The half-edge structure proper (Edge) is maintained by Face instances. Together with Face instances, the half-edge
		// structure defines a simple mesh (either one or two faces incident on each edge).
		template <unsigned int ndim>
		class Edge {
		public:
			typedef Vertex<ndim> vertex_t;
			typedef Face<ndim> face_t;

			// These members can be used like vertex_t*, face_t* and Edge*
			detail::OffsetPointer<vertex_t> vert;
			detail::OffsetPointer<face_t> face;
			detail::OffsetPointer<Edge> prev;
			detail::OffsetPointer<Edge> next;
			detail::OffsetPointer<Edge> rev;

			vertex_t* v1() { return vert; }
			vertex_t* v2() { return next->vert; }

			const vertex_t* v1() const { return vert; }
			const vertex_t* v2() const { return next->vert; }

			// For open edges: next and previous edge along the border of the mesh
			Edge* perimNext() const;
			Edge* perimPrev() const;

			double length2() const { return (v1()->v - v2()->v).length2(); }
			double length() const { return (v1()->v - v2()->v).length(); }
		};

		// A Face contains a pointer to the beginning of the half-edge circular list that defines its boundary.
		template <unsigned int ndim>
		class Face {
		public:
			typedef Vertex<ndim> vertex_t;
			typedef Edge<ndim> edge_t;
			typedef Mesh<ndim> mesh_t;

			typedef typename Vertex<ndim>::vector_t vector_t;
			typedef carve::geom::aabb<ndim> aabb_t;
			typedef carve::geom::plane<ndim> plane_t;

			// Projection to the coordinate plane that is closest to the plane of a face. The axes are chosen in a way that the
			// projected polygon has always the same orientation (counter clockwise).
			struct projection_mapping {
				typedef carve::geom::vector<2> value_type;
				unsigned int axis_x, axis_y;

				projection_mapping(unsigned int _axis_x, unsigned int _axis_y) : axis_x(_axis_x), axis_y(_axis_y) {}

				value_type operator()(const carve::geom::vector<ndim>& v) const { return carve::geom::VECTOR(v.v[axis_x], v.v[axis_y]); }
				value_type operator()(const carve::geom::vector<ndim>* v) const { return (*this)(*v); }
				value_type operator()(const Edge<ndim>& e) const { return (*this)(e.vert->v); }
				value_type operator()(const Edge<ndim>* e) const { return (*this)(e->vert->v); }
				value_type operator()(const Vertex<ndim>& v) const { return (*this)(v.v); }
				value_type operator()(const Vertex<ndim>* v) const { return (*this)(v->v); }
			};

			plane_t plane;
			mesh_t* mesh = nullptr;
			detail::OffsetPointer<edge_t> edge;  // can be used like edge_t*
			uint32_t n_edges : 29;

		private:
			uint32_t m_projection : 3;  // index of the projection axes, see setPlane

			static const unsigned char s_projectionAxes[6][2];

		public:
			Face() : n_edges(0), m_projection(0) {}

			// Check if a point is inside of the polygon, after both are projected to the same coordinate plane. If two adjacent faces
			// have nearly the same normal vector, a point on their common edge is inside of exactly one of them.
			bool containsPointInProjection(const vector_t& p) const;

			// Intersection of a line with the face, for example to find the face at the mouse position
			bool simpleLineSegmentIntersection(const carve::geom::linesegment<ndim>& line, vector_t& intersection, double CARVE_EPSILON) const;

			aabb_t getAABB() const;

			// Compute the plane of the face from its vertices
			bool recalc(double CARVE_EPSILON);

			// Set the plane, and the projection that belongs to it
			void setPlane(const plane_t& _plane);

			// Normal vector of the polygon. Returns false if the polygon has no area.
			bool calcNormal(vector_t& normal) const;

			// Normal vector of the polygon. The normal of a face without area is taken from the adjacent faces
			vector_t computeNormal(double CARVE_EPSILON) const;

			void getVertices(std::vector<vertex_t*>& verts) const;

			projection_mapping projector() const {
				return projection_mapping(s_projectionAxes[m_projection][0], s_projectionAxes[m_projection][1]);
			}

			carve::geom::vector<2> project(const vector_t& v) const { return projector()(v); }

			size_t nVertices() const { return n_edges; }
			size_t nEdges() const { return n_edges; }

			vector_t centroid() const;

			// Reverse the direction of the edges in a way that the pointers to the reverse edges stay correct. It is expected
			// that all other faces of the mesh are inverted too, otherwise the mesh is not consistent any more.
			void invert();
		};

		// A Mesh is a connected set of faces. It may be open (some edges have NULL rev members), or closed. A Mesh is
		// edge-connected, which is to say that each face in the mesh shares an edge with at least one other face in the mesh.
		// Touching at a vertex is not sufficient. The faces and edges belong to the MeshSet.
		template <unsigned int ndim>
		class Mesh {
		public:
			typedef Vertex<ndim> vertex_t;
			typedef Edge<ndim> edge_t;
			typedef Face<ndim> face_t;
			typedef carve::geom::aabb<ndim> aabb_t;
			typedef MeshSet<ndim> meshset_t;

			std::vector<face_t*> faces;

			// open_edges is a vector of all the edges in the mesh that don't have a matching edge in the opposite direction.
			std::vector<edge_t*> open_edges;

			meshset_t* meshset = nullptr;

			aabb_t getAABB() const;

			bool isClosed() const { return open_edges.size() == 0; }

			// Volume of a closed mesh. It is negative if the normal vectors of the faces point to the inside, for example at the
			// boundary of a void in another mesh. The volume is computed at each call.
			double volume() const;

			bool isNegative() const { return isClosed() && volume() < 0.0; }

			// All edges that have a matching edge in the opposite direction. Only one of the two half edges is in the list. The list
			// is created at each call.
			std::vector<edge_t*> getClosedEdges() const;

			// Update open_edges
			void cacheEdges();

			// Update the planes of all faces after vertices have been moved
			void recalc(double CARVE_EPSILON);

			void invert();
		};

		// A MeshSet manages the storage of vertices, edges and faces, and a collection of meshes.
		// A vertex pointer can be turned into its index in vertex_storage by subtracting vertex_storage.data().
		template <unsigned int ndim>
		class MeshSet {
		public:
			typedef Vertex<ndim> vertex_t;
			typedef Edge<ndim> edge_t;
			typedef Face<ndim> face_t;
			typedef Mesh<ndim> mesh_t;
			typedef carve::geom::aabb<ndim> aabb_t;

			detail::Array<vertex_t> vertex_storage;
			std::vector<mesh_t*> meshes;

			// If true, the mesh set can be used at several places. Then it must not be changed, only a copy made by clone()
			bool is_shared = false;

		private:
			friend class detail::FaceStitcher;

			std::unique_ptr<char[]> m_memory;  // vertices, faces and edges
			detail::Array<face_t> m_faces;
			detail::Array<edge_t> m_edges;

			MeshSet() {}

			// allocate memory, and construct the vertices
			void allocate(size_t n_vertices, size_t n_faces, size_t n_edges);

			// construct the edges of a face, which are next to each other in the memory block
			void initFace(face_t* face, edge_t* first_edge, size_t n_edges);

		public:
			MeshSet(const MeshSet&) = delete;
			MeshSet& operator=(const MeshSet&) = delete;

			// Position of a face or edge in the memory block. After the construction from indices or polygons, this is the position
			// of the face in the input data.
			size_t faceIndex(const face_t* face) const { return m_faces.indexOf(face); }
			size_t edgeIndex(const edge_t* edge) const { return m_edges.indexOf(edge); }
			size_t vertexIndex(const vertex_t* vertex) const { return (size_t)(vertex - vertex_storage.data()); }

			// All face and edge indices are lower than these numbers. Faces that were removed from the meshes are counted too.
			size_t faceIndexEnd() const { return m_faces.size(); }
			size_t edgeIndexEnd() const { return m_edges.size(); }

			aabb_t getAABB() const;

			// Move all vertices, for example with a matrix
			template <typename func_t>
			void transform(func_t func, double CARVE_EPSILON) {
				for (size_t i = 0; i < vertex_storage.size(); ++i) {
					vertex_storage[i].v = func(vertex_storage[i].v);
				}
				for (size_t i = 0; i < meshes.size(); ++i) {
					meshes[i]->recalc(CARVE_EPSILON);
				}
			}

			// face_indices: for each face, the number of vertices, followed by the indices of the vertices
			MeshSet(const std::vector<typename vertex_t::vector_t>& points, size_t n_faces, const std::vector<int>& face_indices, double CARVE_EPSILON);

			// Copies meshes, which can belong to different MeshSets. Each mesh must be in the list only once.
			MeshSet(const std::vector<const mesh_t*>& source_meshes);

			MeshSet* clone() const;

			// True if both have the same vertices, faces and edges in the same order
			bool isIdentical(const MeshSet& other) const;

			~MeshSet();

			bool isClosed() const {
				for (size_t i = 0; i < meshes.size(); ++i) {
					if (!meshes[i]->isClosed()) {
						return false;
					}
				}
				return true;
			}

			void invert() {
				for (size_t i = 0; i < meshes.size(); ++i) {
					meshes[i]->invert();
				}
			}
		};
	}  // namespace mesh
}  // namespace carve
