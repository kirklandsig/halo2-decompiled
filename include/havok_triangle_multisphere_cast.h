/* With the triangle first, Havok reverses the pair to test the set of spheres against the triangle. */

#ifndef HAVOK_TRIANGLE_MULTISPHERE_CAST_H
#define HAVOK_TRIANGLE_MULTISPHERE_CAST_H

/* For each sphere whose surface separation is strictly below tolerance, the collector moves the
   contact from the triangle to the sphere along the normal by that separation, then reverses the normal. */
void __cdecl havok_triangle_multisphere_closest_points(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector);

/* Sweep the spheres in the opposite direction. The main collector receives the hit fraction.
   The optional start_collector receives only the nearest starting contact if its signed separation
   is below the original tolerance. Each collector scales the triangle's displacement by its own value. */
void __cdecl havok_triangle_multisphere_linear_cast(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector,
	void *start_collector);

#endif
