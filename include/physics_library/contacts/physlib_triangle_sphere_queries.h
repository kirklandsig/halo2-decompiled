/* The overlap test takes the sphere as its first body. This wrapper swaps the bodies back to report
   the triangle first. */

#ifndef PHYSLIB_TRIANGLE_SPHERE_QUERIES_H
#define PHYSLIB_TRIANGLE_SPHERE_QUERIES_H

/* Reports the pair only if the center is closer to the triangle than the sum of the radii.
   The test ignores input, including the contact tolerance. */
void __cdecl physlib_triangle_sphere_penetrations(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector);

#endif
