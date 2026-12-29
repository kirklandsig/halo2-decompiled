/* The AI removes one squad's actors or all actors on request.
   To make room for new objects, it removes sleeping actors without squads and members of inactive squads. */

#ifndef AI_ACTOR_REMOVAL_H
#define AI_ACTOR_REMOVAL_H

/* Removes one squad's actors or all actors if squad_index is NONE.
   Does nothing while AI is inactive. free_immediately frees units now instead of marking
   them for deletion. Swarms are deleted in either case.
   The actor's clump, a group of nearby teammates, counts the removal as a casualty.
   If the actor's character has the assault bit set, the removal also adds to the casualty
   count that can start an assault. */
void __fastcall ai_remove_squad_actors(long squad_index, bool free_immediately);

/* Remove the next actor or squad's actors from the list that ai_importance_list_build fills
   in buffer. Free their units immediately. Return 1 for an actor, the stored unit count for
   a squad or 0 for an empty queue. Set again if entries remain. Level and buffer sizes are unused. */
long __stdcall garbage_remove_next_ai_entry(
	long level, void *buffer, long size, bool *again, void *unused_buffer, long unused_size);

#endif
