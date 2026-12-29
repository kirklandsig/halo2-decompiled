/* A box volume is a query volume, a region that keeps a list of the bodies overlapping it, in the shape of an
   axis-aligned box. c_contact_query_bounds_info describes one to build and c_physlib_bounds_volume_export_view writes
   such a description from an existing volume. */

#ifndef PHYSLIB_BOUNDS_DESCRIPTION_H
#define PHYSLIB_BOUNDS_DESCRIPTION_H

#include "physlib_world_object_descriptions.h"

#define k_query_bounds_fourth_lane 1e30f

/* The corners of the box in world space, as the broad phase (the first, rough search for overlaps) tests them. */
struct s_physlib_query_volume_bounds
{
	__m128 minimum;
	__m128 maximum;

	/* Sets both corners to the origin with 1e30 in the fourth lane. */
	void physlib_query_bounds_reset()
	{
		minimum = _mm_setzero_ps();
		maximum = _mm_setzero_ps();
		minimum.m128_f32[3] = k_query_bounds_fourth_lane;
		maximum.m128_f32[3] = k_query_bounds_fourth_lane;
	}
};

/* The settings to build a box volume from. Both corners start at the origin. The game view in
   physlib_component_query_volumes.h uses s_physlib_vector4 and frees the property array through the game allocator. */
struct c_contact_query_bounds_info : s_physlib_query_volume_description
{
	c_contact_query_bounds_info();

	s_physlib_query_volume_bounds bounds;
};

CHECK_OFFSET(c_contact_query_bounds_info, bounds, 0x20);
CHECK_SIZE(c_contact_query_bounds_info, 0x40);

/* A view of a box volume with the parts that go into its description. */
class c_physlib_bounds_volume_export_view : public c_physlib_object_property_view
{
public:
	char unknown3c[0x60 - 0x3c];
	__m128 minimum;
	__m128 maximum;

	/* Copies the collision settings, the properties and both corners. The description must have an empty
	   property list because the properties are appended to it. */
	void physlib_bounds_volume_get_description(c_contact_query_bounds_info *description) const;
};
CHECK_OFFSET(c_physlib_bounds_volume_export_view, minimum, 0x60);
CHECK_OFFSET(c_physlib_bounds_volume_export_view, maximum, 0x70);

#endif
