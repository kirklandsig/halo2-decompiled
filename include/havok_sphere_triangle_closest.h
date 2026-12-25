/* Closest point queries transform the triangle's corners into world space. */

#ifndef HAVOK_SPHERE_TRIANGLE_CLOSEST_H
#define HAVOK_SPHERE_TRIANGLE_CLOSEST_H

/* Without an agent to cache the barycentric terms, each query computes them from the local corners. */
void __cdecl havok_sphere_triangle_closest_points(
	void const *a_, void const *b_, void const *input_, void *collector);

#endif
