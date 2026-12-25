/* This query finds contacts between a multisphere and a triangle without a collision agent. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_QUERY_H
#define HAVOK_MULTISPHERE_TRIANGLE_QUERY_H

void __cdecl havok_multisphere_triangle_closest_points(
	void const *a, void const *b, void const *input, void *collector);

#endif
