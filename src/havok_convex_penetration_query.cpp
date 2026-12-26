// @flags /O2 /GL- /GX
// Havok measures penetration by growing a simplex of support point differences around the origin.
// It expands the hull toward the nearest face until the next support point adds too little height.
// If expansion fails, the search retries with a smaller simplex and then with small random offsets.

#include <math.h>
#include <xmmintrin.h>
#include "havok_referenced_objects.h"
#include "havok_triangle_coordinates.h"

#define k_float_sign_mask 0x80000000
#define k_float_magnitude_mask 0x7fffffff
#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_penetration_tolerance 0.001f
#define k_float_epsilon 1.192092896e-07f
#define k_penetration_hull_inline_vertex_capacity 55
#define k_simplex_max_vertex_count 4
#define k_face_vertex_mask 7

enum e_havok_allocation_tag
{
	_havok_allocation_tag_array = 0x12
};

enum e_penetration_query_status
{
	_penetration_query_ok = 0,
	_penetration_query_hull_full = 1,
	_penetration_query_failed = 2
};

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
	k_penetration_hull_inline_vector_count = 0x6e,
	k_simplex_support_point_count = 8,
	k_triangle_vertex_count = 3,
	k_penetration_max_attempts = 20,
	k_penetration_max_projection_walk_steps = 10,
	k_shuffle_splat_x = 0x00,
	k_shuffle_splat_y = 0x55,
	k_shuffle_splat_z = 0xaa,
	k_shuffle_yzx = 0xc9,
	k_shuffle_zxy = 0xd2
};

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {k_float_sign_mask, k_float_sign_mask, k_float_sign_mask, k_float_sign_mask};
static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask};
static __declspec(align(16)) const float g_havok_penetration_height_tolerance[4] = {k_penetration_tolerance, k_penetration_tolerance, k_penetration_tolerance, k_penetration_tolerance};

extern __m128 g_havok_zero_vector;

// The rotation methods use the three axes as matrix columns.
struct c_query_transform
{
	__m128 axes[3];
};

struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

// The search keeps the second support point in both local frames so it can subtract points
// in the first frame and still recover the original pair.
struct s_havok_shape_pair_support
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

class c_havok_support_shape;

class c_havok_pair_support_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;

	void havok_pair_get_support_points(__m128 const *direction, s_havok_shape_pair_support *out) const;
};

// Project the support point difference relative to the supplied origin. The search tests
// both signs of the direction and keeps the larger projection.
struct s_havok_projected_support_point
{
	s_havok_shape_pair_support support;
	float distance;
};

// The first vertex and the flat simplex cases set the weight to 0.5. The hull leaves it unchanged.
struct s_havok_penetration_result
{
	__m128 direction;
	__m128 point;
	float distance;
	float weight;
};

// The caller supplies storage for the one-byte result through a hidden pointer.
class c_havok_simplex_test_result
{
public:
	c_havok_simplex_test_result() {}
	c_havok_simplex_test_result(bool value_) : value((char)value_) {}

	char value;
};

struct s_havok_support_simplex;

class c_havok_simplex_support_search
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;
	s_havok_support_simplex *simplex;
	long field_4c;
	__m128 *differences;

	void havok_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_havok_projected_support_point *out);
	c_havok_simplex_test_result havok_simplex_add_first_vertex(s_havok_penetration_result *out);
	void havok_simplex_add_second_vertex();
	void havok_simplex_add_third_vertex();
};

// Each retry component multiplies the sum of a pseudorandom fraction and low by (high - low).
class c_havok_random_vector_generator
{
public:
	void havok_penetration_generate_retry_offset(long seed, float low, float high, float *out);
};

struct s_havok_penetration_hull_face;

struct s_havok_hull_half_edge
{
	__m128 const *vertex;
	s_havok_hull_half_edge const *next;
	s_havok_hull_half_edge const *twin;
	s_havok_penetration_hull_face *face;
};

struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[k_triangle_vertex_count];
	char mark;
};

struct s_havok_hull_face_distance;

class c_havok_hull_face_list
{
public:
	s_havok_hull_face_distance *havok_hull_find_nearest_face() const;
};

struct s_havok_penetration_hull_vertex
{
	__m128 position;
	char unknown10[0x10];
};

// The high bit of each capacity stores a flag and does not count toward available space.
class c_havok_penetration_hull_storage
{
public:
	char unknown0[0xc];
	long face_pointer_count;
	char unknown10[0x1a0];
	s_havok_penetration_hull_face *faces;
	long face_count;
	long face_capacity_and_flags;
	char unknown1bc[0x1f44];
	s_havok_penetration_hull_vertex *vertices;
	long vertex_count;
	long vertex_capacity_and_flags;

	__forceinline c_havok_simplex_test_result has_vertex_room() const
	{
		return c_havok_simplex_test_result(vertex_count < (vertex_capacity_and_flags & k_havok_array_capacity_mask));
	}
	~c_havok_penetration_hull_storage();
};

// The four simplex vertices form the initial tetrahedron.
class c_havok_penetration_hull : public c_havok_penetration_hull_storage
{
public:
	char unknown210c[4];
	__m128 embedded_vertices[k_penetration_hull_inline_vector_count];

	c_havok_penetration_hull(__m128 const *first_vertex, __m128 const *second_vertex, __m128 const *third_vertex, __m128 const *fourth_vertex);
	s_havok_penetration_hull_face *havok_hull_walk_to_projection(s_havok_penetration_hull_face *start);
	int havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point);
	int havok_hull_expand_with_vertex(long count, s_havok_hull_half_edge *horizon, __m128 const *position);
};

// The array holds 55 points inline. The high bit of the capacity marks storage it must leave in place.
struct s_havok_hull_support_points
{
	__m128 *data;
	int size;
	int capacity_and_flags;
	__m128 embedded[k_penetration_hull_inline_vertex_capacity];

	__forceinline s_havok_hull_support_points()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag | k_penetration_hull_inline_vertex_capacity;
	}
	__forceinline void append(__m128 const &point)
	{
		__m128 &slot = data[size];
		size++;
		slot = point;
	}
	__forceinline ~s_havok_hull_support_points()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(__m128), _havok_allocation_tag_array);
		}
	}
};

// Each support point on the first shape has a partner four entries later on the second shape.
struct s_havok_penetration_simplex
{
	__m128 points[k_simplex_support_point_count];
	long count;
};

class c_havok_convex_penetration_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;
	s_havok_penetration_simplex *simplex;
	long attempts;
	__m128 *differences;

	long havok_convex_query_penetration(long result_address);
};

// Only the first lane holds the sum of x, y and z.
__forceinline __m128 havok_penetration_sum_xyz(__m128 const &vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

__forceinline float havok_penetration_dot3(__m128 const &first, __m128 const &second)
{
	float result;
	_mm_store_ss(&result, havok_penetration_sum_xyz(_mm_mul_ps(first, second)));
	return result;
}

__forceinline __m128 havok_penetration_normalize(__m128 const &vector)
{
	__m128 const sum = havok_penetration_sum_xyz(_mm_mul_ps(vector, vector));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), vector);
}

__forceinline __m128 havok_penetration_edge_vector(__m128 const &end, __m128 const &start)
{
	return _mm_sub_ps(end, start);
}

__forceinline __m128 &havok_penetration_copy_point(__m128 &to, __m128 const &from)
{
	to = from;
	return to;
}

__forceinline __m128 havok_penetration_cross3(__m128 const &first, __m128 const &second)
{
	__m128 second_yzx = _mm_shuffle_ps(second, second, k_shuffle_yzx);
	__m128 first_zxy = _mm_shuffle_ps(first, first, k_shuffle_zxy);
	__m128 subtrahend = _mm_mul_ps(first_zxy, second_yzx);
	__m128 second_zxy = _mm_shuffle_ps(second, second, k_shuffle_zxy);
	__m128 first_yzx = _mm_shuffle_ps(first, first, k_shuffle_yzx);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), subtrahend);
}

// The face weights interpolate the corresponding support points on the first shape.
__forceinline __m128 havok_penetration_blend_hull_face(__m128 const *points, float const *weights)
{
	__m128 const weight_0 = _mm_set_ps1(weights[0]);
	__m128 const term_1 = _mm_mul_ps(_mm_set_ps1(weights[1]), points[1]);
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(weight_0, points[0]), term_1), _mm_mul_ps(_mm_set_ps1(weights[2]), points[2]));
}

// For a flat simplex, blend the first shape's three support points directly. This version reads all three weights
// before broadcasting them to match the original code.
__forceinline __m128 havok_penetration_blend_triangle(__m128 const *points, float const *weights)
{
	__m128 const weight_0 = _mm_set_ss(weights[0]);
	__m128 const weight_1 = _mm_set_ss(weights[1]);
	__m128 const weight_2 = _mm_set_ss(weights[2]);
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(weight_0, weight_0, k_shuffle_splat_x), points[0]),
		_mm_mul_ps(_mm_shuffle_ps(weight_1, weight_1, k_shuffle_splat_x), points[1])),
		_mm_mul_ps(_mm_shuffle_ps(weight_2, weight_2, k_shuffle_splat_x), points[2]));
}

// Return 0 for a contact, including nearly coincident initial support points. The output holds
// the direction, point and distance. Return 1 if the hull fills up, or 2 if the simplex cannot grow
// or the hull exhausts its retries. A full hull still supplies a contact.
// @retail 0x309b50
long c_havok_convex_penetration_query::havok_convex_query_penetration(long result_address)
{
	for (;;)
	{
		s_havok_penetration_result *result = (s_havok_penetration_result *)result_address;
		int grown_stage = _simplex_stage_none;
		__m128 normal;

		// Fall through to grow the simplex. A backward jump discards a vertex and retries
		// an earlier stage. grown_stage records the last stage that added a vertex this attempt.
		switch (simplex->count)
		{
		// Start from an initial support pair along the offset between the shapes.
		case _simplex_stage_empty:
	first:
		if (((c_havok_simplex_support_search *)this)->havok_simplex_add_first_vertex(result).value)
		{
			goto finished;
		}
		grown_stage = _simplex_stage_empty;

		// Reject a near-zero first difference or add a second support point along it.
		case _simplex_stage_point:
	point:
		{
			__m128 const &first_difference = differences[0];
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(first_difference, first_difference)));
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
			((c_havok_simplex_support_search *)this)->havok_simplex_add_second_vertex();
		}

		// Reject a collapsed edge or add a third support point perpendicular to it.
		case _simplex_stage_segment:
	segment:
		{
			__m128 const segment_edge = _mm_sub_ps(differences[0], differences[1]);
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(segment_edge, segment_edge)));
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
			((c_havok_simplex_support_search *)this)->havok_simplex_add_third_vertex();
		}

		// Build a triangle normal; handle collinear or nearly flat simplices, else add a fourth point.
		case _simplex_stage_triangle:
	triangle:
		{
			__m128 const first_edge = _mm_sub_ps(differences[0], differences[1]);
			__m128 const second_edge = _mm_sub_ps(differences[1], differences[2]);
			normal = havok_penetration_cross3(first_edge, second_edge);
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(normal, normal)));
			if (!(length_squared != 0.0f))
			{
				if (grown_stage >= _simplex_stage_segment)
				{
					// The three vertices are collinear. Use a perpendicular direction
					// and interpolate the contact between the endpoints.
					result->distance = 0.0f;
					__m128 segment_edge = _mm_sub_ps(differences[0], differences[1]);
					int across_axis = 1;
					int smallest_axis = 0;
					int other_axis = 2;
					float smallest_magnitude = fabsf(segment_edge.m128_f32[0]);
					float const y_magnitude = fabsf(segment_edge.m128_f32[1]);
					float const z_magnitude = fabsf(segment_edge.m128_f32[2]);
					if (y_magnitude < smallest_magnitude)
					{
						smallest_magnitude = y_magnitude;
						across_axis = 0;
						smallest_axis = 1;
					}
					if (z_magnitude < smallest_magnitude)
					{
						other_axis = smallest_axis;
						smallest_axis = 2;
					}
					result->direction.m128_f32[smallest_axis] = 0.0f;
					result->direction.m128_f32[across_axis] = segment_edge.m128_f32[other_axis];
					result->direction.m128_f32[other_axis] = -segment_edge.m128_f32[across_axis];
					result->direction = havok_penetration_normalize(result->direction);
					__m128 const magnitude = _mm_and_ps(differences[0], *(__m128 const *)g_havok_vector_absolute_value_mask);
					// Both terms deliberately use the sum of the absolute coordinates of differences[0].
					// The blend approaches one half as that sum grows relative to epsilon.
					float second_size;
					float first_size;
					_mm_store_ss(&second_size, havok_penetration_sum_xyz(magnitude));
					_mm_store_ss(&first_size, havok_penetration_sum_xyz(magnitude));
					float const blend_fraction = second_size / (first_size + second_size + k_float_epsilon);
					__m128 const blend_fraction_vector = _mm_set_ps1(blend_fraction);
					result->point = _mm_add_ps(
						_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, blend_fraction_vector),
							simplex->points[0]),
						_mm_mul_ps(blend_fraction_vector, simplex->points[1]));
					result->weight = 0.5f;
					return _penetration_query_ok;
				}
				simplex->count--;
				goto segment;
			}
			s_havok_projected_support_point farther_support;
			grown_stage = _simplex_stage_triangle;
			((c_havok_simplex_support_search *)this)->havok_simplex_choose_farther_support(&normal, differences, &farther_support);
			if (farther_support.distance < k_penetration_tolerance)
			{
				// Use the triangle normal and zero depth for a nearly flat tetrahedron.
				normal = havok_penetration_normalize(normal);
				result->distance = 0.0f;
				result->direction = normal;
				float weights[k_triangle_vertex_count];
				havok_triangle_get_barycentric_weights(&g_havok_zero_vector, &differences[0], &differences[1], &differences[2], weights);
				result->point = havok_penetration_blend_triangle(simplex->points, weights);
				result->weight = 0.5f;
			finished:
				return _penetration_query_ok;
			}
			differences[simplex->count] = _mm_sub_ps(farther_support.support.first, farther_support.support.second_placed);
			simplex->points[simplex->count] = farther_support.support.first;
			simplex->points[simplex->count + k_simplex_max_vertex_count] = farther_support.support.second;
			simplex->count++;
		}

		// The unnormalized normal makes the triple product six times the signed tetrahedron volume.
		// If it is too small, replace a supplied fourth vertex or fail if we just added it.
		case _simplex_stage_tetrahedron:
	tetrahedron:
		{
			__m128 const first_edge = havok_penetration_edge_vector(differences[0], differences[1]);
			__m128 const second_edge = havok_penetration_edge_vector(differences[1], differences[2]);
			__m128 const first_edge_yzx = _mm_shuffle_ps(first_edge, first_edge, k_shuffle_yzx);
			__m128 const second_edge_zxy = _mm_shuffle_ps(second_edge, second_edge, k_shuffle_zxy);
			__m128 const first_edge_zxy = _mm_shuffle_ps(first_edge, first_edge, k_shuffle_zxy);
			__m128 const second_edge_yzx = _mm_shuffle_ps(second_edge, second_edge, k_shuffle_yzx);
			__m128 const cross_subtrahend = _mm_mul_ps(first_edge_zxy, second_edge_yzx);
			normal = _mm_sub_ps(_mm_mul_ps(first_edge_yzx, second_edge_zxy), cross_subtrahend);
			float const triple_product = havok_penetration_dot3(_mm_sub_ps(differences[3], differences[0]), normal);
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
			c_havok_penetration_hull hull(&differences[0], &differences[1], &differences[2], &differences[3]);
			s_havok_hull_support_points first_supports;
			first_supports.size = k_simplex_max_vertex_count;
			first_supports.data[0] = simplex->points[0];
			first_supports.data[1] = simplex->points[1];
			first_supports.data[2] = simplex->points[2];
			first_supports.data[3] = simplex->points[3];
			s_havok_hull_support_points second_supports;
			second_supports.size = k_simplex_max_vertex_count;
			second_supports.data[0] = simplex->points[k_simplex_max_vertex_count + 0];
			second_supports.data[1] = simplex->points[k_simplex_max_vertex_count + 1];
			second_supports.data[2] = simplex->points[k_simplex_max_vertex_count + 2];
			second_supports.data[3] = simplex->points[k_simplex_max_vertex_count + 3];
			long status = _penetration_query_ok;
			s_havok_penetration_hull_face *face;
			int failed;

			// Expand the nearest face toward a new support point until progress falls under the tolerance.
			for (;;)
			{
				face = (s_havok_penetration_hull_face *)((c_havok_hull_face_list const *)&hull)->havok_hull_find_nearest_face();
				s_havok_shape_pair_support support;
				((c_havok_pair_support_query const *)this)->havok_pair_get_support_points(&face->normal, &support);
				__m128 support_difference = _mm_sub_ps(support.first, support.second_placed);
				c_query_transform corner_offsets;
				__m128 const &corner_0_ref = *face->edges[0].vertex;
				__m128 const corner_0 = corner_0_ref;
				__m128 const &corner_1_ref = *face->edges[1].vertex;
				corner_offsets.axes[0] = _mm_sub_ps(support_difference, corner_0);
				__m128 const corner_1 = corner_1_ref;
				__m128 const &corner_2 = *face->edges[2].vertex;
				corner_offsets.axes[1] = _mm_sub_ps(support_difference, corner_1);
				corner_offsets.axes[2] = _mm_sub_ps(support_difference, corner_2);

				// Multiplication by the transpose gives one projection onto the face normal
				// per corner. Stop if any of the three falls below tolerance.
				s_havok_turned_direction heights;
				heights.inverse_rotate(&corner_offsets, &face->normal);
				int const below_tolerance_mask = _mm_movemask_ps(
					_mm_cmplt_ps(heights.value, *(__m128 const *)g_havok_penetration_height_tolerance));
				if (below_tolerance_mask & k_face_vertex_mask)
				{
					goto found;
				}
				int horizon_edge_count = 0;
				s_havok_hull_half_edge const *horizon;
				failed = hull.havok_hull_find_horizon(&horizon_edge_count, &horizon, face, &support_difference);
				if (failed != 0)
				{
					break;
				}
				if (!hull.has_vertex_room().value)
				{
					status = _penetration_query_hull_full;
					break;
				}
				// Each horizon edge needs one new face. The horizon walk put discarded faces
				// back in the pool, so their slots count toward the available space.
				long face_room = hull.face_capacity_and_flags & k_havok_array_capacity_mask;
				face_room -= hull.face_count;
				face_room += hull.face_pointer_count;
				if (face_room < horizon_edge_count)
				{
					status = _penetration_query_hull_full;
					break;
				}
				failed = hull.havok_hull_expand_with_vertex(horizon_edge_count, (s_havok_hull_half_edge *)horizon, &support_difference);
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
					((c_havok_random_vector_generator *)this)->havok_penetration_generate_retry_offset(
						attempts, -0.0001f, 0.0001f, (float *)&retry_offset);
					retry_offset = _mm_add_ps(retry_offset, position);
					position = retry_offset;
					continue;
				}
				status = _penetration_query_failed;
			}

		found:
			// Test up to ten faces for the origin's projection. Each walk can cross several edges.
			// After a tenth miss, the new face still uses the last tested face's weights.
			{
				float weights[k_triangle_vertex_count];
				for (int step = 0; ; )
				{
					havok_penetration_copy_point(differences[0], *face->edges[0].vertex);
					havok_penetration_copy_point(differences[1], *face->edges[1].vertex);
					havok_penetration_copy_point(differences[2], *face->edges[2].vertex);
					havok_triangle_get_barycentric_weights(&g_havok_zero_vector, &differences[0], &differences[1], &differences[2], weights);
					if (!(weights[0] < 0.0f) && !(weights[1] < 0.0f) && !(weights[2] < 0.0f))
					{
						break;
					}
					face = hull.havok_hull_walk_to_projection(face);
					if (++step >= k_penetration_max_projection_walk_steps)
					{
						break;
					}
				}

				// Map the chosen face's vertices back to their shape support pairs and blend the contact.
				long vertex_index = (s_havok_penetration_hull_vertex const *)face->edges[0].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[0], first_supports.data[vertex_index]);
				havok_penetration_copy_point(simplex->points[k_simplex_max_vertex_count + 0], second_supports.data[vertex_index]);
				vertex_index = (s_havok_penetration_hull_vertex const *)face->edges[1].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[1], first_supports.data[vertex_index]);
				havok_penetration_copy_point(simplex->points[k_simplex_max_vertex_count + 1], second_supports.data[vertex_index]);
				vertex_index = (s_havok_penetration_hull_vertex const *)face->edges[2].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[2], first_supports.data[vertex_index]);
				havok_penetration_copy_point(simplex->points[k_simplex_max_vertex_count + 2], second_supports.data[vertex_index]);
				simplex->count = k_triangle_vertex_count;
				result->point = havok_penetration_blend_hull_face(simplex->points, weights);
				result->distance = -face->distance;
				result->direction = _mm_xor_ps(face->normal, *(__m128 const *)g_havok_vector_sign_mask);
			}
			return status;
		}
		}
		return _penetration_query_failed;
	}
}
