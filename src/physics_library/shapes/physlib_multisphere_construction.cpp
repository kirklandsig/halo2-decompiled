// @flags /O2 /GL-
// An allocated sphere set, a shape of up to eight spheres, copies its spheres from a description and uses the same
// bounds and ray tests as a sphere set in a physics model. Both expose the sphere array as vertex storage.

#include "allocated_primitive_shapes.h"
#include "physlib_shape_collection.h"

// Copies the spheres from the description. The shape has room for eight. The description's count is not checked.
// @retail 0x2fca10
c_physlib_allocated_sphere_set::c_physlib_allocated_sphere_set(s_physlib_sphere_set_info const &info) : c_physlib_shape_base(info)
{
	count = info.count;
	for (int i = 0; i < count; i++)
	{
		points[i] = info.points[i];
	}
}

// Returns the type descriptor shared by all sphere sets.
// Its only member describes the sphere array in the shape's creation data.
// This method and the methods through get_descriptor call the corresponding methods of a sphere set
// in a physics model. The two classes keep their count and spheres at the same offsets.
void *c_physlib_allocated_sphere_set::get_type_descriptor()
{
	return ((c_sphere_set_shape *)this)->c_sphere_set_shape::get_type_descriptor();
}

// Encloses the transformed spheres in a box expanded by the tolerance on every side.
void c_physlib_allocated_sphere_set::get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_bounds(
		(c_query_transform const *)transform, tolerance, (s_physlib_bounds *)out);
}

// Returns whether the ray enters a sphere before the cutoff in out.
// The model query takes the address of the first vector and fills the whole hit record.
c_physlib_ray_test_result c_physlib_allocated_sphere_set::cast_ray(s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *out) const
{
	c_physlib_ray_test_result result;
	result.value = ((c_sphere_set_shape const *)this)->c_sphere_set_shape::cast_ray(ray, &out->normal).value;
	return result;
}

// Reports the nearest entry before the collector's cutoff, with the sphere index and world normal.
void c_physlib_allocated_sphere_set::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_sphere_set_shape const *)this)->c_sphere_set_shape::collect_hit(
		ray, (s_physlib_multisphere_ray_body const *)body, (c_physlib_multisphere_hit_collector *)collector);
}

// get_descriptor gives the sphere count and byte stride. The shape supplies its own storage.
s_physlib_shape_vertex_layout c_physlib_allocated_sphere_set::get_descriptor() const
{
	return ((c_sphere_set_shape const *)this)->c_sphere_set_shape::get_descriptor();
}

// Both classes return the address of the first sphere regardless of the requested index.
// The allocated shape uses c_shape_first_vector for that operation.
long *c_physlib_allocated_sphere_set::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}
