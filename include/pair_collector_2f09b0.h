#ifndef PAIR_COLLECTOR_2F09B0_H
#define PAIR_COLLECTOR_2F09B0_H
// Havok (third-party physics library): the collector a pair test reports each
// overlapping pair of bodies to, and the sphere-capsule test that uses it.

#include "lane_b_flip_collectors.h"

typedef c_havok_collision_body_pair_collector collector_2f09b0;

// 0x2f09b0
void __cdecl havok_sphere_capsule_penetrations(s_havok_sphere_capsule_body const *sphere_body, s_havok_sphere_capsule_body const *capsule_body, void const *input, collector_2f09b0 *collector);

#endif
