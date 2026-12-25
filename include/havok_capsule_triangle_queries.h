/* Contacts, the closest point and the overlap of a capsule and a triangle, which has two sides and a
   radius of its own. */

#ifndef HAVOK_CAPSULE_TRIANGLE_QUERIES_H
#define HAVOK_CAPSULE_TRIANGLE_QUERIES_H

/* The same without an agent: the triangle's weights are worked out here. */
void __cdecl havok_capsule_triangle_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* The same without an agent: the triangle's weights are worked out here. */
void __cdecl havok_capsule_triangle_penetrations(
	void const *a, void const *b, void const *input, void *collector);

#endif
