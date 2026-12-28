/* The closest point query for a sphere and a triangle that needs no collision agent.
   It transforms the triangle's corners into world space. */

#ifndef HAVOK_SPHERE_TRIANGLE_CLOSEST_H
#define HAVOK_SPHERE_TRIANGLE_CLOSEST_H

/* Reports a world point on the rounded triangle when the gap is below tolerance.
   The fourth component (w) holds the signed gap. The normal points toward the sphere.
   If the sphere center lies on the face, the corner order determines the normal.
   Each query computes the triangle's barycentric edge terms from the local corners to locate the sphere center on the triangle. */
void __cdecl havok_sphere_triangle_closest_points(
	void const *sphere_body, void const *triangle_body, void const *query, void *collector);

#endif
