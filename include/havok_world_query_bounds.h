/* The world tests boxes of its own: one around an object whose neighbors should wake and six outside the
   level's bounds. */

#ifndef HAVOK_WORLD_QUERY_BOUNDS_H
#define HAVOK_WORLD_QUERY_BOUNDS_H

#include "globals.h"
#include "havok_components.h"
#include "layout_checks.h"

/* This view of c_contact_query_bounds_info in havok_bounds_description.h has the game's vectors and releases
   its own properties. It measures them by numbers where the view in havok_component_query_volumes.h uses names,
   to match the original's code. */
#define c_contact_query_world_bounds_info_view c_contact_query_bounds_info
struct c_contact_query_world_bounds_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte unknown09[3];
	s_havok_array pairs;
	byte unknown18[8];
	hkVector4 minimum;
	hkVector4 maximum;

	/* Both corners start at the origin. */
	c_contact_query_world_bounds_info_view();
	__forceinline ~c_contact_query_world_bounds_info_view()
	{
		if (!(pairs.capacity_and_flags & 0x80000000))
			g_havok_memory_allocator->release_block((long)pairs.data,
				(pairs.capacity_and_flags & 0x7fffffff) * 8, 0x12);
	}
};
CHECK_OFFSET(c_contact_query_world_bounds_info_view, minimum, 0x20);
CHECK_SIZE(c_contact_query_world_bounds_info_view, 0x40);
#undef c_contact_query_world_bounds_info_view

#endif
