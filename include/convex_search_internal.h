/* The closest points of two convex shapes can lie on vertices, edges or faces. Each search step
   discards vertices until the remaining features separate the shapes or show that they overlap.
   havok_convex_feature_search.cpp supplies the shuffle masks, vertex limits and triangle corner cycle. */

#ifndef CONVEX_SEARCH_INTERNAL_H
#define CONVEX_SEARCH_INTERNAL_H

#include "havok_convex_pair.h"
#include "havok_segment_closest_points.h"
#include "havok_plane_priority.h"
#include <math.h>
#include <string.h>

#define k_float_sign_mask 0x80000000
#define k_search_count_shift 3

enum
{
	k_search_vector_lanes = 4,
	k_triangle_edge_mask_count = 8,
	k_triangle_all_edges_mask = k_triangle_edge_mask_count - 1,
	k_first_segment_end_flag = 1,
	k_first_segment_start_flag = 2,
	k_second_segment_end_flag = 4,
	k_second_segment_start_flag = 8
};

/* The low three bits hold the second shape's vertex count. */
enum e_search_feature_pair
{
	_search_point_point = (1 << k_search_count_shift) | 1,
	_search_point_edge = (1 << k_search_count_shift) | 2,
	_search_point_triangle = (1 << k_search_count_shift) | 3,
	_search_point_tetrahedron = (1 << k_search_count_shift) | 4,
	_search_edge_point = (2 << k_search_count_shift) | 1,
	_search_edge_edge = (2 << k_search_count_shift) | 2,
	_search_edge_triangle = (2 << k_search_count_shift) | 3,
	_search_triangle_point = (3 << k_search_count_shift) | 1,
	_search_triangle_edge = (3 << k_search_count_shift) | 2,
	_search_tetrahedron_point = (4 << k_search_count_shift) | 1
};

enum e_segment_triangle_result
{
	_segment_triangle_result_dropped_endpoint = 0,
	_segment_triangle_result_crossing = 1,
	_segment_triangle_result_dropped_corner = 2
};

struct s_havok_oriented_triangle;
struct s_havok_search_segment;
struct s_havok_triangle_with_sources;

/* The reducer operates on the search workspace below. */
class c_havok_convex_feature_reducer
{
public:
	/* Bit i is set if the point projects inside the edge opposite corner i. A nonzero orient saves
	   the face normal. If all three bits are set, it also reverses the triangle when necessary
	   to point the normal from the first shape toward the second. */
	int havok_convex_test_triangle_edges(__m128 const *point, s_havok_oriented_triangle *triangle, int orient);

	/* Returns e_segment_triangle_result. Dropping an endpoint or corner decrements its count.
	   A crossing leaves both counts alone. own_plane requests a fresh plane test, otherwise the
	   saved normal and edge tests are reused. segment_side is 1 for the first shape's edge, -1 for the second. */
	int havok_convex_reduce_segment_triangle(s_havok_search_segment *segment,
		s_havok_triangle_with_sources *triangle, int *endpoint_count, int *triangle_corner_count,
		s_havok_triangle_plane_priority own_plane, long segment_side);

	/* Keeps a vertex and the opposite face when possible, otherwise the closest two edges. */
	void havok_convex_reduce_feature_pair();
};

/* The segment test writes the point on the first edge and the offset from the second point to it. */
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

/* The caller keeps this workspace in c_havok_convex_feature_search. Both features are compared
   in the first shape's space. Moving a vertex of b also moves its original in source_b. */
struct s_havok_convex_search_features
{
	int first_vertex_count;
	int second_vertex_count;
	int previous_b; /* second count after the previous reduction */
	bool skip_penetration; /* report overlap without searching for penetration depth */
	char unknown_d[3];
	long restricted_side; /* 1 stops additions to the first feature, -1 to the second, 0 allows both */
	char unknown_14[12];
	__m128 a[k_feature_pair_max_vertex_count];
	__m128 source_a[k_feature_pair_max_vertex_count];
	__m128 b[k_feature_pair_max_vertex_count];
	__m128 source_b[k_feature_pair_max_vertex_count];
	__m128 normal; /* separating direction before normalization */
	s_havok_segment_closest_points closest;
	__m128 edge_dots; /* triangle edge tests */
};

extern __m128 g_havok_zero_vector;

static __declspec(align(16)) const unsigned long search_sign[k_search_vector_lanes] =
{
	k_float_sign_mask, k_float_sign_mask, k_float_sign_mask, k_float_sign_mask
};
static __declspec(align(16)) const unsigned long search_magnitude[k_search_vector_lanes] =
{
	k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask
};

/* Index by the triangle inside mask. A nonnegative entry selects a corner to test against both
   adjacent edges. Adding eight to a negative entry gives the corner to drop, with 1 as the fallback.
   The all-inside mask keeps the triangle without consulting this table. */
static const signed char search_corner[k_triangle_edge_mask_count] = { -1, 0, 1, -6, 2, -7, -8, -1 };

/* Tests faces containing the newest vertex. orientation is 1 for a tetrahedron on the first shape,
   -1 on the second. Returns the corner opposite the selected face or -1 if none qualifies.
   The definition precedes this header in havok_convex_feature_search.cpp. */
int __cdecl havok_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation);

/* The first lane holds the sum of x, y and z. */
inline __m128 search_sum(__m128 vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

inline float search_dot(__m128 first, __m128 second)
{
	float result;
	_mm_store_ss(&result, search_sum(_mm_mul_ps(first, second)));
	return result;
}

/* Returns the sign bit of the dot product, including for negative zero. */
inline int search_negative_dot(__m128 first, __m128 second)
{
	return _mm_movemask_ps(search_sum(_mm_mul_ps(first, second))) & 1;
}

inline __m128 search_cross(__m128 first, __m128 second)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_yzx), _mm_shuffle_ps(second, second, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_zxy), _mm_shuffle_ps(second, second, k_shuffle_yzx)));
}

inline __m128 search_sign_mask()
{
	__m128 mask;
	memcpy(&mask, search_sign, sizeof(mask));
	return mask;
}

inline __m128 search_magnitude_mask()
{
	__m128 mask;
	memcpy(&mask, search_magnitude, sizeof(mask));
	return mask;
}

inline __m128 search_negate(__m128 vector)
{
	return _mm_xor_ps(vector, search_sign_mask());
}

inline __m128 search_transform(c_query_transform const *transform, __m128 const &point)
{
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(transform->axes[0], _mm_shuffle_ps(point, point, k_shuffle_splat_x)),
		_mm_mul_ps(transform->axes[1], _mm_shuffle_ps(point, point, k_shuffle_splat_y))),
		_mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(point, point, k_shuffle_splat_z)),
			transform->position));
}

/* Rotates the opposite direction into the second shape's local space. */
__forceinline __m128 search_inverse_direction(c_query_transform const *transform, __m128 const &direction)
{
	__m128 c0 = transform->axes[0];
	__m128 c1 = transform->axes[1];
	__m128 c2 = transform->axes[2];
	{
		__m128 const leading_xy = _mm_shuffle_ps(c0, c1, k_shuffle_xy_pair);
		__m128 const leading_zw = _mm_shuffle_ps(c0, c1, k_shuffle_zw_pair);
		__m128 const last_xy = _mm_shuffle_ps(c2, c2, k_shuffle_xy_pair);
		__m128 const last_zw = _mm_shuffle_ps(c2, c2, k_shuffle_zw_pair);
		c0 = _mm_shuffle_ps(leading_xy, last_xy, k_shuffle_even_lanes);
		c1 = _mm_shuffle_ps(leading_xy, last_xy, k_shuffle_odd_lanes);
		c2 = _mm_shuffle_ps(leading_zw, last_zw, k_shuffle_even_lanes);
	}
	__m128 const b0 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_x);
	__m128 const b1 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_y);
	__m128 const b2 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_z);
	__m128 const r0 = _mm_mul_ps(c0, b0);
	__m128 const r1 = _mm_mul_ps(c1, b1);
	__m128 const r2 = _mm_mul_ps(c2, b2);
	return search_negate(_mm_add_ps(_mm_add_ps(r0, r1), r2));
}

/* Uses the same sums as search_transform but takes the point by pointer. */
inline __m128 search_transform_ordered(c_query_transform const *transform, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
	__m128 const y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
	__m128 const z = _mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z));
	return _mm_add_ps(_mm_add_ps(x, y), _mm_add_ps(z, transform->position));
}

__forceinline void search_transform_points(c_query_transform const *transform, __m128 *target, __m128 const *source,
	int count)
{
	for (int i = count - 1; i >= 0; --i)
	{
		*target = search_transform_ordered(transform, source);
		++source;
		++target;
	}
}

/* Reduces the features until normal gives a separating direction (return 0). Overlap and unhandled
   pairs return 1. Each case is eight times the first vertex count plus the second vertex count.
   The nesting and references match the original's code. */
__forceinline int search_reduce_features(s_havok_convex_search_features &features)
{
	c_havok_convex_feature_reducer *helper = (c_havok_convex_feature_reducer *)&features;
	for (;;)
	{
		switch ((features.first_vertex_count << k_search_count_shift) | features.second_vertex_count)
		{
		{
		/* Dropping a triangle corner leaves two edges. Both orders continue at the edge pair below. */
		case _search_edge_triangle:
			switch (helper->havok_convex_reduce_segment_triangle(
				(s_havok_search_segment *)features.a, (s_havok_triangle_with_sources *)features.b,
				&features.first_vertex_count, &features.second_vertex_count,
				s_havok_triangle_plane_priority(features.previous_b == 2), 1))
			{
			case _segment_triangle_result_crossing: return 1;
			case _segment_triangle_result_dropped_corner: break;
			default: goto separated;
			}
			/* The reversed pair enters this block through its case label. */
			if (0)
			{
		case _search_triangle_edge:
				switch (helper->havok_convex_reduce_segment_triangle(
					(s_havok_search_segment *)features.b,
					(s_havok_triangle_with_sources *)features.a,
					&features.second_vertex_count, &features.first_vertex_count,
					s_havok_triangle_plane_priority(features.previous_b == 2), -1))
				{
				case _segment_triangle_result_crossing: return 1;
				case _segment_triangle_result_dropped_corner: break;
				default: goto separated;
				}
			}
		}
		case _search_edge_edge:
		{
			__m128 da = _mm_sub_ps(features.a[1], features.a[0]);
			__m128 db = _mm_sub_ps(features.b[1], features.b[0]);
			int flags = havok_segments_find_closest_points(&features.a[0], &da,
				&features.b[0], &db, &features.closest);
			/* A clamped fraction reduces that edge to an endpoint. */
			if (flags)
			{
				if (flags & k_first_segment_end_flag)
				{
					features.a[0] = features.a[1];
					features.first_vertex_count = 1;
				}
				else if (flags & k_first_segment_start_flag)
					features.first_vertex_count = 1;
				if (flags & k_second_segment_end_flag)
				{
					features.b[0] = features.b[1];
					features.source_b[0] = features.source_b[1];
					features.second_vertex_count = 1;
				}
				else if (flags & k_second_segment_start_flag)
					features.second_vertex_count = 1;
				continue;
			}
			features.normal = search_cross(da, db);
			if (!search_negative_dot(features.normal, _mm_sub_ps(features.a[0], features.b[0])))
				features.normal = search_negate(features.normal);
			break;
		}
		/* Reduce the second shape against a single point, one dimension at a time. */
		case _search_point_tetrahedron:
		{
			int index = havok_tetrahedron_select_separating_face(features.a, features.b, -1.0f);
			if (index < 0)
				return 1;
			--features.second_vertex_count;
			features.b[index] = features.b[k_tetrahedron_apex_index];
			features.source_b[index] = features.source_b[k_tetrahedron_apex_index];
		}
		case _search_point_triangle:
		{
			int inside = helper->havok_convex_test_triangle_edges(
				features.a, (s_havok_oriented_triangle *)features.b, 1);
			if (inside == k_triangle_all_edges_mask)
				break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_havok_triangle_corner_cycle[index];
				int next = g_havok_triangle_corner_cycle[index + 2];
				__m128 delta = _mm_sub_ps(features.a[0], features.b[index]);
				__m128 before = _mm_sub_ps(features.b[previous], features.b[index]);
				__m128 after = _mm_sub_ps(features.b[next], features.b[index]);
				int const behind = search_negative_dot(delta, before);
				features.second_vertex_count = 2;
				if (behind)
				{
					features.b[previous] = features.b[2];
					features.source_b[previous] = features.source_b[2];
					if (search_negative_dot(delta, after))
					{
						if (next == features.second_vertex_count)
							next = previous;
						--features.second_vertex_count;
						features.b[next] = features.b[features.second_vertex_count];
						features.source_b[next] =
							features.source_b[features.second_vertex_count];
					}
				}
				else
				{
					features.b[next] = features.b[2];
					features.source_b[next] = features.source_b[2];
				}
				continue;
			}
			index += k_triangle_edge_mask_count;
			if (index > 3)
				index = 1;
			--features.second_vertex_count;
			features.b[index] = features.b[2];
			features.source_b[index] = features.source_b[2];
		}
		case _search_point_edge:
		{
			__m128 direction = _mm_sub_ps(features.b[1], features.b[0]);
			__m128 start = _mm_sub_ps(features.b[0], features.a[0]);
			__m128 end = _mm_sub_ps(features.b[1], features.a[0]);
			__m128 end_dot = search_sum(_mm_mul_ps(end, direction));
			__m128 start_dot = search_sum(_mm_mul_ps(start, direction));
			int end_sign = _mm_movemask_ps(end_dot) & 1;
			if (end_sign != (_mm_movemask_ps(start_dot) & 1))
			{
				__m128 across = search_cross(end, start);
				features.normal = search_cross(across, direction);
				break;
			}
			if (end_sign)
			{
				features.b[0] = features.b[1];
				features.source_b[0] = features.source_b[1];
			}
			--features.second_vertex_count;
			{
				__m128 const &to = features.b[0];
				__m128 const &from = features.a[0];
				features.normal = _mm_sub_ps(to, from);
			}
			break;
		}
		/* Now the point belongs to the second shape. The orientation signs and the cross product
		   order are reversed so the normal still points from the first shape toward the second. */
		case _search_tetrahedron_point:
		{
			int index = havok_tetrahedron_select_separating_face(features.b, features.a, 1.0f);
			if (index < 0)
				return 1;
			--features.first_vertex_count;
			features.a[index] = features.a[k_tetrahedron_apex_index];
		}
		case _search_triangle_point:
		{
			int inside = helper->havok_convex_test_triangle_edges(
				features.b, (s_havok_oriented_triangle *)features.a, -1);
			if (inside == k_triangle_all_edges_mask)
				break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_havok_triangle_corner_cycle[index];
				int next = g_havok_triangle_corner_cycle[index + 2];
				__m128 delta = _mm_sub_ps(features.b[0], features.a[index]);
				__m128 before = _mm_sub_ps(features.a[previous], features.a[index]);
				__m128 after = _mm_sub_ps(features.a[next], features.a[index]);
				int const behind = search_negative_dot(delta, before);
				features.first_vertex_count = 2;
				if (behind)
				{
					features.a[previous] = features.a[2];
					if (search_negative_dot(delta, after))
					{
						if (next == features.first_vertex_count)
							next = previous;
						--features.first_vertex_count;
						features.a[next] = features.a[features.first_vertex_count];
					}
				}
				else
					features.a[next] = features.a[2];
				continue;
			}
			index += k_triangle_edge_mask_count;
			if (index > 3)
				index = 1;
			--features.first_vertex_count;
			features.a[index] = features.a[2];
		}
		case _search_edge_point:
		{
			__m128 direction = _mm_sub_ps(features.a[1], features.a[0]);
			__m128 start = _mm_sub_ps(features.a[0], features.b[0]);
			__m128 end = _mm_sub_ps(features.a[1], features.b[0]);
			__m128 end_dot = search_sum(_mm_mul_ps(end, direction));
			__m128 start_dot = search_sum(_mm_mul_ps(start, direction));
			int end_sign = _mm_movemask_ps(end_dot) & 1;
			if (end_sign != (_mm_movemask_ps(start_dot) & 1))
			{
				__m128 across = search_cross(end, start);
				features.normal = search_cross(direction, across);
				break;
			}
			if (end_sign)
			{
				features.a[0] = features.a[1];
				features.source_a[0] = features.source_a[1];
			}
			--features.first_vertex_count;
		}
		case _search_point_point:
			{
				__m128 const &to = features.b[0];
				features.normal = _mm_sub_ps(to, features.a[0]);
			}
			break;
		default: return 1;
		}
	separated:
		{
			int const &count = features.second_vertex_count;
			features.previous_b = count;
		}
		return 0;
	}
}
#endif
