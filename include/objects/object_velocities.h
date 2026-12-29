/* Stores an object's velocities without marking them for a network update. */

#ifndef OBJECT_VELOCITIES_H
#define OBJECT_VELOCITIES_H

#include "object_datum.h"
#include "globals.h"

/* Stores an object's linear and angular velocity, each only when it is given. This is what
   object_store_velocities does when it is told to skip the update.
   The lookup is OBJECT_DATUM_AT written out in bytes to match the original's code. */
static inline void object_velocities_store(long object_index, vector3f const *linear, vector3f const *angular)
{
	s_object_common_datum *object = *(s_object_common_datum **)(g_object_headers->data +
		(object_index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum) +
		(long)offsetof(s_object_header_datum, object));

	if (linear)
		object->linear_velocity = *linear;
	if (angular)
		object->angular_velocity = *angular;
}

#endif
