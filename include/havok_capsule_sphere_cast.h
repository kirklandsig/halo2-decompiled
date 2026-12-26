/* Queries for a capsule and a sphere, in that order. */

#ifndef HAVOK_CAPSULE_SPHERE_CAST_H
#define HAVOK_CAPSULE_SPHERE_CAST_H

/* Reports the closest contact within tolerance in capsule-first order. */
void __cdecl havok_capsule_sphere_closest_points(
	void const *capsule_body, void const *sphere_body, void const *input, void *collector);

/* Casts the sphere along the reversed path and restores capsule-first results. The optional second
   collector receives the contact at the start if it lies within tolerance. */
void __cdecl havok_capsule_sphere_linear_cast(
	void const *capsule_body, void const *sphere_body, void const *input, void *collector, void *second_collector);

#endif
