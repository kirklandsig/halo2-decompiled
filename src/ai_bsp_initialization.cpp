#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "squads.h"
// @flags /O2 /Gr

struct s_ai_bsp_squad_view
{
 byte field_0[2];
 char flags;
 byte field_3[0x28 - 3];
 short suspension_delay_ticks;
 byte field_2a[0x7e - 0x2a];
 short bsp_index;
 byte field_80[0x98 - 0x80];
};
bool squad_can_activate(long squad_index);
bool actor_update_bsp_locations(long actor_index);
void squad_remove_actor(long actor_index, bool keep_count);
void actor_release_position_claims(long actor_index, bool conditional);
void squad_suspend_members(long squad_index);
bool actor_can_activate(long actor_index);
void actor_remove_from_unassigned_list(long actor_index);
void squad_add_actor(long actor_index, short squad_index, bool keep_team);
void path_bind_objects_to_bsp(short arg_0);
void path_rebuild_node_bindings();
void actor_add_to_unassigned_list(long actor_index);
void flock_create_for_current_bsp();

struct s_ai_bsp_squad_iterator
{
 byte *squad;
 s_record_pool_iterator records;
 long squad_index;
};

/* starts the squad walk; it tests the ai's active flag again, as the walk's step does */
PRIVATE inline void squad_walk_begin(s_ai_bsp_squad_iterator *arg_0)
{
 if (g_ai_shared_state->active)
 {
  arg_0->records.data = g_squads;
  arg_0->records.index = NONE;
 }
}

PRIVATE __forceinline byte *ai_bsp_next_squad(s_ai_bsp_squad_iterator *arg_0)
{
 byte *result = NULL;
 if (g_ai_shared_state->active)
 {
  byte *datum = data_iterator_next_calling(&arg_0->records);
  if (datum)
   result = datum;
  arg_0->squad_index = arg_0->records.datum_index & 0xffff;
 }
 arg_0->squad = result;
 return result;
}

// Updates squad membership and actor locations for the new BSP and starts its flocks.
// @retail 0x1c7bb0
void ai_reassign_squads_and_flocks()
{
 if (g_ai_shared_state->active)
 {
  short local_0 = g_scenario_loaded_structure;
  s_ai_bsp_squad_iterator local_1;
  byte *datum;
  squad_walk_begin(&local_1);
  while ((datum = ai_bsp_next_squad(&local_1)) != NULL)
  {
   long local_2 = local_1.squad_index;
   if (squad_can_activate(local_2))
   {
    ((s_ai_bsp_squad_view *)g_squads->data)[local_2 & 0xffff].bsp_index = (short)local_0;
    s_squad_actor_iterator local_4;
    squad_actors_begin(&local_4, local_2);
    s_actor_datum *local_6;
    while ((local_6 = squad_actors_next(&local_4)) != NULL)
    {
     if (!actor_update_bsp_locations(local_4.actor_index))
     {
      *(long *)((byte *)local_6 + 0x34) = local_6->squad_index;
      squad_remove_actor(local_4.actor_index, false);
      actor_add_to_unassigned_list(local_4.actor_index);
     }
    }
   }
   else
    ((s_ai_bsp_squad_view *)g_squads->data)[local_2 & 0xffff].bsp_index = NONE;
   if (((s_ai_bsp_squad_view *)datum)->flags & 0x80)
   {
    ((s_ai_bsp_squad_view *)g_squads->data)[local_2 & 0xffff].suspension_delay_ticks = 0;
    squad_suspend_members(local_2);
   }
  }
  long local_4 = g_ai_shared_state->first_unassigned_actor_index;
  while (local_4 != NONE)
  {
   s_actor_view *local_6 = actor_get(local_4);
   long local_5 = local_4;
   local_4 = local_6->next_actor_index;
   if (actor_can_activate(local_5) && actor_update_bsp_locations(local_5))
   {
    long local_7 = *(long *)((byte *)local_6 + 0x34);
    if (local_7 != NONE && ((s_ai_bsp_squad_view *)g_squads->data)[local_7 & 0xffff].bsp_index == (short)local_0)
    {
     actor_remove_from_unassigned_list(local_5);
     squad_add_actor(local_5, (short)*(long *)((byte *)local_6 + 0x34), true);
    }
   }
   local_6 = actor_get(local_5);
   if (local_6->receives_updates)
   {
    local_6->receives_updates = false;
    *(long *)((byte *)local_6 + 0x10) = g_game_time_globals->game_time;
    --*(short *)((byte *)g_ai_shared_state + 0x36a);
   }
  }
  path_bind_objects_to_bsp(local_0);
  path_rebuild_node_bindings();
  flock_create_for_current_bsp();
 }
}
