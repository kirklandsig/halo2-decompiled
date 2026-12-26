// @flags /O2 /GL-
// The convex search tests which triangle edges enclose a projected point. For a segment
// and a triangle, it either finds a crossing or discards one endpoint or corner.

#include <math.h>
#include <xmmintrin.h>
#include "havok_plane_priority.h"
#include "havok_segment_closest_points.h"

enum
{
	k_segment_endpoint_count = 2,
	k_triangle_corner_count = 3
};

enum e_segment_triangle_result
{
	_segment_triangle_result_dropped_endpoint = 0,
	_segment_triangle_result_crossing = 1,
	_segment_triangle_result_dropped_corner = 2
};

// Bits of the edge inside-mask, one per edge opposite corners 0, 1 and 2.
#define k_triangle_edge_opposite_0_flag 1
#define k_triangle_edge_opposite_1_flag 2
#define k_triangle_edge_opposite_2_flag 4
#define k_triangle_all_edges_mask 7

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};
static __declspec(align(16)) const float g_havok_vector_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// The offset runs from the closest point on the second segment to the closest point on the first.
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

inline __m128 havok_convex_triangle_cross3(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

inline void havok_convex_swap_vectors(__m128 &first, __m128 &second)
{
	__m128 saved = first;
	first = second;
	second = saved;
}

inline void havok_triangle_swap_edge_dots(float &first, float &second)
{
	float saved = first;
	first = second;
	second = saved;
}

struct s_havok_oriented_triangle
{
	__m128 vertices[k_triangle_corner_count];
	__m128 field_30;
	__m128 first_source;
	__m128 second_source;
};

// Each endpoint keeps its source so the search can swap or discard them together.
struct s_havok_search_segment
{
	__m128 ends[k_segment_endpoint_count];
	char unknown20[0x40 - 0x20];
	__m128 sources[k_segment_endpoint_count];
};

// The source points follow their corners when the triangle changes orientation.
struct s_havok_triangle_with_sources
{
	__m128 corners[k_triangle_corner_count];
	__m128 field_30;
	__m128 sources[k_triangle_corner_count];
};

inline __m128 havok_segment_triangle_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v));
}

inline __m128 havok_convex_segment_lerp(__m128 const &from, __m128 const &to, __m128 const &fraction)
{
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_vector_ones, fraction), from), _mm_mul_ps(fraction, to));
}

class c_havok_convex_feature_reducer
{
public:
	char unknown0[0x10];
	long restricted_side;
	char unknown14[0x20 - 0x14];
	__m128 first_vertex_a;
	char unknown30[0xa0 - 0x30];
	__m128 first_vertex_b;
	char unknownb0[0x120 - 0xb0];
	__m128 normal;
	char unknown130[0x160 - 0x130];
	union
	{
		__m128 edge_dots;
		float edge_dot[4];
	};

	int havok_convex_test_triangle_edges(__m128 const *point, s_havok_oriented_triangle *triangle, int orient);
	int havok_convex_reduce_segment_triangle(s_havok_search_segment *segment, s_havok_triangle_with_sources *triangle, int *endpoint_count, int *triangle_corner_count, s_havok_triangle_plane_priority own_plane, long segment_side);
};

// Bits 0, 1 and 2 test the edges opposite corners 0, 1 and 2. A mask of 7 means the point projects
// inside the triangle. If requested, save the normal and reverse an enclosing triangle whose normal
// points against the vector from first_vertex_a to first_vertex_b.
// @retail 0x303360
int c_havok_convex_feature_reducer::havok_convex_test_triangle_edges(__m128 const *point, s_havok_oriented_triangle *triangle, int orient)
{
	__m128 corner_0 = triangle->vertices[0];
	__m128 corner_1 = triangle->vertices[1];
	__m128 corner_2 = triangle->vertices[2];
	__m128 edge_12 = _mm_sub_ps(corner_2, corner_1);
	__m128 edge_20 = _mm_sub_ps(corner_0, corner_2);
	__m128 edge_01 = _mm_sub_ps(corner_1, corner_0);
	__m128 face_normal = havok_convex_triangle_cross3(edge_12, edge_20);
	__m128 query_point = *point;
	__m128 across_edge_12 = havok_convex_triangle_cross3(_mm_sub_ps(query_point, corner_1), edge_12);
	__m128 across_edge_20 = havok_convex_triangle_cross3(_mm_sub_ps(query_point, triangle->vertices[2]), edge_20);
	__m128 across_edge_01 = havok_convex_triangle_cross3(_mm_sub_ps(query_point, triangle->vertices[0]), edge_01);

	// Each lane pairs an edge cross product with the triangle normal for a sign test.
	__m128 low = _mm_shuffle_ps(across_edge_12, across_edge_20, 0x44);
	__m128 last_low = _mm_shuffle_ps(across_edge_01, across_edge_01, 0x44);
	__m128 zs = _mm_shuffle_ps(_mm_shuffle_ps(across_edge_12, across_edge_20, 0xee),
		_mm_shuffle_ps(across_edge_01, across_edge_01, 0xee), 0x88);
	__m128 ys = _mm_shuffle_ps(low, last_low, 0xdd);
	__m128 xs = _mm_shuffle_ps(low, last_low, 0x88);
	__m128 dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(xs, _mm_shuffle_ps(face_normal, face_normal, 0x00)),
		_mm_mul_ps(ys, _mm_shuffle_ps(face_normal, face_normal, 0x55))),
		_mm_mul_ps(zs, _mm_shuffle_ps(face_normal, face_normal, 0xaa)));

	int inside_mask = _mm_movemask_ps(dots) & k_triangle_all_edges_mask;
	edge_dots = dots;
	if (orient)
	{
		normal = face_normal;
		if (inside_mask == k_triangle_all_edges_mask)
		{
			__m128 normal_dot_terms = _mm_mul_ps(face_normal, _mm_sub_ps(first_vertex_b, first_vertex_a));
			__m128 alignment_dot = _mm_add_ss(_mm_shuffle_ps(normal_dot_terms, normal_dot_terms, 0xaa),
				_mm_add_ss(_mm_shuffle_ps(normal_dot_terms, normal_dot_terms, 0x55), normal_dot_terms));
			if (_mm_movemask_ps(alignment_dot) & 1)
			{
				normal = _mm_xor_ps(face_normal, *(__m128 const *)g_havok_vector_sign_mask);
				havok_convex_swap_vectors(triangle->vertices[0], triangle->vertices[1]);
				havok_convex_swap_vectors(triangle->first_source, triangle->second_source);
				havok_triangle_swap_edge_dots(edge_dot[0], edge_dot[1]);
			}
		}
	}
	return inside_mask;
}

// The two tests stay together in this order to match the original code.
// Return 1 if the segment crosses the triangle interior. Otherwise drop a segment endpoint
// and return 0, or drop a triangle corner and return 2.
// @retail 0x3037a0
int c_havok_convex_feature_reducer::havok_convex_reduce_segment_triangle(s_havok_search_segment *segment, s_havok_triangle_with_sources *triangle, int *endpoint_count, int *triangle_corner_count, s_havok_triangle_plane_priority own_plane, long segment_side)
{
	// If the second shape was an edge at the last reduction, compute the triangle plane afresh.
	// Otherwise the first endpoint already has a normal and edge tests from the preceding reduction.
	if (own_plane.value)
	{
		// Build the triangle plane normal and signed heights of both segment endpoints.
		__m128 const second_edge = _mm_sub_ps(triangle->corners[1], triangle->corners[2]);
		__m128 const first_edge = _mm_sub_ps(triangle->corners[0], triangle->corners[2]);
		__m128 const plane = havok_convex_triangle_cross3(second_edge, first_edge);
		__m128 const start = segment->ends[0];
		__m128 const start_height = havok_segment_triangle_sum_xyz(_mm_mul_ps(plane, _mm_sub_ps(start, triangle->corners[0])));
		__m128 const end = segment->ends[1];
		__m128 const end_height = havok_segment_triangle_sum_xyz(_mm_mul_ps(plane, _mm_sub_ps(end, triangle->corners[0])));
		// If the endpoints lie on opposite sides of the plane, test the plane crossing against the triangle.
		if ((_mm_movemask_ps(end_height) ^ _mm_movemask_ps(start_height)) & 1)
		{
			__m128 fraction = _mm_div_ss(start_height, _mm_sub_ss(start_height, end_height));
			fraction = _mm_shuffle_ps(fraction, fraction, 0);
			__m128 crossing = havok_convex_segment_lerp(start, end, fraction);
			if (havok_convex_test_triangle_edges(&crossing, (s_havok_oriented_triangle *)triangle, 0) == k_triangle_all_edges_mask)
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
				havok_convex_swap_vectors(segment->ends[0], segment->ends[1]);
				havok_convex_swap_vectors(segment->sources[0], segment->sources[1]);
			}
			if (havok_convex_test_triangle_edges(&segment->ends[0], (s_havok_oriented_triangle *)triangle, 1) == k_triangle_all_edges_mask)
			{
				(*endpoint_count)--;
				return _segment_triangle_result_dropped_endpoint;
			}
		}

		// Keep the nearer of the two edges that meet at corner 2. On a tie keep corners 1 and 2.
		int dropped;
		{
			__m128 direction = _mm_sub_ps(segment->ends[1], segment->ends[0]);
			s_havok_segment_closest_points to_second;
			havok_segments_find_closest_points(&segment->ends[0], &direction, &triangle->corners[2], &second_edge, &to_second);
			s_havok_segment_closest_points to_first;
			havok_segments_find_closest_points(&segment->ends[0], &direction, &triangle->corners[2], &first_edge, &to_first);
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
	__m128 const end_height = havok_segment_triangle_sum_xyz(_mm_mul_ps(normal, _mm_sub_ps(end, corner)));
	__m128 const start = segment->ends[0];
	__m128 const start_height = havok_segment_triangle_sum_xyz(_mm_mul_ps(normal, _mm_sub_ps(start, corner)));
	// If the endpoints straddle the plane, test whether the crossing lies inside the triangle.
	if (_mm_movemask_ps(_mm_mul_ss(start_height, end_height)) & 1)
	{
		__m128 fraction = _mm_div_ss(start_height, _mm_sub_ss(start_height, end_height));
		fraction = _mm_shuffle_ps(fraction, fraction, 0);
		__m128 crossing = havok_convex_segment_lerp(start, end, fraction);
		if (havok_convex_test_triangle_edges(&crossing, (s_havok_oriented_triangle *)triangle, 0) == k_triangle_all_edges_mask)
		{
			return _segment_triangle_result_crossing;
		}
	}
	// If the second endpoint projects inside the triangle, keep only it and stop expanding its shape.
	int const inside = havok_convex_test_triangle_edges(&segment->ends[1], (s_havok_oriented_triangle *)triangle, 0);
	if (inside == k_triangle_all_edges_mask)
	{
		(*endpoint_count)--;
		segment->ends[0] = segment->ends[1];
		segment->sources[0] = segment->sources[1];
		restricted_side = segment_side;
		return _segment_triangle_result_dropped_endpoint;
	}
	float const *old_dot = old_dots.m128_f32;
#ifdef GAME_BUILD
	// The PC build uses double precision to avoid rounding the products to floats before comparison
	// and match the console's floating-point comparison.
	typedef double kept;
#else
	typedef float kept;
#endif
	// Drop the corner opposite the first edge crossed. With two outside edges, compare the
	// crossing fractions by cross multiplication using the edge dots at both endpoints.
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
		if (((kept)edge_dot[1] - old_dot[1]) * old_dot[2] > ((kept)edge_dot[2] - old_dot[2]) * old_dot[1])
		{
			goto drop_third;
		}
		goto drop_second;
	}
	if (inside == k_triangle_edge_opposite_1_flag)
	{
		if (((kept)edge_dot[2] - old_dot[2]) * old_dot[0] > ((kept)edge_dot[0] - old_dot[0]) * old_dot[2])
		{
			goto drop_first;
		}
		goto drop_third;
	}
	if (inside == k_triangle_edge_opposite_2_flag)
	{
		if (((kept)edge_dot[0] - old_dot[0]) * old_dot[1] > ((kept)edge_dot[1] - old_dot[1]) * old_dot[0])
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
