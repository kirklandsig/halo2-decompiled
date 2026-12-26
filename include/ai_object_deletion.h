/* Removes AI references to deleted objects while the AI is active. */

#ifndef AI_OBJECT_DELETION_H
#define AI_OBJECT_DELETION_H

/* Clear clump and dialogue references for units, creatures and objects marked as having a prop.
   Release unit actors and squad links. Clear machine path bindings and the owners of dynamic
   firing point sets. Only projectiles without the prop flag skip actor and swarm notifications.
   Always check player seat reservations while AI is active. */
void __stdcall ai_on_object_deleted(long object_index);

#endif
