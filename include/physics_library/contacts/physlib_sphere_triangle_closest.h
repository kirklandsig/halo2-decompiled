/* The closest point query for a sphere and a triangle that needs no collision agent.
   It transforms the triangle's corners into world space. */

#ifndef PHYSLIB_SPHERE_TRIANGLE_CLOSEST_H
#define PHYSLIB_SPHERE_TRIANGLE_CLOSEST_H

/* Reports a world contact point when the gap is below tolerance.
   The triangle extends by its radius in every direction. The signed gap is the distance
   from the sphere center to the selected point on the flat triangle minus both radii.
   A face projection just beyond an edge also counts if all three corner weights exceed -0.001.
   In that case the query uses the distance to the plane and the contact can lie outside the rounded surface.
   The point's fourth component (w) holds the gap. The normal points toward the sphere.
   If the sphere center lies on the face, the corner order determines the normal.
   Each query computes barycentric terms from the local corners. They give the three corner
   weights of the sphere center's projection onto the triangle's plane. */
void __cdecl physlib_sphere_triangle_closest_points(
	void const *sphere_body, void const *triangle_body, void const *query, void *collector);

#endif
