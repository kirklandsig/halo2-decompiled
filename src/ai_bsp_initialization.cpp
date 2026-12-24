// @flags /O2 /Gr
/* What the ai does when another structure bsp is loaded: which squads and actors take part in it, and the
   start of its pathfinding bindings and flocks. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "squads.h"

/* the squad as this file reads it; bit 0x80 of the flags is set while it is active */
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
void path_bind_objects_to_bsp(short bsp_index);
void path_rebuild_node_bindings();
void actor_add_to_unassigned_list(long actor_index);
void flock_create_for_current_bsp();

struct s_ai_bsp_squad_iterator
{
 byte *squad;
 s_record_pool_iterator records;
 long squad_index;
};

/* starts the walk over all squads */
PRIVATE inline void squad_walk_begin(s_ai_bsp_squad_iterator *iterator)
{
 if (g_ai_shared_state->active)
 {
  iterator->records.data = g_squads;
  iterator->records.index = NONE;
 }
}

/* the next squad, or NULL at the end */
PRIVATE __forceinline byte *ai_bsp_next_squad(s_ai_bsp_squad_iterator *iterator)
{
 byte *result = NULL;
 if (g_ai_shared_state->active)
 {
  byte *datum = data_iterator_next_calling(&iterator->records);
  if (datum)
   result = datum;
  iterator->squad_index = iterator->records.datum_index & 0xffff;
 }
 iterator->squad = result;
 return result;
}

// Sorts squads and actors for the loaded bsp. A squad that can be active there is bound to it, and its
// actors get new locations; an actor that cannot leaves the squad for the unassigned list and remembers it
// at +0x34. Every squad and unassigned actor is put to sleep. Unassigned actors that can be active again
// return to the remembered squad if it is bound to this bsp.
// @retail 0x1c7bb0
void ai_reassign_squads_and_flocks()
{
 if (g_ai_shared_state->active)
 {
  short current_bsp = g_scenario_loaded_structure;
  s_ai_bsp_squad_iterator squad_walk;
  byte *datum;
  squad_walk_begin(&squad_walk);
  while ((datum = ai_bsp_next_squad(&squad_walk)) != NULL)
  {
   long current_squad = squad_walk.squad_index;
   if (squad_can_activate(current_squad))
   {
    ((s_ai_bsp_squad_view *)g_squads->data)[current_squad & 0xffff].bsp_index = (short)current_bsp;
    s_squad_actor_iterator actor_cursor;
    squad_actors_begin(&actor_cursor, current_squad);
    s_actor_datum *actor;
    while ((actor = squad_actors_next(&actor_cursor)) != NULL)
    {
     if (!actor_update_bsp_locations(actor_cursor.actor_index))
     {
      *(long *)((byte *)actor + 0x34) = actor->squad_index;
      squad_remove_actor(actor_cursor.actor_index, false);
      actor_add_to_unassigned_list(actor_cursor.actor_index);
     }
    }
   }
   else
    ((s_ai_bsp_squad_view *)g_squads->data)[current_squad & 0xffff].bsp_index = NONE;
   if (((s_ai_bsp_squad_view *)datum)->flags & 0x80)
   {
    ((s_ai_bsp_squad_view *)g_squads->data)[current_squad & 0xffff].suspension_delay_ticks = 0;
    squad_suspend_members(current_squad);
   }
  }
  long actor_cursor = g_ai_shared_state->first_unassigned_actor_index;
  while (actor_cursor != NONE)
  {
   s_actor_view *actor = actor_get(actor_cursor);
   long unassigned_actor = actor_cursor;
   actor_cursor = actor->next_actor_index;
   if (actor_can_activate(unassigned_actor) && actor_update_bsp_locations(unassigned_actor))
   {
    long previous_squad = *(long *)((byte *)actor + 0x34);
    if (previous_squad != NONE && ((s_ai_bsp_squad_view *)g_squads->data)[previous_squad & 0xffff].bsp_index == (short)current_bsp)
    {
     actor_remove_from_unassigned_list(unassigned_actor);
     squad_add_actor(unassigned_actor, (short)*(long *)((byte *)actor + 0x34), true);
    }
   }
   actor = actor_get(unassigned_actor);
   if (actor->receives_updates)
   {
    actor->receives_updates = false;
    *(long *)((byte *)actor + 0x10) = g_game_time_globals->game_time;
    --*(short *)((byte *)g_ai_shared_state + 0x36a);
   }
  }
  path_bind_objects_to_bsp(current_bsp);
  path_rebuild_node_bindings();
  flock_create_for_current_bsp();
 }
}
