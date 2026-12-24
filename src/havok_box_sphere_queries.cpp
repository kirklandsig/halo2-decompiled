// @flags /O2 /GL- /GX
// Havok (third-party physics library): passing a sphere and box query on,
// and running it with the two sides swapped into a collector that only notes
// whether there was a hit.
#include "sphere_box_pair.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

void __cdecl havok_sphere_box_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector);

typedef c_havok_flip_body_pair_collector c_havok_box_sphere_swap_collector;

// Reports the pair of the agent when the sphere and the box overlap.
// @retail 0x2f2500
void c_havok_sphere_box_overlap::havok_sphere_box_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector)
{
	havok_sphere_box_penetrations(a, b, input, collector);
}

// Runs the overlap test with the box and sphere swapped and reports the pair in its own order.
// @retail 0x2f2520
void c_havok_sphere_box_overlap::havok_box_sphere_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value)
{
	c_havok_box_sphere_swap_collector collector(value);
	havok_sphere_box_penetrations(b, a, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// Reports a box and a sphere that overlap, in that order, without keeping an agent.
// @retail 0x2f2580
void __cdecl havok_box_sphere_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value)
{
	c_havok_box_sphere_swap_collector collector(value);
	havok_sphere_box_penetrations(b, a, input, (c_havok_sphere_box_overlap_collector *)&collector);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f25e0
void c_havok_box_sphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_box_agent_closest(b, a, input, &flipped);
}
