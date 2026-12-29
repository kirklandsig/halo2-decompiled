/* Havok tests convex pairs for overlap and reports contacts within the query tolerance.
   Each side is the address of a body record, laid out as s_havok_convex_query_body in havok_convex_pair.h.
   That header also has the collectors: c_havok_convex_penetration_collector for the overlap query and
   c_havok_convex_contact_collector for the closest points. */

#ifndef HAVOK_CONVEX_PAIR_QUERIES_H
#define HAVOK_CONVEX_PAIR_QUERIES_H

/* Create an agent that keeps the pair's search state between calls. The collision input is unused. */
void *__cdecl havok_convex_agent_create(long first_side, long second_side, long collision_input, long contact_owner);

/* Reports the pair as overlapping if the search returns a nonzero status or the separation
   is below the sum of the radii. Each call starts a fresh search. If the second shape is
   a triangle, the search starts with all three corners. The input is unused. */
void __cdecl havok_convex_query_penetrations(
	void const *first_side, void const *second_side, void const *input, void *collector_raw);

/* Reports the point on the second surface and the normal in world coordinates when the search
   succeeds and the surface gap is strictly below the input tolerance. Starts a fresh search.
   Success means status zero. The gap is the distance between features minus both radii. */
void __cdecl havok_convex_query_closest_points(
	void const *first_side, void const *second_side, void const *input, void *collector);

#endif
