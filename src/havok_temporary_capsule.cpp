// @flags /O2 /GL-
// A temporary capsule starts with one reference and stores its radius in the fourth
// component of both endpoints. In the whole-game build it also passes the shape queries on to
// c_physics_capsule_shape, the capsule of the physics models.

#include "counted_reference_objects.h"

// Copies the two endpoints and puts the radius into the fourth component of each.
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

CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, radius) == offsetof(c_physics_capsule_shape, radius));
CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, first_point) == offsetof(c_physics_capsule_shape, endpoint_a));
CHECK_LAYOUT(offsetof(c_havok_temporary_capsule, second_point) == offsetof(c_physics_capsule_shape, endpoint_b));
CHECK_SIZE(c_havok_temporary_capsule, sizeof(c_physics_capsule_shape));

static inline c_physics_capsule_shape *temporary_capsule_as_physics_capsule(c_havok_temporary_capsule const *capsule)
{
	return (c_physics_capsule_shape *)(void *)capsule;
}

/* Returns the capsule type descriptor. Slot 3 obtains it through havok_capsule_get_type. */
void *c_havok_temporary_capsule::get_type_descriptor()
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_type_descriptor();
}

/* Writes the transformed capsule's bounding box to out in slot 6.
   Slot 7 gives the capsule's reach along the requested direction. */
void c_havok_temporary_capsule::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::get_bounds(transform, tolerance, out);
}

float c_havok_temporary_capsule::reach(__m128 const *direction) const
{
	return temporary_capsule_as_physics_capsule(this)->c_radius_part::reach(direction);
}

/* Returns true if the segment hits the capsule and writes the hit fraction and outward normal to hit.
   Slot 8 uses havok_capsule_cast_segment. Slot 9 reports a hit to the collector through
   havok_shape_report_hit. */
s_havok_sphere_cast_answer c_havok_temporary_capsule::cast_ray(s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return temporary_capsule_as_physics_capsule(this)->c_physics_capsule_shape::cast_ray(segment, hit);
}

void c_havok_temporary_capsule::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	temporary_capsule_as_physics_capsule(this)->c_radius_part::collect_hit(query, body, collector);
}

/* Returns the capsule's vertex layout in slot 10.
   Slot 11 gives access to the vertex storage. Slot 12 finds the farthest point along a direction.
   Slot 13 copies vertices by byte offset. Slot 14 uses the second endpoint as the first vertex. */
s_havok_shape_vertex_layout c_havok_temporary_capsule::get_descriptor() const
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
