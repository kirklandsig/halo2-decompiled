// @flags /O2 /GL-
// Havok (third-party physics library): triangle and segment queries: the
// point of a segment closest to a given point, with which part of the segment
// it is; the terms that solve for a point's weights in a triangle's plane; a
// triangle's edge and area measures; its weighted edge planes as a matrix;
// and the closest point of a triangle to a point.
#include "havok_triangle_distance.h"
#include <math.h>
#include <xmmintrin.h>

// three-term dot product of two vectors
inline void havok_triangle_projection_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	_mm_store_ss(result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
}

// out: start (returns 8) when the point projects before it, end (returns 4)
// when it projects past it, else the projection itself (returns 0)
// @retail 0x308830
long __cdecl havok_segment_find_closest_point(__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out)
{
	__m128 const b = start;
	__m128 const direction = _mm_sub_ps(end, b);
	float along;
	havok_triangle_projection_store_dot3(&along, direction, _mm_sub_ps(b, point));
	float length_squared;
	havok_triangle_projection_store_dot3(&length_squared, direction, direction);
	if ((along = -along) <= 0.0f)
	{
		out = b;
		return 8;
	}
	if (along >= length_squared)
	{
		out = _mm_add_ps(b, direction);
		return 4;
	}
	__m128 const single = _mm_set_ss(along / length_squared);
	out = _mm_add_ps(b, _mm_mul_ps(_mm_shuffle_ps(single, single, 0), direction));
	return 0;
}

// the cross product of two vectors' first three terms
inline __m128 havok_triangle_distance_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// a vector's first term
inline float havok_triangle_distance_first_lane(__m128 v)
{
	float result;
	_mm_store_ss(&result, v);
	return result;
}

// a triangle's two edges from its second corner, as the terms that solve for
// a point's weights in its plane: the edges' squared lengths and their dot
// product over the determinant, then one over the length of their cross
// product
// (the parentheses around the products and the first result are kept: VC
// schedules a parenthesised float term as written, and retail's divide and
// first store follow that order)
// @retail 0x308910
void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out)
{
	float length_b_squared;
	float edges_dot;
	float length_a_squared;
	__m128 const edge_a = _mm_sub_ps(corners[0], corners[1]);
	__m128 const edge_b = _mm_sub_ps(corners[2], corners[1]);
	havok_triangle_projection_store_dot3(&length_a_squared, edge_a, edge_a);
	havok_triangle_projection_store_dot3(&length_b_squared, edge_b, edge_b);
	havok_triangle_projection_store_dot3(&edges_dot, edge_b, edge_a);
	double const inverse = 1.0f / ((length_b_squared * length_a_squared) - (edges_dot * edges_dot));
	__m128 const normal = havok_triangle_distance_cross3(edge_a, edge_b);
	out[0] = inverse * length_a_squared;
	__m128 const squares = _mm_mul_ps(normal, normal);
	out[1] = (inverse * length_b_squared);
	out[2] = inverse * edges_dot;
	out[3] = 1.0f / havok_triangle_distance_first_lane(_mm_sqrt_ss(_mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares))));
}

struct s_havok_triangle_measures
{
	float inverse_edge_lengths[3];
	float inverse_double_area;
	float double_area;
};

// each inverse length is the estimate refined by one Newton step
// @retail 0x308a50
void __cdecl havok_triangle_get_normalization_factors(__m128 const *vertices, s_havok_triangle_measures *measures)
{
	__m128 const edge_0 = _mm_sub_ps(vertices[2], vertices[1]);
	__m128 const edge_2 = _mm_sub_ps(vertices[0], vertices[2]);
	__m128 const edge_1 = _mm_sub_ps(vertices[1], vertices[0]);

	__m128 squares = _mm_mul_ps(edge_0, edge_0);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	__m128 estimate = _mm_rsqrt_ss(sum);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float first_inverse_length;
	_mm_store_ss(&first_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[0] = first_inverse_length;

	squares = _mm_mul_ps(edge_2, edge_2);
	sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	estimate = _mm_rsqrt_ss(sum);
	correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float second_inverse_length;
	_mm_store_ss(&second_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[1] = second_inverse_length;

	squares = _mm_mul_ps(edge_1, edge_1);
	sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	estimate = _mm_rsqrt_ss(sum);
	correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, estimate), estimate));
	float third_inverse_length;
	_mm_store_ss(&third_inverse_length, _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction));
	measures->inverse_edge_lengths[2] = third_inverse_length;

	__m128 const normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(edge_0, edge_0, 0xc9), _mm_shuffle_ps(edge_2, edge_2, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(edge_0, edge_0, 0xd2), _mm_shuffle_ps(edge_2, edge_2, 0xc9)));
	squares = _mm_mul_ps(normal, normal);
	__m128 const area_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	float double_area;
	_mm_store_ss(&double_area, _mm_sqrt_ss(area_squared));
	measures->inverse_double_area = 1.0f / double_area;
	measures->double_area = double_area;
}

// the cross product of two vectors' first three terms
inline __m128 havok_triangle_plane_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// a vector of four copies of a float
inline __m128 havok_triangle_plane_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// two floats exchanged
inline void havok_triangle_plane_swap_terms(float &a, float &b)
{
	float const old_a = a;
	float const old_b = b;
	a = old_b;
	b = old_a;
}

// the weight of each edge, of the normal, and of the last row
struct s_havok_triangle_plane_weights
{
	float edges[3];
	float normal;
	float last;
};

// a vector set in place
struct s_havok_triangle_plane_row
{
	__m128 value;

	void set_cross(__m128 const &a, __m128 const &b) { value = havok_triangle_plane_cross3(a, b); }
};

struct s_havok_triangle_planes
{
	s_havok_triangle_plane_row rows[4];

	s_havok_triangle_plane_row &column(int index) { return rows[index]; }
};

// Builds the matrix of edge and face distances and writes the scaled triangle normal.
// @retail 0x308c20
void __cdecl havok_triangle_build_plane_matrix(__m128 const *corners, s_havok_triangle_plane_weights const *weights, s_havok_triangle_planes *out, __m128 *normal)
{
	__m128 const edge_0 = _mm_sub_ps(corners[2], corners[1]);
	__m128 const edge_1 = _mm_sub_ps(corners[0], corners[2]);
	__m128 const edge_2 = _mm_sub_ps(corners[1], corners[0]);
	__m128 const scaled_normal = _mm_mul_ps(havok_triangle_plane_splat(weights->normal), havok_triangle_plane_cross3(edge_0, edge_1));
	*normal = scaled_normal;
	__m128 const weighted_0 = _mm_mul_ps(havok_triangle_plane_splat(weights->edges[0]), edge_0);
	__m128 const weighted_1 = _mm_mul_ps(havok_triangle_plane_splat(weights->edges[1]), edge_1);
	__m128 const weighted_2 = _mm_mul_ps(havok_triangle_plane_splat(weights->edges[2]), edge_2);
	out->column(0).set_cross(weighted_0, scaled_normal);
	out->column(1).set_cross(weighted_1, scaled_normal);
	out->column(2).set_cross(weighted_2, scaled_normal);
	float *terms = (float *)out->rows;
	havok_triangle_plane_swap_terms(terms[4], terms[1]);
	havok_triangle_plane_swap_terms(terms[8], terms[2]);
	havok_triangle_plane_swap_terms(terms[9], terms[6]);
	float const *normal_terms = (float const *)normal;
	terms[3] = normal_terms[0];
	terms[7] = normal_terms[1];
	terms[11] = normal_terms[2];
	out->column(3).value = _mm_setzero_ps();
	terms[12] = -(weights->last * weights->edges[0]);
}

/* Box corner flips and the two SIMD masks used by the collision queries. */
extern const unsigned short g_havok_box_corner_flip_table[7] = {0x50, 0x30, 0x60, 0x10, 0x20, 0x40, 0x00};
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

/* the sign mask retail keeps once (verified at g_havok_vector_sign_mask), shared with
   src/havok_box_edge_normals.cpp */
extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// a vector of four copies of a float
inline __m128 havok_triangle_distance_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector of zeros the weights are compared with
__m128 g_havok_zero_vector;

// for each set of weights inside the triangle (a bit per corner), the corner
// to measure from (0 to 2), or the edge (-8 to -6), or -1
// corner indices: the corner before a corner at [i], and after it at [i + 2]
// The zero-mask path also reads entries 7 and 9.
const s_triangle_corner_tables g_triangle_corner_tables =
{
	{-1, 0, 1, -6, 2, -7, -8, -1},
	{2, 0, 1, 2, 0, 0, 0, 0, 0, 0}
};

// the dot product of two vectors' first three terms
__forceinline float havok_triangle_distance_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// one over the square root of the first term, refined by a Newton step, in
// all four terms
__forceinline __m128 havok_triangle_distance_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

// 0 when the point lies over the triangle (the normal faces the point), 1
// when it is nearest an edge or a corner
// @retail 0x308d90
int __cdecl havok_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms, s_havok_point_triangle_distance *out)
{
	__m128 const edge_0 = _mm_sub_ps(corners[0], corners[1]);
	__m128 const to_corner = _mm_sub_ps(corners[1], *point);
	float const along_0 = havok_triangle_distance_dot3(to_corner, edge_0);
	__m128 const edge_2 = _mm_sub_ps(corners[2], corners[1]);
	float const along_2 = havok_triangle_distance_dot3(to_corner, edge_2);
	float const u = along_2 * terms[2] - along_0 * terms[1];
	float const v = along_0 * terms[2] - along_2 * terms[0];
	union
	{
		__m128 vector;
		float terms[4];
	} weights;
	weights.terms[0] = u + 0.001f;
	weights.terms[1] = 1.001f - u - v;
	weights.terms[2] = v + 0.001f;
	weights.terms[3] = 0.001f;
	int const inside = _mm_movemask_ps(_mm_cmplt_ps(g_havok_zero_vector, weights.vector)) & 7;
	if (inside == 7)
	{
		__m128 const normal = havok_triangle_distance_cross3(edge_0, edge_2);
		out->normal = normal;
		__m128 const scaled = _mm_mul_ps(havok_triangle_distance_splat(terms[3]), normal);
		float const distance = havok_triangle_distance_dot3(scaled, to_corner);
		out->normal = scaled;
		out->distance = distance;
		if (distance > 0.0f)
		{
			out->normal = _mm_xor_ps(scaled, *(__m128 const *)g_havok_vector_sign_mask);
		}
		else
		{
			out->distance = -distance;
		}
		return 0;
	}
	int index = g_triangle_corner_tables.choices[inside];
	if (index < 0)
	{
		index += 8;
		__m128 nearest;
		havok_segment_find_closest_point(*point, corners[g_triangle_corner_tables.indices[index + 2]], corners[g_triangle_corner_tables.indices[index]], nearest);
		__m128 const offset = _mm_sub_ps(*point, nearest);
		__m128 const squares = _mm_mul_ps(offset, offset);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		__m128 const inverse = havok_triangle_distance_inverse_sqrt(length_squared);
		out->normal = _mm_mul_ps(inverse, offset);
		out->distance = havok_triangle_distance_first_lane(_mm_mul_ss(length_squared, inverse));
		return 1;
	}
	__m128 first;
	havok_segment_find_closest_point(*point, corners[index], corners[g_triangle_corner_tables.indices[index + 2]], first);
	__m128 second;
	havok_segment_find_closest_point(*point, corners[g_triangle_corner_tables.indices[index]], corners[index], second);
	__m128 const first_offset = _mm_sub_ps(*point, first);
	__m128 const second_offset = _mm_sub_ps(*point, second);
	float const first_squared = havok_triangle_distance_dot3(first_offset, first_offset);
	float const second_squared = havok_triangle_distance_dot3(second_offset, second_offset);
	if (first_squared < second_squared)
	{
		float const inverse = 1.0f / (float)sqrt(first_squared);
		out->distance = first_squared * inverse;
		out->normal = _mm_mul_ps(havok_triangle_distance_splat(inverse), first_offset);
	}
	else
	{
		float const inverse = 1.0f / (float)sqrt(second_squared);
		out->distance = second_squared * inverse;
		out->normal = _mm_mul_ps(havok_triangle_distance_splat(inverse), second_offset);
	}
	return 1;
}
