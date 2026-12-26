// @flags /O2 /GL-
// The convex search reduces a pair of features to the vertex and face or the two edges
// that determine their closest approach.
#include <xmmintrin.h>
#include "havok_triangle_distance.h"
#include "havok_segment_closest_points.h"

enum
{
	k_triangle_corner_count = 3,
	k_triangle_edge_count = 3,
	k_triangle_all_edges_mask = 7
};

// The offset runs from the closest point on the second segment to the closest point on the first.
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

struct s_havok_oriented_triangle
{
	__m128 vertices[k_triangle_corner_count];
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
	__m128 corners_a[k_triangle_corner_count];
	char unknown50[0xa0 - 0x50];
	__m128 corners_b[k_triangle_corner_count];
	__m128 field_d0;
	// corners_b is in A's frame. Keep the corresponding vertices in B's frame with their original IDs.
	__m128 sources_b[k_triangle_corner_count];

	int havok_convex_test_triangle_edges(__m128 const *point, s_havok_oriented_triangle *triangle, int orient);
	void havok_convex_reduce_feature_pair();
};

// If any corner projects inside all three edges of the opposite triangle, reduce to that vertex and face.
// Otherwise, keep the closest pair of edges and drop the opposite corner of each triangle.
// @retail 0x303b80
void c_havok_convex_feature_reducer::havok_convex_reduce_feature_pair()
{
	int i;
	if (second_corner_count == k_triangle_corner_count)
	{
		for (i = 0; i < first_corner_count; i++)
		{
			if (havok_convex_test_triangle_edges(&corners_a[i], (s_havok_oriented_triangle *)corners_b, 0) == k_triangle_all_edges_mask)
			{
				corners_a[0] = corners_a[i];
				first_corner_count = 1;
				return;
			}
		}
	}
	if (first_corner_count == k_triangle_corner_count)
	{
		for (i = 0; i < second_corner_count; i++)
		{
			if (havok_convex_test_triangle_edges(&corners_b[i], (s_havok_oriented_triangle *)corners_a, 0) == k_triangle_all_edges_mask)
			{
				_mm_store_ps(sources_b[0].m128_f32, sources_b[i]);
				corners_b[0] = corners_b[i];
				second_corner_count = 1;
				return;
			}
		}
	}

	// A segment contributes one edge and a triangle three. Edge e starts at corner e,
	// ends at indices[e + 2] and leaves indices[e] opposite it.
	int const edges_a = (first_corner_count == k_triangle_corner_count) * 2 + 1;
	int const edges_b = (second_corner_count == k_triangle_corner_count) * 2 + 1;
	float best_distance_squared = 3.40282347e+38f;
	int best_edge_a = 0;
	int best_edge_b = 0;
	for (int edge_a = 0; edge_a < edges_a; edge_a++)
	{
		for (int edge_b = 0; edge_b < edges_b; edge_b++)
		{
			__m128 const direction_a = _mm_sub_ps(corners_a[g_triangle_corner_tables.indices[edge_a + 2]], corners_a[edge_a]);
			__m128 const direction_b = _mm_sub_ps(corners_b[g_triangle_corner_tables.indices[edge_b + 2]], corners_b[edge_b]);
			s_havok_segment_closest_points closest;
			havok_segments_find_closest_points(&corners_a[edge_a], &direction_a, &corners_b[edge_b], &direction_b, &closest);
			if (closest.distance_squared < best_distance_squared)
			{
				best_distance_squared = closest.distance_squared;
				best_edge_a = edge_a;
				best_edge_b = edge_b;
			}
		}
	}
	if (edges_a == k_triangle_edge_count)
	{
		first_corner_count--;
		corners_a[g_triangle_corner_tables.indices[best_edge_a]] = corners_a[first_corner_count];
	}
	if (edges_b == k_triangle_edge_count)
	{
		second_corner_count--;
		int const dropped_corner_b = g_triangle_corner_tables.indices[best_edge_b];
		sources_b[dropped_corner_b] = sources_b[second_corner_count];
		corners_b[dropped_corner_b] = corners_b[second_corner_count];
	}
}
