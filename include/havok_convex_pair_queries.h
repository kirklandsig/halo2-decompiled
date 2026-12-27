/* Havok tests convex pairs for overlap and reports contacts within the query tolerance. */

#ifndef HAVOK_CONVEX_PAIR_QUERIES_H
#define HAVOK_CONVEX_PAIR_QUERIES_H

/* Create an agent that keeps the pair's search state between calls. The collision input is unused. */
void *__cdecl havok_convex_agent_create(long first_side, long second_side, long collision_input, long contact_owner);

/* Reports the pair on a nonzero search status or a separation below the sum of the radii.
   Starts a fresh search with all three corners if the second shape is a triangle.
   The input is unused. */
void __cdecl havok_convex_query_penetrations(
	void const *first_side, void const *second_side, void const *input, void *collector_raw);

/* Reports the point on the second surface and the normal in world coordinates when the search
   succeeds and the surface gap is strictly below the input tolerance. Starts a fresh search.
   Success means status zero. The gap is the distance between features minus both radii. */
void __cdecl havok_convex_query_closest_points(
	void const *first_side, void const *second_side, void const *input, void *collector);

#endif
