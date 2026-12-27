/* When the transform shape comes second, these queries swap the shapes and restore the caller's order when
   reporting results. */

#ifndef HAVOK_TRANSFORM_SWAPPED_QUERIES_H
#define HAVOK_TRANSFORM_SWAPPED_QUERIES_H

/* Reports overlaps with the transformed child in the caller's body order.
   The collector swaps each pair back. It does not pass the caller's stop flag back to the query. */
void __cdecl havok_transform_query_penetrations_swapped(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

/* Reports closest points between the other shape and the transformed child in the caller's body order.
   The collector moves the point along the normal by the signed separation, reverses the normal
   and forwards the hit. The query then uses the caller's updated distance limit. */
void __cdecl havok_transform_query_closest_points_swapped(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
