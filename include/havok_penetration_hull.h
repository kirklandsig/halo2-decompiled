/* The penetration search grows a hull of point differences. Each new vertex replaces
   the faces visible from it with a fan of triangles along their boundary. */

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
	char unknown14[0xc];
};

// Each edge starts at vertex. Its twin runs the other way on the adjacent face.
struct s_havok_hull_half_edge
{
	s_havok_hull_fan_vertex const *vertex;
	s_havok_hull_half_edge *next;
	s_havok_hull_half_edge *twin;
	s_havok_penetration_hull_face *face;
};

// A zero mark means the face is unvisited. The horizon search saves the plane test result here.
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

// The clipping plane reads the face normal and the position of the first edge's vertex.
class c_havok_hull_clipping_plane
{
public:
	__m128 direction;
	long field_10;
	__m128 const *origin;

	int havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

CHECK_OFFSET(c_havok_hull_clipping_plane, origin, 0x14);

// The nearest-face search compares only the signed distances in the face array.
struct s_havok_hull_face_distance
{
	char unknown0[0x10];
	float value;
	char unknown14[0x3c];
};

class c_havok_hull_face_list
{
public:
	char unknown0[0x1b0];
	s_havok_hull_face_distance *entries;
	long count;

	s_havok_hull_face_distance *havok_hull_find_nearest_face() const;
};

CHECK_SIZE(s_havok_hull_face_distance, sizeof(s_havok_penetration_hull_face));
CHECK_OFFSET(s_havok_hull_face_distance, value, 0x10);
CHECK_OFFSET(c_havok_hull_face_list, entries, 0x1b0);
CHECK_OFFSET(c_havok_hull_face_list, count, 0x1b4);

class c_havok_simplex_test_result;

// This view of the hull storage omits the array destructors to match the original's code.
class c_havok_penetration_hull_storage_view
{
public:
	// Face tests narrow the interval shared by the whole horizon search.
	float low;
	float high;

	// The high bit of each capacity marks storage the array must leave in place.
	s_havok_penetration_hull_face **free_records;
	int free_count;
	int free_capacity_and_flags;
	char unknown14[0x19c];
	s_havok_penetration_hull_face *faces;
	int face_count;
	long face_capacity_and_flags;
	char unknown1bc[0x1f44];
	s_havok_hull_fan_vertex *vertices;
	int vertex_count;
	long vertex_capacity_and_flags;

	s_havok_penetration_hull_face *faces_end()
	{
		return faces + face_count;
	}
};

// Only the storage destructor needs all three array destructors.
class c_havok_penetration_hull_storage
#ifndef HAVOK_HULL_RELEASE
	: public c_havok_penetration_hull_storage_view
#endif
{
public:
#ifdef HAVOK_HULL_RELEASE
	float low;
	float high;
	s_havok_hull_pointer_storage free_records;
	char unknown14[0x19c];
	s_havok_hull_face_allocation faces;
	char unknown1bc[0x1f44];
	s_havok_hull_vertex_allocation vertices;
#endif

	__forceinline c_havok_simplex_test_result has_vertex_room() const;
	~c_havok_penetration_hull_storage();
};

CHECK_SIZE(c_havok_penetration_hull_storage, 0x210c);
CHECK_OFFSET(c_havok_penetration_hull_storage, free_records, 8);
CHECK_OFFSET(c_havok_penetration_hull_storage, faces, 0x1b0);
CHECK_OFFSET(c_havok_penetration_hull_storage, vertices, 0x2100);

enum { k_penetration_hull_inline_vector_count = 0x6e };

// This view of the penetration hull omits the array constructors to match the original's code.
class c_havok_penetration_hull_view : public c_havok_penetration_hull_storage
{
public:
	char unknown210c[4];
	__m128 embedded_vertices[k_penetration_hull_inline_vector_count];
};

// The constructor sets up all three arrays before building the tetrahedron from the four simplex vertices.
class c_havok_penetration_hull
#ifndef HAVOK_HULL_CONSTRUCTION
	: public c_havok_penetration_hull_view
#endif
{
public:
#ifdef HAVOK_HULL_CONSTRUCTION
	float low;
	float high;
	s_havok_hull_face_pointers free_records;
	s_havok_hull_face_array faces;
	s_havok_hull_builder_vertices vertices;
#endif

	c_havok_penetration_hull(__m128 const *corner_0, __m128 const *corner_1,
		__m128 const *corner_2, __m128 const *corner_3);
	void havok_hull_build_initial_tetrahedron();
	void clear_marks();
	s_havok_penetration_hull_face *havok_hull_walk_to_projection(s_havok_penetration_hull_face *start);
	int havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found,
		s_havok_penetration_hull_face *face, __m128 const *point);
	int havok_hull_collect_horizon_edges(int *count, s_havok_hull_half_edge const **found,
		s_havok_penetration_hull_face *face, __m128 const *point);
	int havok_hull_expand_with_vertex(long horizon_edge_count, s_havok_hull_half_edge *horizon,
		__m128 const *position);
	int havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused,
		s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex);
};

CHECK_SIZE(c_havok_penetration_hull, 0x27f0);
CHECK_OFFSET(c_havok_penetration_hull, free_records, 8);
CHECK_OFFSET(c_havok_penetration_hull, faces, 0x1b0);
CHECK_OFFSET(c_havok_penetration_hull, vertices, 0x2100);

#endif
