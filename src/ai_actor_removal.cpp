// @flags /O2 /Gr
/* The removal of actors together with their units: all of a squad, all there are, or, when object memory runs
   short, the next entry of the list that ai_importance_list_build (ai.cpp) makes. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_actor_traversal.h"
#include "ai_actor_removal.h"

/* The this pointer is the index of the actor: it is a member function to match the original's calling
   convention (actor_lifecycle.cpp). */
class c_actor_removal
{
public:
 void actor_remove_with_objects(bool free_immediately);
};

/* Returns the next squad member, or NULL at the end or while the AI is off. */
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

// Removes a squad's actors, or all actors when squad_index is -1. With free_immediately set, units are
// freed immediately. Otherwise they are marked for deletion. Swarms are deleted in either case.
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


/* Each entry in s_ai_importance_list from ai_importance_list_build identifies an actor or a squad. */
struct s_ai_removal_candidate
{
 byte is_actor;
 byte field_1[3];
 long target_index;
 long field_8;
};
struct s_ai_removal_queue
{
 short entry_count;
 short next_entry_index;
 s_ai_removal_candidate entries[1];
};

// Removes the next entry for g_object_garbage_collection_table. Returns 1 for an actor, the stored
// unit count for a squad or 0 for an empty queue. Sets again if more entries remain.
// @retail 0x1c88c0
long __stdcall garbage_remove_next_ai_entry(long level, void *buffer, long size, bool *again, void *unused_buffer, long unused_size)
{
 long removed_count = 0;
 s_ai_removal_queue *queue = (s_ai_removal_queue *)buffer;
 if (queue->next_entry_index < queue->entry_count)
 {
  s_ai_removal_candidate *entry = &queue->entries[queue->next_entry_index];
  if (entry->is_actor)
  {
   removed_count = 1;
   ((c_actor_removal *)entry->target_index)->actor_remove_with_objects(true);
  }
  else
  {
   long squad_index = entry->target_index;
   removed_count = squad_get(squad_index)->unit_count;
   ai_remove_squad_actors(squad_index, 1);
  }
  ++queue->next_entry_index;
 }
 *again = queue->next_entry_index < queue->entry_count;
 return removed_count;
}
