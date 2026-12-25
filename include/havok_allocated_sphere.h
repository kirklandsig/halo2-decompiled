#ifndef HAVOK_ALLOCATED_SPHERE_H
#define HAVOK_ALLOCATED_SPHERE_H

#if GAME_BUILD
/* The factory and the constructor must see the same virtual functions. */
#include "havok_shape_base.h"
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* The descriptor matches the definition in havok_sphere_vertices.cpp. */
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

class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(0x22)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);
	/* The PC version supplies all 16 virtual functions expected by the physics code. The sphere has
	   its own destructor. The other 15 calls use c_physics_sphere_shape, the sphere in tag data, and its bases
	   because the two spheres have the same layout. */
	/* Bit 0x8000 of memory_size says that the sphere was given a name. The name is given up here, and the
	   bit is cleared so that the block is released with its true size. */
	virtual ~c_havok_allocated_sphere()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			part()->c_part_registry::set_name(0);
		}
	}
	virtual unsigned int copy_name(char *buffer, unsigned int size) { return part()->c_part_registry::copy_name(buffer, size); }
	virtual void set_name(char const *name) { part()->c_part_registry::set_name(name); }
	virtual void *get_type_descriptor() { return part()->c_physics_sphere_shape::get_type_descriptor(); }
	virtual void add_referenced_object(dword value) { part()->c_part_registry::add_referenced_object(value); }
	virtual long shape_kind() const { return part()->c_physics_sphere_shape::shape_kind(); }
	virtual void get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
	{
		part()->c_physics_sphere_shape::get_bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const { return part()->c_radius_part::reach(direction); }
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
	{
		return part()->c_physics_sphere_shape::cast_ray(segment, hit);
	}
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		part()->c_radius_part::collect_hit(query, body, collector);
	}
	virtual s_havok_sphere_vertex_layout get_descriptor() const { return part()->c_physics_sphere_shape::get_descriptor(); }
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_physics_sphere_shape::get_vertices(out); }
	virtual void get_support(__m128 const *direction, __m128 *out) const { part()->c_physics_sphere_shape::get_support(direction, out); }
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		part()->c_physics_sphere_shape::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { part()->c_physics_sphere_shape::get_first_vertex(out); }
	virtual long vertex_count() const { return part()->c_physics_sphere_shape::vertex_count(); }

private:
	c_physics_sphere_shape *part() const
	{
		CHECK_LAYOUT(offsetof(c_havok_allocated_sphere, radius) == offsetof(c_physics_sphere_shape, radius) &&
			sizeof(c_havok_allocated_sphere) == sizeof(c_physics_sphere_shape));
		return (c_physics_sphere_shape *)(void *)this;
	}
};
#endif

#endif
