/* The sphere tests take the triangle second. */

#ifndef HAVOK_TRIANGLE_SPHERE_QUERIES_H
#define HAVOK_TRIANGLE_SPHERE_QUERIES_H

/* Without an agent, the overlap test computes the triangle's terms on each call. */
void __cdecl havok_triangle_sphere_penetrations(
	void const *a, void const *b, void const *input, void *collector);

#endif
