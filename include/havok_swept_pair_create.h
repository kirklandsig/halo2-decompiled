/* The dispatcher uses this factory for convex pairs with one or two swept shapes. */

#ifndef HAVOK_SWEPT_PAIR_CREATE_H
#define HAVOK_SWEPT_PAIR_CREATE_H

/* Returns a new c_havok_swept_pair_agent with both sweep flags clear. first_side and second_side
   point to s_havok_transform_agent_side records that supply the shapes and their placements.
   contact_owner is the address of the contact manager. The factory ignores collision_input. */
void *__cdecl havok_swept_pair_agent_create(
	long first_side, long second_side, long collision_input, long contact_owner);

#endif
