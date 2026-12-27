/* A box pair can keep an agent for repeated contacts. The two queries below run without one
   and add each box's rounding radius to its half extents before testing for overlap. */

#ifndef HAVOK_BOX_BOX_QUERIES_H
#define HAVOK_BOX_BOX_QUERIES_H

/* Creates a collision agent for two boxes. It returns the general convex agent if 1.999 times
   either box's smallest half extent is at most the collision tolerance. The test excludes
   the rounding radii. Otherwise it returns an agent that keeps the pair's contacts. */
void *__cdecl havok_box_box_agent_create(long first_side, long second_side, long collision_input, long contact_manager);

/* Reports one contact if the boxes pass the overlap test and the search finds a corner
   against a face or a pair of edges that supplies a contact. */
void __cdecl havok_box_box_closest_points(
	void const *first_side, void const *second_side, void const *collision_input, void *collector);

/* Reports the pair if the boxes overlap or are within the collision tolerance. */
void __cdecl havok_box_box_penetrations(
	void const *first_side, void const *second_side, void const *collision_input, void *collector);

#endif
