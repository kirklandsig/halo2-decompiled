/* With the triangle first, Havok reverses the pair to test the set of spheres against the triangle. */

#ifndef HAVOK_TRIANGLE_MULTISPHERE_CAST_H
#define HAVOK_TRIANGLE_MULTISPHERE_CAST_H

/* For each sphere within tolerance, the collector moves the contact from the triangle to the sphere along
   the normal by the signed separation, then reverses the normal. */
void __cdecl havok_triangle_multisphere_closest_points(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector);

/* Reverses the cast and puts hits back in the caller's frame. The optional start_collector
   receives contacts at the start of the path. */
void __cdecl havok_triangle_multisphere_linear_cast(
	void const *triangle_body, void const *multisphere_body, void const *input, void *collector,
		void *start_collector);

#endif
