/* Sphere and capsule queries measure from the sphere centre to the nearest point on the capsule's axis
   segment. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

void __cdecl havok_sphere_capsule_closest_points(
	void const *a, void const *b, void const *input, void *collector);

#endif
