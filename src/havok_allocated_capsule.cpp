// @flags /O2 /GL-
// Havok (third-party physics library): a capsule on the heap, built from a description: two end points and
// a radius.
#include "havok_shape_base.h"

#if GAME_BUILD
#include "havok_allocated_capsule.h"
#else
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
};
#endif

// The fourth term of each end point also holds the radius.
// @retail 0x2de750
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
	first = info.first;
	((float *)&first)[3] = info.radius;
	second = info.second;
	((float *)&second)[3] = info.radius;
}

#if GAME_BUILD
/* The original capsule uses the virtual functions of c_physics_capsule_shape and its bases. The PC version returns
   the shape kind and vertex count directly. The other queries can use the same functions as c_physics_capsule_shape
   because the two layouts agree from the user value onward. */
#include "layout_checks.h"
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* The descriptor matches the definition in havok_capsule_vertex_layout.cpp. */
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

CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, radius) == offsetof(c_physics_capsule_shape, radius));
CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, first) == offsetof(c_physics_capsule_shape, endpoint_a));
CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, second) == offsetof(c_physics_capsule_shape, endpoint_b));
CHECK_SIZE(c_havok_allocated_capsule, sizeof(c_physics_capsule_shape));

static inline c_physics_capsule_shape *heap_capsule_segment(c_havok_allocated_capsule const *capsule)
{
	return (c_physics_capsule_shape *)(void *)capsule;
}

unsigned int c_havok_allocated_capsule::copy_name(char *buffer, unsigned int size)
{
	return heap_capsule_segment(this)->c_part_registry::copy_name(buffer, size);
}

void c_havok_allocated_capsule::set_name(char const *name)
{
	heap_capsule_segment(this)->c_part_registry::set_name(name);
}

void *c_havok_allocated_capsule::get_type_descriptor()
{
	return heap_capsule_segment(this)->c_physics_capsule_shape::get_type_descriptor();
}

void c_havok_allocated_capsule::add_referenced_object(unsigned long object)
{
	heap_capsule_segment(this)->c_part_registry::add_referenced_object(object);
}

void c_havok_allocated_capsule::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	heap_capsule_segment(this)->c_physics_capsule_shape::get_bounds(transform, tolerance, out);
}

float c_havok_allocated_capsule::reach(__m128 const *direction) const
{
	return heap_capsule_segment(this)->c_radius_part::reach(direction);
}

s_havok_sphere_cast_answer c_havok_allocated_capsule::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return heap_capsule_segment(this)->c_physics_capsule_shape::cast_ray(segment, hit);
}

void c_havok_allocated_capsule::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	heap_capsule_segment(this)->c_radius_part::collect_hit(query, body, collector);
}

s_havok_capsule_vertex_layout c_havok_allocated_capsule::get_descriptor() const
{
	return heap_capsule_segment(this)->c_physics_capsule_shape::get_descriptor();
}

long *c_havok_allocated_capsule::get_vertex_storage(long index)
{
	return heap_capsule_segment(this)->c_physics_capsule_shape::get_vertex_storage(index);
}

void c_havok_allocated_capsule::get_support(__m128 const *direction, __m128 *out) const
{
	heap_capsule_segment(this)->c_physics_capsule_shape::get_support(direction, out);
}

void c_havok_allocated_capsule::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	heap_capsule_segment(this)->c_physics_capsule_shape::gather(offsets, count, out);
}

void c_havok_allocated_capsule::get_first_vertex(__m128 *out) const
{
	heap_capsule_segment(this)->c_physics_capsule_shape::get_first_vertex(out);
}
#endif
