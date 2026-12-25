/* The overlap and distance tests take the capsule first. */

#ifndef HAVOK_TRIANGLE_CAPSULE_QUERIES_H
#define HAVOK_TRIANGLE_CAPSULE_QUERIES_H

/* The direct overlap test measures the triangle on each call. */
void __cdecl havok_triangle_capsule_penetrations(
	void const *a, void const *b, void const *input, void *collector);

#endif
