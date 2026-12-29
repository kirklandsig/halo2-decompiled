/* The penetration search grows a hull from a tetrahedron to measure overlap between two convex shapes.
   A support point lies farthest along a search direction. Each vertex is the first shape's support
   point minus the second's in the opposite direction, both in the first shape's coordinates.
   The first tetrahedron need not contain the origin, so the distances of the faces are signed.
   A new point replaces the faces that it lies in front of by more than a threshold. The horizon is
   the loop of edges between those faces and the faces that stay. c_physlib_penetration_hull joins
   each horizon edge to the new point with a triangle.
   physlib_convex_penetration_query.cpp runs the search. It takes the nearest face from
   c_physlib_hull_face_list, then calls physlib_hull_find_horizon and physlib_hull_expand_with_vertex.
   If the origin projects outside the chosen face, physlib_hull_walk_to_projection looks for another face. */

#ifndef PHYSLIB_PENETRATION_HULL_H
#define PHYSLIB_PENETRATION_HULL_H

#include <xmmintrin.h>
#include "layout_checks.h"

#define k_physlib_hull_face_edge_count 3

// What the current horizon search or projection walk has found out about a face.
// low and high are the bounds of the horizon search, declared in c_physlib_penetration_hull_storage below.
enum
{
	_physlib_hull_face_mark_unvisited = 0,
	_physlib_hull_face_mark_above_low = 1, // The horizon search replaces this face.
	_physlib_hull_face_mark_not_above_low = 2, // This face stays. Its edges to replaced faces form the horizon.
	_physlib_hull_face_mark_visited = 3, // The projection walk has been here. Meeting the mark again ends the walk.
	_physlib_hull_face_mark_empty_interval = 4 // The test of this face made low reach high, so the horizon search fails.
};

struct s_physlib_hull_half_edge;
struct s_physlib_penetration_hull_face;

// A vertex of the hull. On the horizon, horizon_edge is the outgoing edge that leads to the next vertex of the loop.
struct s_physlib_hull_fan_vertex
{
	__m128 position;
	s_physlib_hull_half_edge *horizon_edge;
	char vertex_padding[0xc];
};

// A half-edge starts at vertex and belongs to one face. Its twin runs the other way on the adjacent face.
struct s_physlib_hull_half_edge
{
	s_physlib_hull_fan_vertex const *vertex;
	s_physlib_hull_half_edge *next;
	s_physlib_hull_half_edge *twin;
	s_physlib_penetration_hull_face *face;
};

// A triangle of the hull. Its unit normal points outward.
struct s_physlib_penetration_hull_face
{
	__m128 normal;
	float distance; // From the origin to the face's plane, along the normal. FLT_MAX in a discarded face.
	s_physlib_hull_half_edge edges[k_physlib_hull_face_edge_count];
	char mark; // One of the face marks above.

	// Computes normal and distance from the three vertices.
	void physlib_hull_compute_face_plane();
};

// The new triangles of one expansion, which form a fan around the new vertex.
struct s_physlib_hull_fan_faces
{
	s_physlib_penetration_hull_face **faces;
	int count;
};

CHECK_SIZE(s_physlib_hull_fan_vertex, 0x20);
CHECK_OFFSET(s_physlib_hull_fan_vertex, horizon_edge, 0x10);
CHECK_SIZE(s_physlib_hull_half_edge, 0x10);
CHECK_SIZE(s_physlib_penetration_hull_face, 0x50);
CHECK_OFFSET(s_physlib_penetration_hull_face, distance, 0x10);
CHECK_OFFSET(s_physlib_penetration_hull_face, edges, 0x14);
CHECK_OFFSET(s_physlib_penetration_hull_face, mark, 0x44);
CHECK_SIZE(s_physlib_hull_fan_faces, 8);

// This view of s_physlib_penetration_hull_face treats the face as a plane. direction is the face's normal
// and origin is the position of its first edge's vertex.
class c_physlib_hull_clipping_plane
{
public:
	__m128 direction;
	long unused_face_distance;
	__m128 const *origin;

	// Tests the new point against the plane and returns the mark for the face.
	// If the point's signed distance is above low, the mark is above_low and the distance can lower high.
	// Otherwise the mark is not_above_low and the distance plus a margin of 0.00001 can raise low.
	// A test can also leave both bounds alone. If low reaches or exceeds high, the mark is empty_interval.
	int physlib_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

CHECK_OFFSET(c_physlib_hull_clipping_plane, unused_face_distance, 0x10);
CHECK_OFFSET(c_physlib_hull_clipping_plane, origin, 0x14);

// This view of s_physlib_penetration_hull_face names only the distance, which is all the nearest-face search reads.
struct s_physlib_hull_face_distance
{
	char normal_bytes[0x10];
	float value;
	char edges_mark_and_padding[0x3c];
};

// The nearest-face search's view of c_physlib_penetration_hull_storage.
class c_physlib_hull_face_list
{
public:
	char bounds_and_free_records[0x1b0];
	s_physlib_hull_face_distance *entries;
	long count;

	// Returns the face with the smallest signed plane distance from the origin. The first face wins a tie.
	// Discarded faces stay in the array with a distance of FLT_MAX.
	// If all faces are discarded, the search returns the first one.
	// The array must contain at least one face.
	s_physlib_hull_face_distance *physlib_hull_find_nearest_face() const;
};

CHECK_SIZE(s_physlib_hull_face_distance, sizeof(s_physlib_penetration_hull_face));
CHECK_OFFSET(s_physlib_hull_face_distance, value, 0x10);
CHECK_OFFSET(c_physlib_hull_face_list, entries, 0x1b0);
CHECK_OFFSET(c_physlib_hull_face_list, count, 0x1b4);

class c_physlib_simplex_test_result;

/* The arrays of a hull. The hull and its initial arrays live on the stack.
   The destructors in physlib_hull_storage_release.cpp free only owned storage. */
class c_physlib_penetration_hull_storage
{
public:
	// The new point replaces a face if it lies farther than low in front of the face's plane.
	// high is the smallest distance found so far for a face to replace.
	// A horizon search starts with low at 0.00001 and high at FLT_MAX. A face that stays can raise low to
	// 0.00001 more than its own distance. The search fails if low >= high, because a face already marked for
	// replacement would then no longer pass the test. A face keeps its mark when a later test raises low.
	float low;
	float high;

	// The high bit of each capacity marks storage the array must leave in place.
	// face_count includes discarded slots. free_records lists them for reuse, so the room for new faces
	// is the capacity minus face_count plus free_count.
	// The two byte arrays below include the embedded storage and alignment space.
	// The 100 free face pointers end with 12 bytes of padding. The 100 faces start after 4 bytes of padding.
	s_physlib_penetration_hull_face **free_records;
	int free_count;
	int free_capacity_and_flags;
	char embedded_free_pointers_and_padding[0x19c];
	s_physlib_penetration_hull_face *faces;
	int face_count;
	long face_capacity_and_flags;
	char embedded_faces_and_padding[0x1f44];
	s_physlib_hull_fan_vertex *vertices;
	int vertex_count;
	long vertex_capacity_and_flags;

	s_physlib_penetration_hull_face *faces_end()
	{
		return faces + face_count;
	}

	// Returns whether the vertex array has room for one more vertex.
	__forceinline c_physlib_simplex_test_result has_vertex_room() const;
	~c_physlib_penetration_hull_storage();
};

CHECK_SIZE(c_physlib_penetration_hull_storage, 0x210c);
CHECK_OFFSET(c_physlib_penetration_hull_storage, free_records, 8);
CHECK_OFFSET(c_physlib_penetration_hull_storage, faces, 0x1b0);
CHECK_OFFSET(c_physlib_penetration_hull_storage, vertices, 0x2100);

// Each vertex record takes two vectors of storage, so 110 vectors hold 55 vertices.
enum { k_penetration_hull_inline_vector_count = 110 };

/* A hull that grows by one vertex at a time. The four simplex vertices form the initial tetrahedron.
   In physlib_hull_tetrahedron_initialization.cpp a view of this class points each array at its embedded storage. */
class c_physlib_penetration_hull : public c_physlib_penetration_hull_storage
{
public:
	char vertex_alignment_padding[4];
	__m128 embedded_vertices[k_penetration_hull_inline_vector_count];

	c_physlib_penetration_hull(__m128 const *corner_0, __m128 const *corner_1,
		__m128 const *corner_2, __m128 const *corner_3);

	// Joins the first four vertices into four faces whose normals point outward.
	void physlib_hull_build_initial_tetrahedron();

	// Marks every face unvisited and clears horizon_edge in every vertex.
	void clear_face_marks_and_horizon_edges();

	// Walks from face to face toward the origin's projection onto the hull and returns the face where it stops.
	// It first clears the face marks and horizon edges. At each face it projects the origin onto the plane and
	// crosses an edge if the projection lies outside it by more than a small tolerance. The walk skips the
	// entry edge and neighbors below 90 percent of a positive starting distance.
	// It stops at the first face revisited or at a face with no eligible edge. Because of the tolerance,
	// the projection can still lie just outside that face.
	s_physlib_penetration_hull_face *physlib_hull_walk_to_projection(s_physlib_penetration_hull_face *start);

	// Finds the horizon that the new point sees from the starting face and returns zero on success or 2 on failure.
	// It writes the number of horizon edges and the last edge found, where the fan starts.
	// The new point's signed distance from the starting face must exceed 0.00001, or the search fails.
	// Success does not promise an edge or a closed loop: with no surviving neighbor, count and found stay zero.
	// physlib_hull_link_horizon_fan checks the loop.
	int physlib_hull_find_horizon(int *count, s_physlib_hull_half_edge const **found,
		s_physlib_penetration_hull_face *face, __m128 const *point);

	// The recursive part of that search. It tests the unvisited neighbors of a face marked above_low and follows
	// those that the point replaces too. For each edge shared with a surviving neighbor it adds one to count,
	// writes the neighbor's half-edge to found and stores it as horizon_edge in the vertex where it starts.
	// The caller sets count and found to zero before the first call.
	// The function returns zero, or 2 as soon as a test gives empty_interval. In both cases it discards the face
	// it was given: it sets the distance to FLT_MAX and adds the face to free_records.
	int physlib_hull_collect_horizon_edges(int *count, s_physlib_hull_half_edge const **found,
		s_physlib_penetration_hull_face *face, __m128 const *point);

	// Adds a vertex at position, joins it to each horizon edge with a triangle and returns zero on success.
	// The function checks no limits. The caller makes sure of room for one vertex and one face per edge,
	// counting reusable slots. The temporary array of new faces holds 100 pointers. The embedded face array has
	// 100 slots too, so the caller's check covers both.
	// A failed link returns 2 and leaves the vertex and face slots in the hull.
	int physlib_hull_expand_with_vertex(long horizon_edge_count, s_physlib_hull_half_edge *horizon,
		__m128 const *position);

	// Links the new triangles around their shared vertex, the apex, by following the horizon from its first edge.
	// The walk uses new_faces->count and ignores the edge count passed in a pointer slot.
	// It returns 2 if a step needs a missing edge or the walk ends away from its starting edge.
	// Otherwise it returns zero, even with no faces and a null starting edge.
	// Either way it clears the face marks and horizon edges and keeps the triangles linked so far.
	int physlib_hull_link_horizon_fan(s_physlib_hull_fan_faces const *new_faces, void const *unused_horizon_edge_count,
		s_physlib_hull_half_edge *horizon, s_physlib_hull_fan_vertex const *const *apex);
};

CHECK_SIZE(c_physlib_penetration_hull, 0x27f0);
CHECK_OFFSET(c_physlib_penetration_hull, free_records, 8);
CHECK_OFFSET(c_physlib_penetration_hull, faces, 0x1b0);
CHECK_OFFSET(c_physlib_penetration_hull, vertices, 0x2100);

#endif
