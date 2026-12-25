/* Casting a shape along a path against a shape collection. */

#ifndef HAVOK_COLLECTION_SWAPPED_CAST_H
#define HAVOK_COLLECTION_SWAPPED_CAST_H

struct s_havok_collection_query_side;
struct s_havok_cast_query;

/* Casts b against collection a. Both collectors use the original direction to restore hit positions. The
   optional second_collector receives closest points at the start of the path. */
void __cdecl havok_collection_query_linear_cast_swapped(
	s_havok_collection_query_side const *b, s_havok_collection_query_side const *a,
	s_havok_cast_query const *query, void *collector, void *second_collector);

#endif
