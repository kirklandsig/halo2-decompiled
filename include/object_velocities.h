/* Stores an object's velocities without marking them for a network update. */

#ifndef OBJECT_VELOCITIES_H
#define OBJECT_VELOCITIES_H

#include "globals.h"

struct s_object_velocities_view
{
	byte unknown00[0x88];
	vector3f linear;
	vector3f angular;
};

/* Stores an object's linear and angular velocity, each only when it is given. This is what
   object_store_velocities does when it is told to skip the update. */
static inline void object_velocities_store(long object_index, vector3f const *linear, vector3f const *angular)
{
	s_object_velocities_view *object = *(s_object_velocities_view **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);

	if (linear)
		object->linear = *linear;
	if (angular)
		object->angular = *angular;
}

#endif
