/* Closest point queries test a sphere against the nearest point on the line segment between the capsule ends. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

/* Report a point on the capsule to the collector when the gap is below tolerance.
   The fourth component (w) of the point holds the signed gap. The normal points from the nearest
   point on the segment toward the sphere center. If the center lies on the segment, the query
   chooses a normal perpendicular to the segment. This requires distinct capsule ends. */
void __cdecl havok_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
