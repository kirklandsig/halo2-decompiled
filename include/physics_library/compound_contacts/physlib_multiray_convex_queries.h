/* Collision queries between a multiray shape (a set of line segments) and a convex shape, without keeping
   an agent. The closest point queries test each ray where it stands. The linear cast moves the convex
   body along a path. */

#ifndef PHYSLIB_MULTIRAY_CONVEX_QUERIES_H
#define PHYSLIB_MULTIRAY_CONVEX_QUERIES_H

/* Report one world contact per ray hit. The fourth component of the hit point holds the signed
   distance from the ray end, negative for an earlier hit. The query ignores input. */
void __cdecl physlib_multiray_convex_closest_points(
	void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector_arg);

/* Report one contact per ray hit with the convex body first. Before the caller's collector receives
   each hit, the query moves the point along the normal by the signed distance and reverses the normal.
   The query ignores input. */
void __cdecl physlib_convex_multiray_closest_points(
	void const *convex_body, void const *multiray_body, void const *input, void *collector);

/* Cast the convex body against the multiray shape by moving the rays along the reverse path.
   input points to an s_physlib_swapped_cast_query from physlib_reversed_cast.h.
   Report hits to the collectors in the caller's body order. The main collector receives a path
   fraction. The optional start collector receives the nearest initial contact with its signed
   distance if that distance is below the requested tolerance. */
void __cdecl physlib_convex_multiray_linear_cast(
	void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector);

#endif
