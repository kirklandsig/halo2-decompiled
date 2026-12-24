// @flags /O2 /GL-
// Havok (third-party physics library): a box's constructor from its
// description: its half extents, with the smallest of them kept in the
// fourth component (w).
#include "allocated_primitive_shapes.h"

// @retail 0x2fe6d0
box_2fe6d0::box_2fe6d0(radius_info_2de750 const &info) : radius_shape_2de750(info)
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

void *box_2fe6d0::v3()
{
	return ((c_box_shape *)this)->c_box_shape::v3();
}

void box_2fe6d0::get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
{
	((c_box_shape const *)this)->c_box_shape::get_bounds(transform, tolerance, (box_2fcba0 *)out);
}

answer_2fbb70 box_2fe6d0::cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *out) const
{
	answer_2fbb70 result;
	result.value = ((c_box_shape const *)this)->c_box_shape::cast_ray(
		(ray_input_2fcc80 const *)ray, (ray_output_2fcc80 *)out).value;
	return result;
}

__m128 *box_2fe6d0::get_vertices(__m128 *out) const
{
	return ((c_box_shape const *)this)->c_box_shape::get_vertices(out);
}

void box_2fe6d0::get_support(__m128 const *direction, __m128 *out) const
{
	((c_box_shape const *)this)->c_box_shape::get_support(direction, out);
}

void box_2fe6d0::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_box_shape const *)this)->c_box_shape::gather(indices, count, out);
}

void box_2fe6d0::get_first_vertex(s_2fd230 *out) const
{
	((c_shape_first_vector const *)this)->get_first_vertex((__m128 *)out);
}
