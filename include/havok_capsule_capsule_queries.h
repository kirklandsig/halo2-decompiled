/* Havok compares the distance between the two finite segments with the sum of their radii. */

#ifndef HAVOK_CAPSULE_CAPSULE_QUERIES_H
#define HAVOK_CAPSULE_CAPSULE_QUERIES_H

/* The same query without an agent. */
void __cdecl havok_capsule_capsule_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Reports the pair to the collector when the segments are closer than the sum of the radii. */
void __cdecl havok_capsule_capsule_penetrations(
	void const *a, void const *b, void const *input, void *collector);

#endif
