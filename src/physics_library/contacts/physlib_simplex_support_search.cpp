// @flags /O2 /GL-
// The search for how deep two convex shapes penetrate each other grows a simplex, a set of up to four vertices,
// around the origin. This file finds the first three: a point, an edge, then a triangle.
// physlib_convex_query_penetration in physlib_convex_penetration_query.cpp calls these functions and adds the fourth.
// A support point is the farthest point of a shape in some direction. Each vertex is the difference of two
// support points, taken on the two shapes in opposite directions, in the first shape's frame.
// The first direction is the offset between the shapes. The second runs through the first vertex and the third
// at right angles to the edge.
#include "physlib_shuffle_orders.h"
#include <math.h>
#include "physlib_simplex_support_vertex.h"
#include "physlib_shape_penetration_test.h"
#include "physlib_dot_products.h"

// The mask flips the sign of each component.
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Up to this squared length the offset between the shapes is too short to give a direction.
#define k_shortest_offset_squared 0.001f

// Returns the length of the first three components.
inline float physlib_simplex_support_length3(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares))));
	return result;
}

// Find the farther support vertex along either direction of the axis and store it in out.
// Callers supply the first simplex vertex as the origin for measuring both projections.
// Store the larger projection in out->distance. It scales with the length of the direction vector.
// A tie favors the supplied direction.
// @retail 0x3093e0
void c_physlib_simplex_support_search::physlib_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_physlib_projected_support_point *out)
{
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_physlib_vector_sign_mask);
	s_physlib_shape_pair_support_view along;
	// The query and builder share the search state and take the three support vectors as plain __m128 values.
	((c_physlib_pair_support_query *)this)->physlib_pair_get_support_points(
		direction, (s_physlib_shape_pair_support *)&along);
	((c_physlib_pair_support_query *)this)->physlib_pair_get_support_points(
		&opposite, (s_physlib_shape_pair_support *)&out->support);
	float const along_distance = physlib_vector_dot3(
		_mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), *origin), *direction);
	float const against_distance = physlib_vector_dot3(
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

// Adds the first simplex vertex and returns true if the two support points are within k_penetration_tolerance.
// On success it fills in the penetration result. Otherwise it returns false and leaves the vertex for the next step.
// The search runs from the second shape toward the first, using positive Y for a small offset.
// @retail 0x3094d0
c_physlib_simplex_test_result c_physlib_simplex_support_search::physlib_simplex_add_first_vertex(s_physlib_penetration_result *out)
{
	__m128 direction = _mm_xor_ps(position, *(__m128 const *)g_physlib_vector_sign_mask);
	if (physlib_vector_dot3(direction, direction) <= k_shortest_offset_squared)
	{
		direction.m128_f32[0] = 0.0f;
		direction.m128_f32[1] = 1.0f;
		direction.m128_f32[2] = 0.0f;
		direction.m128_f32[3] = 0.0f;
	}
	s_physlib_shape_pair_support_view support;
	((c_physlib_pair_support_query *)this)->physlib_pair_get_support_points(
		&direction, (s_physlib_shape_pair_support *)&support);
	((c_physlib_simplex_builder *)this)->add((s_physlib_shape_pair_support const *)&support);
	__m128 const *difference = differences;
	if (physlib_vector_dot3(*difference, *difference) <= k_penetration_tolerance * k_penetration_tolerance)
	{
		out->distance = physlib_simplex_support_length3(_mm_load_ps(difference->m128_f32));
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
void c_physlib_simplex_support_search::physlib_simplex_add_second_vertex()
{
	__m128 const *direction = differences;
	s_physlib_shape_pair_support_view along;
	((c_physlib_pair_support_query *)this)->physlib_pair_get_support_points(
		direction, (s_physlib_shape_pair_support *)&along);
	__m128 const along_offset = _mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), differences[0]);
	float const along_distance_squared = physlib_vector_dot3(along_offset, along_offset);
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_physlib_vector_sign_mask);
	s_physlib_shape_pair_support_view against;
	((c_physlib_pair_support_query *)this)->physlib_pair_get_support_points(
		&opposite, (s_physlib_shape_pair_support *)&against);
	__m128 const against_offset = _mm_sub_ps(_mm_sub_ps(against.first, against.second_placed), differences[0]);
	float const against_distance_squared = physlib_vector_dot3(against_offset, against_offset);
	if (along_distance_squared >= against_distance_squared)
	{
		((c_physlib_simplex_builder *)this)->add((s_physlib_shape_pair_support const *)&along);
	}
	else
	{
		((c_physlib_simplex_builder *)this)->add((s_physlib_shape_pair_support const *)&against);
	}
}

// Scale the direction to unit length. Refine the reciprocal square root once to get the scale.
__forceinline void physlib_simplex_normalize_direction(__m128 &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), v);
}

// Adds the third simplex vertex, which makes a triangle. The search goes both ways along two axes at right
// angles to the edge and to each other, and keeps the largest projection.
// The first axis uses the two largest edge components by magnitude. The cross product gives the other.
// @retail 0x309700
void c_physlib_simplex_support_search::physlib_simplex_add_third_vertex()
{
	s_physlib_simplex_vector const edge = _mm_sub_ps(differences[0], differences[1]);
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

	// Dropping the smallest component leaves the other two to form a perpendicular.
	s_physlib_simplex_vector perpendicular;
	perpendicular.value.m128_f32[smallest] = 0.0f;
	perpendicular.value.m128_f32[second] = edge.value.m128_f32[third];
	perpendicular.value.m128_f32[third] = -edge.value.m128_f32[second];
	s_physlib_simplex_vector second_perpendicular = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, k_shuffle_yzx), _mm_shuffle_ps(perpendicular, perpendicular, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, k_shuffle_zxy), _mm_shuffle_ps(perpendicular, perpendicular, k_shuffle_yzx)));
	physlib_simplex_normalize_direction(perpendicular.value);
	physlib_simplex_normalize_direction(second_perpendicular.value);

	// Each axis contributes its farther support. A tie between axes favors the second.
	s_physlib_projected_support_point first_support;
	physlib_simplex_choose_farther_support(&perpendicular.value, differences, &first_support);
	s_physlib_projected_support_point second_support;
	physlib_simplex_choose_farther_support(&second_perpendicular.value, differences, &second_support);
	if (first_support.distance > second_support.distance)
	{
		((c_physlib_simplex_builder *)this)->add((s_physlib_shape_pair_support const *)&first_support.support);
	}
	else
	{
		((c_physlib_simplex_builder *)this)->add((s_physlib_shape_pair_support const *)&second_support.support);
	}
}
