/* Havok tests convex pairs for overlap and reports contacts within the query tolerance. */

#ifndef HAVOK_CONVEX_PAIR_QUERIES_H
#define HAVOK_CONVEX_PAIR_QUERIES_H

void *__cdecl havok_convex_agent_create(long first_side, long second_side, long collision_input, long value);

/* This overlap test starts a fresh search, using all three corners if the second shape is a triangle. */
void __cdecl havok_convex_query_penetrations(
	void const *a_, void const *b_, void const *input, void *collector_);

/* Start a fresh search and account for both radii. If the surfaces are within tolerance, report the point
   on the second surface and the contact normal in world coordinates. */
void __cdecl havok_convex_query_closest_points(
	void const *a_, void const *b_, void const *input, void *collector);

#endif
