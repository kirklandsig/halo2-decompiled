/* The dispatcher uses this factory for convex pairs with one or two swept shapes. */

#ifndef HAVOK_SWEPT_PAIR_CREATE_H
#define HAVOK_SWEPT_PAIR_CREATE_H

/* The new agent starts with its moving_sides field cleared. */
void *__cdecl havok_swept_pair_agent_create(
	long first_side, long second_side, long collision_input, long value);

#endif
