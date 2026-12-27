/* A capsule built from a physics description keeps two local endpoints and a radius. */

#ifndef HAVOK_ALLOCATED_CAPSULE_H
#define HAVOK_ALLOCATED_CAPSULE_H

#include "havok_shape_base.h"
#include "havok_query_transform.h"
#if GAME_BUILD
#include "havok_shape_type_names.h"
#include "physics_part_tables.h"
#endif

/* The factory and constructor share this virtual table. The allocated capsule has the same layout
   as c_physics_capsule_shape in tag data, so its queries can use that class's methods. */
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
#if GAME_BUILD
	enum
	{
		k_havok_object_has_name_flag = 0x8000,
		k_havok_object_size_mask = 0x7fff,
		k_capsule_vertex_count = 2
	};
#endif

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	/* Each endpoint also holds the radius in its fourth component. */
	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);

#if GAME_BUILD
	/* The port removes any registered name and restores the allocation size before freeing the shape. */
	virtual ~c_havok_allocated_capsule()
	{
		if (size_and_flags & k_havok_object_has_name_flag)
		{
			size_and_flags &= (long)k_havok_object_size_mask;
			c_havok_allocated_capsule::set_name(0);
		}
	}

	/* Returns the full name length. If it reaches size, the copy has no terminator.
	   An unnamed capsule returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);

	/* The registry copies the name. A null name removes it. */
	virtual void set_name(char const *name);

	virtual void *get_type_descriptor();

	/* The base implementation ignores the object. */
	virtual void add_referenced_object(unsigned long object);
	virtual long shape_kind() const { return _havok_shape_type_capsule; }

	/* Writes the world bounds expanded by the radius and tolerance. */
	virtual void get_bounds(
		struct s_havok_shape_transform const &transform, float tolerance,
		struct s_havok_shape_bounds &out) const;

	/* Returns the larger endpoint projection plus the radius. */
	virtual float reach(__m128 const *direction) const;

	/* Returns true if the segment hits the capsule and writes the entry fraction and outward normal to hit.
	   Starts inside miss. Only a side hit can count at fraction 1. */
	virtual struct s_havok_sphere_cast_answer cast_ray(
		struct s_havok_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;

	/* Reports a hit with the body key and a world-space normal. */
	virtual void collect_hit(
		void const *query, struct s_havok_hit_body_view const *body,
		class c_havok_ray_hit_collector *collector) const;

	/* The descriptor gives the endpoint count and byte stride. get_vertex_storage returns the
	   address of the first endpoint for every index. */
	virtual struct s_havok_shape_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);

	/* Selects the farther endpoint, the second on a tie. The fourth lane encodes its byte offset. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;

	/* Fetches count endpoints by byte offset from the first. Each result carries its offset
	   in the low 16 bits of the fourth lane, as in get_support. */
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;

	/* Writes the second endpoint to out as the initial support vertex. */
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_limit() const { return k_capsule_vertex_count; }
#endif
};

#if GAME_BUILD
CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, radius) == offsetof(c_physics_capsule_shape, radius));
CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, first) == offsetof(c_physics_capsule_shape, endpoint_a));
CHECK_LAYOUT(offsetof(c_havok_allocated_capsule, second) == offsetof(c_physics_capsule_shape, endpoint_b));
CHECK_SIZE(c_havok_allocated_capsule, sizeof(c_physics_capsule_shape));
#endif

#endif
