/* With the triangle first, Havok reverses the pair to test the capsule against the triangle. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CAST_H
#define HAVOK_TRIANGLE_CAPSULE_CAST_H

/* Reports the closer of the first two contacts only if its separation is below the query tolerance.
   The collector moves the point from the triangle to the capsule and reverses the normal. */
void __cdecl havok_triangle_capsule_closest_points(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

/* Sweeps the capsule in the opposite direction and reports hits in triangle-first order.
   The optional start_collector receives the nearest starting contact if its separation is below
   the original tolerance, even if the shapes are moving apart. */
void __cdecl havok_triangle_capsule_linear_cast(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector, void *start_collector);

#endif
