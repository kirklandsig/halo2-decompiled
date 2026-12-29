/* With the triangle first, the physics library reverses the pair to test the sphere against the triangle. */

#ifndef PHYSLIB_TRIANGLE_SPHERE_CAST_H
#define PHYSLIB_TRIANGLE_SPHERE_CAST_H

/* Reports a closest point on the sphere when its signed separation from the triangle is below tolerance.
   The query moves the point from the triangle to the sphere by that separation along the normal,
   then reverses the normal before passing the point to collector. */
void __cdecl physlib_triangle_sphere_closest_points(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector);

/* Finds when the moving triangle hits the sphere by sweeping the sphere in the opposite direction.
   The cast shifts the hit by the triangle's displacement times the hit fraction before passing it
   to collector.
   The optional start_collector receives the starting contact only below the tolerance in input, without
   the extra tolerance that the cast adds for its own search. The cast shifts this contact by the
   displacement times its signed separation. */
void __cdecl physlib_triangle_sphere_linear_cast(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
