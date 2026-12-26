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
struct c_contact_query_bounds_info : s_havok_query_volume_description
{
	c_contact_query_bounds_info();

	s_havok_query_volume_bounds bounds;
};

CHECK_OFFSET(c_contact_query_bounds_info, bounds, 0x20);
CHECK_SIZE(c_contact_query_bounds_info, 0x40);

#endif
