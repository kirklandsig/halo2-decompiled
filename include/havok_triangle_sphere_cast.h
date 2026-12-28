/* With the triangle first, Havok reverses the pair to test the sphere against the triangle. */

#ifndef HAVOK_TRIANGLE_SPHERE_CAST_H
#define HAVOK_TRIANGLE_SPHERE_CAST_H

/* Reports a closest point on the sphere when its signed separation from the triangle is below tolerance.
   The collector moves the point from the triangle to the sphere by that separation along the normal,
   then reverses the normal. */
void __cdecl havok_triangle_sphere_closest_points(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector);

/* Finds when the moving triangle hits the sphere by sweeping the sphere in the opposite direction.
   The main collector shifts the hit by the triangle's displacement times the hit fraction.
   The optional start_collector receives the starting contact only below the tolerance in input, without
   the extra tolerance that the cast adds for its own search. It uses the signed separation in place
   of the fraction. */
void __cdecl havok_triangle_sphere_linear_cast(
	void const *triangle_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
