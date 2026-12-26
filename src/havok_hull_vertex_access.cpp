// @flags /O2 /GL-
// The first hull vertex comes from the first lane of each coordinate row and has a zero fourth
// component. Support and indexed queries use the same blocks and encode the vertex index instead.

#include "convex_hull_shape.h"
#include "layout_checks.h"

#define k_havok_hull_vertex_block_shift 2
#define k_havok_hull_vertex_lane_mask 3
#define k_havok_hull_vertex_index_half_bits 0x3f000000

enum
{
	k_havok_hull_coordinate_count = 3
};

struct s_havok_hull_coordinate_rows
{
	long first_x;
	long unknown4[3];
	long first_y;
	long unknown14[3];
	long first_z;
};

struct s_havok_first_shape_vertex
{
	long x;
	long y;
	long z;
	long w;
};

class c_havok_hull_first_vertex
{
public:
	char unknown0[0x30];
	s_havok_hull_coordinate_rows *source;

	void get(s_havok_first_shape_vertex *out) const;
};

// Fetching vertex zero by index would put the bits of 0.5 in the fourth component.
// @retail 0x2fd230
void c_havok_hull_first_vertex::get(s_havok_first_shape_vertex *out) const
{
	out->x = source->first_x;
	out->y = source->first_y;
	out->z = source->first_z;
	out->w = 0;
}

struct s_havok_support_vertex_block
{
	__m128 coordinates[k_havok_hull_coordinate_count];
};

class c_havok_hull_vertex_queries
{
public:
	char unknown0[0x30];
	s_havok_support_vertex_block const *blocks;
	int block_count;

	void havok_hull_get_support_vertex(__m128 const *direction, __m128 *support) const;
	void havok_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const;

	// The fourth component combines the vertex index with the bit pattern of 0.5.
	void fetch_vertex(int index, __m128 *const &vertex) const
	{
		s_havok_support_vertex_block const *block = &blocks[index >> k_havok_hull_vertex_block_shift];
		int const lane = index & k_havok_hull_vertex_lane_mask;
		vertex->m128_f32[0] = block->coordinates[0].m128_f32[lane];
		vertex->m128_f32[1] = block->coordinates[1].m128_f32[lane];
		vertex->m128_f32[2] = block->coordinates[2].m128_f32[lane];
		((int *)vertex)[3] = index | k_havok_hull_vertex_index_half_bits;
	}
};

CHECK_LAYOUT(offsetof(c_havok_hull_vertex_queries, blocks) == offsetof(c_shape_array_members, vertices));

void c_shape_array_members::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_get_support_vertex(direction, out);
}

void c_shape_array_members::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_gather_indexed_vertices(indices, count, out);
}
