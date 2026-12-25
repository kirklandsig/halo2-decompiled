/* Removes AI references to deleted objects while the AI is active. */

#ifndef AI_OBJECT_DELETION_H
#define AI_OBJECT_DELETION_H

/* Bipeds (0), vehicles (1), creatures (12) and objects marked as props need clump and dialogue cleanup.
   Only unmarked projectiles (5) skip actor and swarm notifications. Every deletion checks seat
   reservations. */
void __stdcall ai_on_object_deleted(long object_index);

#endif
