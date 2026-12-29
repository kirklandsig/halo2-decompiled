/* The two descriptions from which the game builds a query volume, a region that finds the bodies
   overlapping it without pushing them. c_contact_query_bounds_info describes a box and
   c_contact_query_transform_info describes a shape in a place.
   Vehicle query volumes track nearby bodies in a box or around the vehicle's friction points.
   Temporary volumes test whether an object has room to move. */

#ifndef PHYSLIB_COMPONENT_QUERY_VOLUMES_H
#define PHYSLIB_COMPONENT_QUERY_VOLUMES_H

#include "physlib_query_volume_access.h"
#include "physlib_transform_query_volume.h"

enum
{
	k_physlib_property_size = 8
};

/* The two descriptions below are filled in to make a query volume: a box, or a shape in a place. The broad
   phase, the search for pairs whose bounds overlap, tells a body (broadphase_type 1) from a query volume
   (type 2). Both descriptions start with type 1, and the volumes made from them use type 2 all the same.
   The box ignores collision_shape.
   For vehicle volumes, collision_filter holds the collision layer in the low 16 bits and the object slot
   plus one in the high 16 bits. */

/* This view of c_contact_query_bounds_info in physlib_bounds_description.h has the game's vectors and releases
   its own properties to match the original's code. */
#define c_contact_query_bounds_info_view c_contact_query_bounds_info
struct c_contact_query_bounds_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_physlib_array properties;
	byte pad18[8];
	s_physlib_vector4 minimum;
	s_physlib_vector4 maximum;

	/* Both corners start at the origin. */
	c_contact_query_bounds_info_view();
	__forceinline ~c_contact_query_bounds_info_view()
	{
		if (!(properties.capacity_and_flags & k_physlib_array_unowned_flag))
			g_physlib_memory_allocator->release_block((long)properties.data,
				(properties.capacity_and_flags & k_physlib_array_capacity_mask) * k_physlib_property_size,
				k_physlib_array_block_tag);
	}
};
CHECK_OFFSET(c_contact_query_bounds_info_view, minimum, 0x20);
CHECK_SIZE(c_contact_query_bounds_info_view, 0x40);
#undef c_contact_query_bounds_info_view

/* This view of c_contact_query_transform_info in placed_query_shape.h has the game's s_physlib_pose and property
   array. The filter uses the same packing as the box. */
#define c_contact_query_transform_info_view c_contact_query_transform_info
struct c_contact_query_transform_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_physlib_array properties;
	byte pad18[8];
	s_physlib_pose transform;

	/* Starts with the identity transform. */
	c_contact_query_transform_info_view();
	__forceinline ~c_contact_query_transform_info_view()
	{
		if (!(properties.capacity_and_flags & k_physlib_array_unowned_flag))
			g_physlib_memory_allocator->release_block((long)properties.data,
				(properties.capacity_and_flags & k_physlib_array_capacity_mask) * k_physlib_property_size,
				k_physlib_array_block_tag);
	}
};
#undef c_contact_query_transform_info_view

#endif
