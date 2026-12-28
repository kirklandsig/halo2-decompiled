// @flags /O2 /Gr
/* Remove the actors of one squad or all actors, together with their units or swarms.
   When object memory or free headers run critically low, the garbage collector removes
   one entry at a time from the list built by ai_importance_list_build. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_actor_traversal.h"
#include "ai_actor_removal.h"
#include "ai.h"

// The this pointer is the index of the actor: it is a member function to match the original's calling convention.
// This view of c_actor_removal in actor_lifecycle.cpp declares the method without noinline to match the original's
// code.
#define c_actor_removal_call_view c_actor_removal
class c_actor_removal_call_view
{
public:
	void actor_remove_with_objects(bool free_immediately);
};
#undef c_actor_removal_call_view

/* Returns the next actor in the squad or NULL at the end or while AI is inactive.
   Saves the next link so the caller can remove the current actor from the squad. */
PRIVATE inline s_actor_datum *ai_squad_actor_next(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

// Removes a squad's actors, or all actors when squad_index is NONE, while AI is active. With
// free_immediately set, units are freed immediately. Otherwise they are marked for deletion. Swarms
// are deleted in either case. Each actor's clump (a group of nearby teammates) counts the loss.
// If the actor's character has the assault bit set, the loss also adds to the casualty count
// that can start an assault.
// @retail 0x1c84a0
void ai_remove_squad_actors(long squad_index, bool free_immediately)
{
	if (g_ai_shared_state->active)
	{
		if (squad_index != NONE)
		{
			s_squad_actor_iterator squad_walk;
			squad_begin_member_walk(&squad_walk, squad_index);
			while (ai_squad_actor_next(&squad_walk) != NULL)
				((c_actor_removal *)squad_walk.actor_index)->actor_remove_with_objects(free_immediately);
		}
		else
		{
			s_actor_iterator actor_walk;
			actor_iterator_initialize(&actor_walk, false);
			while (actor_iterator_advance(&actor_walk))
				((c_actor_removal *)actor_walk.actor_index)->actor_remove_with_objects(free_immediately);
		}
	}
}

// Removes the next actor or squad on the importance list in buffer. The garbage collector calls this
// through g_object_garbage_collection_table. Returns 1 for an actor, the stored
// unit count for a squad or 0 for an empty queue. Sets again if more entries remain.
// @retail 0x1c88c0
long __stdcall garbage_remove_next_ai_entry(long level, void *buffer, long size, bool *again,
	void *unused_buffer, long unused_size)
{
	long removed_count = 0;
	s_ai_importance_list *queue = (s_ai_importance_list *)buffer;
	if (queue->next_entry_index < queue->count)
	{
		s_ai_importance_entry *entry = &queue->entries[queue->next_entry_index];
		if (entry->kind != _ai_importance_kind_squad)
		{
			removed_count = 1;
			((c_actor_removal *)entry->index)->actor_remove_with_objects(true);
		}
		else
		{
			long squad_index = entry->index;
			removed_count = squad_get(squad_index)->unit_count;
			ai_remove_squad_actors(squad_index, true);
		}
		++queue->next_entry_index;
	}
	*again = queue->next_entry_index < queue->count;
	return removed_count;
}
