/* Declares collision queries between a shape collection and another shape.
   A collection agent keeps track of which children are paired with the other shape between
   updates. These queries work without an agent. Each query filters the collection's children
   by key and chooses a collision test for each accepted child and the other shape.
   This header also defines the input header and constants that the two reversed casts share. */

#ifndef HAVOK_COLLECTION_QUERIES_H
#define HAVOK_COLLECTION_QUERIES_H

/* To test a shape moving against a collection, both the swapped agent and the query without
   an agent move the collection backward instead. They reverse the sign of every component
   of the displacement. The collectors initially accept hits up to the largest finite float. */
enum { k_havok_collection_cast_lanes = 4 };
#define k_havok_float_sign_bit_mask 0x80000000
#define k_havok_collection_maximum_hit_distance 3.40282347e+38f

/* The start of a cast's input. The reversed casts copy the four words of
   s_havok_cast_distance_query (havok_pair_linear_cast.cpp) unchanged.
   The first, second and fourth words are addresses. */
struct s_havok_collection_cast_header
{
	long dispatcher;
	long collision_filter;
	long tolerance_bits;
	long cast_settings;
};

/* havok_collection_queries.cpp defines these three records. A query side is one body of the pair:
   its shape, its key, its placement and its parent. The query input starts with the dispatcher
   and the filter. */
struct s_havok_collection_query_side;
struct s_havok_collection_query_input;
struct s_havok_early_out_collector;

/* Finds closest points between each accepted child and the other body and sends them to the collector.
   The two shape types select the query for each child. */
void __cdecl havok_collection_query_closest_points(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, void *collector);

/* Tests each accepted child for collisions as the collection moves along a straight path.
   The input must contain the full cast settings and displacement. The collection reads the
   dispatcher and filter at the start of the input and passes the whole input to each cast.
   The optional start_collector receives closest points at the start of the path. */
void __cdecl havok_collection_query_linear_cast(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, void *collector, void *start_collector);

/* Reports pairs in which an accepted child overlaps the other body.
   Stops when the collector asks to stop or the keys run out. */
void __cdecl havok_collection_query_penetrations(
	s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

/* Reports overlapping pairs in the caller's order when the collection comes second.
   The temporary collector ignores the caller's early_out, so the query continues
   through all accepted children. */
void __cdecl havok_collection_query_penetrations_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);

/* Finds closest points when the caller supplies the collection second.
   It restores the caller's body order, moves each point along the normal by the signed
   separation and reverses the normal. */
void __cdecl havok_collection_query_closest_points_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_collection_query_input const *input, void *collector);

#endif
