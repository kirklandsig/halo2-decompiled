/* Contact queries place a box or a shape in the physics world. Listeners can follow its lifetime. */

#ifndef OBSERVED_QUERY_VOLUME_H
#define OBSERVED_QUERY_VOLUME_H

#include "havok_shape_owner.h"

#define k_havok_volume_borrowed_flag 0x80000000
#define k_havok_volume_capacity_mask 0x7fffffff
#define k_havok_volume_array_tag 0x12
#define k_havok_volume_allocation_tag 0x2c

/* A volume calls each registered listener before releasing its shape. */
class c_havok_volume_destruction_listener
{
public:
	virtual void object_destroyed(c_reference_object *object) = 0;
};

/* The low bits give the capacity in elements. The high bit marks borrowed storage. */
#define HAVOK_VOLUME_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_havok_volume_borrowed_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_volume_borrowed_flag) == 0) \
			{ \
				type *block = data; \
				g_havok_block_allocator->release_block(block, \
					(capacity_and_flags & k_havok_volume_capacity_mask) * sizeof(type), \
					k_havok_volume_array_tag); \
			} \
		} \
	}

HAVOK_VOLUME_ARRAY(havok_volume_words, long);
HAVOK_VOLUME_ARRAY(havok_volume_listeners, c_havok_volume_destruction_listener *);

/* Boxes and placed shapes store overlap listeners as words here. The world object view
   in c_havok_overlap_volume uses a pointer array for the same listeners. */
class c_havok_observed_query_volume : public c_havok_world_shape_owner
{
public:
	__forceinline c_havok_observed_query_volume() { collidable.owner = this; }

	havok_volume_words overlap_listeners; /* Overlap listeners can reject an entering body and hear when one leaves. */
	havok_volume_listeners destruction_listeners;

	/* Notifies listeners from last to first, skipping empty slots. */
	virtual ~c_havok_observed_query_volume();
	virtual void *get_type_descriptor();
#if GAME_BUILD
	/* The physics world calls boxes (kind 0) and shapes (kind 1) through these same slots. */
	virtual long kind() = 0;

	/* Writes the lower and upper world corners to out[0] and out[1]. */
	virtual void get_bounds(__m128 *out) const = 0;

	/* A detected duplicate still reaches the listeners but is never added twice. */
	virtual void add_body(void *body, bool check_duplicates) = 0;

	/* Reports whether the body was present before removing it. */
	virtual void remove_body(void *body) = 0;

	/* The base volume does nothing on this callback. */
	virtual void slot_9();
#endif

	HAVOK_REFERENCED_NEW(k_havok_volume_allocation_tag)
};

#endif
