// @flags /O2 /GL-
// Havok (third-party physics library): a capsule built from its two points and
// its radius, with one reference.
#include "counted_reference_objects.h"

// @retail 0x2de0a0
c_z_capsule_temp::c_z_capsule_temp(void const *first, void const *second, real radius)
{
	this->radius = radius;
	first_point = *(__m128 const *)first;
	second_point = *(__m128 const *)second;
	/* the component index stays in a local: writing 3 directly makes VC copy
	   `second` into ECX one instruction before retail does */
	long index = 3;
	first_point.m128_f32[index] = radius;
	second_point.m128_f32[index] = radius;
}

#if GAME_BUILD
/* The slots of the capsule's table (retail 0x455458), which the physics
   calls. Retail has the tag-placed segment's functions there (c_part_c,
   table 0x455500), so each slot hands the capsule, which has the same layout
   from the radius on, to the segment's function. */
#include <stddef.h>
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* as havok_capsule_vertex_layout.cpp has it */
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

typedef char assert_capsule_radius[(offsetof(c_z_capsule_temp, radius) == offsetof(c_part_c, radius)) ? 1 : -1];
typedef char assert_capsule_first_point[(offsetof(c_z_capsule_temp, first_point) == offsetof(c_part_c, endpoint_a)) ? 1 : -1];
typedef char assert_capsule_second_point[(offsetof(c_z_capsule_temp, second_point) == offsetof(c_part_c, endpoint_b)) ? 1 : -1];
typedef char assert_capsule_size[(sizeof(c_z_capsule_temp) == sizeof(c_part_c)) ? 1 : -1];

static inline c_part_c *capsule_segment(c_z_capsule_temp const *capsule)
{
	return (c_part_c *)(void *)capsule;
}

/* slot 3, retail havok_capsule_get_type */
void *c_z_capsule_temp::v3()
{
	return capsule_segment(this)->c_part_c::v3();
}

/* slot 6, retail 0x2de0f0 */
void c_z_capsule_temp::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	capsule_segment(this)->c_part_c::get_bounds(transform, tolerance, out);
}

/* slot 7, retail 0x2df0b0 */
float c_z_capsule_temp::reach(__m128 const *direction) const
{
	return capsule_segment(this)->c_radius_part::reach(direction);
}

/* slot 8, retail havok_capsule_cast_segment */
s_havok_sphere_cast_answer c_z_capsule_temp::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return capsule_segment(this)->c_part_c::cast_ray(segment, hit);
}

/* slot 9, retail havok_shape_report_hit */
void c_z_capsule_temp::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	capsule_segment(this)->c_radius_part::collect_hit(query, body, collector);
}

/* slot 10, retail 0x2ddca0 */
s_havok_capsule_vertex_layout c_z_capsule_temp::get_descriptor() const
{
	return capsule_segment(this)->c_part_c::get_descriptor();
}

/* slot 11, retail 0x2ddcc0 */
long *c_z_capsule_temp::get_vertex_storage(long index)
{
	return capsule_segment(this)->c_part_c::get_vertex_storage(index);
}

/* slot 12, retail 0x2ddd30 */
void c_z_capsule_temp::get_support(__m128 const *direction, __m128 *out) const
{
	capsule_segment(this)->c_part_c::get_support(direction, out);
}

/* slot 13, retail 0x2dddb0 */
void c_z_capsule_temp::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	capsule_segment(this)->c_part_c::gather(offsets, count, out);
}

/* slot 14, retail 0x1ee340 */
void c_z_capsule_temp::get_first_vertex(__m128 *out) const
{
	capsule_segment(this)->c_part_c::get_first_vertex(out);
}
#endif
