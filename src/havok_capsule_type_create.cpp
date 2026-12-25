// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating a capsule on the heap from its description. It is one of the
// callbacks in g_havok_capsule_callback_table.
#include "havok_shape_base.h"
#include "havok_capsule_type_create.h"

// a capsule: the radius of its base and the two ends of its segment
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
#if GAME_BUILD
	/* The PC version declares these 15 methods so they and the virtual destructor occupy the 16 slots
	   used by the physics code. havok_allocated_capsule.cpp defines the remaining method bodies. */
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
#endif
};

// The new capsule starts with one reference, which belongs to the caller.
// @retail 0x2df320
c_havok_allocated_capsule *__cdecl havok_capsule_type_create(s_havok_rounded_primitive_settings const &info)
{
	return new c_havok_allocated_capsule(info);
}
