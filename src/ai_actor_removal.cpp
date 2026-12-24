#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_actor_traversal.h"
// @flags /O2 /Gr

class c_actor_removal
{
public:
 void actor_remove_with_objects(bool arg_0);
};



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

// Removes the actors in one squad or all actors, freeing units immediately or marking them for deletion.
// @retail 0x1c84a0
void ai_remove_squad_actors(long arg_0, bool arg_1)
{
 if (g_ai_shared_state->active)
 {
  if (arg_0 != NONE)
  {
   s_squad_actor_iterator local_0;
   squad_begin_member_walk(&local_0, arg_0);
   while (ai_squad_actor_next(&local_0) != NULL)
    ((c_actor_removal *)local_0.actor_index)->actor_remove_with_objects(arg_1);
  }
  else
  {
   s_actor_iterator local_4;
   actor_iterator_initialize(&local_4, false);
   while (actor_iterator_advance(&local_4))
    ((c_actor_removal *)local_4.actor_index)->actor_remove_with_objects(arg_1);
  }
 }
}

struct s_ai_removal_candidate
{
 byte field_0;
 byte field_1[3];
 long field_4;
 long field_8;
};
struct s_ai_removal_queue
{
 short field_0;
 short field_2;
 s_ai_removal_candidate field_4[1];
};

// Removes the next actor or squad on the importance list and returns one or the recorded squad size.
// @retail 0x1c88c0
long __stdcall garbage_remove_next_ai_entry(long arg_0, void *arg_1, long arg_2, bool *arg_3, void *arg_4, long arg_5)
{
 long local_0 = 0;
 s_ai_removal_queue *local_1 = (s_ai_removal_queue *)arg_1;
 if (local_1->field_2 < local_1->field_0)
 {
  s_ai_removal_candidate *local_2 = &local_1->field_4[local_1->field_2];
  if (local_2->field_0)
  {
   local_0 = 1;
   ((c_actor_removal *)local_2->field_4)->actor_remove_with_objects(true);
  }
  else
  {
   long local_3 = local_2->field_4;
   local_0 = *(short *)(g_squads->data + (local_3 & 0xffff) * 0x98 + 0xa);
   ai_remove_squad_actors(local_3, 1);
  }
  ++local_1->field_2;
 }
 *arg_3 = local_1->field_2 < local_1->field_0;
 return local_0;
}
