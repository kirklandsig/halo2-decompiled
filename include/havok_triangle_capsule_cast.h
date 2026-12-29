/* With the triangle first, Havok reverses the pair to test the capsule against the triangle. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CAST_H
#define HAVOK_TRIANGLE_CAPSULE_CAST_H

/* The test finds up to two contacts, usually one for each end of the capsule. It reports the closer
   contact only if its separation is below the query tolerance.
   The query moves the point from the triangle to the capsule and reverses the normal before passing
   the contact to collector. */
void __cdecl havok_triangle_capsule_closest_points(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

/* Finds when the moving triangle hits the capsule by sweeping the capsule in the opposite direction.
   The cast reports hits in triangle-first order. It shifts each hit by the triangle's displacement
   times the hit fraction.
   The optional start_collector receives the nearest starting contact if its separation is below
   the tolerance in input, even if the shapes are moving apart. The cast shifts this contact by
   the displacement times its signed separation. */
void __cdecl havok_triangle_capsule_linear_cast(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector, void *start_collector);

#endif
