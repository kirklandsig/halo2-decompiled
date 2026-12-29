// @flags /O2 /GL-
// The physics library builds a box shape on the heap. Most queries here go to c_box_shape, which
// has the same layout. get_first_vertex uses c_shape_first_vector.
#include "allocated_primitive_shapes.h"

// Takes the user value, the radius and the half extents from the description. The fourth component of the
// half extents holds the smallest of the three. physlib_box_box_agent_create uses it to choose the general convex agent
// for thin boxes. It is written twice to match the original's code.
// @retail 0x2fe6d0
c_physlib_allocated_box::c_physlib_allocated_box(s_physlib_rounded_primitive_settings const &info) : c_physlib_rounded_shape_base(info)
{
	half_extents = info.first;
	float smallest = half_extents.m128_f32[0] < half_extents.m128_f32[1] ? half_extents.m128_f32[0] : half_extents.m128_f32[1];
	float &w = half_extents.m128_f32[3];
	w = smallest;
	if (smallest > half_extents.m128_f32[2])
	{
		smallest = half_extents.m128_f32[2];
	}
	w = smallest;
}

void *c_physlib_allocated_box::get_type_descriptor()
{
	return ((c_box_shape *)this)->c_box_shape::get_type_descriptor();
}

void c_physlib_allocated_box::get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	((c_box_shape const *)this)->c_box_shape::get_bounds(transform, tolerance, (s_physlib_convex_shape_bounds *)out);
}

c_physlib_ray_test_result c_physlib_allocated_box::cast_ray(s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *out) const
{
	c_physlib_ray_test_result result;
	result.value = ((c_box_shape const *)this)->c_box_shape::cast_ray(
		(s_physlib_convex_ray_input const *)ray, (s_physlib_convex_ray_output *)out).value;
	return result;
}

__m128 *c_physlib_allocated_box::get_vertices(__m128 *out) const
{
	return ((c_box_shape const *)this)->c_box_shape::get_vertices(out);
}

void c_physlib_allocated_box::get_support(__m128 const *direction, __m128 *out) const
{
	((c_box_shape const *)this)->c_box_shape::get_support(direction, out);
}

void c_physlib_allocated_box::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_box_shape const *)this)->c_box_shape::gather(indices, count, out);
}

void c_physlib_allocated_box::get_first_vertex(s_physlib_first_shape_vertex *out) const
{
	((c_shape_first_vector const *)this)->get_first_vertex((__m128 *)out);
}
