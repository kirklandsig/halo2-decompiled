// @flags /O2 /GL- /GX
// Havok (third-party physics library): the sphere-capsule pair test run in
// either order, the reversed order reporting through a collector that swaps
// each pair back.
#include "sphere_capsule_pair.h"
#include "pair_collector_2f09b0.h"
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "swapped_query_2ed2a0.h"

typedef c_havok_flip_body_pair_collector c_havok_capsule_sphere_swap_collector;

// Reports the pair of the agent when the sphere and the capsule overlap.
// @retail 0x2f0b00
void c_havok_sphere_capsule_agent::havok_sphere_capsule_agent_penetrations(s_havok_sphere_capsule_body const *sphere_body, s_havok_sphere_capsule_body const *capsule_body, void const *input, collector_2f09b0 *collector)
{
	havok_sphere_capsule_penetrations(sphere_body, capsule_body, input, collector);
}

// Runs the overlap test with the capsule and sphere swapped and reports the pair in its own order.
// @retail 0x2f0b20
void c_havok_capsule_sphere_agent::havok_capsule_sphere_agent_penetrations(s_havok_sphere_capsule_body const *capsule_body, s_havok_sphere_capsule_body const *sphere_body, void const *input, collector_2f09b0 *collector)
{
	c_havok_capsule_sphere_swap_collector swapped(collector);
	havok_sphere_capsule_penetrations(sphere_body, capsule_body, input, &swapped);
}

// Reports a capsule and a sphere that overlap, in that order, without keeping an agent.
// @retail 0x2f0b80
void __cdecl havok_capsule_sphere_penetrations(s_havok_sphere_capsule_body const *capsule_body, s_havok_sphere_capsule_body const *sphere_body, void const *input, collector_2f09b0 *collector)
{
	c_havok_capsule_sphere_swap_collector swapped(collector);
	havok_sphere_capsule_penetrations(sphere_body, capsule_body, input, &swapped);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f0be0
void c_havok_capsule_sphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	flipped_collector_2ed110 flipped(collector);
	havok_sphere_capsule_query_contact(b, a, input, &flipped);
}
