#ifndef HAVOK_PAIR_COLLECTOR_H
#define HAVOK_PAIR_COLLECTOR_H
// Havok (third-party physics library): the collector a pair test reports each
// overlapping pair of bodies to, and the sphere-capsule test that uses it.

#include "havok_flip_collectors.h"

typedef c_havok_collision_body_pair_collector c_havok_capsule_overlap_collector;

// havok_sphere_capsule_penetrations
void __cdecl havok_sphere_capsule_penetrations(s_havok_sphere_capsule_body const *sphere_body, s_havok_sphere_capsule_body const *capsule_body, void const *input, c_havok_capsule_overlap_collector *collector);

#endif
