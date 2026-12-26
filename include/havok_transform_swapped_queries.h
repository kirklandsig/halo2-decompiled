/* When the transform shape comes second, these queries swap the shapes and restore the caller's order when
   reporting results. */

#ifndef HAVOK_TRANSFORM_SWAPPED_QUERIES_H
#define HAVOK_TRANSFORM_SWAPPED_QUERIES_H

/* The collector swaps each penetrating pair back before reporting it. */
void __cdecl havok_transform_query_penetrations_swapped(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

/* The collector reports each closest point from the opposite side of the pair. */
void __cdecl havok_transform_query_closest_points_swapped(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
