/* The end of the table that records which actor has claimed which firing position. */

#ifndef ACTOR_FIRING_POSITION_CLEANUP_H
#define ACTOR_FIRING_POSITION_CLEANUP_H

/* Frees the table that actor_storage_initialize creates. */
void ai_free_position_owner_table(void);

#endif
