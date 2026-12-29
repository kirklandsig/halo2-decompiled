/* The sphere and capsule overlap test sends penetrating body pairs to a shared collision collector. */

#ifndef PHYSLIB_PAIR_COLLECTOR_H
#define PHYSLIB_PAIR_COLLECTOR_H

#include "physlib_flip_collectors.h"

typedef c_physlib_collision_body_pair_collector c_physlib_capsule_overlap_collector;

/* Report the sphere first on strict overlap. The test ignores input, including its tolerance. */
void __cdecl physlib_sphere_capsule_penetrations(s_physlib_sphere_capsule_body const *sphere_body,
	s_physlib_sphere_capsule_body const *capsule_body, void const *input,
	c_physlib_capsule_overlap_collector *collector);

#endif
