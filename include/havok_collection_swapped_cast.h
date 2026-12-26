/* Casting a shape along a path against a shape collection. */

#ifndef HAVOK_COLLECTION_SWAPPED_CAST_H
#define HAVOK_COLLECTION_SWAPPED_CAST_H

struct s_havok_collection_query_side;
struct s_havok_cast_query;

/* Casts the collection backwards and uses the original displacement to restore hit positions.
   The optional start_collector receives closest points at the start of the path. */
void __cdecl havok_collection_query_linear_cast_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_cast_query const *query, void *collector, void *start_collector);

#endif
