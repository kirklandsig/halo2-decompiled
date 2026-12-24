// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-only object from its
// description.
#include "havok_shape_base.h"
#if GAME_BUILD // for the table's slots below
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* as havok_sphere_vertices.cpp has it */
struct s_havok_sphere_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_sphere_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};
#endif

class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);
#if GAME_BUILD
	/* The physics calls a shape through its table, so the whole game needs retail's 16 slots (0x455418): the
	   destructor and the tag sphere's fifteen (c_part_a, table 0x4554c0). verified at 0x455418 */
	/* 0x244930: a sphere that was given a name gives it up, and the block's size loses the name's bit */
	virtual ~c_havok_allocated_sphere()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			part()->c_part_registry::v2(0);
		}
	}
	virtual unsigned int v1(char *buffer, unsigned int size) { return part()->c_part_registry::v1(buffer, size); }
	virtual void v2(char const *name) { part()->c_part_registry::v2(name); }
	virtual void *v3() { return part()->c_part_a::v3(); }
	virtual void v4(dword value) { part()->c_part_registry::v4(value); }
	virtual long shape_kind() const { return part()->c_part_a::shape_kind(); }
	virtual void get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
	{
		part()->c_part_a::get_bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const { return part()->c_radius_part::reach(direction); }
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
	{
		return part()->c_part_a::cast_ray(segment, hit);
	}
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		part()->c_radius_part::collect_hit(query, body, collector);
	}
	virtual s_havok_sphere_vertex_layout get_descriptor() const { return part()->c_part_a::get_descriptor(); }
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_part_a::get_vertices(out); }
	virtual void get_support(__m128 const *direction, __m128 *out) const { part()->c_part_a::get_support(direction, out); }
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		part()->c_part_a::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { part()->c_part_a::get_first_vertex(out); }
	virtual long vertex_count() const { return part()->c_part_a::vertex_count(); }

private:
	c_part_a *part() const
	{
		typedef char assert_same_places[offsetof(c_havok_allocated_sphere, radius) == offsetof(c_part_a, radius) &&
			sizeof(c_havok_allocated_sphere) == sizeof(c_part_a) ? 1 : -1];
		return (c_part_a *)(void *)this;
	}
#endif
};

// Represents a sphere on the heap, built from a description.
// @retail 0x2deff0
c_havok_allocated_sphere::c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
}
