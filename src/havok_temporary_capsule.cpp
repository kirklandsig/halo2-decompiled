// @flags /O2 /GL-
// A temporary capsule starts with one reference and stores its radius in the fourth
// component of both endpoints.

#include "counted_reference_objects.h"

// @retail 0x2de0a0
c_havok_temporary_capsule::c_havok_temporary_capsule(void const *first, void const *second, real radius)
{
	this->radius = radius;
	first_point = *(__m128 const *)first;
	second_point = *(__m128 const *)second;
	/* The index stays in a local to match the original's code. */
	long index = 3;
	first_point.m128_f32[index] = radius;
	second_point.m128_f32[index] = radius;
}

#if GAME_BUILD
/* The temporary capsule forwards to the model capsule because their layouts agree from the radius onward. */
#include "layout_checks.h"
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* The descriptor layout must agree with havok_capsule_vertex_layout.cpp. */
struct s_havok_capsule_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_capsule_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, radius) == offsetof(c_physics_capsule_shape, radius));
CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, first_point) == offsetof(c_physics_capsule_shape, endpoint_a));
CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, second_point) == offsetof(c_physics_capsule_shape, endpoint_b));
CHECK_SIZE(c_havok_temporary_capsule, sizeof(c_physics_capsule_shape));

static inline c_physics_capsule_shape *temporary_capsule_as_physics_capsule(c_havok_temporary_capsule const *capsule)
{
	return (c_physics_capsule_shape *)(void *)capsule;
}

/* Slot 3 gets the capsule type through havok_capsule_get_type. */
void *c_havok_temporary_capsule::get_type_descriptor()
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_type_descriptor();
}

/* Slots 6 and 7 give the bounds and the reach along a direction. */
void c_havok_temporary_capsule::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_bounds(transform, tolerance, out);
}

float c_havok_temporary_capsule::reach(__m128 const *direction) const
{
	return temporary_capsule_as_physics_capsule(this)->c_radius_part::reach(direction);
}

/* Slots 8 and 9 use havok_capsule_cast_segment and havok_shape_report_hit. */
s_havok_sphere_cast_answer c_havok_temporary_capsule::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::cast_ray(segment, hit);
}

void c_havok_temporary_capsule::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	temporary_capsule_as_physics_capsule(this)->c_radius_part::collect_hit(query, body, collector);
}

/* Slots 10 through 14 provide the vertex layout, storage, support point, batch lookup and first vertex. */
s_havok_capsule_vertex_layout c_havok_temporary_capsule::get_descriptor() const
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_descriptor();
}

long *c_havok_temporary_capsule::get_vertex_storage(long index)
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_vertex_storage(index);
}

void c_havok_temporary_capsule::get_support(__m128 const *direction, __m128 *out) const
{
	temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_support(direction, out);
}

void c_havok_temporary_capsule::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::gather(offsets, count, out);
}

void c_havok_temporary_capsule::get_first_vertex(__m128 *out) const
{
	temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_first_vertex(out);
}
#endif
