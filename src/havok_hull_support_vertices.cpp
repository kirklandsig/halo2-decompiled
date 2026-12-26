// @flags /O2 /GL-
// Convex hull queries find the farthest vertex along a direction or gather vertices by index.
// Each block stores four x coordinates, then four y coordinates, then four z coordinates.
#include <float.h>
#include <xmmintrin.h>

#define k_havok_hull_vertex_block_size 4
#define k_havok_hull_vertex_block_shift 2
#define k_havok_hull_vertex_lane_mask 3
#define k_havok_hull_vertex_index_half_bits 0x3f000000

enum
{
	k_havok_hull_coordinate_count = 3
};

enum
{
	k_shuffle_xxxx = 0
};

enum
{
	k_havok_hull_lane_none_mask = 0,
	k_havok_hull_lane_0_mask = 1,
	k_havok_hull_lane_1_mask = 2,
	k_havok_hull_lane_2_mask = 4,
	k_havok_hull_lane_3_mask = 8,
	k_havok_hull_lanes_023_mask = k_havok_hull_lane_0_mask | k_havok_hull_lane_2_mask | k_havok_hull_lane_3_mask,
	k_havok_hull_lanes_123_mask = k_havok_hull_lane_1_mask | k_havok_hull_lane_2_mask | k_havok_hull_lane_3_mask
};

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

// Each mask bit marks a vertex whose projection beats the best from earlier blocks.
// Ties favor the last matching lane within a block and the first matching block.
// The returned index can therefore refer to a padding copy of the last vertex.
// @retail 0x2fd260
void c_havok_hull_vertex_queries::havok_hull_get_support_vertex(__m128 const *direction, __m128 *support) const
{
	__m128 best = _mm_set_ps1(-FLT_MAX);
	int const padded_vertex_count = block_count * k_havok_hull_vertex_block_size;
	int best_index = 0;
	s_havok_support_vertex_block const *block = blocks;
	for (int i = 0; i < padded_vertex_count; i += k_havok_hull_vertex_block_size)
	{
		// Project all four vertices in the block onto the query direction.
		__m128 const scalar_x = _mm_set_ss(direction->m128_f32[0]);
		__m128 const scalar_y = _mm_set_ss(direction->m128_f32[1]);
		__m128 const scalar_z = _mm_set_ss(direction->m128_f32[2]);
		__m128 const direction_x = _mm_shuffle_ps(scalar_x, scalar_x, k_shuffle_xxxx);
		__m128 const direction_y = _mm_shuffle_ps(scalar_y, scalar_y, k_shuffle_xxxx);
		__m128 const direction_z = _mm_shuffle_ps(scalar_z, scalar_z, k_shuffle_xxxx);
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
			case k_havok_hull_lanes_023_mask:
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
			case k_havok_hull_lanes_123_mask:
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
			case k_havok_hull_lane_none_mask:
			case k_havok_hull_lane_0_mask:
				best_dot = dots.m128_f32[0];
				best_index = i;
				break;
			case k_havok_hull_lane_1_mask:
				best_dot = dots.m128_f32[1];
				best_index = i + 1;
				break;
			case k_havok_hull_lane_2_mask:
				best_dot = dots.m128_f32[2];
				best_index = i + 2;
				break;
			case k_havok_hull_lane_3_mask:
				best_dot = dots.m128_f32[3];
				best_index = i + 3;
				break;
			}
			best = _mm_set_ps1(best_dot);
		}
		++block;
	}
	// Unpack the winning vertex and store its index in the fourth component.
	s_havok_support_vertex_block const *found = &blocks[best_index >> k_havok_hull_vertex_block_shift];
	int const lane = best_index & k_havok_hull_vertex_lane_mask;
	for (int component = 0; component < k_havok_hull_coordinate_count; ++component)
	{
		support->m128_f32[component] = found->coordinates[component].m128_f32[lane];
	}
	((int *)support)[3] = best_index | k_havok_hull_vertex_index_half_bits;
}

// Hull indices count vertices. The base convex shape's gather function takes byte offsets. The helper takes the
// destination pointer by reference to match the original's code.
// @retail 0x2fd430
void c_havok_hull_vertex_queries::havok_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const
{
	for (int remaining = count - 1; remaining >= 0; --remaining)
	{
		fetch_vertex(*indices++, vertices++);
	}
}
