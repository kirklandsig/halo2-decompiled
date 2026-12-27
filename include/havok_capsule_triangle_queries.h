/* A capsule can touch either face of a rounded triangle. These queries compute the triangle
   measures for each call without keeping an agent. */

#ifndef HAVOK_CAPSULE_TRIANGLE_QUERIES_H
#define HAVOK_CAPSULE_TRIANGLE_QUERIES_H

/* Reports the closer of up to two candidate contacts if its separation is below the input tolerance. */
void __cdecl havok_capsule_triangle_closest_points(
	void const *capsule_body, void const *triangle_body, void const *input, void *collector);

/* Reports the pair when either of up to two candidate contacts has negative separation. */
void __cdecl havok_capsule_triangle_penetrations(
	void const *capsule_body, void const *triangle_body, void const *input, void *collector);

#endif
