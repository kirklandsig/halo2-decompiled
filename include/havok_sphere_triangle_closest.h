/* Closest point queries transform the triangle's corners into world space. */

#ifndef HAVOK_SPHERE_TRIANGLE_CLOSEST_H
#define HAVOK_SPHERE_TRIANGLE_CLOSEST_H

/* Compute the projection terms from the local corners. For gaps below tolerance, report a world point
   on the rounded triangle with the signed gap in w and the normal toward the sphere.
   If the sphere centre lies on the face, the corner order determines the normal. */
void __cdecl havok_sphere_triangle_closest_points(
	void const *sphere_body, void const *triangle_body, void const *query, void *collector);

#endif
