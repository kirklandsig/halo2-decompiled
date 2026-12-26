/* A sphere built from a physics description has one support vertex at its local origin. */

#ifndef HAVOK_ALLOCATED_SPHERE_H
#define HAVOK_ALLOCATED_SPHERE_H

#if GAME_BUILD
#include "havok_shape_base.h"
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* The sphere reports one vertex with a stride of 16 bytes. */
struct s_havok_sphere_vertex_layout
{
	long kind;  /* Vertex count, one for a sphere. */
	bool flag;  /* Always true for a sphere. */
	long stride;  /* Bytes per vertex. */

	s_havok_sphere_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

/* The factory and constructor share this virtual table. The sphere uses the same layout and
   collision queries as a sphere stored in tag data. */
class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
	enum
	{
		_havok_memory_tag_shape = 0x22,
		k_havok_object_has_name_flag = 0x8000,
		k_havok_object_size_mask = 0x7fff
	};

	HAVOK_REFERENCED_NEW(_havok_memory_tag_shape)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);

	/* Remove any registered name and restore the allocation size before freeing the shape. */
	virtual ~c_havok_allocated_sphere()
	{
		if (memory_size & k_havok_object_has_name_flag)
		{
			memory_size &= (long)k_havok_object_size_mask;
			part()->c_part_registry::set_name(0);
		}
	}

	/* Returns the full length. A name of size bytes or more leaves no terminator.
	   An unnamed sphere returns zero and leaves the buffer untouched. Pass null to set_name to remove a name. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		return part()->c_part_registry::copy_name(buffer, size);
	}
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

	/* The origin projects to zero in every direction, so reach is the radius. */
	virtual float reach(__m128 const *direction) const { return part()->c_radius_part::reach(direction); }

	/* Returns true for entry fractions in [0, 1) and writes the fraction and outward normal in local space.
	   Tangencies and starts inside miss. A miss leaves hit untouched. */
	virtual s_havok_sphere_cast_answer cast_ray(
		s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
	{
		return part()->c_physics_sphere_shape::cast_ray(segment, hit);
	}

	/* Reports a hit with the body key and a world-space normal. */
	virtual void collect_hit(
		void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		part()->c_radius_part::collect_hit(query, body, collector);
	}
	virtual s_havok_sphere_vertex_layout get_descriptor() const
	{
		return part()->c_physics_sphere_shape::get_descriptor();
	}

	/* Writes the local center with the radius in its fourth component and returns out. */
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_physics_sphere_shape::get_vertices(out); }

	/* All support vertices are zero. Gather writes count copies regardless of the indices. */
	virtual void get_support(__m128 const *direction, __m128 *out) const
	{
		part()->c_physics_sphere_shape::get_support(direction, out);
	}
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
