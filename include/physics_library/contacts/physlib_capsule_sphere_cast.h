/* Queries for a capsule and a sphere, in that order. */

#ifndef PHYSLIB_CAPSULE_SPHERE_CAST_H
#define PHYSLIB_CAPSULE_SPHERE_CAST_H

/* Reports the closest point on the sphere if separation is strictly below the input tolerance.
   The normal points toward the capsule. */
void __cdecl physlib_capsule_sphere_closest_points(
	void const *capsule_body, void const *sphere_body, void const *input, void *collector);

/* Casts the capsule against the sphere. It sweeps the sphere along the reversed path and restores
   capsule-first results. The optional start collector receives the starting contact if its separation
   is below tolerance, even on a miss. */
void __cdecl physlib_capsule_sphere_linear_cast(
	void const *capsule_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
