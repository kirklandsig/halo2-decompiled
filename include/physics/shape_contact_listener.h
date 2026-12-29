/* A phantom pairs a collision shape with a listener that reports when a rigid body enters or leaves.
   The listener has no extent of its own and never registers a ray hit. */

#ifndef SHAPE_CONTACT_LISTENER_H
#define SHAPE_CONTACT_LISTENER_H

#include "physlib_object_base.h"
#include "physlib_shape_type_names.h"
#include "counted_shape_collection.h"
#include <xmmintrin.h>
#include "layout_checks.h"

struct s_physlib_bounds_transform;
struct s_contact_body;

/* The physics model stores the listener with the phantom shape. */
struct c_shape_contact_fields : c_physlib_object_base
{
	/* The material at this index in the physics model selects the phantom's overlap rule.
	   Loading preserves the stored index. Restoring the shapes sets it to zero. */
	long material_index;
	c_shape_contact_fields(long material) : material_index(material)
	{
		reference_count = c_bsp_surface_collection::k_tag_shape_reference_count;
	}
};

/* The listener reports overlaps and ignores rays. */
struct c_shape_contact_listener : c_shape_contact_fields
{
	c_shape_contact_listener(long material) : c_shape_contact_fields(material) {}
	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, ((c_physlib_object_base *)block)->size_and_flags,
			k_physlib_shape_memory_tag);
	}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_contact_listener; }
	/* Writes two zero vectors regardless of the transform and tolerance. */
	virtual void get_bounds(s_physlib_bounds_transform const &transform, float tolerance, __m128 *out) const;
	/* Returns zero in every direction, matching the projection of the zero bounding box. */
	virtual float reach(__m128 const &direction) const;
	/* Reports no hit for a single-ray cast by clearing the result byte in answer. The ray and hit record are
	   untouched. */
	virtual void cast_ray(byte *answer, long ray, long hit);
	/* Reports no hits to the collector. */
	virtual void collect_hits(void const *ray, void const *body, void const *collector);

	/* Tell the physics component of the phantom's body that another body has entered or left the phantom.
	   Both do nothing unless both bodies are rigid bodies and the phantom's body has a component.
	   The agent passes the root bodies, the phantom's own body first. added ignores contact. */
	virtual void added(s_contact_body const *phantom_body, s_contact_body const *other_body, void *contact);
	virtual void removed(s_contact_body const *phantom_body, s_contact_body const *other_body);
};

CHECK_OFFSET(c_shape_contact_listener, material_index, 8);
CHECK_SIZE(c_shape_contact_listener, 0xc);

#endif
