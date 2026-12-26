/* A sphere tests against the nearest point on the line segment between the capsule ends. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

/* Report a point on the capsule only if the surface gap is below the tolerance. When the sphere centre
   lies on the segment, use a normal perpendicular to it. */
void __cdecl havok_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
