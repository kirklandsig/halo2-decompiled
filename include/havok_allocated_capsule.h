#ifndef HAVOK_ALLOCATED_CAPSULE_H
#define HAVOK_ALLOCATED_CAPSULE_H

#if GAME_BUILD
/* The factory and the constructor must see the same virtual functions. */
#include "havok_shape_base.h"

class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
	/* The physics calls a shape through its table of 16 virtual functions, so the PC version declares them
	   all: the destructor and the fifteen of c_physics_capsule_shape, the capsule inside tag data. */
	/* Bit 0x8000 of memory_size says that the capsule was given a name. The name is given up here, and the
	   bit is cleared so that the block is released with its true size. */
	virtual ~c_havok_allocated_capsule()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			c_havok_allocated_capsule::set_name(0);
		}
	}
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	virtual void add_referenced_object(unsigned long value);
	virtual long shape_kind() const { return 7; }
	virtual void get_bounds(struct s_havok_shape_transform const &transform, float tolerance, struct s_havok_shape_bounds &out) const;
	virtual float reach(__m128 const *direction) const;
	virtual struct s_havok_sphere_cast_answer cast_ray(struct s_havok_sphere_cast_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;
	virtual void collect_hit(void const *query, struct s_havok_hit_body_view const *body, class c_havok_ray_hit_collector *collector) const;
	virtual struct s_havok_capsule_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return 2; }
};
#endif

#endif
