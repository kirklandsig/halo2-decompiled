/* Collision queries between a shape collection and another shape. */

#ifndef HAVOK_COLLECTION_QUERIES_H
#define HAVOK_COLLECTION_QUERIES_H

struct s_havok_collection_query_side;
struct s_havok_collection_query_input;
struct s_havok_early_out_collector;

/* Each child that passes the filter uses the closest point query for the two shape types. */
void __cdecl havok_collection_query_closest_points(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, void *collector);

/* Casts every accepted child against the other body. The optional start_collector receives closest
   points at the start of the path. */
void __cdecl havok_collection_query_linear_cast(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, void *collector, void *start_collector);

/* Tests accepted children until the collector asks to stop or the keys run out. */
void __cdecl havok_collection_query_penetrations(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

/* Reports pairs in the caller's order. The temporary collector never copies back early_out. */
void __cdecl havok_collection_query_penetrations_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

/* Restores the order of the bodies and reverses the normal of each hit. */
void __cdecl havok_collection_query_closest_points_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, void *collector);

#endif
