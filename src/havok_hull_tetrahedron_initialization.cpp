// @flags /O2 /GL- /GX
// Havok (third-party physics library): a hull builder started from four
// points: room for 100 face pointers, 100 faces and 55 vertices held inside
// it, the four points as its first vertices, and the starting tetrahedron's
// faces built over them.
#include <xmmintrin.h>
#include "reference_counted_2d88a0.h"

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

// an array of `type` with room for `count` elements held inside it
#define EMBEDDED_ARRAY_309A50(name, type, count, tag) \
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
			capacity_and_flags = 0x80000000 | count; \
		} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(type), tag); \
			} \
		} \
	};

EMBEDDED_ARRAY_309A50(s_havok_hull_face_pointers, s_havok_penetration_hull_face *, 100, 0x12)
EMBEDDED_ARRAY_309A50(s_havok_hull_face_array, s_havok_hull_seed_face, 100, 0x12)
EMBEDDED_ARRAY_309A50(s_havok_hull_builder_vertices, s_havok_hull_seed_vertex, 55, 0x12)

class c_havok_penetration_hull
{
public:
	char unknown0[8];
	s_havok_hull_face_pointers face_pointers;
	s_havok_hull_face_array faces;
	s_havok_hull_builder_vertices vertices;

	c_havok_penetration_hull(__m128 const *a, __m128 const *b, __m128 const *c, __m128 const *d);
	void havok_hull_build_initial_tetrahedron();
};

// Builds an initial tetrahedron and expands the hull by joining a new vertex to the horizon.
// @retail 0x309a50
c_havok_penetration_hull::c_havok_penetration_hull(__m128 const *a, __m128 const *b, __m128 const *c, __m128 const *d)
{
	vertices.size = 4;
	vertices.data[0].position = *a;
	vertices.data[0].horizon_edge = 0;
	vertices.data[1].position = *b;
	vertices.data[1].horizon_edge = 0;
	vertices.data[2].position = *c;
	vertices.data[2].horizon_edge = 0;
	vertices.data[3].position = *d;
	vertices.data[3].horizon_edge = 0;
	havok_hull_build_initial_tetrahedron();
}
