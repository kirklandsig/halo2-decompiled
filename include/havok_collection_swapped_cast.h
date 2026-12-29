/* Casting a shape along a path against a shape collection. */

#ifndef HAVOK_COLLECTION_SWAPPED_CAST_H
#define HAVOK_COLLECTION_SWAPPED_CAST_H

struct s_havok_collection_query_side;
struct s_havok_cast_query;

/* Casts other_body along the path in query against collection_body and reports hits to collector.
   It casts the collection backward, swaps the bodies back and reverses each hit normal.
   It adds the original displacement times the hit fraction to each hit position.
   For closest points sent to the optional start_collector, the signed separation takes
   the place of the hit fraction. */
void __cdecl havok_collection_query_linear_cast_swapped(
	s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body,
	s_havok_cast_query const *query, void *collector, void *start_collector);

#endif
