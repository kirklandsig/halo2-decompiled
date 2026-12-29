// @flags /O2 /GL- /GX
// physlib_convex_query_penetration measures how deep two convex shapes overlap, and where they touch. It leaves out
// the shapes' radii, so a sphere counts as the point at its center. The feature search computes its own distance.
// The pair queries subtract both radii from that distance.
// A support point is the point of a shape that lies farthest along a direction. Each vertex of the search is a support
// point of the first shape minus the second shape's support point in the opposite direction, both in the first
// shape's frame. The shapes overlap if the origin lies inside the hull of all such vertices.
// The simplex is a set of up to four such vertices: a point, segment, triangle or tetrahedron. The caller supplies
// one, and the search starts at its stage. A new first vertex within tolerance of the origin or a new third
// vertex in line with the first two gives a contact. A triangle also gives a contact if both sides are too low.
// A tetrahedron becomes a hull. The search expands the face with the smallest signed plane distance from the
// origin. Expansion stops when a new vertex adds too little height, the hull runs out of room or a step fails.
// The horizon is the loop of edges between the faces replaced and the faces that stay.
// A face is replaced if the new vertex lies far enough above its plane. How far is
// enough can rise from one face test to the next.
// If a step on the hull fails, the search starts again, first with one vertex kept, then with none and the second
// shape moved by a small pseudorandom offset. After the 20th failure it still writes the last face's contact
// but returns 2.

#include <math.h>
#include "physlib_query_transform.h"
#include "physlib_penetration_hull.h"
#include "physlib_shape_penetration_test.h"
#include <float.h>
#include "physlib_referenced_objects.h"
#include "physlib_triangle_coordinates.h"
#include "physlib_shuffle_orders.h"
#include "sphere_box_contact.h" // Float sign, magnitude and coordinate masks.
#include "physlib_shape_type_names.h"

// The low and high arguments of physlib_penetration_generate_retry_offset. They are not the bounds of its result: it
// adds low to a fraction from 0 to 1, then multiplies by high - low. Each component lies from -0.00000002 to 0.0002.
#define k_penetration_retry_low -0.0001f
#define k_penetration_retry_high 0.0001f

#define k_penetration_hull_inline_vertex_capacity 55

enum e_penetration_query_status
{
	_penetration_query_ok = 0,
	_penetration_query_hull_full = 1,
	_penetration_query_failed = 2
};

// Each stage has the number of vertices in the simplex as its value. In grown_stage, none means that the search has
// not added a vertex yet.
enum e_simplex_stage
{
	_simplex_stage_none = -1,
	_simplex_stage_empty = 0,
	_simplex_stage_point = 1,
	_simplex_stage_segment = 2,
	_simplex_stage_triangle = 3,
	_simplex_stage_tetrahedron = 4
};

enum
{
	k_penetration_max_attempts = 20,
	k_penetration_max_projection_walk_steps = 10
};

static __declspec(align(16)) const float g_physlib_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask, k_physlib_float_sign_mask, k_physlib_float_sign_mask
};
static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};
static __declspec(align(16)) const float g_physlib_penetration_height_tolerance[k_physlib_matrix_lane_count] =
{
	k_penetration_tolerance, k_penetration_tolerance, k_penetration_tolerance, k_penetration_tolerance
};

extern __m128 g_physlib_zero_vector;

// This view of c_query_transform stores only the three corner offsets to match the original's code.
struct c_query_transform_view
{
	__m128 axes[k_physlib_triangle_corner_count];
};

// This view of s_physlib_projected_support_point uses vectors without constructors to match the original's code.
struct s_physlib_projected_support_point_view
{
	s_physlib_shape_pair_support support;
	float distance;
};

CHECK_SIZE(s_physlib_projected_support_point_view, sizeof(s_physlib_projected_support_point));
CHECK_OFFSET(s_physlib_projected_support_point_view, distance, 0x30);

// Returns whether the hull can store another vertex. The high bit of the capacity is a flag and does not count.
__forceinline c_physlib_simplex_test_result c_physlib_penetration_hull_storage::has_vertex_room() const
{
	return c_physlib_simplex_test_result(vertex_count < (vertex_capacity_and_flags & k_physlib_array_capacity_mask));
}

// The support points of one shape, one for each vertex of the hull and in the same order. They lead from a face of the
// hull back to the points of the two shapes.
// append does not check for room. The search asks the hull first, which has room for the same 55 vertices.
// The high bit of the capacity marks storage that the destructor must not free, such as the inline points.
struct s_physlib_hull_support_points
{
	__m128 *data;
	int size;
	int capacity_and_flags;
	__m128 embedded[k_penetration_hull_inline_vertex_capacity];

	__forceinline s_physlib_hull_support_points()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag | k_penetration_hull_inline_vertex_capacity;
	}
	__forceinline void append(__m128 const &point)
	{
		__m128 &slot = data[size];
		size++;
		slot = point;
	}
	__forceinline ~s_physlib_hull_support_points()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(__m128), k_physlib_array_block_tag);
		}
	}
};

// Returns the sum of x, y and z in the first lane. Only that lane holds the sum.
__forceinline __m128 physlib_penetration_sum_xyz(__m128 const &vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

// Returns the dot product of x, y and z.
__forceinline float physlib_penetration_dot3(__m128 const &first, __m128 const &second)
{
	float result;
	_mm_store_ss(&result, physlib_penetration_sum_xyz(_mm_mul_ps(first, second)));
	return result;
}

// Returns the vector scaled to unit length. One Newton step refines the estimate of the reciprocal length.
// The fourth lane is scaled too but does not count toward the length.
__forceinline __m128 physlib_penetration_normalize(__m128 const &vector)
{
	__m128 const sum = physlib_penetration_sum_xyz(_mm_mul_ps(vector, vector));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), vector);
}

// Returns the edge that leads from start to end.
__forceinline __m128 physlib_penetration_edge_vector(__m128 const &end, __m128 const &start)
{
	return _mm_sub_ps(end, start);
}

// Copies a point and returns the copy.
__forceinline __m128 &physlib_penetration_copy_point(__m128 &to, __m128 const &from)
{
	to = from;
	return to;
}

// Returns the cross product of x, y and z.
__forceinline __m128 physlib_penetration_cross3(__m128 const &first, __m128 const &second)
{
	__m128 second_yzx = _mm_shuffle_ps(second, second, k_shuffle_yzx);
	__m128 first_zxy = _mm_shuffle_ps(first, first, k_shuffle_zxy);
	__m128 subtrahend = _mm_mul_ps(first_zxy, second_yzx);
	__m128 second_zxy = _mm_shuffle_ps(second, second, k_shuffle_zxy);
	__m128 first_yzx = _mm_shuffle_ps(first, first, k_shuffle_yzx);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), subtrahend);
}

// Returns the sum of three points, each times its weight. For a contact on the hull these are the first shape's support
// points at the corners of the last face. The weights can come from the face before it, see the label found.
__forceinline __m128 physlib_penetration_blend_hull_face(__m128 const *points, float const *weights)
{
	__m128 const weight_0 = _mm_set_ps1(weights[0]);
	__m128 const term_1 = _mm_mul_ps(_mm_set_ps1(weights[1]), points[1]);
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(weight_0, points[0]), term_1), _mm_mul_ps(_mm_set_ps1(weights[2]), points[2]));
}

// Returns the same sum for the contact of a flat simplex. It reads all three weights before it spreads them over
// the lanes to match the original's code.
__forceinline __m128 physlib_penetration_blend_triangle(__m128 const *points, float const *weights)
{
	__m128 const weight_0 = _mm_set_ss(weights[0]);
	__m128 const weight_1 = _mm_set_ss(weights[1]);
	__m128 const weight_2 = _mm_set_ss(weights[2]);
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(weight_0, weight_0, k_shuffle_splat_x), points[0]),
		_mm_mul_ps(_mm_shuffle_ps(weight_1, weight_1, k_shuffle_splat_x), points[1])),
		_mm_mul_ps(_mm_shuffle_ps(weight_2, weight_2, k_shuffle_splat_x), points[2]));
}

// Finds the direction, point and signed distance of the contact between two convex shapes and writes them to the
// s_physlib_penetration_result at result_address. The caller's simplex and its four point differences change in place.
// Returns 0 on success, 1 if the hull is full, and 2 after 20 failed hulls or if the simplex cannot grow. Only the
// last case can leave the result untouched.
// A negative distance is the depth of the overlap. The hull gives the distance of a face's plane from the origin and
// the face's normal, both with the sign reversed. A contact at the first vertex gives that vertex's distance from the
// origin, 0.001 at most, and a flat simplex gives zero.
// Discarding a face sets its distance to FLT_MAX. After a full hull or the last retry the contact can come from such
// a face. Its distance is then -FLT_MAX.
// A contact found before the hull sets the weight to one half. The hull leaves the weight as it was.
// The casts of this lead to the helper classes. They are views of this same record.
// @retail 0x309b50
long c_physlib_convex_penetration_query::physlib_convex_query_penetration(long result_address)
{
	for (;;)
	{
		s_physlib_penetration_result *result = (s_physlib_penetration_result *)result_address;
		int grown_stage = _simplex_stage_none;
		__m128 normal;

		// Each case up to the triangle adds a vertex and falls through to the next, which tests it. A vertex on
		// another one, or in one line or plane with the others, is no use. If the caller supplied it, the search
		// drops it and jumps back to find another. A new degenerate vertex ends the search with a contact or a
		// failure, except that a collapsed second vertex is retried. grown_stage records the last stage that adds
		// a vertex in this attempt.
		switch (simplex->count)
		{
		// The first search direction leads from the second shape toward the first, or along positive y if the two
		// are very close. A first vertex on the origin is already a contact.
		case _simplex_stage_empty:
	first:
		if (((c_physlib_simplex_support_search *)this)->physlib_simplex_add_first_vertex(result).value)
		{
			goto finished;
		}
		grown_stage = _simplex_stage_empty;

		// A supplied first vertex on the origin is dropped. Otherwise the second vertex comes from the line through
		// the origin and the first one. The search tries both directions and keeps the vertex farther from the first.
		case _simplex_stage_point:
	point:
		{
			__m128 const &first_difference = differences[0];
			float length_squared;
			_mm_store_ss(&length_squared, physlib_penetration_sum_xyz(_mm_mul_ps(first_difference, first_difference)));
			if (length_squared <= k_penetration_tolerance * k_penetration_tolerance)
			{
				if (grown_stage >= _simplex_stage_empty)
				{
					break;
				}
				simplex->count--;
				goto first;
			}
			grown_stage = _simplex_stage_point;
			((c_physlib_simplex_support_search *)this)->physlib_simplex_add_second_vertex();
		}

		// The second vertex is dropped if it lies on the first. Otherwise the search for the third goes both ways
		// along two axes perpendicular to the edge.
		// The test of grown_stage never holds here, because only this stage and the later ones set it so high.
		// A second vertex that the search has just added is dropped as well. The same search then gives the same
		// vertex, so the loop has no end, as in the original.
		case _simplex_stage_segment:
	segment:
		{
			__m128 const segment_edge = _mm_sub_ps(differences[0], differences[1]);
			float length_squared;
			_mm_store_ss(&length_squared, physlib_penetration_sum_xyz(_mm_mul_ps(segment_edge, segment_edge)));
			if (length_squared <= k_penetration_tolerance * k_penetration_tolerance)
			{
				if (grown_stage >= _simplex_stage_segment)
				{
					break;
				}
				simplex->count--;
				goto point;
			}
			grown_stage = _simplex_stage_segment;
			((c_physlib_simplex_support_search *)this)->physlib_simplex_add_third_vertex();
		}

		// Three vertices in a line have no normal. A supplied third vertex is then dropped, a new one gives a contact.
		// For a triangle the fourth vertex is the one that lies farthest from its plane, on either side. If both
		// sides are too low, the triangle itself is the contact.
		case _simplex_stage_triangle:
	triangle:
		{
			__m128 const first_edge = _mm_sub_ps(differences[0], differences[1]);
			__m128 const second_edge = _mm_sub_ps(differences[1], differences[2]);
			normal = physlib_penetration_cross3(first_edge, second_edge);
			float length_squared;
			_mm_store_ss(&length_squared, physlib_penetration_sum_xyz(_mm_mul_ps(normal, normal)));
			if (!(length_squared != 0.0f))
			{
				if (grown_stage >= _simplex_stage_segment)
				{
					// The direction is perpendicular to the first edge. The point lies between the first two support
					// points on the first shape, which need not be the outer two of the three.
					result->distance = 0.0f;
					__m128 segment_edge = _mm_sub_ps(differences[0], differences[1]);
					int second_axis = 1;
					int smallest_axis = 0;
					int third_axis = 2;
					float smallest_magnitude = fabsf(segment_edge.m128_f32[0]);
					float const y_magnitude = fabsf(segment_edge.m128_f32[1]);
					float const z_magnitude = fabsf(segment_edge.m128_f32[2]);
					if (y_magnitude < smallest_magnitude)
					{
						smallest_magnitude = y_magnitude;
						second_axis = 0;
						smallest_axis = 1;
					}
					if (z_magnitude < smallest_magnitude)
					{
						third_axis = smallest_axis;
						smallest_axis = 2;
					}
					result->direction.m128_f32[smallest_axis] = 0.0f;
					result->direction.m128_f32[second_axis] = segment_edge.m128_f32[third_axis];
					result->direction.m128_f32[third_axis] = -segment_edge.m128_f32[second_axis];
					result->direction = physlib_penetration_normalize(result->direction);
					__m128 const magnitude = _mm_and_ps(differences[0], *(__m128 const *)g_physlib_vector_absolute_value_mask);
					// Both sums use the absolute coordinates of the first difference to match the original's code.
					// The blend approaches one half as that sum grows relative to epsilon.
					float repeated_magnitude_sum;
					float magnitude_sum;
					_mm_store_ss(&repeated_magnitude_sum, physlib_penetration_sum_xyz(magnitude));
					_mm_store_ss(&magnitude_sum, physlib_penetration_sum_xyz(magnitude));
					float const blend_fraction = repeated_magnitude_sum /
						(magnitude_sum + repeated_magnitude_sum + FLT_EPSILON);
					__m128 const blend_fraction_vector = _mm_set_ps1(blend_fraction);
					result->point = _mm_add_ps(
						_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, blend_fraction_vector),
							simplex->first[0]),
						_mm_mul_ps(blend_fraction_vector, simplex->first[1]));
					result->weight = 0.5f;
					return _penetration_query_ok;
				}
				simplex->count--;
				goto segment;
			}
			s_physlib_projected_support_point_view farther_support;
			grown_stage = _simplex_stage_triangle;
			((c_physlib_simplex_support_search *)this)->physlib_simplex_choose_farther_support(
				&normal, differences, (s_physlib_projected_support_point *)&farther_support);
			if (farther_support.distance < k_penetration_tolerance)
			{
				// Neither side has a vertex high enough above the triangle, measured along the unnormalized normal.
				// The simplex stays a triangle, and the contact has distance zero.
				normal = physlib_penetration_normalize(normal);
				result->distance = 0.0f;
				result->direction = normal;
				// Barycentric weights give each corner's share of the projected origin.
				float weights[k_physlib_triangle_corner_count];
				physlib_triangle_get_barycentric_weights(&g_physlib_zero_vector, &differences[0], &differences[1], &differences[2], weights);
				result->point = physlib_penetration_blend_triangle(simplex->first, weights);
				result->weight = 0.5f;
			finished:
				return _penetration_query_ok;
			}
			differences[simplex->count] = _mm_sub_ps(farther_support.support.first, farther_support.support.second_placed);
			simplex->first[simplex->count] = farther_support.support.first;
			// Indexing second directly here changes the generated code. Its points
			// follow all four slots of first in the flat array.
			simplex->points[simplex->count + k_simplex_max_vertex_count] = farther_support.support.second;
			simplex->count++;
		}

		// The triple product is six times the signed volume of the tetrahedron. If that is too small, a supplied
		// fourth vertex is dropped, and a new one ends the search with a failure.
		case _simplex_stage_tetrahedron:
	tetrahedron:
		{
			__m128 const first_edge = physlib_penetration_edge_vector(differences[0], differences[1]);
			__m128 const second_edge = physlib_penetration_edge_vector(differences[1], differences[2]);
			__m128 const first_edge_yzx = _mm_shuffle_ps(first_edge, first_edge, k_shuffle_yzx);
			__m128 const second_edge_zxy = _mm_shuffle_ps(second_edge, second_edge, k_shuffle_zxy);
			__m128 const first_edge_zxy = _mm_shuffle_ps(first_edge, first_edge, k_shuffle_zxy);
			__m128 const second_edge_yzx = _mm_shuffle_ps(second_edge, second_edge, k_shuffle_yzx);
			__m128 const cross_subtrahend = _mm_mul_ps(first_edge_zxy, second_edge_yzx);
			normal = _mm_sub_ps(_mm_mul_ps(first_edge_yzx, second_edge_zxy), cross_subtrahend);
			float const triple_product = physlib_penetration_dot3(_mm_sub_ps(differences[3], differences[0]), normal);
			if ((float)fabs(triple_product) <= k_penetration_tolerance)
			{
				if (grown_stage < _simplex_stage_triangle)
				{
					simplex->count--;
					goto triangle;
				}
				break;
			}
		}

		// Build the initial hull from the tetrahedron and track each vertex's support pair.
		default:
		{
			c_physlib_penetration_hull hull(&differences[0], &differences[1], &differences[2], &differences[3]);
			s_physlib_hull_support_points first_supports;
			first_supports.size = k_simplex_max_vertex_count;
			first_supports.data[0] = simplex->first[0];
			first_supports.data[1] = simplex->first[1];
			first_supports.data[2] = simplex->first[2];
			first_supports.data[3] = simplex->first[3];
			s_physlib_hull_support_points second_supports;
			second_supports.size = k_simplex_max_vertex_count;
			second_supports.data[0] = simplex->second[0];
			second_supports.data[1] = simplex->second[1];
			second_supports.data[2] = simplex->second[2];
			second_supports.data[3] = simplex->second[3];
			long status = _penetration_query_ok;
			s_physlib_penetration_hull_face *face;
			int failed;

			// Replaces the nearest face by faces to the next vertex, the difference of the two support points along
			// the face's normal. The loop ends when this vertex lies too little above the face (found:), when the
			// hull is full or when a step fails.
			for (;;)
			{
				face = (s_physlib_penetration_hull_face *)((c_physlib_hull_face_list const *)&hull)->physlib_hull_find_nearest_face();
				s_physlib_shape_pair_support support;
				((c_physlib_pair_support_query const *)this)->physlib_pair_get_support_points(&face->normal, &support);
				__m128 support_difference = _mm_sub_ps(support.first, support.second_placed);
				c_query_transform_view corner_offsets;
				__m128 const &corner_0_ref = face->edges[0].vertex->position;
				__m128 const corner_0 = corner_0_ref;
				__m128 const &corner_1_ref = face->edges[1].vertex->position;
				corner_offsets.axes[0] = _mm_sub_ps(support_difference, corner_0);
				__m128 const corner_1 = corner_1_ref;
				__m128 const &corner_2 = face->edges[2].vertex->position;
				corner_offsets.axes[1] = _mm_sub_ps(support_difference, corner_1);
				corner_offsets.axes[2] = _mm_sub_ps(support_difference, corner_2);

				// Multiplication by the transpose gives one projection onto the face normal
				// per corner. Stop if any of the three falls below tolerance.
				s_physlib_turned_direction heights;
				heights.inverse_rotate((c_query_transform const *)&corner_offsets, &face->normal);
				int const below_tolerance_mask = _mm_movemask_ps(
					_mm_cmplt_ps(heights.value, *(__m128 const *)g_physlib_penetration_height_tolerance));
				if (below_tolerance_mask & k_physlib_vector_xyz_mask)
				{
					goto found;
				}
				int horizon_edge_count = 0;
				s_physlib_hull_half_edge const *horizon;
				failed = hull.physlib_hull_find_horizon(&horizon_edge_count, &horizon, face, &support_difference);
				if (failed != 0)
				{
					break;
				}
				if (!hull.has_vertex_room().value)
				{
					status = _penetration_query_hull_full;
					break;
				}
				// Each horizon edge needs one new face. The horizon walk
				// put discarded faces back in the pool, so their slots count toward the available space.
				long face_room = hull.face_capacity_and_flags & k_physlib_array_capacity_mask;
				face_room -= hull.face_count;
				face_room += hull.free_count;
				if (face_room < horizon_edge_count)
				{
					status = _penetration_query_hull_full;
					break;
				}
				failed = hull.physlib_hull_expand_with_vertex(horizon_edge_count, (s_physlib_hull_half_edge *)horizon, &support_difference);
				first_supports.append(support.first);
				second_supports.append(support.second);
				if (failed != 0)
				{
					break;
				}
			}

			if (failed != 0)
			{
				// Keep one vertex on the first retry. Later retries start empty and add
				// a new offset to the second shape's position from the preceding attempt.
				if (++attempts == 1)
				{
					simplex->count = _simplex_stage_point;
					continue;
				}
				if (attempts < k_penetration_max_attempts)
				{
					__m128 retry_offset;
					simplex->count = _simplex_stage_empty;
					((c_physlib_random_vector_generator *)this)->physlib_penetration_generate_retry_offset(
						attempts, k_penetration_retry_low, k_penetration_retry_high, retry_offset.m128_f32);
					// The generator sets only xyz. As in the original, the addition reads all four lanes.
					retry_offset = _mm_add_ps(retry_offset, position);
					position = retry_offset;
					continue;
				}
				status = _penetration_query_failed;
			}

		found:
			// Looks for the face that the origin projects into and tests up to ten. After each miss the walk leads on,
			// at times back to the same face. After the tenth miss it moves once more: the support pairs, distance and
			// direction come from the face it ends on, the differences and weights from the tenth face tested.
			{
				float weights[k_physlib_triangle_corner_count];
				for (int step = 0; ; )
				{
					physlib_penetration_copy_point(differences[0], face->edges[0].vertex->position);
					physlib_penetration_copy_point(differences[1], face->edges[1].vertex->position);
					physlib_penetration_copy_point(differences[2], face->edges[2].vertex->position);
					physlib_triangle_get_barycentric_weights(&g_physlib_zero_vector, &differences[0], &differences[1], &differences[2], weights);
					if (!(weights[0] < 0.0f) && !(weights[1] < 0.0f) && !(weights[2] < 0.0f))
					{
						break;
					}
					face = hull.physlib_hull_walk_to_projection(face);
					if (++step >= k_penetration_max_projection_walk_steps)
					{
						break;
					}
				}

				// Map the chosen face's vertices back to their shape support pairs and blend the contact.
				long vertex_index = face->edges[0].vertex - hull.vertices;
				physlib_penetration_copy_point(simplex->first[0], first_supports.data[vertex_index]);
				physlib_penetration_copy_point(simplex->second[0], second_supports.data[vertex_index]);
				vertex_index = face->edges[1].vertex - hull.vertices;
				physlib_penetration_copy_point(simplex->first[1], first_supports.data[vertex_index]);
				physlib_penetration_copy_point(simplex->second[1], second_supports.data[vertex_index]);
				vertex_index = face->edges[2].vertex - hull.vertices;
				physlib_penetration_copy_point(simplex->first[2], first_supports.data[vertex_index]);
				physlib_penetration_copy_point(simplex->second[2], second_supports.data[vertex_index]);
				simplex->count = k_physlib_triangle_corner_count;
				result->point = physlib_penetration_blend_hull_face(simplex->first, weights);
				result->distance = -face->distance;
				result->direction = _mm_xor_ps(face->normal, *(__m128 const *)g_physlib_vector_sign_mask);
			}
			return status;
		}
		}
		return _penetration_query_failed;
	}
}
