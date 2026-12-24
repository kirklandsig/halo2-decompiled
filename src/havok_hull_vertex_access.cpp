// @flags /O2 /GL-
// Havok (third-party physics library): three words read from the object at
// +0x30, and a zero.

#include "convex_hull_shape.h"

struct s_havok_hull_coordinate_rows
{
	long field_0;
	long unknown4[3];
	long field_10;
	long unknown14[3];
	long field_20;
};

struct s_havok_first_shape_vertex
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

class c_havok_hull_first_vertex
{
public:
	char unknown0[0x30];
	s_havok_hull_coordinate_rows *source;

	void get(s_havok_first_shape_vertex *out) const;
};

// @retail 0x2fd230
void c_havok_hull_first_vertex::get(s_havok_first_shape_vertex *out) const
{
	out->field_0 = source->field_0;
	out->field_4 = source->field_10;
	out->field_8 = source->field_20;
	out->field_c = 0;
}

struct s_havok_support_vertex_block
{
	__m128 coordinates[3];
};

class c_havok_hull_vertex_queries
{
public:
	char unknown0[0x30];
	s_havok_support_vertex_block const *blocks;
	int block_count;

	void havok_hull_get_support_vertex(__m128 const *direction, __m128 *support) const;
	void havok_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const;

	// a vertex by index, with its index in the fourth term tagged with the
	// bits of 0.5
	void fetch_vertex(int index, __m128 *const &vertex) const
	{
		s_havok_support_vertex_block const *block = &blocks[index >> 2];
		int const lane = index & 3;
		vertex->m128_f32[0] = block->coordinates[0].m128_f32[lane];
		vertex->m128_f32[1] = block->coordinates[1].m128_f32[lane];
		vertex->m128_f32[2] = block->coordinates[2].m128_f32[lane];
		((int *)vertex)[3] = index | 0x3f000000;
	}
};

typedef char assert_hull_support_blocks[
	(offsetof(c_havok_hull_vertex_queries, blocks) == offsetof(c_shape_array_members, vertices)) ? 1 : -1];

void c_shape_array_members::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_get_support_vertex(direction, out);
}

void c_shape_array_members::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_gather_indexed_vertices(indices, count, out);
}
