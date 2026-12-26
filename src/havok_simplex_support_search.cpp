// @flags /O2 /GL-
// The penetration search finds the first three vertices of its simplex: a point, an edge, then a triangle.
// A support point is the farthest point of a shape in some direction. Each vertex is the difference of two
// support points, taken on the two shapes in opposite directions, in the first shape's frame.
// The first direction is the offset between the shapes. The second runs through the first vertex and the third
// at right angles to the edge.
#include <math.h>
#include "havok_simplex_support_vertex.h"
#include "havok_shape_penetration_test.h"
#include "havok_dot_products.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Up to this squared length the offset between the shapes is too short to give a direction.
#define k_shortest_offset_squared 0.001f

// Returns the length of the first three components.
inline float havok_simplex_support_length3(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(_mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares))));
	return result;
}

// Finds the vertex farthest from the given origin along an axis, searching both ways.
// A tie favors the supplied direction.
// @retail 0x3093e0
void c_havok_simplex_support_search::havok_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_havok_projected_support_point *out)
{
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_havok_vector_sign_mask);
	s_havok_shape_pair_support_view along;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(
		direction, (s_havok_shape_pair_support *)&along);
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(
		&opposite, (s_havok_shape_pair_support *)&out->support);
	float const along_distance = havok_vector_dot3(
		_mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), *origin), *direction);
	float const against_distance = havok_vector_dot3(
		_mm_sub_ps(_mm_sub_ps(out->support.first, out->support.second_placed), *origin), opposite);
	if (along_distance >= against_distance)
	{
		out->support = along;
		out->distance = along_distance;
	}
	else
	{
		out->distance = against_distance;
	}
}

// Adds the first simplex vertex from a pair of support points and tests whether they are close enough for a contact.
// The search runs from the second shape toward the first, using positive Y for a small offset.
// If the points are within k_penetration_tolerance, it fills in the penetration result and returns true.
// Otherwise it returns false and leaves the vertex for the next step.
// @retail 0x3094d0
c_havok_simplex_test_result c_havok_simplex_support_search::havok_simplex_add_first_vertex(s_havok_penetration_result *out)
{
	__m128 direction = _mm_xor_ps(position, *(__m128 const *)g_havok_vector_sign_mask);
	if (havok_vector_dot3(direction, direction) <= k_shortest_offset_squared)
	{
		direction.m128_f32[0] = 0.0f;
		direction.m128_f32[1] = 1.0f;
		direction.m128_f32[2] = 0.0f;
		direction.m128_f32[3] = 0.0f;
	}
	s_havok_shape_pair_support_view support;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(
		&direction, (s_havok_shape_pair_support *)&support);
	((c_havok_simplex_builder *)this)->add((s_havok_shape_pair_support const *)&support);
	__m128 const *difference = differences;
	if (havok_vector_dot3(*difference, *difference) <= k_penetration_tolerance * k_penetration_tolerance)
	{
		out->distance = havok_simplex_support_length3(_mm_load_ps(difference->m128_f32));
		out->direction = direction;
		out->point = support.first;
		out->weight = 0.5f;
		return true;
	}
	return false;
}

// Adds the second simplex vertex, which makes an edge. The search goes both ways along the line from the
// origin through the first vertex and keeps the candidate farther from that vertex.
// @retail 0x309610
void c_havok_simplex_support_search::havok_simplex_add_second_vertex()
{
	__m128 const *direction = differences;
	s_havok_shape_pair_support_view along;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(
		direction, (s_havok_shape_pair_support *)&along);
	__m128 const along_offset = _mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), differences[0]);
	float const along_distance_squared = havok_vector_dot3(along_offset, along_offset);
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_havok_vector_sign_mask);
	s_havok_shape_pair_support_view against;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(
		&opposite, (s_havok_shape_pair_support *)&against);
	__m128 const against_offset = _mm_sub_ps(_mm_sub_ps(against.first, against.second_placed), differences[0]);
	float const against_distance_squared = havok_vector_dot3(against_offset, against_offset);
	if (along_distance_squared >= against_distance_squared)
	{
		((c_havok_simplex_builder *)this)->add((s_havok_shape_pair_support const *)&along);
	}
	else
	{
		((c_havok_simplex_builder *)this)->add((s_havok_shape_pair_support const *)&against);
	}
}

// Refine the reciprocal square root once before scaling the direction to unit length.
__forceinline void havok_simplex_normalize_direction(__m128 &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), v);
}

// Adds the third simplex vertex, which makes a triangle. The search goes both ways along two axes at right
// angles to the edge and to each other, and keeps the largest projection.
// The first axis uses the two largest edge components by magnitude. The cross product gives the other.
// @retail 0x309700
void c_havok_simplex_support_search::havok_simplex_add_third_vertex()
{
	s_havok_simplex_vector const edge = _mm_sub_ps(differences[0], differences[1]);
	int smallest = 0;
	int second = 1;
	int third = 2;
	float least = fabsf(edge.value.m128_f32[0]);
	float const size_1 = fabsf(edge.value.m128_f32[1]);
	float const size_2 = fabsf(edge.value.m128_f32[2]);
	if (size_1 < least)
	{
		second = 0;
		least = size_1;
		smallest = 1;
	}
	if (size_2 < least)
	{
		third = smallest;
		smallest = 2;
	}
	s_havok_simplex_vector perpendicular;
	perpendicular.value.m128_f32[smallest] = 0.0f;
	perpendicular.value.m128_f32[second] = edge.value.m128_f32[third];
	perpendicular.value.m128_f32[third] = -edge.value.m128_f32[second];
	s_havok_simplex_vector second_perpendicular = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, 0xc9), _mm_shuffle_ps(perpendicular, perpendicular, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, 0xd2), _mm_shuffle_ps(perpendicular, perpendicular, 0xc9)));
	havok_simplex_normalize_direction(perpendicular.value);
	havok_simplex_normalize_direction(second_perpendicular.value);
	s_havok_projected_support_point first_support;
	havok_simplex_choose_farther_support(&perpendicular.value, differences, &first_support);
	s_havok_projected_support_point second_support;
	havok_simplex_choose_farther_support(&second_perpendicular.value, differences, &second_support);
	if (first_support.distance > second_support.distance)
	{
		((c_havok_simplex_builder *)this)->add((s_havok_shape_pair_support const *)&first_support);
	}
	else
	{
		((c_havok_simplex_builder *)this)->add((s_havok_shape_pair_support const *)&second_support);
	}
}
