/* A triangle can move against a set of spheres. */

#ifndef HAVOK_TRIANGLE_MULTISPHERE_CAST_H
#define HAVOK_TRIANGLE_MULTISPHERE_CAST_H

/* For each sphere within tolerance, the collector moves the contact from the triangle to the sphere along
   the normal by the signed separation, then reverses the normal. */
void __cdecl havok_triangle_multisphere_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Sweeping the spheres in the opposite direction keeps the triangle fixed during the test. */
void __cdecl havok_triangle_multisphere_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
