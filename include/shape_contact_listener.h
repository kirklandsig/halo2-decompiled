// A phantom pairs a collision shape with a listener that reports when a rigid body enters or leaves.
// The listener has no extent of its own and never registers a ray hit.

#ifndef SHAPE_CONTACT_LISTENER_H
#define SHAPE_CONTACT_LISTENER_H

#include "havok_bsp_surface_keys.h"
#include <xmmintrin.h>
#include "layout_checks.h"

struct s_havok_bounds_transform;
struct s_contact_body;

struct c_shape_contact_fields : c_havok_object_base
{
	// The material at this index in the physics model selects the phantom's overlap rule.
	long material_index;
	c_shape_contact_fields(long value) : material_index(value) { reference_count = 0x80; }
};

struct c_shape_contact_listener : c_shape_contact_fields
{
	c_shape_contact_listener(long value) : c_shape_contact_fields(value) {}
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_havok_object_base *)block)->size_and_flags, 0x22);
	}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return 0x16; }
	virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, __m128 *out) const;
	virtual float reach(__m128 const &direction) const;
	virtual void clear_hit(byte *answer, long ray, long hit);
	virtual void collect_hits(void const *ray, void const *body, void const *collector);

	// The first body's physics component keeps track of overlaps with the second body.
	virtual void added(s_contact_body const *a, s_contact_body const *b, void *contact);
	virtual void removed(s_contact_body const *a, s_contact_body const *b);
};

CHECK_OFFSET(c_shape_contact_listener, material_index, 8);
CHECK_SIZE(c_shape_contact_listener, 0xc);

#endif
