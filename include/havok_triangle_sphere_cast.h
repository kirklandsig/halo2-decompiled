/* Havok tests a triangle against a sphere by giving the sphere to the collision routines first. */

#ifndef HAVOK_TRIANGLE_SPHERE_CAST_H
#define HAVOK_TRIANGLE_SPHERE_CAST_H

/* The collector moves the point from the triangle to the sphere by the signed separation along the normal,
   then reverses the normal. */
void __cdecl havok_triangle_sphere_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Moving the sphere in the opposite direction gives the same relative motion as sweeping the triangle. */
void __cdecl havok_triangle_sphere_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
