/* Stores an object's velocities without marking them for a network update. */

#ifndef OBJECT_VELOCITIES_H
#define OBJECT_VELOCITIES_H

#include "object_datum.h"
#include "globals.h"

enum
{
	k_object_header_stride = 12,
	k_object_header_pointer_offset = 8
};

/* The velocity fields of the object reached through g_object_headers. */
struct s_object_velocities_view
{
	byte unknown00[0x88];
	vector3f linear; /* World units per second. */
	vector3f angular; /* Radians per second. */
};

/* Stores an object's linear and angular velocity, each only when it is given. This is what
   object_store_velocities does when it is told to skip the update. */
static inline void object_velocities_store(long object_index, vector3f const *linear, vector3f const *angular)
{
	s_object_velocities_view *object = *(s_object_velocities_view **)(g_object_headers->data +
		(object_index & k_object_pool_index_mask) * (long)k_object_header_stride + (long)k_object_header_pointer_offset);

	if (linear)
		object->linear = *linear;
	if (angular)
		object->angular = *angular;
}

#endif
