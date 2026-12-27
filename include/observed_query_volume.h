/* The common base of the query volumes. A query volume is a box or a shape placed in the physics world that
   keeps a list of the bodies overlapping it. Overlap listeners decide which bodies it admits, and destruction
   listeners hear when it goes away. */

#ifndef OBSERVED_QUERY_VOLUME_H
#define OBSERVED_QUERY_VOLUME_H

#include "havok_shape_owner.h"

/* Marks the memory of query volumes for the physics allocator. */
#define k_havok_volume_allocation_tag 0x2c

/* A volume calls each registered listener before releasing its shape. */
class c_havok_volume_destruction_listener
{
public:
	virtual void object_destroyed(c_reference_object *object) = 0;
};

/* Declares an array that starts empty and frees the storage it owns when it goes away. In capacity_and_flags the
   low bits give the capacity in elements and the high bit marks borrowed storage. */
#define HAVOK_VOLUME_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0) \
			{ \
				type *block = data; \
				g_havok_block_allocator->release_block(block, \
					(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(type), \
					k_havok_array_block_tag); \
			} \
		} \
	}

HAVOK_VOLUME_ARRAY(havok_volume_words, long);
HAVOK_VOLUME_ARRAY(havok_volume_listeners, c_havok_volume_destruction_listener *);

/* What boxes and placed shapes have in common. The overlap listeners stand here as plain words that hold their
   addresses. c_havok_overlap_volume in placed_query_shape.h views the same volume with an array of pointers. */
class c_havok_observed_query_volume : public c_havok_world_shape_owner
{
public:
	__forceinline c_havok_observed_query_volume() { collidable.owner = this; }

	havok_volume_words overlap_listeners; /* Overlap listeners can reject an entering body and hear when one leaves. */
	havok_volume_listeners destruction_listeners;

	/* Tells the destruction listeners, from last to first, that the volume goes away. Skips empty slots. */
	virtual ~c_havok_observed_query_volume();

	/* Returns the physics library's description of this class. */
	virtual void *get_type_descriptor();
#if GAME_BUILD
	/* Returns 0 for a box and 1 for a placed shape. The physics world calls both kinds
	   through the same virtual functions. */
	virtual long kind() = 0;

	/* Writes the lower and upper world corners to out[0] and out[1]. */
	virtual void get_bounds(__m128 *out) const = 0;

	/* Adds an entering body to the list unless the overlap listeners reject it. With duplicate checks on, a body
	   that is already in the list still reaches the listeners but is never added twice. With them off, an accepted
	   body can appear more than once. A placed shape ignores bodies without a shape here and in remove_body. */
	virtual void add_body(void *body, bool check_duplicates) = 0;

	/* Tells the overlap listeners whether the body is present, then removes one occurrence if present.
	   A box removes the first occurrence. A placed shape removes the last and ignores bodies without a shape. */
	virtual void remove_body(void *body) = 0;

	/* Does nothing in any volume. What the physics world means by this call is unknown. */
	virtual void empty_overlap_callback();
#endif

	HAVOK_REFERENCED_NEW(k_havok_volume_allocation_tag)
};

#endif
