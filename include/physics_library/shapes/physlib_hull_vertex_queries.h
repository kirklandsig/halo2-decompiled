/* A support query finds the vertex farthest along a direction. An indexed query retrieves
   vertices by number. Both read blocks of four vertices with separate rows for x, y and z.
   Both store the vertex index in the low bits of the fourth component. A support query can return
   the index of a copy of the last vertex that fills an unused slot in the final block.
   c_physlib_hull_vertex_queries is a view of c_model_hull_shape in convex_hull_shape.h. It names only
   the blocks and their count. */

#ifndef PHYSLIB_HULL_VERTEX_QUERIES_H
#define PHYSLIB_HULL_VERTEX_QUERIES_H

#include <xmmintrin.h>
#include "physlib_shape_vertex_layout.h"

#define k_physlib_hull_vertex_block_size 4
#define k_physlib_hull_vertex_block_shift 2
#define k_physlib_hull_vertex_lane_mask 3

enum
{
	k_physlib_hull_coordinate_count = 3
};

/* Four vertices: a row of x, a row of y and a row of z. */
struct s_physlib_support_vertex_block
{
	__m128 coordinates[k_physlib_hull_coordinate_count];
};

class c_physlib_hull_vertex_queries
{
public:
	char header_radius_and_box[0x30];
	s_physlib_support_vertex_block const *blocks;
	int block_count;

	void physlib_hull_get_support_vertex(__m128 const *direction, __m128 *support) const;
	void physlib_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const;

	// Unpack the vertex at index into the caller's vector.
	// The fourth component combines the vertex index with the bit pattern of 0.5.
	void fetch_vertex(int index, __m128 *const &vertex) const
	{
		s_physlib_support_vertex_block const *block = &blocks[index >> k_physlib_hull_vertex_block_shift];
		int const lane = index & k_physlib_hull_vertex_lane_mask;
		vertex->m128_f32[0] = block->coordinates[0].m128_f32[lane];
		vertex->m128_f32[1] = block->coordinates[1].m128_f32[lane];
		vertex->m128_f32[2] = block->coordinates[2].m128_f32[lane];
		((int *)vertex)[3] = index | k_physlib_vertex_id_float_tag;
	}
};

#endif
