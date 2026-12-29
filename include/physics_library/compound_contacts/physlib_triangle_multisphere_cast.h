/* With the triangle first, the physics library reverses the pair to test the set of spheres against the triangle. */

#ifndef PHYSLIB_TRIANGLE_MULTISPHERE_CAST_H
#define PHYSLIB_TRIANGLE_MULTISPHERE_CAST_H

/* Reports a closest point on each sphere whose signed surface separation is strictly below tolerance.
   The query moves the contact from the triangle to the sphere along the normal by that separation,
   then reverses the normal before passing the contact to collector. */
void __cdecl physlib_triangle_multisphere_closest_points(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector);

/* Finds when the moving triangle hits the set of spheres by sweeping the spheres in reverse.
   The cast adds the triangle's displacement times the hit fraction to the position sent to collector.
   The optional start_collector receives only the nearest starting contact if its signed separation
   is below the tolerance in input, without the extra tolerance that the cast adds for its own search.
   The cast uses that separation in place of the fraction
   when shifting the starting contact. */
void __cdecl physlib_triangle_multisphere_linear_cast(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector,
	void *start_collector);

#endif
