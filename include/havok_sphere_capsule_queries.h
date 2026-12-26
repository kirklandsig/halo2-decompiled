/* A sphere tests against the nearest point on the line segment between the capsule ends. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

/* For a gap below tolerance, report a point on the capsule with the signed gap in w and the normal
   toward the sphere centre. If the centre lies on the segment, the perpendicular normal requires
   distinct capsule ends. */
void __cdecl havok_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
