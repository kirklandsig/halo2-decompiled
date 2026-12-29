// @flags /O2 /GL- /GX
// The closest point query and the linear cast for a triangle and a set of spheres, with the triangle as the
// first body. The cast moves the triangle along a straight path to find when it hits the spheres.
// Havok runs both with the spheres as the first body and converts each hit back to the triangle's point of view.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_triangle_multisphere_cast.h"
#include "havok_pair_linear_cast.h"
#include "havok_multisphere_triangle_query.h"

// Reports a closest point on each sphere whose signed separation from the triangle is below tolerance.
// The collector moves the contact from the triangle to the sphere along the normal by that
// separation, then reverses the normal.
// @retail 0x2f8740
void __cdecl havok_triangle_multisphere_closest_points(void const *triangle_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_closest_points(multisphere_body, triangle_body, input, &flipped);
}

// Finds when the moving triangle hits the set of spheres.
// Sweeping the spheres in the opposite direction keeps the triangle fixed during the test.
// The main collector adds the triangle's displacement times the hit fraction to the hit position.
// The cast searches with the sum of header.tolerance and extra_tolerance from input.
// The optional start_collector gets only the closest starting contact, and only if its separation
// is below header.tolerance.
// Its position shifts by the triangle's displacement times the signed separation.
// @retail 0x2f87a0
void __cdecl havok_triangle_multisphere_linear_cast(void const *triangle_body, void const *multisphere_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_flip_cast_collector first(query->displacement, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector second(query->displacement, start_collector);
		havok_pair_linear_cast(multisphere_body, triangle_body, &swapped, &first, &second);
	}
	else
	{
		havok_pair_linear_cast(multisphere_body, triangle_body, &swapped, &first, 0);
	}
}
