// @flags /O2 /GL-
// Convex hull queries find the farthest vertex along a direction or gather vertices by index.
// Each block stores four x coordinates, then four y coordinates, then four z coordinates.
#include "physlib_matrix_compare.h"
#include "physlib_shape_vertex_layout.h"
#include <float.h>
#include <xmmintrin.h>
#include "physlib_hull_vertex_queries.h"

enum
{
	k_physlib_hull_lane_none_mask = 0,
	k_physlib_hull_lane_0_mask = 1,
	k_physlib_hull_lane_1_mask = 2,
	k_physlib_hull_lane_2_mask = 4,
	k_physlib_hull_lane_3_mask = 8,
	k_physlib_hull_lanes_023_mask = k_physlib_hull_lane_0_mask | k_physlib_hull_lane_2_mask |
	k_physlib_hull_lane_3_mask,
	k_physlib_hull_lanes_123_mask = k_physlib_hull_lane_1_mask | k_physlib_hull_lane_2_mask | k_physlib_hull_lane_3_mask
};

// Writes the vertex farthest along the given direction and encodes its index in the fourth component.
// Each lane holds one vertex's projection. Its mask bit is set if it beats the best from earlier blocks.
// Ties favor the last matching lane within a block and the first matching block.
// The returned index can therefore refer to a padding copy of the last vertex.
// @retail 0x2fd260
void c_physlib_hull_vertex_queries::physlib_hull_get_support_vertex(__m128 const *direction, __m128 *support) const
{
	__m128 best = _mm_set_ps1(-FLT_MAX);
	int const padded_vertex_count = block_count * k_physlib_hull_vertex_block_size;
	int best_index = 0;
	s_physlib_support_vertex_block const *block = blocks;
	for (int i = 0; i < padded_vertex_count; i += k_physlib_hull_vertex_block_size)
	{
		// Project all four vertices in the block onto the query direction.
		__m128 const scalar_x = _mm_set_ss(direction->m128_f32[0]);
		__m128 const scalar_y = _mm_set_ss(direction->m128_f32[1]);
		__m128 const scalar_z = _mm_set_ss(direction->m128_f32[2]);
		__m128 const direction_x = _mm_shuffle_ps(scalar_x, scalar_x, k_physlib_splat_x);
		__m128 const direction_y = _mm_shuffle_ps(scalar_y, scalar_y, k_physlib_splat_x);
		__m128 const direction_z = _mm_shuffle_ps(scalar_z, scalar_z, k_physlib_splat_x);
		__m128 const z = _mm_mul_ps(direction_z, block->coordinates[2]);
		__m128 const y = _mm_mul_ps(direction_y, block->coordinates[1]);
		__m128 const x = _mm_mul_ps(direction_x, block->coordinates[0]);
		__m128 dots = _mm_add_ps(_mm_add_ps(x, y), z);
		// Test which lanes beat the best projection so far and pick the largest among them.
		int const better_mask = _mm_movemask_ps(_mm_cmplt_ps(best, dots));
		if (better_mask != 0)
		{
			float best_dot;
			switch (better_mask)
			{
			// Multiple lanes beat the best: compare lanes directly, with ties going to the later lane.
			default:
				if (dots.m128_f32[0] > dots.m128_f32[1])
				{
			// Mask 023 enters here directly. The default case gets here when lane 0 beats lane 1.
			case k_physlib_hull_lanes_023_mask:
					if (dots.m128_f32[0] > dots.m128_f32[2])
					{
						if (dots.m128_f32[0] > dots.m128_f32[3])
						{
							best_dot = dots.m128_f32[0];
							best_index = i;
						}
						else
						{
							best_dot = dots.m128_f32[3];
							best_index = i + 3;
						}
					}
					else if (dots.m128_f32[2] > dots.m128_f32[3])
					{
						best_dot = dots.m128_f32[2];
						best_index = i + 2;
					}
					else
					{
						best_dot = dots.m128_f32[3];
						best_index = i + 3;
					}
				}
				else
				{
			// Mask 123 enters here directly. The default case gets here when lane 1 wins or ties.
			case k_physlib_hull_lanes_123_mask:
					if (dots.m128_f32[1] > dots.m128_f32[2])
					{
						if (dots.m128_f32[1] > dots.m128_f32[3])
						{
							best_dot = dots.m128_f32[1];
							best_index = i + 1;
						}
						else
						{
							best_dot = dots.m128_f32[3];
							best_index = i + 3;
						}
					}
					else if (dots.m128_f32[2] > dots.m128_f32[3])
					{
						best_dot = dots.m128_f32[2];
						best_index = i + 2;
					}
					else
					{
						best_dot = dots.m128_f32[3];
						best_index = i + 3;
					}
				}
				break;
			// Single-bit masks select a lane directly. The outer test excludes the zero mask.
			case k_physlib_hull_lane_none_mask:
			case k_physlib_hull_lane_0_mask:
				best_dot = dots.m128_f32[0];
				best_index = i;
				break;
			case k_physlib_hull_lane_1_mask:
				best_dot = dots.m128_f32[1];
				best_index = i + 1;
				break;
			case k_physlib_hull_lane_2_mask:
				best_dot = dots.m128_f32[2];
				best_index = i + 2;
				break;
			case k_physlib_hull_lane_3_mask:
				best_dot = dots.m128_f32[3];
				best_index = i + 3;
				break;
			}
			best = _mm_set_ps1(best_dot);
		}
		++block;
	}
	// Unpack the winning vertex and store its index in the fourth component.
	s_physlib_support_vertex_block const *found = &blocks[best_index >> k_physlib_hull_vertex_block_shift];
	int const lane = best_index & k_physlib_hull_vertex_lane_mask;
	for (int component = 0; component < k_physlib_hull_coordinate_count; ++component)
	{
		support->m128_f32[component] = found->coordinates[component].m128_f32[lane];
	}
	// The index occupies the low bits of the float, so this is an integer store.
	((int *)support)[3] = best_index | k_physlib_vertex_id_float_tag;
}

// Unpacks the requested hull vertices into the output array in index list order.
// Hull indices count vertices. The base convex shape's gather function takes byte offsets.
// The helper takes the destination pointer by reference to match the original's code.
// @retail 0x2fd430
void c_physlib_hull_vertex_queries::physlib_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const
{
	for (int remaining = count - 1; remaining >= 0; --remaining)
	{
		fetch_vertex(*indices++, vertices++);
	}
}
