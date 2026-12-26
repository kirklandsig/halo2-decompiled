/* Havok reports overlaps in triangle-first order after testing the capsule first. */

#ifndef HAVOK_TRIANGLE_CAPSULE_QUERIES_H
#define HAVOK_TRIANGLE_CAPSULE_QUERIES_H

/* Measures the triangle for this call and reports the pair if the capsule overlaps it. */
void __cdecl havok_triangle_capsule_penetrations(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

#endif
