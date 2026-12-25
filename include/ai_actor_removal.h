/* Removing squad actors and collecting unused AI entries. */

#ifndef AI_ACTOR_REMOVAL_H
#define AI_ACTOR_REMOVAL_H

/* Removes a squad's actors, or all actors when squad_index is -1. With free_immediately set, units are freed
   immediately. Otherwise they are marked for deletion. Swarms are deleted in either case. */
void __fastcall ai_remove_squad_actors(long squad_index, bool free_immediately);

/* Removes the next entry for g_object_garbage_collection_table. Returns 1 for an actor, the stored unit
   count for a squad or 0 for an empty queue. Sets again if more entries remain. */
long __stdcall garbage_remove_next_ai_entry(
	long level, void *buffer, long size, bool *again, void *unused_buffer, long unused_size);

#endif
