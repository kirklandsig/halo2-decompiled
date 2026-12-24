// @flags /O2 /GL- /GX
// Havok (third-party physics library): a convex shape made from a list of
// points and a list of planes: the points kept four to a block, each block
// holding the four x, then the four y, then the four z (the last block padded
// with copies of the last point), with the box around them as a centre and
// half extents.
#include "allocated_hull_shape.h"

void __cdecl function_2fe730(const void *points, long count, long stride, void *output);

struct info_2fdcf0
{
	long user_value;
	float radius;
	float const *points;
	long point_count;
	long field_10;
	plane_list_2fdcf0 planes;
};

// the points, `stride` bytes apart, kept in blocks of four, and the box
// around them
// @retail 0x2fdaa0
void c_shape_arrays::function_2fdaa0(float const *points, long stride, long count)
{
	long const padded = (count + 3) & ~3;
	blocks_2fdaa0 *const list = &blocks;
	point_count = count;
	list->resize(padded / 4);
	char const *point = (char const *)points;
	int i;
	for (i = 0; i < count; i++)
	{
		list->set_point(i, (float const *)point);
		point += stride;
	}
	point -= stride;
	for (; i < padded; i++)
	{
		float const *last = (float const *)point;
		list->data[i >> 2].x.m128_f32[i & 3] = last[0];
		list->data[i >> 2].y.m128_f32[i & 3] = last[1];
		list->data[i >> 2].z.m128_f32[i & 3] = last[2];
	}
	bounds_2fdaa0 bounds;
	function_2fe730(points, count, stride, &bounds);
	centre.set_add(bounds.lower, bounds.upper);
	centre.scale(0.5f);
	half_extents.set_sub(bounds.upper, bounds.lower);
	half_extents.scale(0.5f);
}

// @retail 0x2fdcf0
c_shape_arrays::c_shape_arrays(void const *source) :
	radius_shape_2de750(*(radius_info_2de750 const *)source)
{
	info_2fdcf0 const *info = (info_2fdcf0 const *)source;
	planes.assign(info->planes);
	function_2fdaa0(info->points, 0x10, info->point_count);
}

struct object_4802a8;
struct class_2df1c0
{
	object_4802a8 *function_2df1c0();
};

void *c_allocated_convex_shape::v3()
{
	return ((class_2df1c0 *)this)->function_2df1c0();
}

float c_allocated_convex_shape::reach(__m128 const &direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(&direction);
}

void c_allocated_convex_shape::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(ray, (body_2df110 const *)body, (collector_2df110 *)collector);
}

void *c_shape_arrays::v3()
{
	return ((c_shape_array_members *)this)->c_shape_array_members::v3();
}

void c_shape_arrays::get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::get_bounds((__m128 const *)transform, tolerance, (__m128 *)out);
}

answer_2fbb70 c_shape_arrays::cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const
{
	answer_2fbb70 result;
	result.value = ((c_shape_array_members const *)this)->c_shape_array_members::cast_ray((ray_2fd5c0 const *)ray, (hit_2fd5c0 *)hit).value;
	return result;
}

__m128 *c_shape_arrays::get_vertices(__m128 *out) const
{
	return ((c_shape_array_members const *)this)->c_shape_array_members::get_vertices(out);
}

void c_shape_arrays::get_support(__m128 const *direction, __m128 *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::get_support(direction, out);
}

void c_shape_arrays::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::gather(indices, count, out);
}

void c_shape_arrays::get_first_vertex(s_2fd230 *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::get_first_vertex(out);
}
