/* Queries for a capsule and a sphere, in that order. */

#ifndef HAVOK_CAPSULE_SPHERE_CAST_H
#define HAVOK_CAPSULE_SPHERE_CAST_H

/* Passes the closest points of the pair to the collector, as seen from the capsule's side, without an
   agent. */
void __cdecl havok_capsule_sphere_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Moves the sphere against the capsule instead of the capsule against the sphere: the direction of the
   path is turned around, and each collector is wrapped in one that turns its results back. */
void __cdecl havok_capsule_sphere_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
