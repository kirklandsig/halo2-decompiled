/* The common base of the query volumes. A query volume is a box or a shape placed in the physics world that
   keeps a list of the bodies overlapping it. Overlap listeners decide which bodies it admits, and destruction
   listeners hear when it goes away. */

#ifndef OBSERVED_QUERY_VOLUME_H
#define OBSERVED_QUERY_VOLUME_H

#include "physlib_shape_owner.h"
#include "physlib_virtual_methods.h"

/* Marks the memory of query volumes for the physics allocator. */
#define k_physlib_volume_allocation_tag 0x2c

/* A volume calls each registered listener before releasing its shape. */
class c_physlib_volume_destruction_listener
{
public:
	virtual void object_destroyed(c_reference_object *object) = 0;
};

/* Declares an array that starts empty and frees the storage it owns when it goes away. In capacity_and_flags the
   low bits give the capacity in elements and the high bit marks borrowed storage. */
#define PHYSLIB_VOLUME_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0) \
			{ \
				type *block = data; \
				g_physlib_block_allocator->release_block(block, \
					(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(type), \
					k_physlib_array_block_tag); \
			} \
		} \
	}

PHYSLIB_VOLUME_ARRAY(physlib_volume_words, long);
PHYSLIB_VOLUME_ARRAY(physlib_volume_listeners, c_physlib_volume_destruction_listener *);

/* What boxes and placed shapes have in common. The bounds and the list of bodies are in the derived classes:
   c_contact_query_bounds_volume in physlib_bounds_volume.h for a box and c_contact_query_transform_volume in
   physlib_transform_query_volume.h for a placed shape. The overlap listeners stand here as plain words that hold their
   addresses. c_physlib_overlap_volume in placed_query_shape.h views the same volume with an array of pointers. */
class c_physlib_observed_query_volume : public c_physlib_world_shape_owner
{
public:
	__forceinline c_physlib_observed_query_volume() { collidable.owner = this; }

	physlib_volume_words overlap_listeners; /* Overlap listeners can reject an entering body and hear when one leaves. */
	physlib_volume_listeners destruction_listeners;

	/* Tells the destruction listeners, from last to first, that the volume goes away. Skips empty slots. */
	virtual ~c_physlib_observed_query_volume();

	/* Returns the physics library's description of this class. */
	virtual void *get_type_descriptor();
	/* In the PC version, declares the calls for the kind, the bounds and the list of bodies.
	   Empty in the matching build. */
	PHYSLIB_QUERY_VOLUME_METHODS

	PHYSLIB_REFERENCED_NEW(k_physlib_volume_allocation_tag)
};

#endif
