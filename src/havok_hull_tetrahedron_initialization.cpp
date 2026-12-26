// @flags /O2 /GL- /GX
// The penetration hull starts as a tetrahedron whose corners are the four input points.
// The builder has room for 100 face pointers, 100 faces and 55 vertices before it needs more storage.
#include <xmmintrin.h>
#include "havok_referenced_objects.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_hull_embedded_face_pointer_count 100
#define k_havok_hull_embedded_face_count 100
#define k_havok_hull_embedded_vertex_count 55

enum
{
	_havok_allocation_tag_array = 0x12
};

enum
{
	k_havok_tetrahedron_vertex_count = 4
};

struct s_havok_penetration_hull_face;

struct s_havok_hull_seed_vertex
{
	__m128 position;
	void *horizon_edge;
	char unknown14[0xc];
};

struct s_havok_hull_seed_face
{
	__m128 normal;
	char unknown10[0x40];
};

// The high bit keeps the destructor from freeing the embedded array.
#define HAVOK_EMBEDDED_ARRAY(name, type, count, tag) \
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
			capacity_and_flags = k_havok_array_unowned_flag | count; \
		} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0) \
			{ \
				g_havok_block_allocator->release_block(data, (capacity_and_flags & k_havok_array_capacity_mask) * sizeof(type), tag); \
			} \
		} \
	};

HAVOK_EMBEDDED_ARRAY(s_havok_hull_face_pointers, s_havok_penetration_hull_face *,
	k_havok_hull_embedded_face_pointer_count, _havok_allocation_tag_array)
HAVOK_EMBEDDED_ARRAY(s_havok_hull_face_array, s_havok_hull_seed_face,
	k_havok_hull_embedded_face_count, _havok_allocation_tag_array)
HAVOK_EMBEDDED_ARRAY(s_havok_hull_builder_vertices, s_havok_hull_seed_vertex,
	k_havok_hull_embedded_vertex_count, _havok_allocation_tag_array)

class c_havok_penetration_hull
{
public:
	char unknown0[8];
	s_havok_hull_face_pointers face_pointers;
	s_havok_hull_face_array faces;
	s_havok_hull_builder_vertices vertices;

	c_havok_penetration_hull(__m128 const *corner_0, __m128 const *corner_1, __m128 const *corner_2, __m128 const *corner_3);
	void havok_hull_build_initial_tetrahedron();
};

// Each corner is the difference between a pair of support points, one from each shape.
// @retail 0x309a50
c_havok_penetration_hull::c_havok_penetration_hull(__m128 const *corner_0, __m128 const *corner_1, __m128 const *corner_2, __m128 const *corner_3)
{
	vertices.size = k_havok_tetrahedron_vertex_count;
	vertices.data[0].position = *corner_0;
	vertices.data[0].horizon_edge = 0;
	vertices.data[1].position = *corner_1;
	vertices.data[1].horizon_edge = 0;
	vertices.data[2].position = *corner_2;
	vertices.data[2].horizon_edge = 0;
	vertices.data[3].position = *corner_3;
	vertices.data[3].horizon_edge = 0;
	havok_hull_build_initial_tetrahedron();
}
