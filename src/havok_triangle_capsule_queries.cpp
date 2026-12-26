// @flags /O2 /GL- /GX
// The overlap and distance tests take the capsule first. The collectors report the triangle
// first to preserve the order of the caller's pair.
#include "havok_capsule_triangle.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_triangle_capsule_queries.h"
#include "havok_capsule_triangle_queries.h"

// Reports the triangle and capsule as an overlapping pair if either of the first two contacts
// has negative separation. The agent uses its saved triangle measurements.
// The contact update can use all three slots.
// @retail 0x2f7790
void c_havok_triangle_capsule_agent::get_penetrations(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_capsule_triangle_agent_penetrations(capsule_body, triangle_body, input, &swapped);
}

// Reports the triangle and capsule as an overlapping pair if either of the first two contacts
// has negative separation. This direct test measures the triangle on each call.
// @retail 0x2f77f0
void __cdecl havok_triangle_capsule_penetrations(void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_capsule_triangle_penetrations(capsule_body, triangle_body, input, &swapped);
}

// Reports the closer of the first two contacts if its separation is below the query tolerance.
// The collector moves the point to the capsule and turns the normal toward the triangle.
// @retail 0x2f7850
void c_havok_triangle_capsule_agent::get_closest_points(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_capsule_triangle_agent_closest(capsule_body, triangle_body, input, &flipped);
}
