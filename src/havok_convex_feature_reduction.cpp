// @flags /O2 /GL-
// The convex search reduces a pair of features to the vertex and face or the two edges
// that determine their closest approach.
#include <xmmintrin.h>
#include "havok_triangle_distance.h"

// The offset runs from the closest point on the second segment to the closest point on the first.
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

int __cdecl havok_segments_find_closest_points(__m128 const *first_start, __m128 const *first_direction, __m128 const *second_start, __m128 const *second_direction, s_havok_segment_closest_points *result);

struct s_havok_oriented_triangle
{
	__m128 vertices[3];
	__m128 field_30;
	__m128 field_40;
	__m128 field_50;
};

class c_havok_convex_feature_reducer
{
public:
	long first_corner_count;
	long second_corner_count;
	char unknown8[0x20 - 0x8];
	__m128 corners_a[3];
	char unknown50[0xa0 - 0x50];
	__m128 corners_b[3];
	__m128 field_d0;
	__m128 sources_b[3];

	int havok_convex_test_triangle_edges(__m128 const *point, s_havok_oriented_triangle *triangle, int orient);
	void havok_convex_reduce_feature_pair();
};

// A mask of 7 means the vertex projects inside all three edges of the opposite triangle.
// Otherwise, keep the closest pair of edges and drop the opposite corner of each triangle.
// @retail 0x303b80
void c_havok_convex_feature_reducer::havok_convex_reduce_feature_pair()
{
	int i;
	if (second_corner_count == 3)
	{
		for (i = 0; i < first_corner_count; i++)
		{
			if (havok_convex_test_triangle_edges(&corners_a[i], (s_havok_oriented_triangle *)corners_b, 0) == 7)
			{
				corners_a[0] = corners_a[i];
				first_corner_count = 1;
				return;
			}
		}
	}
	if (first_corner_count == 3)
	{
		for (i = 0; i < second_corner_count; i++)
		{
			if (havok_convex_test_triangle_edges(&corners_b[i], (s_havok_oriented_triangle *)corners_a, 0) == 7)
			{
				_mm_store_ps(sources_b[0].m128_f32, sources_b[i]);
				corners_b[0] = corners_b[i];
				second_corner_count = 1;
				return;
			}
		}
	}
	// The corner table gives the previous corner at index i and the next at i + 2.
	int const edges_a = (first_corner_count == 3) * 2 + 1;
	int const edges_b = (second_corner_count == 3) * 2 + 1;
	float best = 3.40282347e+38f;
	int best_a = 0;
	int best_b = 0;
	for (int a = 0; a < edges_a; a++)
	{
		for (int b = 0; b < edges_b; b++)
		{
			__m128 const direction_a = _mm_sub_ps(corners_a[g_triangle_corner_tables.indices[a + 2]], corners_a[a]);
			__m128 const direction_b = _mm_sub_ps(corners_b[g_triangle_corner_tables.indices[b + 2]], corners_b[b]);
			s_havok_segment_closest_points closest;
			havok_segments_find_closest_points(&corners_a[a], &direction_a, &corners_b[b], &direction_b, &closest);
			if (closest.distance_squared < best)
			{
				best = closest.distance_squared;
				best_a = a;
				best_b = b;
			}
		}
	}
	if (edges_a == 3)
	{
		first_corner_count--;
		corners_a[g_triangle_corner_tables.indices[best_a]] = corners_a[first_corner_count];
	}
	if (edges_b == 3)
	{
		second_corner_count--;
		int const replace_b = g_triangle_corner_tables.indices[best_b];
		sources_b[replace_b] = sources_b[second_corner_count];
		corners_b[replace_b] = corners_b[second_corner_count];
	}
}
