// @flags /O2 /GL-
// Havok (third-party physics library): an object holding a copy of a list of
// points, built from its description, and a triangle's description out as a
// free function.
#include "allocated_primitive_shapes.h"

// @retail 0x2fca10
points_2fca10::points_2fca10(points_info_2fca10 const &info) : shape_2de750(info)
{
	count = info.count;
	for (int i = 0; i < count; i++)
	{
		points[i] = info.points[i];
	}
}

struct s_2fcb70;

class triangle_2fcb70
{
public:
	void function_2fcb70(s_2fcb70 *out) const;
};

// @retail 0x2fca60
void __cdecl function_2fca60(triangle_2fcb70 const *object, s_2fcb70 *out)
{
	object->function_2fcb70(out);
}

void *points_2fca10::v3()
{
	return ((c_sphere_set_shape *)this)->c_sphere_set_shape::v3();
}

void points_2fca10::get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_bounds(
		(transform_2fc890 const *)transform, tolerance, (bounds_2fc890 *)out);
}

answer_2fbb70 points_2fca10::cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *out) const
{
	answer_2fbb70 result;
	result.value = ((c_sphere_set_shape const *)this)->c_sphere_set_shape::find_point(ray, (__m128 *)out).value;
	return result;
}

void points_2fca10::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::collect_hit(
		ray, (body_2fc980 const *)body, (collector_2fc980 *)collector);
}

descriptor_2fcb50 points_2fca10::get_descriptor() const
{
	return ((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_descriptor();
}

long *points_2fca10::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}
