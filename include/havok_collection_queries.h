/* Collision queries between a shape collection and another shape. */

#ifndef HAVOK_COLLECTION_QUERIES_H
#define HAVOK_COLLECTION_QUERIES_H

struct s_havok_collection_query_side;
struct s_havok_collection_query_input;
struct s_havok_early_out_collector;

/* For each accepted child of a, the child type and the type of b select the closest point query. */
void __cdecl havok_collection_query_closest_points(
	s_havok_collection_query_side const *a, s_havok_collection_query_side const *b,
	s_havok_collection_query_input const *input, void *collector);

/* Without a stored agent, the dispatcher casts each child of a that passes the filter against b. */
void __cdecl havok_collection_query_linear_cast(
	s_havok_collection_query_side const *a, s_havok_collection_query_side const *b,
	s_havok_collection_query_input const *input, void *collector, void *start_collector);

/* Tests accepted children of a against b until the collector asks to stop or the keys run out. */
void __cdecl havok_collection_query_penetrations(
	s_havok_collection_query_side const *a, s_havok_collection_query_side const *b,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

void __cdecl havok_collection_query_penetrations_swapped(
	s_havok_collection_query_side const *b, s_havok_collection_query_side const *a,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points_swapped(
	s_havok_collection_query_side const *b, s_havok_collection_query_side const *a,
	s_havok_collection_query_input const *input, void *collector);

#endif
