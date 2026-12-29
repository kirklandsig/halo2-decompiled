/* The overlap test for a triangle and a set of spheres when the triangle is the first body of the pair.
   It runs the test that takes the spheres as the first body and reports the pair in the caller's order. */

#ifndef PHYSLIB_TRIANGLE_MULTISPHERE_QUERIES_H
#define PHYSLIB_TRIANGLE_MULTISPHERE_QUERIES_H

/* Reports the pair once, at the first sphere whose center is closer to the triangle than the sum
   of the two radii. The test computes the triangle's edge and area measures once for up to eight
   spheres. It ignores input. */
void __cdecl physlib_triangle_multisphere_penetrations(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector);

#endif
