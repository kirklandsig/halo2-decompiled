// @flags /O2 /GL-
// The convex search keeps at most four vertices of both shapes together. When a penetration query leaves
// it with more, it reduces the two features to the vertex and face or the two edges that determine
// their closest approach.
#include <xmmintrin.h>
#include "real_math_types.h"
#include "physlib_triangle_distance.h"
#include "physlib_convex_feature_reduction.h"
#include "physlib_segment_closest_points.h"

enum
{
	k_triangle_edge_count = 3,
	k_triangle_all_edges_mask = 7
};

// Reduces the two features to a vertex and a face or to the closest pair of edges.
// A corner that projects inside all three edges of the opposite triangle keeps that vertex and face.
// Otherwise the search keeps the closest pair of edges and drops the opposite corner of each triangle.
// @retail 0x303b80
void c_physlib_convex_feature_reducer::physlib_convex_reduce_feature_pair()
{
	int i;
	if (second_vertex_count == k_physlib_triangle_corner_count)
	{
		for (i = 0; i < first_vertex_count; i++)
		{
			if (physlib_convex_test_triangle_edges(&a[i], (s_physlib_oriented_triangle *)b, 0) ==
				k_triangle_all_edges_mask)
			{
				a[0] = a[i];
				first_vertex_count = 1;
				return;
			}
		}
	}
	if (first_vertex_count == k_physlib_triangle_corner_count)
	{
		for (i = 0; i < second_vertex_count; i++)
		{
			if (physlib_convex_test_triangle_edges(&b[i], (s_physlib_oriented_triangle *)a, 0) ==
				k_triangle_all_edges_mask)
			{
				_mm_store_ps(source_b[0].m128_f32, source_b[i]);
				b[0] = b[i];
				second_vertex_count = 1;
				return;
			}
		}
	}

	// A segment contributes one edge and a triangle three. Edge e starts at corner e,
	// ends at indices[e + 2] and leaves indices[e] opposite it.
	int const edges_a = (first_vertex_count == k_physlib_triangle_corner_count) * 2 + 1;
	int const edges_b = (second_vertex_count == k_physlib_triangle_corner_count) * 2 + 1;
	float best_distance_squared = k_real_max;
	int best_edge_a = 0;
	int best_edge_b = 0;
	for (int edge_a = 0; edge_a < edges_a; edge_a++)
	{
		for (int edge_b = 0; edge_b < edges_b; edge_b++)
		{
			__m128 const direction_a = _mm_sub_ps(a[g_triangle_corner_tables.indices[edge_a + 2]], a[edge_a]);
			__m128 const direction_b = _mm_sub_ps(b[g_triangle_corner_tables.indices[edge_b + 2]], b[edge_b]);
			s_physlib_segment_closest_points closest;
			physlib_segments_find_closest_points(&a[edge_a], &direction_a, &b[edge_b], &direction_b, &closest);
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
		first_vertex_count--;
		a[g_triangle_corner_tables.indices[best_edge_a]] = a[first_vertex_count];
	}
	if (edges_b == k_triangle_edge_count)
	{
		second_vertex_count--;
		int const dropped_corner_b = g_triangle_corner_tables.indices[best_edge_b];
		source_b[dropped_corner_b] = source_b[second_vertex_count];
		b[dropped_corner_b] = b[second_vertex_count];
	}
}
