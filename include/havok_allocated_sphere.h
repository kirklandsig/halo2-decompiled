/* A sphere built from a physics description has one support vertex at its local origin. */

#ifndef HAVOK_ALLOCATED_SPHERE_H
#define HAVOK_ALLOCATED_SPHERE_H

#include "havok_shape_base.h"
#if GAME_BUILD
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"
#endif

/* The factory and constructor share this virtual table. The sphere uses the same layout and
   collision queries as a sphere stored in tag data. */
class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
#if GAME_BUILD
	enum
	{
		k_havok_object_has_name_flag = 0x8000,
		k_havok_object_size_mask = 0x7fff
	};
#endif

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);

#if GAME_BUILD
	/* The PC version removes any registered name and restores the allocation size before freeing the shape. */
	virtual ~c_havok_allocated_sphere()
	{
		if (size_and_flags & k_havok_object_has_name_flag)
		{
			size_and_flags &= (long)k_havok_object_size_mask;
			part()->c_part_registry::set_name(0);
		}
	}

	/* Copies the sphere's name and returns its full length. A name of size bytes or more leaves no terminator.
	   An unnamed sphere returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		return part()->c_part_registry::copy_name(buffer, size);
	}
	/* Registers a name for the sphere. A null name removes it. */
	virtual void set_name(char const *name) { part()->c_part_registry::set_name(name); }
	virtual void *get_type_descriptor() { return part()->c_physics_sphere_shape::get_type_descriptor(); }

	/* The base implementation ignores the object. */
	virtual void add_referenced_object(dword object) { part()->c_part_registry::add_referenced_object(object); }
	virtual long shape_kind() const { return part()->c_physics_sphere_shape::shape_kind(); }

	/* Writes the world bounds expanded by the radius and tolerance. */
	virtual void get_bounds(
		s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
	{
		part()->c_physics_sphere_shape::get_bounds(transform, tolerance, out);
	}

	/* Returns the radius. The sphere's center is at the origin, which projects to zero in every direction. */
	virtual float reach(__m128 const *direction) const { return part()->c_radius_part::reach(direction); }

	/* Returns true for entry fractions in [0, 1) and writes the fraction and outward normal in local space.
	   Tangencies and starts inside miss. A miss leaves hit untouched. */
	virtual s_havok_sphere_cast_answer cast_ray(
		s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const
	{
		return part()->c_physics_sphere_shape::cast_ray(segment, hit);
	}

	/* Reports a hit with the body key and a world-space normal. */
	virtual void collect_hit(
		void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		part()->c_radius_part::collect_hit(query, body, collector);
	}
	virtual s_havok_shape_vertex_layout get_descriptor() const
	{
		return part()->c_physics_sphere_shape::get_descriptor();
	}

	/* Writes the local center with the radius in its fourth component and returns out. */
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_physics_sphere_shape::get_vertices(out); }

	/* Writes the local origin as a zero vector for every direction.
	   The sphere has only one support vertex. gather writes count copies regardless of the indices. */
	virtual void get_support(__m128 const *direction, __m128 *out) const
	{
		part()->c_physics_sphere_shape::get_support(direction, out);
	}
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		part()->c_physics_sphere_shape::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { part()->c_physics_sphere_shape::get_first_vertex(out); }
	virtual long vertex_limit() const { return part()->c_physics_sphere_shape::vertex_limit(); }

private:
	c_physics_sphere_shape *part() const
	{
		CHECK_LAYOUT(offsetof(c_havok_allocated_sphere, radius) == offsetof(c_physics_sphere_shape, radius) &&
			sizeof(c_havok_allocated_sphere) == sizeof(c_physics_sphere_shape));
		return (c_physics_sphere_shape *)(void *)this;
	}
#endif
};

#endif
