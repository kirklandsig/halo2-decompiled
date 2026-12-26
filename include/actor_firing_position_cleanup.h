/* Each claimed firing position has one owner. AI shutdown releases the table of claims. */

#ifndef ACTOR_FIRING_POSITION_CLEANUP_H
#define ACTOR_FIRING_POSITION_CLEANUP_H

/* Frees the allocated table and clears g_firing_position_owners. */
void ai_free_position_owner_table(void);

#endif
