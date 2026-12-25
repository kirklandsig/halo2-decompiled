/* These queries cast a multiray shape against a convex shape without keeping an agent. */

#ifndef HAVOK_MULTIRAY_CONVEX_QUERIES_H
#define HAVOK_MULTIRAY_CONVEX_QUERIES_H

/* The collector receives one contact per ray that hits the convex shape. */
void __cdecl havok_multiray_convex_closest_points(
	void const *a_, void const *b_, void const *input, void *collector_);

/* The collector flips each hit back into the caller's body order. */
void __cdecl havok_convex_multiray_closest_points(
	void const *a, void const *b, void const *input, void *collector);

/* Swapping the bodies reverses the cast direction. Both collectors convert hits back to the original
   order. */
void __cdecl havok_convex_multiray_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
