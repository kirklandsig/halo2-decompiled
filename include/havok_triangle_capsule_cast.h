/* The collision tests expect the capsule first. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CAST_H
#define HAVOK_TRIANGLE_CAPSULE_CAST_H

/* The collector moves the closest point from the triangle to the capsule along the contact normal. */
void __cdecl havok_triangle_capsule_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Sweeping the triangle is equivalent to moving the capsule in the opposite direction. */
void __cdecl havok_triangle_capsule_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
