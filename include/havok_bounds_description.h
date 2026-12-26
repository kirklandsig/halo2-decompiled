#ifndef HAVOK_BOUNDS_DESCRIPTION_H
#define HAVOK_BOUNDS_DESCRIPTION_H

#include "havok_world_object_descriptions.h"

#define k_query_bounds_fourth_lane 1e30f

/* The broad phase tests this axis-aligned box in world space. */
struct s_havok_query_volume_bounds
{
	__m128 minimum;
	__m128 maximum;

	/* Both corners start at the origin with 1e30 in the fourth lane. */
	void havok_query_bounds_reset()
	{
		minimum = _mm_setzero_ps();
		maximum = _mm_setzero_ps();
		minimum.m128_f32[3] = k_query_bounds_fourth_lane;
		maximum.m128_f32[3] = k_query_bounds_fourth_lane;
	}
};

/* Both corners start at the origin. The game view in havok_component_query_volumes.h
   uses hkVector4 and frees the property array through the game allocator. */
struct c_contact_query_bounds_info
#ifdef HAVOK_BOX_VOLUME_VIEW
	: c_contact_query_bounds_info_view
#else
	: s_havok_query_volume_description
#endif
{
	c_contact_query_bounds_info();

#ifdef HAVOK_BOX_VOLUME_VIEW
	__forceinline ~c_contact_query_bounds_info()
	{
#if defined(HAVOK_WORLD_QUERIES) || defined(HAVOK_BOUNDARY_QUERIES)
		if (!(pairs.capacity_and_flags & 0x80000000))
			g_havok_memory_allocator->release_block((long)pairs.data,
				(pairs.capacity_and_flags & 0x7fffffff) * 8, 0x12);
#else
		if (!(pairs.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)pairs.data,
				(pairs.capacity_and_flags & k_havok_array_capacity_mask) * k_havok_property_size,
				k_havok_array_block_tag);
#endif
	}
#else
	s_havok_query_volume_bounds bounds;
#endif
};

#ifdef HAVOK_BOX_VOLUME_VIEW
CHECK_OFFSET(c_contact_query_bounds_info, minimum, 0x20);
#else
CHECK_OFFSET(c_contact_query_bounds_info, bounds, 0x20);
#endif
CHECK_SIZE(c_contact_query_bounds_info, 0x40);

/* A box volume exports its world settings and both corners. */
class c_havok_bounds_volume_snapshot : public c_havok_object_property_view
{
public:
	char unknown3c[0x60 - 0x3c];
	__m128 minimum;
	__m128 maximum;

	void havok_bounds_volume_get_description(c_contact_query_bounds_info *description) const;
};
CHECK_OFFSET(c_havok_bounds_volume_snapshot, minimum, 0x60);
CHECK_OFFSET(c_havok_bounds_volume_snapshot, maximum, 0x70);

#endif
