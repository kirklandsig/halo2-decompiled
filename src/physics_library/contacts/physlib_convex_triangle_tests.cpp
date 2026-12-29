// @flags /O2 /GL-
// The convex search tests a projected point against a triangle and reduces a segment and a triangle
// to their closest features. Start with physlib_convex_reduce_segment_triangle. It finds a crossing
// or discards one endpoint or corner. It either computes the triangle plane or reuses the saved tests.
// It calls physlib_convex_test_triangle_edges to find which edges enclose a projected point.

#include <math.h>
#include <xmmintrin.h>
#include "physlib_dot_products.h"
#include "physlib_collection_queries.h"
#include "physlib_convex_feature_reduction.h"
#include "physlib_convex_pair.h"
#include "physlib_shuffle_orders.h"
#include "physlib_segment_closest_points.h"
#include "float_rounding.h"

// Bits of the edge inside-mask, one per edge opposite corners 0, 1 and 2.
#define k_triangle_edge_opposite_0_flag 1
#define k_triangle_edge_opposite_1_flag 2
#define k_triangle_edge_opposite_2_flag 4
#define k_triangle_all_edges_mask 7

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};
static __declspec(align(16)) const float g_physlib_vector_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

inline __m128 physlib_convex_triangle_cross3(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, k_shuffle_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, k_shuffle_zxy);
	__m128 a_zxy = _mm_shuffle_ps(a, a, k_shuffle_zxy);
	__m128 a_yzx = _mm_shuffle_ps(a, a, k_shuffle_yzx);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

inline void physlib_convex_swap_vectors(__m128 &first, __m128 &second)
{
	__m128 saved = first;
	first = second;
	second = saved;
}

inline void physlib_triangle_swap_edge_dots(float &first, float &second)
{
	float saved = first;
	first = second;
	second = saved;
}

// An edge in the search's workspace: two of the shape's four working vertices, then their sources.
// Either shape can supply the segment. The reduction moves each endpoint with its source.
// A source of the second shape is the vertex in that shape's own frame, with its ID in the fourth lane. The
// transform overwrites the ID in ends. The first shape needs no sources, and nothing fills them.
struct s_physlib_search_segment
{
	__m128 ends[k_segment_endpoint_count];
	char unused_vertices[0x40 - 0x20];
	__m128 sources[k_segment_endpoint_count];
};

// The source points follow their corners when the triangle changes orientation.
// The edge test sees the same corners and first two sources as s_physlib_oriented_triangle.
struct s_physlib_triangle_with_sources
{
	__m128 corners[k_physlib_triangle_corner_count];
	__m128 unused_fourth_vertex;
	__m128 sources[k_physlib_triangle_corner_count];
};

// Returns the sum of the three components in the first lane.
inline __m128 physlib_segment_triangle_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(v, v, k_shuffle_splat_y), v));
}

// Returns the point a fraction of the way along the segment.
inline __m128 physlib_convex_segment_lerp(__m128 const &from, __m128 const &to, __m128 const &fraction)
{
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_vector_ones, fraction), from), _mm_mul_ps(fraction, to));
}

// Returns a mask. Bit i is set if the projected point lies on the inner side of the edge opposite corner i.
// Always replaces the saved edge dots. If requested, saves the normal and reverses an enclosing triangle
// whose normal points against the vector from a[0] to b[0].
// @retail 0x303360
int c_physlib_convex_feature_reducer::physlib_convex_test_triangle_edges(__m128 const *point, s_physlib_oriented_triangle *triangle, int orient)
{
	__m128 corner_0 = triangle->vertices[0];
	__m128 corner_1 = triangle->vertices[1];
	__m128 corner_2 = triangle->vertices[2];
	__m128 edge_12 = _mm_sub_ps(corner_2, corner_1);
	__m128 edge_20 = _mm_sub_ps(corner_0, corner_2);
	__m128 edge_01 = _mm_sub_ps(corner_1, corner_0);
	__m128 face_normal = physlib_convex_triangle_cross3(edge_12, edge_20);
	__m128 query_point = *point;
	__m128 across_edge_12 = physlib_convex_triangle_cross3(_mm_sub_ps(query_point, corner_1), edge_12);
	__m128 across_edge_20 = physlib_convex_triangle_cross3(_mm_sub_ps(query_point, triangle->vertices[2]), edge_20);
	__m128 across_edge_01 = physlib_convex_triangle_cross3(_mm_sub_ps(query_point, triangle->vertices[0]), edge_01);

	// Each lane pairs an edge cross product with the triangle normal for a sign test.
	// A set sign bit puts the point on the inside of that edge. The fourth lane repeats the last edge.
	__m128 low = _mm_shuffle_ps(across_edge_12, across_edge_20, k_pair_shuffle_xy_pair);
	__m128 last_low = _mm_shuffle_ps(across_edge_01, across_edge_01, k_pair_shuffle_xy_pair);
	__m128 zs = _mm_shuffle_ps(_mm_shuffle_ps(across_edge_12, across_edge_20, k_pair_shuffle_zw_pair),
		_mm_shuffle_ps(across_edge_01, across_edge_01, k_pair_shuffle_zw_pair), k_pair_shuffle_even_lanes);
	__m128 ys = _mm_shuffle_ps(low, last_low, k_pair_shuffle_odd_lanes);
	__m128 xs = _mm_shuffle_ps(low, last_low, k_pair_shuffle_even_lanes);
	__m128 dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(xs, _mm_shuffle_ps(face_normal, face_normal, k_shuffle_splat_x)),
		_mm_mul_ps(ys, _mm_shuffle_ps(face_normal, face_normal, k_shuffle_splat_y))),
		_mm_mul_ps(zs, _mm_shuffle_ps(face_normal, face_normal, k_shuffle_splat_z)));

	int inside_mask = _mm_movemask_ps(dots) & k_triangle_all_edges_mask;
	edge_dots = dots;
	if (orient)
	{
		normal = face_normal;
		if (inside_mask == k_triangle_all_edges_mask)
		{
			__m128 normal_dot_terms = _mm_mul_ps(face_normal, _mm_sub_ps(b[0], a[0]));
			__m128 alignment_dot = _mm_add_ss(_mm_shuffle_ps(normal_dot_terms, normal_dot_terms, k_shuffle_splat_z),
				_mm_add_ss(_mm_shuffle_ps(normal_dot_terms, normal_dot_terms, k_shuffle_splat_y), normal_dot_terms));
			if (_mm_movemask_ps(alignment_dot) & k_first_lane_sign_mask)
			{
				normal = _mm_xor_ps(face_normal, *(__m128 const *)g_physlib_vector_sign_mask);
				physlib_convex_swap_vectors(triangle->vertices[0], triangle->vertices[1]);
				physlib_convex_swap_vectors(triangle->first_source, triangle->second_source);
				physlib_triangle_swap_edge_dots(edge_dot[0], edge_dot[1]);
			}
		}
	}
	return inside_mask;
}

// Tests whether the segment crosses the interior of the triangle and returns 1 if it does. If not, it drops
// a segment endpoint and returns 0, or drops a triangle corner and returns 2.
// The two tests stay together in this order to match the original code.
// @retail 0x3037a0
int c_physlib_convex_feature_reducer::physlib_convex_reduce_segment_triangle(s_physlib_search_segment *segment, s_physlib_triangle_with_sources *triangle, int *endpoint_count, int *triangle_corner_count, s_physlib_recompute_plane_flag recompute_plane, long segment_side)
{
	// If the second shape was an edge at the last reduction, compute the triangle plane afresh.
	// Otherwise the first endpoint already has a normal and edge tests from the preceding reduction.
	if (recompute_plane.value)
	{
		// Build the triangle plane normal and signed heights of both segment endpoints.
		__m128 const second_edge = _mm_sub_ps(triangle->corners[1], triangle->corners[2]);
		__m128 const first_edge = _mm_sub_ps(triangle->corners[0], triangle->corners[2]);
		__m128 const plane = physlib_convex_triangle_cross3(second_edge, first_edge);
		__m128 const start = segment->ends[0];
		__m128 const start_height = physlib_segment_triangle_sum_xyz(_mm_mul_ps(plane, _mm_sub_ps(start, triangle->corners[0])));
		__m128 const end = segment->ends[1];
		__m128 const end_height = physlib_segment_triangle_sum_xyz(_mm_mul_ps(plane, _mm_sub_ps(end, triangle->corners[0])));
		// If the endpoints lie on opposite sides of the plane, test the plane crossing against the triangle.
		if ((_mm_movemask_ps(end_height) ^ _mm_movemask_ps(start_height)) & k_first_lane_sign_mask)
		{
			__m128 fraction = _mm_div_ss(start_height, _mm_sub_ss(start_height, end_height));
			fraction = _mm_shuffle_ps(fraction, fraction, k_shuffle_splat_x);
			__m128 crossing = physlib_convex_segment_lerp(start, end, fraction);
			if (physlib_convex_test_triangle_edges(&crossing, (s_physlib_oriented_triangle *)triangle, 0) == k_triangle_all_edges_mask)
			{
				return _segment_triangle_result_crossing;
			}
		}
		else
		{
			// Both endpoints lie on the same side: place the nearer one first and drop the other if the nearer projects inside.
			float start_signed_height;
			_mm_store_ss(&start_signed_height, start_height);
			float end_signed_height;
			_mm_store_ss(&end_signed_height, end_height);
			if (fabs(start_signed_height) > fabs(end_signed_height))
			{
				physlib_convex_swap_vectors(segment->ends[0], segment->ends[1]);
				physlib_convex_swap_vectors(segment->sources[0], segment->sources[1]);
			}
			if (physlib_convex_test_triangle_edges(&segment->ends[0], (s_physlib_oriented_triangle *)triangle, 1) == k_triangle_all_edges_mask)
			{
				(*endpoint_count)--;
				return _segment_triangle_result_dropped_endpoint;
			}
		}

		// Keep the nearer of the two edges that meet at corner 2. On a tie keep corners 1 and 2.
		int dropped;
		{
			__m128 direction = _mm_sub_ps(segment->ends[1], segment->ends[0]);
			s_physlib_segment_closest_points to_second;
			physlib_segments_find_closest_points(&segment->ends[0], &direction, &triangle->corners[2], &second_edge, &to_second);
			s_physlib_segment_closest_points to_first;
			physlib_segments_find_closest_points(&segment->ends[0], &direction, &triangle->corners[2], &first_edge, &to_first);
			dropped = to_second.distance_squared > to_first.distance_squared ? 1 : 0;
		}
		triangle->corners[dropped] = triangle->corners[2];
		triangle->sources[dropped] = triangle->sources[2];
		(*triangle_corner_count)--;
		return _segment_triangle_result_dropped_corner;
	}
	// Reuse the saved normal. Copy the first endpoint's edge tests before the next test overwrites
	// edge_dots so both endpoints can guide the choice of corner to drop.
	__m128 const old_dots = edge_dots;
	__m128 const corner = triangle->corners[0];
	__m128 const end = segment->ends[1];
	__m128 const end_height = physlib_segment_triangle_sum_xyz(_mm_mul_ps(normal, _mm_sub_ps(end, corner)));
	__m128 const start = segment->ends[0];
	__m128 const start_height = physlib_segment_triangle_sum_xyz(_mm_mul_ps(normal, _mm_sub_ps(start, corner)));
	// If the endpoints straddle the plane, test whether the crossing lies inside the triangle.
	if (_mm_movemask_ps(_mm_mul_ss(start_height, end_height)) & k_first_lane_sign_mask)
	{
		__m128 fraction = _mm_div_ss(start_height, _mm_sub_ss(start_height, end_height));
		fraction = _mm_shuffle_ps(fraction, fraction, k_shuffle_splat_x);
		__m128 crossing = physlib_convex_segment_lerp(start, end, fraction);
		if (physlib_convex_test_triangle_edges(&crossing, (s_physlib_oriented_triangle *)triangle, 0) == k_triangle_all_edges_mask)
		{
			return _segment_triangle_result_crossing;
		}
	}
	// If the second endpoint projects inside the triangle, keep only it and skip expanding its shape this iteration.
	int const inside = physlib_convex_test_triangle_edges(&segment->ends[1], (s_physlib_oriented_triangle *)triangle,
		0);
	if (inside == k_triangle_all_edges_mask)
	{
		(*endpoint_count)--;
		segment->ends[0] = segment->ends[1];
		segment->sources[0] = segment->sources[1];
		restricted_side = segment_side;
		return _segment_triangle_result_dropped_endpoint;
	}
	float const *old_dot = old_dots.m128_f32;
	// Drop the corner opposite the first edge crossed, or corner 0 if the endpoint is outside all three.
	// With two outside edges, compare the crossing fractions by cross multiplication, using the edge dots at
	// both endpoints.
	if (inside == (k_triangle_edge_opposite_1_flag | k_triangle_edge_opposite_2_flag))
	{
		goto drop_first;
	}
	if (inside == (k_triangle_edge_opposite_0_flag | k_triangle_edge_opposite_2_flag))
	{
		goto drop_second;
	}
	if (inside == (k_triangle_edge_opposite_0_flag | k_triangle_edge_opposite_1_flag))
	{
		goto drop_third;
	}
	if (inside == k_triangle_edge_opposite_0_flag)
	{
		if (((unrounded_real)edge_dot[1] - old_dot[1]) * old_dot[2] > ((unrounded_real)edge_dot[2] - old_dot[2]) * old_dot[1])
		{
			goto drop_third;
		}
		goto drop_second;
	}
	if (inside == k_triangle_edge_opposite_1_flag)
	{
		if (((unrounded_real)edge_dot[2] - old_dot[2]) * old_dot[0] > ((unrounded_real)edge_dot[0] - old_dot[0]) * old_dot[2])
		{
			goto drop_first;
		}
		goto drop_third;
	}
	if (inside == k_triangle_edge_opposite_2_flag)
	{
		if (((unrounded_real)edge_dot[0] - old_dot[0]) * old_dot[1] > ((unrounded_real)edge_dot[1] - old_dot[1]) * old_dot[0])
		{
			goto drop_second;
		}
	}
drop_first:
	(*triangle_corner_count)--;
	triangle->corners[0] = triangle->corners[2];
	triangle->sources[0] = triangle->sources[2];
	return _segment_triangle_result_dropped_corner;
drop_second:
	(*triangle_corner_count)--;
	triangle->corners[1] = triangle->corners[2];
	triangle->sources[1] = triangle->sources[2];
	return _segment_triangle_result_dropped_corner;
drop_third:
	(*triangle_corner_count)--;
	return _segment_triangle_result_dropped_corner;
}
