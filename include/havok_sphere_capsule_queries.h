/* Closest point queries test a sphere against the nearest point on the line segment between the capsule ends. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

/* Reports a point on the capsule to collector when the gap is below tolerance.
   The fourth component (w) holds the signed gap, and the normal points toward the sphere center.
   If the center lies on the segment, the perpendicular normal requires distinct capsule ends. */
void __cdecl havok_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
