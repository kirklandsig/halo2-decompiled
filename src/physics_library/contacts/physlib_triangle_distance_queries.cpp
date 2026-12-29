// @flags /O2 /GL-
// Sphere and capsule tests measure distances to a triangle's face and edges. A capsule is a segment with a radius.
// Start at physlib_triangle_get_point_distance, which the sphere tests call. It locates a point by its barycentric
// weights, one per corner, and can reuse the four terms of physlib_triangle_prepare_barycentric_terms.
// physlib_segment_find_closest_point serves it for the edges and also handles a single segment on its own.
// Capsule tests use physlib_triangle_build_plane_matrix and can reuse reciprocal edge lengths,
// twice the area and its reciprocal (physlib_triangle_get_normalization_factors) as the triangle moves and rotates.
// Triangle and box tests share the sign mask. Box contacts also use the corner flip table.
#include "physlib_triangle_distance.h"
#include "physlib_triangle_measures.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_triangle_distance_queries.h"
#include "physlib_dot_products.h"
#include "physlib_segment_closest_points.h"
#include "physlib_matrix_compare.h"
#include "physlib_shuffle_orders.h"
#include "sphere_box_contact.h" // Float sign and magnitude masks.
#include "physlib_box_manifold_entry.h"

// Writes the closest point on the segment to out and returns 8 at the start, 4 at the end
// or 0 between them. The function clamps the projection onto the line to the segment.
// A segment of zero length always selects the start.
// These are the endpoint flags for the second segment in physlib_segments_find_closest_points.
// @retail 0x308830
long __cdecl physlib_segment_find_closest_point(__m128 const &point, __m128 const &start, __m128 const &end,
	__m128 &out)
{
	__m128 const segment_start = start;
	__m128 const direction = _mm_sub_ps(end, segment_start);
	float along;
	physlib_vector_store_dot3(&along, direction, _mm_sub_ps(segment_start, point));
	float length_squared;
	physlib_vector_store_dot3(&length_squared, direction, direction);
	if ((along = -along) <= 0.0f)
	{
		out = segment_start;
		return k_second_segment_start_flag;
	}
	if (along >= length_squared)
	{
		out = _mm_add_ps(segment_start, direction);
		return k_second_segment_end_flag;
	}
	__m128 const single = _mm_set_ss(along / length_squared);
	out = _mm_add_ps(segment_start, _mm_mul_ps(_mm_shuffle_ps(single, single, k_physlib_splat_x), direction));
	return 0;
}

// Returns the cross product of a and b. The shuffles order the coordinates as y, z, x and z, x, y
// and leave the fourth component in place.
inline __m128 physlib_triangle_distance_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Returns the scalar result of a calculation in the first lane.
inline float physlib_triangle_distance_first_lane(__m128 v)
{
	float result;
	_mm_store_ss(&result, v);
	return result;
}

// Prepares four terms for locating a projected point on the triangle and computing the unit normal.
// The point has three barycentric weights, one per corner. They sum to one.
// A negative weight puts the point beyond the edge opposite that corner.
// The two edges from corner 1 form the basis for the projection. The triangle must have nonzero area.
// The first three terms are the squared edge lengths and dot product divided by the determinant.
// The fourth is the reciprocal of twice the area, used to turn the cross product into a unit normal.
// @retail 0x308910
void __cdecl physlib_triangle_prepare_barycentric_terms(__m128 const *corners, float *out)
{
	float length_b_squared;
	float edges_dot;
	float length_a_squared;
	__m128 const edge_a = _mm_sub_ps(corners[0], corners[1]);
	__m128 const edge_b = _mm_sub_ps(corners[2], corners[1]);
	physlib_vector_store_dot3(&length_a_squared, edge_a, edge_a);
	physlib_vector_store_dot3(&length_b_squared, edge_b, edge_b);
	physlib_vector_store_dot3(&edges_dot, edge_b, edge_a);
	// The determinant is the square of twice the area. The parentheses and order of stores match the original's code.
	double const inverse = 1.0f / ((length_b_squared * length_a_squared) - (edges_dot * edges_dot));
	__m128 const normal = physlib_triangle_distance_cross3(edge_a, edge_b);
	out[0] = inverse * length_a_squared;
	__m128 const squares = _mm_mul_ps(normal, normal);
	out[1] = (inverse * length_b_squared);
	out[2] = inverse * edges_dot;
	out[3] = 1.0f / physlib_triangle_distance_first_lane(_mm_sqrt_ss(_mm_add_ss(
		_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares))));
}

// Computes reciprocal edge lengths, twice the area and its reciprocal for capsule tests.
// Supply a triangle of nonzero area. Each length belongs to the edge opposite its corner.
// One Newton step refines each reciprocal length estimate.
// @retail 0x308a50
void __cdecl physlib_triangle_get_normalization_factors(__m128 const *vertices, s_physlib_triangle_measures *measures)
{
	__m128 const edge_0 = _mm_sub_ps(vertices[2], vertices[1]);
	__m128 const edge_1 = _mm_sub_ps(vertices[0], vertices[2]);
	__m128 const edge_2 = _mm_sub_ps(vertices[1], vertices[0]);

	__m128 squares = _mm_mul_ps(edge_0, edge_0);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	__m128 estimate = _mm_rsqrt_ss(sum);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float first_inverse_length;
	_mm_store_ss(&first_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[0] = first_inverse_length;

	squares = _mm_mul_ps(edge_1, edge_1);
	sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	estimate = _mm_rsqrt_ss(sum);
	correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float second_inverse_length;
	_mm_store_ss(&second_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[1] = second_inverse_length;

	squares = _mm_mul_ps(edge_2, edge_2);
	sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	estimate = _mm_rsqrt_ss(sum);
	correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float third_inverse_length;
	_mm_store_ss(&third_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[2] = third_inverse_length;

	__m128 const normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(edge_0, edge_0, k_shuffle_yzx),
			_mm_shuffle_ps(edge_1, edge_1, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(edge_0, edge_0, k_shuffle_zxy),
			_mm_shuffle_ps(edge_1, edge_1, k_shuffle_yzx)));
	squares = _mm_mul_ps(normal, normal);
	__m128 const double_area_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	float double_area;
	_mm_store_ss(&double_area, _mm_sqrt_ss(double_area_squared));
	measures->inverse_double_area = 1.0f / double_area;
	measures->double_area = double_area;
}

// Returns the cross product of the two vectors. The plane builder has its own version
// and scalar broadcast to match the original's code.
inline __m128 physlib_triangle_plane_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Copies the scale factor into all four lanes.
inline __m128 physlib_triangle_plane_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Exchanges two coordinates while transposing the edge normals.
inline void physlib_triangle_plane_swap_terms(float &a, float &b)
{
	float const old_a = a;
	float const old_b = b;
	a = old_b;
	b = old_a;
}

// Stores the cross product as a column of the plane matrix.
inline void s_physlib_triangle_plane_column::set_cross(__m128 const &a, __m128 const &b)
{
	value = physlib_triangle_plane_cross3(a, b);
}

enum { k_physlib_triangle_face_normal_lane = 3, k_physlib_triangle_offset_column = 3 };

// Builds the plane matrix and writes the unit face normal. Supply matching measures in corner order.
// Capsule tests also use the separate normal to place contacts and determine their normals.
// The matrix maps an offset from corner 0 to signed distances from the three opposite edges
// in corner order, then height along the normal. Positive edge distances mean outside.
// @retail 0x308c20
void __cdecl physlib_triangle_build_plane_matrix(__m128 const *corners, s_physlib_triangle_measures const *measures, s_physlib_triangle_planes *out, __m128 *normal)
{
	__m128 const edge_0 = _mm_sub_ps(corners[2], corners[1]);
	__m128 const edge_1 = _mm_sub_ps(corners[0], corners[2]);
	__m128 const edge_2 = _mm_sub_ps(corners[1], corners[0]);
	__m128 const scaled_normal = _mm_mul_ps(physlib_triangle_plane_splat(measures->inverse_double_area),
		physlib_triangle_plane_cross3(edge_0, edge_1));
	*normal = scaled_normal;
	__m128 const weighted_0 = _mm_mul_ps(physlib_triangle_plane_splat(measures->inverse_edge_lengths[0]), edge_0);
	__m128 const weighted_1 = _mm_mul_ps(physlib_triangle_plane_splat(measures->inverse_edge_lengths[1]), edge_1);
	__m128 const weighted_2 = _mm_mul_ps(physlib_triangle_plane_splat(measures->inverse_edge_lengths[2]), edge_2);
	out->column(0).set_cross(weighted_0, scaled_normal);
	out->column(1).set_cross(weighted_1, scaled_normal);
	out->column(2).set_cross(weighted_2, scaled_normal);

	// Transpose the three edge normals so each vector holds one coordinate of all three.
	// The fourth lane takes the same coordinate of the face normal.
	// The two pointers keep the original access order through the column array and the saved normal.
	s_physlib_triangle_plane_column *columns = out->columns;
	physlib_triangle_plane_swap_terms(columns[1].value.m128_f32[0], columns[0].value.m128_f32[1]);
	physlib_triangle_plane_swap_terms(columns[2].value.m128_f32[0], columns[0].value.m128_f32[2]);
	physlib_triangle_plane_swap_terms(columns[2].value.m128_f32[1], columns[1].value.m128_f32[2]);
	__m128 const *normal_terms = normal;
	columns[0].value.m128_f32[k_physlib_triangle_face_normal_lane] = normal_terms->m128_f32[0];
	columns[1].value.m128_f32[k_physlib_triangle_face_normal_lane] = normal_terms->m128_f32[1];
	columns[2].value.m128_f32[k_physlib_triangle_face_normal_lane] = normal_terms->m128_f32[2];
	out->column(k_physlib_triangle_offset_column).value = _mm_setzero_ps();
	// Only the edge opposite corner 0 needs an offset. Its distance from that corner is the altitude.
	columns[k_physlib_triangle_offset_column].value.m128_f32[0] = -(measures->double_area * measures->inverse_edge_lengths[0]);
}

#define CORNER_FLIP(axis) (1 << (k_physlib_box_corner_bit_shift + _physlib_box_axis_##axis))

/* Masks that turn the key of one box corner into the key of another. Box contact tests use them to try the
   four corners of a face. XOR switches x (0x10), y (0x20) or z (0x40) to the opposite side of the box.
   The caller skips flips that change the face's fixed coordinate. Zero keeps the starting corner. */
extern const unsigned short g_physlib_box_corner_flip_table[k_physlib_box_corner_flip_table_size] =
{
	CORNER_FLIP(x) | CORNER_FLIP(z),
	CORNER_FLIP(x) | CORNER_FLIP(y),
	CORNER_FLIP(y) | CORNER_FLIP(z),
	CORNER_FLIP(x), CORNER_FLIP(y), CORNER_FLIP(z),
	0
};

#undef CORNER_FLIP

/* Collision queries clear the sign bit in each component to get its magnitude. */
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

/* Triangle queries and box edge tests share this mask for reversing normals. */
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};

// Copies the factor that turns a vector into a unit normal into all four lanes.
inline __m128 physlib_triangle_distance_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

__m128 g_physlib_zero_vector;

// These tables choose which edges to test when the point projects outside the face tolerance.
// A mask with one bit per corner indexes choices. Each set bit marks a corner whose weight passes the
// tolerance test. One bit selects a corner (0 to 2) and both adjoining edges. Two bits select the edge
// opposite corner 0, 1 or 2, encoded as -8, -7 or -6. Adding 8 to a negative choice gives i, and the edge
// joins corners indices[i] and indices[i + 2]. A mask of 7 skips the table. A mask of 0 maps to -1, so
// the edge lookup reads indices[7] and indices[9], both of which select corner 0.
const s_triangle_corner_tables g_triangle_corner_tables =
{
	{-1, 0, 1, -6, 2, -7, -8, -1},
	{2, 0, 1, 2, 0, 0, 0, 0, 0, 0}
};

// Returns the reciprocal square root of the first component in all four lanes.
// One Newton step refines the initial estimate.
__forceinline __m128 physlib_triangle_distance_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, k_physlib_splat_x);
}

#define k_physlib_triangle_weight_margin 0.001f
#define k_physlib_triangle_weight_sum_with_margin 1.001f

// Writes the distance and normal from the triangle to the point. Returns 0 for a projection
// within the face tolerance or 1 for the nearest point on the candidate edges or corners.
// Within the face tolerance, the distance is perpendicular to the face even just beyond an edge.
// terms holds the four numbers that physlib_triangle_prepare_barycentric_terms writes for the same corners.
// The normal faces the query point. At zero face distance the cross product keeps its sign.
// @retail 0x308d90
int __cdecl physlib_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms, s_physlib_point_triangle_distance *out)
{
	// The edges to corners 0 and 2 start at corner 1, as in physlib_triangle_prepare_barycentric_terms.
	// The vector to_corner points from the query point to corner 1.
	__m128 const edge_to_corner_0 = _mm_sub_ps(corners[0], corners[1]);
	__m128 const to_corner = _mm_sub_ps(corners[1], *point);
	float const along_0 = physlib_vector_dot3(to_corner, edge_to_corner_0);
	__m128 const edge_to_corner_2 = _mm_sub_ps(corners[2], corners[1]);
	float const along_2 = physlib_vector_dot3(to_corner, edge_to_corner_2);
	float const u = along_2 * terms[2] - along_0 * terms[1];
	float const v = along_0 * terms[2] - along_2 * terms[0];
	// u and v are the weights of corners 0 and 2. The three weights sum to one, so corner 1 has the rest.
	// The union lets one comparison test all three weights. A margin of 0.001 on each weight
	// lets points just beyond an edge count as face hits.
	union
	{
		__m128 vector;
		float terms[k_physlib_matrix_lane_count];
	} weights;
	weights.terms[0] = u + k_physlib_triangle_weight_margin;
	weights.terms[1] = k_physlib_triangle_weight_sum_with_margin - u - v;
	weights.terms[2] = v + k_physlib_triangle_weight_margin;
	weights.terms[3] = k_physlib_triangle_weight_margin;
	int const passing_weight_mask = _mm_movemask_ps(_mm_cmplt_ps(g_physlib_zero_vector, weights.vector)) &
		s_triangle_corner_tables::k_all_corner_weights;
	if (passing_weight_mask == s_triangle_corner_tables::k_all_corner_weights)
	{
		__m128 const normal = physlib_triangle_distance_cross3(edge_to_corner_0, edge_to_corner_2);
		// The original stores the cross product before replacing it with the unit normal.
		out->normal = normal;
		__m128 const scaled = _mm_mul_ps(physlib_triangle_distance_splat(terms[3]), normal);
		float const distance = physlib_vector_dot3(scaled, to_corner);
		out->normal = scaled;
		out->distance = distance;
		if (distance > 0.0f)
		{
			out->normal = _mm_xor_ps(scaled, *(__m128 const *)g_physlib_vector_sign_mask);
		}
		else
		{
			out->distance = -distance;
		}
		return 0;
	}

	// A negative entry selects two endpoints. Adding 8 gives the index into the corner table.
	// They form one edge unless the entry is -1, which selects corner 0 twice.
	int index = g_triangle_corner_tables.choices[passing_weight_mask];
	if (index < 0)
	{
		index += s_triangle_corner_tables::k_weight_mask_count;
		__m128 nearest;
		physlib_segment_find_closest_point(*point,
			corners[g_triangle_corner_tables.indices[index + 2]],
			corners[g_triangle_corner_tables.indices[index]], nearest);
		__m128 const offset = _mm_sub_ps(*point, nearest);
		__m128 const squares = _mm_mul_ps(offset, offset);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
		__m128 const inverse = physlib_triangle_distance_inverse_sqrt(length_squared);
		out->normal = _mm_mul_ps(inverse, offset);
		out->distance = physlib_triangle_distance_first_lane(_mm_mul_ss(length_squared, inverse));
		return 1;
	}

	// One weight passed. Test both edges meeting at that corner and take the nearer point.
	__m128 first;
	physlib_segment_find_closest_point(*point, corners[index], corners[g_triangle_corner_tables.indices[index + 2]], first);
	__m128 second;
	physlib_segment_find_closest_point(*point, corners[g_triangle_corner_tables.indices[index]], corners[index],
		second);
	__m128 const first_offset = _mm_sub_ps(*point, first);
	__m128 const second_offset = _mm_sub_ps(*point, second);
	float const first_squared = physlib_vector_dot3(first_offset, first_offset);
	float const second_squared = physlib_vector_dot3(second_offset, second_offset);
	if (first_squared < second_squared)
	{
		float const inverse = 1.0f / (float)sqrt(first_squared);
		out->distance = first_squared * inverse;
		out->normal = _mm_mul_ps(physlib_triangle_distance_splat(inverse), first_offset);
	}
	else
	{
		float const inverse = 1.0f / (float)sqrt(second_squared);
		out->distance = second_squared * inverse;
		out->normal = _mm_mul_ps(physlib_triangle_distance_splat(inverse), second_offset);
	}
	return 1;
}
