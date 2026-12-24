// @flags /O2 /GL- /GX
// Havok (third-party physics library): a convex shape made from a list of
// points and a list of planes: the points kept four to a block, each block
// holding the four x, then the four y, then the four z (the last block padded
// with copies of the last point), with the box around them as a centre and
// half extents.
#include "allocated_hull_shape.h"

void __cdecl havok_compute_strided_point_bounds(const void *points, long count, long stride, void *output);

struct s_havok_hull_creation_info
{
	long user_value;
	float radius;
	float const *points;
	long point_count;
	long field_10;
	s_havok_hull_plane_view planes;
};

// the points, `stride` bytes apart, kept in blocks of four, and the box
// around them
// @retail 0x2fdaa0
void c_shape_arrays::havok_hull_set_vertices(float const *points, long stride, long count)
{
	long const padded = (count + 3) & ~3;
	s_havok_hull_vertex_array *const list = &blocks;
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
	s_havok_hull_bounds bounds;
	havok_compute_strided_point_bounds(points, count, stride, &bounds);
	centre.set_add(bounds.lower, bounds.upper);
	centre.scale(0.5f);
	half_extents.set_sub(bounds.upper, bounds.lower);
	half_extents.scale(0.5f);
}

// @retail 0x2fdcf0
c_shape_arrays::c_shape_arrays(void const *source) :
	c_havok_rounded_shape_base(*(s_havok_rounded_primitive_settings const *)source)
{
	s_havok_hull_creation_info const *info = (s_havok_hull_creation_info const *)source;
	planes.assign(info->planes);
	havok_hull_set_vertices(info->points, 0x10, info->point_count);
}

struct s_havok_rounded_shape_type;
struct c_havok_shape_descriptor_provider
{
	s_havok_rounded_shape_type *havok_radius_shape_get_type();
};

void *c_allocated_convex_shape::v3()
{
	return ((c_havok_shape_descriptor_provider *)this)->havok_radius_shape_get_type();
}

float c_allocated_convex_shape::reach(__m128 const &direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(&direction);
}

void c_allocated_convex_shape::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(ray, (s_havok_hit_body_view const *)body, (c_havok_ray_hit_collector *)collector);
}

void *c_shape_arrays::v3()
{
	return ((c_shape_array_members *)this)->c_shape_array_members::v3();
}

void c_shape_arrays::get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::get_bounds((__m128 const *)transform, tolerance, (__m128 *)out);
}

c_havok_ray_test_result c_shape_arrays::cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
{
	c_havok_ray_test_result result;
	result.value = ((c_shape_array_members const *)this)->c_shape_array_members::cast_ray((s_havok_hull_ray const *)ray, (s_havok_hull_ray_hit *)hit).value;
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

void c_shape_arrays::get_first_vertex(s_havok_first_shape_vertex *out) const
{
	((c_shape_array_members const *)this)->c_shape_array_members::get_first_vertex(out);
}
