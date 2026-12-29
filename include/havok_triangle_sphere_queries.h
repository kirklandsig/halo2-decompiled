/* The overlap test takes the sphere as its first body. This wrapper swaps the bodies back to report
   the triangle first. */

#ifndef HAVOK_TRIANGLE_SPHERE_QUERIES_H
#define HAVOK_TRIANGLE_SPHERE_QUERIES_H

/* Reports the pair only if the center is closer to the triangle than the sum of the radii.
   The test ignores input, including the contact tolerance. */
void __cdecl havok_triangle_sphere_penetrations(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector);

#endif
