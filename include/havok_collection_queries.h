/* Collision queries without a stored agent. Each query filters the collection's children by key
   and chooses a collision test for each accepted child and the other shape. */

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

/* Reports pairs in the caller's order. The temporary collector ignores the caller's early_out,
   so the query continues through all accepted children. */
void __cdecl havok_collection_query_penetrations_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

/* Restores the order of the bodies, moves each point along the normal by the signed separation
   and reverses the normal. */
void __cdecl havok_collection_query_closest_points_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, void *collector);

#endif
