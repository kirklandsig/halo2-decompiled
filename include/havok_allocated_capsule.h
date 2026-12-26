/* A capsule built from a physics description keeps two local endpoints and a radius. */

#ifndef HAVOK_ALLOCATED_CAPSULE_H
#define HAVOK_ALLOCATED_CAPSULE_H

#if GAME_BUILD
#include "havok_shape_base.h"

/* The factory and constructor share this virtual table. Queries use the capsule stored in tag data
   as a view of the allocated shape. */
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	enum
	{
		_havok_memory_tag_shape = 0x22,
		k_havok_object_has_name_flag = 0x8000,
		k_havok_object_size_mask = 0x7fff,
		_havok_shape_kind_capsule = 7,
		k_capsule_vertex_count = 2
	};

	HAVOK_REFERENCED_NEW(_havok_memory_tag_shape)

	/* Each endpoint also holds the radius in its fourth component. */
	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);

	/* Remove any registered name and restore the allocation size before freeing the shape. */
	virtual ~c_havok_allocated_capsule()
	{
		if (memory_size & k_havok_object_has_name_flag)
		{
			memory_size &= (long)k_havok_object_size_mask;
			c_havok_allocated_capsule::set_name(0);
		}
	}

	/* Returns the full length even if truncated, or zero without a name. Pass null to set_name to remove it. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();

	/* The base implementation ignores the object. */
	virtual void add_referenced_object(unsigned long object);
	virtual long shape_kind() const { return _havok_shape_kind_capsule; }

	/* Writes the world bounds expanded by the radius and tolerance. */
	virtual void get_bounds(
		struct s_havok_shape_transform const &transform, float tolerance,
		struct s_havok_shape_bounds &out) const;

	/* Returns the larger endpoint projection plus the radius. */
	virtual float reach(__m128 const *direction) const;

	/* Reports entry fraction and outward normal. Starts inside miss. Only a side hit can count at fraction 1. */
	virtual struct s_havok_sphere_cast_answer cast_ray(
		struct s_havok_sphere_cast_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;

	/* Reports a hit with the body key and a world-space normal. */
	virtual void collect_hit(
		void const *query, struct s_havok_hit_body_view const *body,
		class c_havok_ray_hit_collector *collector) const;

	/* Two endpoints one vector apart. The storage address is independent of index. */
	virtual struct s_havok_capsule_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);

	/* Selects the farther endpoint, the second on a tie. The fourth lane encodes its byte offset. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;

	/* Fetches count endpoints by byte offset from the first. */
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;

	/* The initial support vertex is the second endpoint. */
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return k_capsule_vertex_count; }
};

#endif

#endif
