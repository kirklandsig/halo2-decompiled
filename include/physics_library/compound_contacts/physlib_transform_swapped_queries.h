/* Overlap and closest point queries for a pair with a transform shape second. A transform shape places another
   shape, its child, by a transform. The queries in physlib_transform_child_queries.h take it first, so these
   swap the two bodies and restore the caller's order when reporting results. */

#ifndef PHYSLIB_TRANSFORM_SWAPPED_QUERIES_H
#define PHYSLIB_TRANSFORM_SWAPPED_QUERIES_H

/* Reports overlaps with the transformed child in the caller's body order.
   The collector swaps each pair back. It does not pass the caller's stop flag back to the query. */
void __cdecl physlib_transform_query_penetrations_swapped(
	void const *other_body, void const *transform_body, void const *input, void *collector);

/* Reports closest points between the other shape and the transformed child in the caller's body order.
   The collector moves the point along the normal by the signed separation, reverses the normal
   and forwards the hit. The query then uses the caller's updated distance limit. */
void __cdecl physlib_transform_query_closest_points_swapped(
	void const *other_body, void const *transform_body, void const *input, void *collector);

#endif
