/* The dispatcher uses this factory for convex pairs with one or two swept shapes. */

#ifndef HAVOK_SWEPT_PAIR_CREATE_H
#define HAVOK_SWEPT_PAIR_CREATE_H

/* Returns a new swept pair agent with both sweep flags clear. first_side and second_side are addresses
   of the two shape and placement records. The factory ignores collision_input. */
void *__cdecl havok_swept_pair_agent_create(
	long first_side, long second_side, long collision_input, long contact_owner);

#endif
