/* Havok reports overlaps in triangle-first order after testing the set of spheres first. */

#ifndef HAVOK_TRIANGLE_MULTISPHERE_QUERIES_H
#define HAVOK_TRIANGLE_MULTISPHERE_QUERIES_H

/* Computes the triangle terms once and reports the pair at the first overlapping sphere. Tangency is
   excluded. */
void __cdecl havok_triangle_multisphere_penetrations(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector);

#endif
