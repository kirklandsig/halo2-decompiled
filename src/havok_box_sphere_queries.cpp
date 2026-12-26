// @flags /O2 /GL- /GX
// Havok (third-party physics library): overlap tests of a sphere and a box in either order, and the
// box-first agent's closest points. The overlap test requires penetration, so touching alone misses.
// Box-first queries swap the bodies and the collector restores their order.
#include "sphere_box_pair.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_box_sphere_queries.h"
#include "havok_sphere_box_queries.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

// This collector restores the original order of the two bodies before forwarding the pair.
typedef c_havok_flip_body_pair_collector c_havok_box_sphere_swap_collector;

// Passes the pair to the collector when the sphere and the box overlap.
// @retail 0x2f2500
void c_havok_sphere_box_overlap::havok_sphere_box_agent_penetrations(s_havok_sphere_box_body const *sphere_body, s_havok_sphere_box_body const *box_body, void const *input, c_havok_sphere_box_overlap_collector *collector)
{
	havok_sphere_box_penetrations(sphere_body, box_body, input, collector);
}

// Passes the pair to the collector when the box and the sphere overlap.
// @retail 0x2f2520
void c_havok_sphere_box_overlap::havok_box_sphere_agent_penetrations(s_havok_sphere_box_body const *box_body, s_havok_sphere_box_body const *sphere_body, void const *input, long collector_address)
{
	c_havok_box_sphere_swap_collector collector(collector_address);
	havok_sphere_box_penetrations(sphere_body, box_body, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// Tests for penetration without an agent. The test runs sphere first, and the collector
// receives the box first. Touching alone does not count.
// @retail 0x2f2580
void __cdecl havok_box_sphere_penetrations(s_havok_sphere_box_body const *box_body, s_havok_sphere_box_body const *sphere_body, void const *input, long collector_address)
{
	c_havok_box_sphere_swap_collector collector(collector_address);
	havok_sphere_box_penetrations(sphere_body, box_body, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// Reports the contact between the box and the sphere to the collector, with the point on the sphere.
// Outside the box, separation may equal the tolerance. For a sphere center inside or on the box,
// the nearest face supplies the normal without a tolerance test.
// @retail 0x2f25e0
void c_havok_box_sphere_agent::get_closest_points(void const *box_body, void const *sphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_box_agent_closest(sphere_body, box_body, input, &flipped);
}
