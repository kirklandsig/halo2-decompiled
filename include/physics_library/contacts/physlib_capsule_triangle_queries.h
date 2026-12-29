/* The closest point and overlap queries for a capsule and a rounded triangle, in that order.
   They compute the triangle measures for each call without keeping an agent.
   The capsule can touch either face of the triangle. */

#ifndef PHYSLIB_CAPSULE_TRIANGLE_QUERIES_H
#define PHYSLIB_CAPSULE_TRIANGLE_QUERIES_H

/* Reports the closer of up to two candidate contacts if its separation is below the input tolerance. */
void __cdecl physlib_capsule_triangle_closest_points(
	void const *capsule_body, void const *triangle_body, void const *input, void *collector);

/* Reports the pair when either of up to two candidate contacts has negative separation. */
void __cdecl physlib_capsule_triangle_penetrations(
	void const *capsule_body, void const *triangle_body, void const *input, void *collector);

#endif
