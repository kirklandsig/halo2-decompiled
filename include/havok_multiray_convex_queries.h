/* Collision queries between a multiray shape (a set of line segments) and a convex shape, without keeping
   an agent. The closest point queries test each ray where it stands. The linear cast moves the convex
   body along a path. */

#ifndef HAVOK_MULTIRAY_CONVEX_QUERIES_H
#define HAVOK_MULTIRAY_CONVEX_QUERIES_H

/* Report one world contact per ray hit. The fourth component of the hit point holds the signed
   distance from the ray end, negative for an earlier hit. The query ignores input. */
void __cdecl havok_multiray_convex_closest_points(
	void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector_arg);

/* Report one contact per ray hit with the convex body first. To restore the caller's body
   order, move the point along the normal by the signed distance and reverse the normal. */
void __cdecl havok_convex_multiray_closest_points(
	void const *convex_body, void const *multiray_body, void const *input, void *collector);

/* Cast the convex body against the multiray shape by moving the rays along the reverse path.
   Report hits to the collectors in the caller's body order. The main collector receives a path
   fraction. The optional start collector receives the nearest initial contact with its signed
   distance if that distance is below the requested tolerance. */
void __cdecl havok_convex_multiray_linear_cast(
	void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector);

#endif
