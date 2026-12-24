// @flags /O2 /GL- /GX
// Havok (third-party physics library): the overlap tests of a sphere and a box in either order, and the
// closest points of a box and a sphere. With the box first, the two sides are swapped and the results turned
// back.
#include "sphere_box_pair.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

void __cdecl havok_sphere_box_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector);

// This collector restores the original order of the two bodies before forwarding the pair.
typedef c_havok_flip_body_pair_collector c_havok_box_sphere_swap_collector;

// Passes the pair to the collector when the sphere and the box overlap.
// @retail 0x2f2500
void c_havok_sphere_box_overlap::havok_sphere_box_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector)
{
	havok_sphere_box_penetrations(a, b, input, collector);
}

// Passes the pair to the collector when the box and the sphere overlap. value is the address of the
// collector.
// @retail 0x2f2520
void c_havok_sphere_box_overlap::havok_box_sphere_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value)
{
	c_havok_box_sphere_swap_collector collector(value);
	havok_sphere_box_penetrations(b, a, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// The same test for a pair that has no agent.
// @retail 0x2f2580
void __cdecl havok_box_sphere_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value)
{
	c_havok_box_sphere_swap_collector collector(value);
	havok_sphere_box_penetrations(b, a, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// Passes the contact of the box and the sphere to the collector when they are within the tolerance.
// @retail 0x2f25e0
void c_havok_box_sphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_box_agent_closest(b, a, input, &flipped);
}
