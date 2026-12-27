/* The penetration search grows a hull around the origin. Each vertex is a support point on the
   first shape minus one on the second, both in the first shape's coordinates. A support point
   lies farthest along a search direction. The two shapes use opposite directions.
   Hull construction starts once the search has a simplex of four points forming a tetrahedron.
   The horizon is the loop of edges between faces visible from a new point and faces that stay.
   c_havok_penetration_hull finds that loop and joins each edge to the point with a triangle. */

#ifndef HAVOK_PENETRATION_HULL_H
#define HAVOK_PENETRATION_HULL_H

#include <xmmintrin.h>
#include "layout_checks.h"

#define k_havok_hull_face_edge_count 3

enum
{
	_havok_hull_face_mark_unvisited = 0,
	_havok_hull_face_mark_above_low = 1,
	_havok_hull_face_mark_not_above_low = 2,
	_havok_hull_face_mark_visited = 3,
	_havok_hull_face_mark_empty_interval = 4
};

struct s_havok_hull_half_edge;
struct s_havok_penetration_hull_face;

// Each horizon vertex points to the outgoing edge that leads to the next vertex in the loop.
struct s_havok_hull_fan_vertex
{
	__m128 position;
	s_havok_hull_half_edge *horizon_edge;
	char vertex_padding[0xc];
};

// A half-edge starts at vertex and belongs to one face. Its twin runs the other way on the adjacent face.
struct s_havok_hull_half_edge
{
	s_havok_hull_fan_vertex const *vertex;
	s_havok_hull_half_edge *next;
	s_havok_hull_half_edge *twin;
	s_havok_penetration_hull_face *face;
};

 // The face stores its unit normal and the signed distance of its plane from the origin.
// The horizon search marks the face using the new point's signed distance from that plane.
// A zero mark means the face is unvisited. above_low means the point's distance exceeds
// the current lower bound. The search replaces that face. A neighbor marked not_above_low
// stays and supplies the shared edge.
struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[k_havok_hull_face_edge_count];
	char mark;

	void havok_hull_compute_face_plane();
};

struct s_havok_hull_fan_faces
{
	s_havok_penetration_hull_face **faces;
	int count;
};

CHECK_SIZE(s_havok_hull_fan_vertex, 0x20);
CHECK_OFFSET(s_havok_hull_fan_vertex, horizon_edge, 0x10);
CHECK_SIZE(s_havok_hull_half_edge, 0x10);
CHECK_SIZE(s_havok_penetration_hull_face, 0x50);
CHECK_OFFSET(s_havok_penetration_hull_face, distance, 0x10);
CHECK_OFFSET(s_havok_penetration_hull_face, edges, 0x14);
CHECK_OFFSET(s_havok_penetration_hull_face, mark, 0x44);
CHECK_SIZE(s_havok_hull_fan_faces, 8);

// The clipping plane tests the new point against a face. It reads the face normal
// and the position of the first edge's vertex.
class c_havok_hull_clipping_plane
{
public:
	__m128 direction;
	long unused_face_distance;
	__m128 const *origin;

	// Returns the face mark for the point's signed distance from the plane.
	// A distance above low can lower high. Otherwise the distance plus the
	// plane margin can raise low. If low reaches or exceeds high, the result
	// is empty_interval.
	int havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

CHECK_OFFSET(c_havok_hull_clipping_plane, unused_face_distance, 0x10);
CHECK_OFFSET(c_havok_hull_clipping_plane, origin, 0x14);

 // The nearest-face search returns the face with the smallest signed plane distance from the origin.
// It compares only the distances. Discarded faces stay in the array with the largest finite float
// as their distance. The first face wins a tie. The array must contain at least one face.
struct s_havok_hull_face_distance
{
	char normal_bytes[0x10];
	float value;
	char edges_mark_and_padding[0x3c];
};

class c_havok_hull_face_list
{
public:
	char bounds_and_free_records[0x1b0];
	s_havok_hull_face_distance *entries;
	long count;

	s_havok_hull_face_distance *havok_hull_find_nearest_face() const;
};

CHECK_SIZE(s_havok_hull_face_distance, sizeof(s_havok_penetration_hull_face));
CHECK_OFFSET(s_havok_hull_face_distance, value, 0x10);
CHECK_OFFSET(c_havok_hull_face_list, entries, 0x1b0);
CHECK_OFFSET(c_havok_hull_face_list, count, 0x1b4);

class c_havok_simplex_test_result;

/* The search keeps the hull's arrays in a block on its stack. havok_hull_storage_release.cpp has the view whose
   arrays free their storage. */
class c_havok_penetration_hull_storage
{
public:
	// The horizon search needs a distance threshold that separates the faces that stay
	// from the faces it replaces. Each face test narrows the range of possible thresholds.
	// The search fails if low reaches or exceeds high.
	float low;
	float high;

	// The high bit of each capacity marks storage the array must leave in place.
	// The two byte arrays below include the embedded storage and alignment space.
	// The 100 free face pointers end with 12 bytes of padding. The 100 faces start after 4 bytes of padding.
	s_havok_penetration_hull_face **free_records;
	int free_count;
	int free_capacity_and_flags;
	char embedded_free_pointers_and_padding[0x19c];
	s_havok_penetration_hull_face *faces;
	int face_count;
	long face_capacity_and_flags;
	char embedded_faces_and_padding[0x1f44];
	s_havok_hull_fan_vertex *vertices;
	int vertex_count;
	long vertex_capacity_and_flags;

	s_havok_penetration_hull_face *faces_end()
	{
		return faces + face_count;
	}

	__forceinline c_havok_simplex_test_result has_vertex_room() const;
	~c_havok_penetration_hull_storage();
};

CHECK_SIZE(c_havok_penetration_hull_storage, 0x210c);
CHECK_OFFSET(c_havok_penetration_hull_storage, free_records, 8);
CHECK_OFFSET(c_havok_penetration_hull_storage, faces, 0x1b0);
CHECK_OFFSET(c_havok_penetration_hull_storage, vertices, 0x2100);

// Each vertex record takes two vectors of storage, so 110 vectors hold 55 vertices.
enum { k_penetration_hull_inline_vector_count = 110 };

/* The four simplex vertices form the initial tetrahedron. havok_hull_tetrahedron_initialization.cpp has the view
   whose arrays start with their embedded storage. */
class c_havok_penetration_hull : public c_havok_penetration_hull_storage
{
public:
	char vertex_alignment_padding[4];
	__m128 embedded_vertices[k_penetration_hull_inline_vector_count];

	c_havok_penetration_hull(__m128 const *corner_0, __m128 const *corner_1,
		__m128 const *corner_2, __m128 const *corner_3);
	void havok_hull_build_initial_tetrahedron();
	void clear_face_marks_and_horizon_edges();

	// Finds a face by projecting the origin onto each face's plane and crossing an edge
	// when the projection lies outside it. The walk skips the edge it just crossed.
	// If the starting distance is positive, it skips neighbors whose distance is less
	// than 90 percent of that distance. It returns the first face revisited or the face
	// where no edge qualifies for crossing.
	s_havok_penetration_hull_face *havok_hull_walk_to_projection(s_havok_penetration_hull_face *start);

	// Finds the horizon around the faces to replace when adding the new point.
	// On success it returns zero and writes the edge count and a starting edge of the loop.
	// The point's signed distance from the starting face must exceed 0.00001.
	// The recursive search in havok_hull_collect_horizon_edges can discard
	// faces even on failure.
	int havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found,
		s_havok_penetration_hull_face *face, __m128 const *point);
	int havok_hull_collect_horizon_edges(int *count, s_havok_hull_half_edge const **found,
		s_havok_penetration_hull_face *face, __m128 const *point);

	// Adds one triangle per horizon edge and returns zero on success.
	// The caller must check that the hull has room for one more vertex and one face
	// per horizon edge. Discarded faces count as available slots.
	// A failed link leaves the new vertex and the allocated face slots in the hull.
	int havok_hull_expand_with_vertex(long horizon_edge_count, s_havok_hull_half_edge *horizon,
		__m128 const *position);
	// Links the new triangles into a fan around their shared vertex, the apex.
	// Returns zero if the walk follows all the horizon edges back to the starting edge.
	// The caller passes the edge count in a pointer slot. The loop uses new_faces->count.
	int havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused_horizon_edge_count,
		s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex);
};

CHECK_SIZE(c_havok_penetration_hull, 0x27f0);
CHECK_OFFSET(c_havok_penetration_hull, free_records, 8);
CHECK_OFFSET(c_havok_penetration_hull, faces, 0x1b0);
CHECK_OFFSET(c_havok_penetration_hull, vertices, 0x2100);

#endif
