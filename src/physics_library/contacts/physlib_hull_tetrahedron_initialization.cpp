// @flags /O2 /GL- /GX
// The constructor of c_physlib_penetration_hull, which starts as a tetrahedron with the four input points as corners.
// The physics grows this hull to find how deeply two shapes overlap. physlib_penetration_hull.h describes it.
// The hull has room for 100 face pointers, 100 faces and 55 vertices. The search stops if a new point
// needs more vertices or faces than that.
#include <xmmintrin.h>
#include "physlib_referenced_objects.h"

#define k_physlib_hull_embedded_face_pointer_count 100
#define k_physlib_hull_embedded_face_count 100
#define k_physlib_hull_embedded_vertex_count 55

enum
{
	k_physlib_tetrahedron_vertex_count = 4
};

struct s_physlib_penetration_hull_face;

// s_physlib_hull_fan_vertex of physlib_penetration_hull.h, with the edge as a plain pointer.
struct s_physlib_hull_seed_vertex
{
	__m128 position;
	void *horizon_edge;
	char vertex_padding[0xc];
};

// The bytes of s_physlib_penetration_hull_face from the same header.
struct s_physlib_hull_seed_face
{
	__m128 normal;
	char distance_edges_and_mark[0x40];
};

// An array with room for count elements inside itself. It starts empty.
// The high bit keeps the destructor from freeing the embedded array.
#define PHYSLIB_EMBEDDED_ARRAY(name, type, count, tag) \
	struct name \
	{ \
		type *data; \
		int size; \
		int capacity_and_flags; \
		type embedded[count]; \
	\
		name() \
		{ \
			data = embedded; \
			size = 0; \
			capacity_and_flags = k_physlib_array_unowned_flag | count; \
		} \
		~name() \
		{ \
			if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0) \
			{ \
				g_physlib_block_allocator->release_block(data, (capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(type), tag); \
			} \
		} \
	};

PHYSLIB_EMBEDDED_ARRAY(s_physlib_hull_face_pointers, s_physlib_penetration_hull_face *,
	k_physlib_hull_embedded_face_pointer_count, k_physlib_array_block_tag)
PHYSLIB_EMBEDDED_ARRAY(s_physlib_hull_face_array, s_physlib_hull_seed_face,
	k_physlib_hull_embedded_face_count, k_physlib_array_block_tag)
PHYSLIB_EMBEDDED_ARRAY(s_physlib_hull_builder_vertices, s_physlib_hull_seed_vertex,
	k_physlib_hull_embedded_vertex_count, k_physlib_array_block_tag)

// This view of c_physlib_penetration_hull has arrays with constructors to match the original's code.
#define c_physlib_penetration_hull_construction_view c_physlib_penetration_hull
class c_physlib_penetration_hull_construction_view
{
public:
	float low;
	float high;
	s_physlib_hull_face_pointers free_records;
	s_physlib_hull_face_array faces;
	s_physlib_hull_builder_vertices vertices;

	c_physlib_penetration_hull_construction_view(__m128 const *corner_0, __m128 const *corner_1,
		__m128 const *corner_2, __m128 const *corner_3);
	void physlib_hull_build_initial_tetrahedron();
};
#undef c_physlib_penetration_hull_construction_view

// Builds the initial penetration hull from four corners.
// Each corner is the difference between a pair of support points, one from each shape.
// A support point is a point farthest along a chosen direction.
// When the hull grows, the horizon is the loop of edges between faces that stay and
// faces that the new point replaces. No corner has an outgoing horizon edge yet.
// @retail 0x309a50
c_physlib_penetration_hull::c_physlib_penetration_hull(__m128 const *corner_0, __m128 const *corner_1, __m128 const *corner_2, __m128 const *corner_3)
{
	vertices.size = k_physlib_tetrahedron_vertex_count;
	vertices.data[0].position = *corner_0;
	vertices.data[0].horizon_edge = 0;
	vertices.data[1].position = *corner_1;
	vertices.data[1].horizon_edge = 0;
	vertices.data[2].position = *corner_2;
	vertices.data[2].horizon_edge = 0;
	vertices.data[3].position = *corner_3;
	vertices.data[3].horizon_edge = 0;
	physlib_hull_build_initial_tetrahedron();
}
