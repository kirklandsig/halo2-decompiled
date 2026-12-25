// @flags /O2 /GL-
// An allocated sphere set copies its spheres from a description and uses the same bounds and
// ray tests as a sphere set in a physics model. This file also provides the triangle description callback.

#include "allocated_primitive_shapes.h"
#include "havok_multisphere_construction.h"

// The shape has room for eight spheres. The constructor copies the description's count without checking it.
// @retail 0x2fca10
c_havok_allocated_sphere_set::c_havok_allocated_sphere_set(s_havok_sphere_set_info const &info) : c_havok_shape_base(info)
{
	count = info.count;
	for (int i = 0; i < count; i++)
	{
		points[i] = info.points[i];
	}
}

struct s_havok_triangle_description;

class c_havok_triangle_description_source
{
public:
	void havok_triangle_export_description(s_havok_triangle_description *out) const;
};

// The triangle description includes the user value, radius and all three vertices.
// @retail 0x2fca60
void __cdecl havok_triangle_type_get_description(c_havok_triangle_description_source const *object, s_havok_triangle_description *out)
{
	object->havok_triangle_export_description(out);
}

void *c_havok_allocated_sphere_set::get_type_descriptor()
{
	return ((c_sphere_set_shape *)this)->c_sphere_set_shape::get_type_descriptor();
}

void c_havok_allocated_sphere_set::get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_bounds(
		(s_havok_multisphere_transform const *)transform, tolerance, (s_havok_multisphere_bounds *)out);
}

c_havok_ray_test_result c_havok_allocated_sphere_set::cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *out) const
{
	c_havok_ray_test_result result;
	result.value = ((c_sphere_set_shape const *)this)->c_sphere_set_shape::cast_ray(ray, (__m128 *)out).value;
	return result;
}

void c_havok_allocated_sphere_set::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::collect_hit(
		ray, (s_havok_multisphere_ray_body const *)body, (c_havok_multisphere_hit_collector *)collector);
}

s_havok_shape_vertex_layout c_havok_allocated_sphere_set::get_descriptor() const
{
	return ((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_descriptor();
}

long *c_havok_allocated_sphere_set::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}
