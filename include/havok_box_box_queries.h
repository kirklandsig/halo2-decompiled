/* Collision between two boxes. */

#ifndef HAVOK_BOX_BOX_QUERIES_H
#define HAVOK_BOX_BOX_QUERIES_H

/* Uses the general convex agent if 1.999 times either box's smallest half extent is at most the collision
   tolerance. The test excludes the rounding radii. value is the contact manager. */
void *__cdecl havok_box_box_agent_create(long first_side, long second_side, long collision_input, long value);

/* The same query for a pair that has no agent. */
void __cdecl havok_box_box_closest_points(void const *a_, void const *b_, void const *input_, void *collector_);

/* The same test for a pair that has no agent. */
void __cdecl havok_box_box_penetrations(void const *a_, void const *b_, void const *input_, void *collector_);

#endif
