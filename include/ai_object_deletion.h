/* Removes AI references to deleted objects while the AI is active. */

#ifndef AI_OBJECT_DELETION_H
#define AI_OBJECT_DELETION_H

/* Clear clump and dialogue references for units, creatures and objects with props. Release unit actors,
   squad links and paths tied to the object. Only projectiles without props skip actor and swarm
   notifications. Always check player seat reservations. */
void __stdcall ai_on_object_deleted(long object_index);

#endif
