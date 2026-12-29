/* One step of the search for the closest points of two convex shapes, and the vector functions that it and
   its caller use. The closest points can lie on vertices, edges or faces. The search keeps a feature
   of each shape. A feature is a point, an edge, a triangle or a tetrahedron made of the shape's vertices.
   Start at search_reduce_features at the end of this file. It discards vertices until the features give
   a separating direction or show an overlap. Its caller in physlib_convex_feature_search.cpp looks for
   a farther vertex on the first shape along that direction and on the second in the opposite direction.
   It repeats the reduction when it adds a vertex. That file also supplies the shuffle masks,
   search_corner and the triangle corner cycle. Its restricted_side values name the shape that cannot add a vertex next. */

#ifndef CONVEX_SEARCH_INTERNAL_H
#define CONVEX_SEARCH_INTERNAL_H

#include "physlib_convex_pair.h"
#include "physlib_segment_closest_points.h"
#include "physlib_convex_feature_reduction.h"
#include <math.h>
#include <string.h>

#define k_float_sign_mask 0x80000000
#define k_search_count_shift 3

enum
{
	k_search_vector_lanes = 4,
	k_search_dot_lane_mask = 1, /* search_sum puts the dot product in the first of four vector components. */
	k_triangle_all_edges_mask = k_triangle_edge_mask_count - 1
};

/* The vertex counts of the two features, packed into one number for the switch in search_reduce_features.
   The low three bits hold the second shape's count, the bits above them the first shape's. */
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

extern __m128 g_physlib_zero_vector;

/* Returns the corner opposite a face that separates the point from the tetrahedron, or -1 if none qualifies.
   Only faces containing the newest vertex compete. orientation is 1 for a tetrahedron on the first shape
   and -1 for one on the second. The definition precedes this header in physlib_convex_feature_search.cpp. */
int __cdecl physlib_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation);

/* Adds x, y and z and puts the sum in the first component (lane). */
inline __m128 search_sum(__m128 vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

/* Returns the dot product of the first three components. */
inline float search_dot(__m128 first, __m128 second)
{
	float result;
	_mm_store_ss(&result, search_sum(_mm_mul_ps(first, second)));
	return result;
}

/* Returns the sign bit of the dot product, including for negative zero. */
inline int search_negative_dot(__m128 first, __m128 second)
{
	return _mm_movemask_ps(search_sum(_mm_mul_ps(first, second))) & k_search_dot_lane_mask;
}

/* Returns the three-dimensional cross product. */
inline __m128 search_cross(__m128 first, __m128 second)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_yzx), _mm_shuffle_ps(second, second, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_zxy), _mm_shuffle_ps(second, second, k_shuffle_yzx)));
}

/* Returns a mask with only the sign bit set in each of the four components. */
inline __m128 search_sign_mask()
{
	static __declspec(align(16)) const unsigned long sign_bits[k_search_vector_lanes] =
	{
		k_float_sign_mask, k_float_sign_mask, k_float_sign_mask, k_float_sign_mask
	};
	__m128 mask;
	memcpy(&mask, sign_bits, sizeof(mask));
	return mask;
}

/* Returns a mask that clears the sign of each component. */
inline __m128 search_magnitude_mask()
{
	static __declspec(align(16)) const unsigned long magnitude_bits[k_search_vector_lanes] =
	{
		k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask
	};
	__m128 mask;
	memcpy(&mask, magnitude_bits, sizeof(mask));
	return mask;
}

/* Returns the vector with the sign of each component reversed. */
inline __m128 search_negate(__m128 vector)
{
	return _mm_xor_ps(vector, search_sign_mask());
}

/* Transforms a point from the second shape into the first shape's frame. */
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
		__m128 const leading_xy = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
		__m128 const leading_zw = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
		__m128 const last_xy = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
		__m128 const last_zw = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
		c0 = _mm_shuffle_ps(leading_xy, last_xy, k_pair_shuffle_even_lanes);
		c1 = _mm_shuffle_ps(leading_xy, last_xy, k_pair_shuffle_odd_lanes);
		c2 = _mm_shuffle_ps(leading_zw, last_zw, k_pair_shuffle_even_lanes);
	}
	__m128 const b0 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_x);
	__m128 const b1 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_y);
	__m128 const b2 = _mm_shuffle_ps(direction, direction, k_shuffle_splat_z);
	__m128 const r0 = _mm_mul_ps(c0, b0);
	__m128 const r1 = _mm_mul_ps(c1, b1);
	__m128 const r2 = _mm_mul_ps(c2, b2);
	return search_negate(_mm_add_ps(_mm_add_ps(r0, r1), r2));
}

/* Transforms a point from the second shape into the first shape's frame, like search_transform, but takes the
   point by pointer. */
inline __m128 search_transform_by_pointer(c_query_transform const *transform, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
	__m128 const y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
	__m128 const z = _mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z));
	return _mm_add_ps(_mm_add_ps(x, y), _mm_add_ps(z, transform->position));
}

/* Writes the second shape's vertices in the first shape's frame, in source order. */
__forceinline void search_transform_points(c_query_transform const *transform, __m128 *target, __m128 const *source,
	int count)
{
	for (int i = count - 1; i >= 0; --i)
	{
		*target = search_transform_by_pointer(transform, source);
		++source;
		++target;
	}
}

/* Reduces the two features and returns 0 for a separating direction or 1 for overlap or an
   unhandled pair. On return 0, normal points from the first shape toward the second and need
   not have unit length. Each case is eight times the first vertex count plus the second vertex
   count. The nesting and references match the original's code. */
__forceinline int search_reduce_features(s_physlib_convex_search_features &features)
{
	// The reducer views the same vertex arrays as segments or triangles according to their counts.
	c_physlib_convex_feature_reducer *helper = (c_physlib_convex_feature_reducer *)&features;
	for (;;)
	{
		switch ((features.first_vertex_count << k_search_count_shift) | features.second_vertex_count)
		{
		{
		/* Test whether the edge crosses the triangle. If the second shape was an edge after the last
		   reduction, compute the triangle plane again. Otherwise reuse the saved normal and the first
		   endpoint's edge tests. The last argument is 1 for an edge on the first shape and -1 for
		   an edge on the second. Dropping a triangle corner leaves two edges. Both orders continue
		   at the edge pair below. */
		case _search_edge_triangle:
			switch (helper->physlib_convex_reduce_segment_triangle(
				(s_physlib_search_segment *)features.a, (s_physlib_triangle_with_sources *)features.b,
				&features.first_vertex_count, &features.second_vertex_count,
				s_physlib_recompute_plane_flag(features.previous_b == (int)k_segment_endpoint_count), _restricted_side_first))
			{
			case _segment_triangle_result_crossing: return 1;
			case _segment_triangle_result_dropped_corner: break;
			default: goto separated;
			}
			/* The reversed pair enters this block through its case label. */
			if (0)
			{
		case _search_triangle_edge:
				switch (helper->physlib_convex_reduce_segment_triangle(
					(s_physlib_search_segment *)features.b,
					(s_physlib_triangle_with_sources *)features.a,
					&features.second_vertex_count, &features.first_vertex_count,
					s_physlib_recompute_plane_flag(features.previous_b == (int)k_segment_endpoint_count), _restricted_side_second))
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
			int flags = physlib_segments_find_closest_points(&features.a[0], &da,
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
		/* Reduce the second shape against a single point. A tetrahedron can shrink to a face,
		   a triangle to an edge or a corner, and an edge to an endpoint. Fall through to test
		   the smaller feature, or restart the switch after choosing between a corner and its edges.
		   Stop when a feature supplies a separating direction or no tetrahedron face qualifies
		   for separation. The face test rejects even a positive score below its cutoff.
		   The last vertex replaces a discarded one in both b and source_b. The latter holds the
		   same vertices in the second shape's own frame. */
		case _search_point_tetrahedron:
		{
			int index = physlib_tetrahedron_select_separating_face(features.a, features.b, -1.0f);
			if (index < 0)
				return 1;
			--features.second_vertex_count;
			features.b[index] = features.b[k_tetrahedron_apex_index];
			features.source_b[index] = features.source_b[k_tetrahedron_apex_index];
		}
		case _search_point_triangle:
		{
			/* Test which edges enclose the projected point. Both 1 here and -1 in the reversed
			   case ask the test to save the normal. If the point lies inside all three edges,
			   the test orients the normal from a toward b.
			   With one bit set, search_corner gives the common corner of the two outside edges.
			   With two bits set, add k_triangle_edge_mask_count to the negative entry to get
			   the corner opposite the outside edge. With no bits set, drop corner 1. */
			int inside = helper->physlib_convex_test_triangle_edges(
				features.a, (s_physlib_oriented_triangle *)features.b, 1);
			if (inside == k_triangle_all_edges_mask)
				break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_physlib_triangle_corner_cycle[index];
				int next = g_physlib_triangle_corner_cycle[index + 2];
				__m128 delta = _mm_sub_ps(features.a[0], features.b[index]);
				__m128 before = _mm_sub_ps(features.b[previous], features.b[index]);
				__m128 after = _mm_sub_ps(features.b[next], features.b[index]);
				// A set sign bit on the dot product puts the point behind the corner along that edge.
				// Negative zero counts as behind.
				int const behind = search_negative_dot(delta, before);
				features.second_vertex_count = 2;
				if (behind)
				{
					// The previous corner goes, and the last vertex takes its slot. If the point is behind along
					// both edges, the next corner goes too and only this corner is left. If the next corner was
					// the last vertex, it now sits in the slot of the previous one.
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
			if (index > (int)k_physlib_triangle_corner_count)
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
			int end_sign = _mm_movemask_ps(end_dot) & k_search_dot_lane_mask;
			// Opposite signs put the point's projection between the endpoints.
			// Otherwise the nearer endpoint stays.
			if (end_sign != (_mm_movemask_ps(start_dot) & k_search_dot_lane_mask))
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
		/* Reduce the first shape against a point on the second shape. Reverse the tetrahedron's
		   orientation sign and the order of the final cross product in the edge test. The triangle
		   test still orients its normal from the first shape toward the second.
		   If two edges face the point, test the edge to the previous corner first. Test the other
		   edge only if the point lies behind the common corner along the first edge. Repeat the
		   reduction with the surviving vertices. If only one edge faces the point, drop its opposite
		   corner and continue into the edge test below. */
		case _search_tetrahedron_point:
		{
			int index = physlib_tetrahedron_select_separating_face(features.b, features.a, 1.0f);
			if (index < 0)
				return 1;
			--features.first_vertex_count;
			features.a[index] = features.a[k_tetrahedron_apex_index];
		}
		case _search_triangle_point:
		{
			// Use the same edge mask and corner table as in the point against triangle case.
			// Both 1 and -1 enable orientation. For an inside point the sign bit of the normal's
			// dot product with b[0] - a[0] decides whether the normal flips.
			// After the triangle shrinks to an edge, opposite signs at the endpoints keep
			// the edge. Equal signs leave the nearer endpoint for the point against point test.
			int inside = helper->physlib_convex_test_triangle_edges(
				features.b, (s_physlib_oriented_triangle *)features.a, -1);
			if (inside == k_triangle_all_edges_mask)
				break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_physlib_triangle_corner_cycle[index];
				int next = g_physlib_triangle_corner_cycle[index + 2];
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
			if (index > (int)k_physlib_triangle_corner_count)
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
			int end_sign = _mm_movemask_ps(end_dot) & k_search_dot_lane_mask;
			if (end_sign != (_mm_movemask_ps(start_dot) & k_search_dot_lane_mask))
			{
				__m128 across = search_cross(end, start);
				features.normal = search_cross(direction, across);
				break;
			}
			if (end_sign)
			{
				features.a[0] = features.a[1];
				// The search fills a directly and can copy an uninitialized source slot here, as in the original.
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
