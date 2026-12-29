/* The description from which the game builds a box query volume, a region that tracks the bodies overlapping it.
   havok_object_wake_neighbors builds one box around an object whose neighbors should wake.
   c_havok_overlap_listener builds six boxes outside the bounds of the physics world. */

#ifndef HAVOK_WORLD_QUERY_BOUNDS_H
#define HAVOK_WORLD_QUERY_BOUNDS_H

#include "globals.h"
#include "havok_components.h"
#include "layout_checks.h"

/* This view of c_contact_query_bounds_info in havok_bounds_description.h has the game's vectors and releases
   its own properties, unless the capacity is marked as storage that someone else owns. The broad phase, the
   rough search for overlapping bounding boxes, uses broadphase_type to tell a body (1) from a query volume (2).
   The description starts with type 1. The box constructor ignores broadphase_type and collision_shape
   and gives the volume type 2. Each property takes eight bytes. The view in
   havok_component_query_volumes.h has a name for that 8. The number stands here to match the original's code. */
#define c_contact_query_world_bounds_info_view c_contact_query_bounds_info
struct c_contact_query_world_bounds_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte unknown09[3];
	s_havok_array properties;
	byte unknown18[8];
	hkVector4 minimum;
	hkVector4 maximum;

	/* Both corners start at the origin. */
	c_contact_query_world_bounds_info_view();
	__forceinline ~c_contact_query_world_bounds_info_view()
	{
		if (!(properties.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)properties.data,
				(properties.capacity_and_flags & k_havok_array_capacity_mask) * 8, k_havok_array_block_tag);
	}
};
CHECK_OFFSET(c_contact_query_world_bounds_info_view, minimum, 0x20);
CHECK_SIZE(c_contact_query_world_bounds_info_view, 0x40);
#undef c_contact_query_world_bounds_info_view

#endif
