// @flags /O2 /GL- /GX
// The overlap and distance tests take the capsule first. The collectors report the triangle
// first to preserve the order of the caller's pair.
#include "physlib_capsule_triangle.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_triangle_capsule_queries.h"
#include "physlib_capsule_triangle_queries.h"

// Reports the pair if the triangle and the capsule overlap, each with its radius included.
// The test finds up to two contacts, as a rule one for each end of the capsule. One with negative
// separation is enough. The agent uses its saved triangle measurements.
// Only the contact update can find a third contact.
// @retail 0x2f7790
void c_physlib_triangle_capsule_agent::get_penetrations(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_capsule_triangle_agent_penetrations(capsule_body, triangle_body, input, &swapped);
}

// Reports the pair if the triangle and the capsule overlap, each with its radius included.
// As above, one of up to two contacts must have negative separation.
// This direct test has no agent and measures the triangle on each call.
// @retail 0x2f77f0
void __cdecl physlib_triangle_capsule_penetrations(void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_capsule_triangle_penetrations(capsule_body, triangle_body, input, &swapped);
}

// Reports the closest contact between the triangle and the capsule if its separation is below the query tolerance.
// The collector moves the point to the capsule and turns the normal toward the triangle.
// @retail 0x2f7850
void c_physlib_triangle_capsule_agent::get_closest_points(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_capsule_triangle_agent_closest(capsule_body, triangle_body, input, &flipped);
}
