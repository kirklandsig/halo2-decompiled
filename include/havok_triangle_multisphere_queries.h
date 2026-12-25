/* Collision tests for a set of spheres take the triangle second. */

#ifndef HAVOK_TRIANGLE_MULTISPHERE_QUERIES_H
#define HAVOK_TRIANGLE_MULTISPHERE_QUERIES_H

/* Without an agent, the overlap test computes the triangle's terms once for the entire set. */
void __cdecl havok_triangle_multisphere_penetrations(
	void const *a, void const *b, void const *input, void *collector);

#endif
