/* This query finds contacts between a multisphere and a triangle without a collision agent. */

#ifndef PHYSLIB_MULTISPHERE_TRIANGLE_QUERY_H
#define PHYSLIB_MULTISPHERE_TRIANGLE_QUERY_H

/* Report a world point on the rounded triangle for every gap below tolerance. The signed gap in w
   is negative for overlapping surfaces. */
void __cdecl physlib_multisphere_triangle_closest_points(
	void const *multisphere_body, void const *triangle_body, void const *input, void *collector);

#endif
