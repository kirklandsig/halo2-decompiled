/* Havok reports overlaps in triangle-first order after testing the capsule first. */

#ifndef HAVOK_TRIANGLE_CAPSULE_QUERIES_H
#define HAVOK_TRIANGLE_CAPSULE_QUERIES_H

/* Reports the pair once if either of the first two contacts has negative separation.
   Touching at zero separation does not count. The test measures the triangle on each call. */
void __cdecl havok_triangle_capsule_penetrations(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

#endif
