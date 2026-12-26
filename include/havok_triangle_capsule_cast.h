/* With the triangle first, Havok reverses the pair to test the capsule against the triangle. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CAST_H
#define HAVOK_TRIANGLE_CAPSULE_CAST_H

/* The collector moves the closest point from the triangle to the capsule and reverses the normal. */
void __cdecl havok_triangle_capsule_closest_points(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector);

/* Reverses the cast and puts hits back in the caller's frame. The optional start_collector
   receives contacts at the start of the path. */
void __cdecl havok_triangle_capsule_linear_cast(
	void const *triangle_body, void const *capsule_body, void const *input, void *collector, void *start_collector);

#endif
