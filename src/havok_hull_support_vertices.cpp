// @flags /O2 /GL-
// Havok (third-party physics library): the support vertex of a convex vertex
// set stored four vertices to a block, one term at a time.
#include <float.h>
#include <xmmintrin.h>

// four vertices: their x terms, then their y terms, then their z terms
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

// the vertex furthest along a direction, with its index in the fourth term
// tagged with the bits of 0.5
// The remaining four differences are the x/z scalar transfers for direction.
// the vertex furthest along a direction, with its index in the fourth term
// tagged with the bits of 0.5
// @retail 0x2fd260
void c_havok_hull_vertex_queries::havok_hull_get_support_vertex(__m128 const *direction, __m128 *support) const
{
	__m128 best = _mm_set_ps1(-FLT_MAX);
	int const vertex_count = block_count * 4;
	int best_index = 0;
	s_havok_support_vertex_block const *block = blocks;
	for (int i = 0; i < vertex_count; i += 4)
	{
		__m128 const scalar_x = _mm_set_ss(direction->m128_f32[0]);
		__m128 const scalar_y = _mm_set_ss(direction->m128_f32[1]);
		__m128 const scalar_z = _mm_set_ss(direction->m128_f32[2]);
		__m128 const direction_x = _mm_shuffle_ps(scalar_x, scalar_x, 0);
		__m128 const direction_y = _mm_shuffle_ps(scalar_y, scalar_y, 0);
		__m128 const direction_z = _mm_shuffle_ps(scalar_z, scalar_z, 0);
		__m128 const z = _mm_mul_ps(direction_z, block->coordinates[2]);
		__m128 const y = _mm_mul_ps(direction_y, block->coordinates[1]);
		__m128 const x = _mm_mul_ps(direction_x, block->coordinates[0]);
		__m128 dots = _mm_add_ps(_mm_add_ps(x, y), z);
		int const better = _mm_movemask_ps(_mm_cmplt_ps(best, dots));
		if (better != 0)
		{
			float best_dot;
			switch (better)
			{
			default:
				if (dots.m128_f32[0] > dots.m128_f32[1])
				{
			case 13:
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
			case 14:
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
			case 0:
			case 1:
				best_dot = dots.m128_f32[0];
				best_index = i;
				break;
			case 2:
				best_dot = dots.m128_f32[1];
				best_index = i + 1;
				break;
			case 4:
				best_dot = dots.m128_f32[2];
				best_index = i + 2;
				break;
			case 8:
				best_dot = dots.m128_f32[3];
				best_index = i + 3;
				break;

			}
			best = _mm_set_ps1(best_dot);
		}
		++block;
	}
	s_havok_support_vertex_block const *found = &blocks[best_index >> 2];
	int const lane = best_index & 3;
	for (int component = 0; component < 3; ++component)
		support->m128_f32[component] = found->coordinates[component].m128_f32[lane];
	((int *)support)[3] = best_index | 0x3f000000;
}

// the vertices for a list of indices
// Keep the destination pointer bound through the inline helper; this preserves
// the coordinate-store and receiver-reload order in the unrolled loop.
// the vertices for a list of indices
// @retail 0x2fd430
void c_havok_hull_vertex_queries::havok_hull_gather_indexed_vertices(unsigned short const *indices, int count, __m128 *vertices) const
{
	for (int remaining = count - 1; remaining >= 0; --remaining)
	{
		fetch_vertex(*indices++, vertices++);
	}
}
