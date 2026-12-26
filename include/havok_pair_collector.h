/* The sphere and capsule overlap test sends penetrating body pairs to a shared collision collector. */

#ifndef HAVOK_PAIR_COLLECTOR_H
#define HAVOK_PAIR_COLLECTOR_H

#include "havok_flip_collectors.h"

typedef c_havok_collision_body_pair_collector c_havok_capsule_overlap_collector;

/* Report the sphere first on strict overlap. The test ignores input, including its tolerance. */
void __cdecl havok_sphere_capsule_penetrations(s_havok_sphere_capsule_body const *sphere_body,
	s_havok_sphere_capsule_body const *capsule_body, void const *input,
	c_havok_capsule_overlap_collector *collector);

#endif
