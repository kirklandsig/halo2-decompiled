// @flags /O2 /GL- /GX
// The overlap test of a sphere and a capsule in either order, and the closest points of a capsule and a sphere. The
// reversed order reports through a collector that swaps the two sides back.
#include "sphere_capsule_pair.h"
#include "physlib_pair_collector.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"

typedef c_physlib_flip_body_pair_collector c_physlib_capsule_sphere_swap_collector;

// Reports the pair to the collector when the sphere and the capsule overlap.
// @retail 0x2f0b00
void c_physlib_sphere_capsule_agent::physlib_sphere_capsule_agent_penetrations(
	s_physlib_sphere_capsule_body const *sphere_body, s_physlib_sphere_capsule_body const *capsule_body,
	void const *input, c_physlib_capsule_overlap_collector *collector)
{
	physlib_sphere_capsule_penetrations(sphere_body, capsule_body, input, collector);
}

// Reports the pair to the collector when the capsule and the sphere overlap. The capsule comes first in the pair.
// @retail 0x2f0b20
void c_physlib_capsule_sphere_agent::physlib_capsule_sphere_agent_penetrations(
	s_physlib_sphere_capsule_body const *capsule_body, s_physlib_sphere_capsule_body const *sphere_body,
	void const *input, c_physlib_capsule_overlap_collector *collector)
{
	c_physlib_capsule_sphere_swap_collector swapped(collector);
	physlib_sphere_capsule_penetrations(sphere_body, capsule_body, input, &swapped);
}

// Reports a capsule and a sphere that overlap, in that order, without keeping an agent.
// @retail 0x2f0b80
void __cdecl physlib_capsule_sphere_penetrations(
	s_physlib_sphere_capsule_body const *capsule_body, s_physlib_sphere_capsule_body const *sphere_body,
	void const *input, c_physlib_capsule_overlap_collector *collector)
{
	c_physlib_capsule_sphere_swap_collector swapped(collector);
	physlib_sphere_capsule_penetrations(sphere_body, capsule_body, input, &swapped);
}

// Reports the closest points of the capsule and sphere to the agent's caller.
// The reversed collector exchanges the bodies, moves the contact point to the sphere and reverses the normal.
// @retail 0x2f0be0
void c_physlib_capsule_sphere_agent::get_closest_points(void const *capsule_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_sphere_capsule_query_contact(sphere_body, capsule_body, input, &flipped);
}
