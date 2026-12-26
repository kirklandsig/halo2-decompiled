/* With the triangle first, Havok reverses the pair to test the sphere against the triangle. */

#ifndef HAVOK_TRIANGLE_SPHERE_CAST_H
#define HAVOK_TRIANGLE_SPHERE_CAST_H

/* For a gap below tolerance the collector moves the point from the triangle to the sphere by the signed
   separation along the normal, then reverses the normal. */
void __cdecl havok_triangle_sphere_closest_points(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector);

/* Reverses the cast and puts hits back in the caller's frame. The optional start_collector
   receives contacts at the start of the path. */
void __cdecl havok_triangle_sphere_linear_cast(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
