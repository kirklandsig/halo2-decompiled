/* Sphere and triangle overlap tests work in the triangle's local frame. */

#ifndef HAVOK_SPHERE_TRIANGLE_PENETRATIONS_H
#define HAVOK_SPHERE_TRIANGLE_PENETRATIONS_H

/* Without an agent, each query computes the projection terms from the triangle corners. */
void __cdecl havok_sphere_triangle_penetrations(
	void const *a_, void const *b_, void const *input, void *collector);

#endif
