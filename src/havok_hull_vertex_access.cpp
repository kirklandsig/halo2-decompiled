// @flags /O2 /GL-
// Havok (third-party physics library): three words read from the object at
// +0x30, and a zero.

#include "convex_hull_shape.h"

struct s_2fd230_source
{
	long field_0;
	long unknown4[3];
	long field_10;
	long unknown14[3];
	long field_20;
};

struct s_2fd230
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

class class_2fd230
{
public:
	char unknown0[0x30];
	s_2fd230_source *source;

	void get(s_2fd230 *out) const;
};

// @retail 0x2fd230
void class_2fd230::get(s_2fd230 *out) const
{
	out->field_0 = source->field_0;
	out->field_4 = source->field_10;
	out->field_8 = source->field_20;
	out->field_c = 0;
}

struct vertex_block_2fd260
{
	__m128 coordinates[3];
};

class convex_vertices_2fd260
{
public:
	char unknown0[0x30];
	vertex_block_2fd260 const *blocks;
	int block_count;

	void function_2fd260(__m128 const *direction, __m128 *support) const;
	void function_2fd430(unsigned short const *indices, int count, __m128 *vertices) const;

	// a vertex by index, with its index in the fourth term tagged with the
	// bits of 0.5
	void fetch_vertex(int index, __m128 *const &vertex) const
	{
		vertex_block_2fd260 const *block = &blocks[index >> 2];
		int const lane = index & 3;
		vertex->m128_f32[0] = block->coordinates[0].m128_f32[lane];
		vertex->m128_f32[1] = block->coordinates[1].m128_f32[lane];
		vertex->m128_f32[2] = block->coordinates[2].m128_f32[lane];
		((int *)vertex)[3] = index | 0x3f000000;
	}
};

typedef char assert_hull_support_blocks[
	(offsetof(convex_vertices_2fd260, blocks) == offsetof(c_shape_array_members, vertices)) ? 1 : -1];

void c_shape_array_members::get_support(__m128 const *direction, __m128 *out) const
{
	((convex_vertices_2fd260 const *)this)->function_2fd260(direction, out);
}

void c_shape_array_members::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((convex_vertices_2fd260 const *)this)->function_2fd430(indices, count, out);
}
