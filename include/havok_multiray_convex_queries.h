/* These queries cast a multiray shape against a convex shape without keeping an agent. */

#ifndef HAVOK_MULTIRAY_CONVEX_QUERIES_H
#define HAVOK_MULTIRAY_CONVEX_QUERIES_H

/* Report one world contact per ray hit. The signed distance from the ray end is negative for an earlier hit.
   The query ignores input. */
void __cdecl havok_multiray_convex_closest_points(
	void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector_arg);

/* The collector flips each hit back into the caller's body order. */
void __cdecl havok_convex_multiray_closest_points(
	void const *convex_body, void const *multiray_body, void const *input, void *collector);

/* Swapping the bodies reverses the cast direction. Both collectors convert hits back to the original
   order. The start collector is optional. */
void __cdecl havok_convex_multiray_linear_cast(
	void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector);

#endif
