/* The overlap test for a triangle and a capsule when the triangle is the first body of the pair.
   It runs the test that takes the capsule as the first body and reports the pair in the caller's order. */

#ifndef PHYSLIB_TRIANGLE_CAPSULE_QUERIES_H
#define PHYSLIB_TRIANGLE_CAPSULE_QUERIES_H

/* Reports the pair once if the triangle and the capsule overlap. The test finds up to two contacts,
   as a rule one for each end of the capsule. One with negative separation is enough.
   Touching at zero separation does not count. The test measures the triangle on each call. */
void __cdecl physlib_triangle_capsule_penetrations(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

#endif
