#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor_traversal.h"
#include "globals.h"
// @flags /O2 /Gr

struct s_ai_cleanup_unit
{
 byte field_0[0xaa];
 char object_type;
 byte field_ab[7];
 byte ai_flags;
 byte field_b3[0x12c - 0xb3];
 long actor_index;
 long mapping_index;
 byte field_134[0x3a0 - 0x134];
 long squad_index;
};
struct s_ai_unit_list
{
 byte field_0[0x342];
 short unit_count;
 long unit_indices[1];
};
struct s_ai_tracked_vehicle
{
 byte field_0[0x40];
 long vehicle_index;
 byte field_44[0x69 - 0x44];
 bool is_gunner;
 bool drives_hazardous_vehicle;
};
void clump_on_object_deleted(long object_index);
void simulation_unit_release_actor_slot(long index);
void __stdcall actor_release_and_unlink(long actor_index, bool value);
void squad_unlink_vehicle_member(long squad_index, long object_index);
void __stdcall squad_on_object_deleted(long group_index);
void creature_controller_on_object_deleted(long arg_0);
void vocalization_on_object_deleted(long object_index);
void path_on_machine_deleted(long object_index);
void joint_clear_references(long joint_index);
void actor_on_object_deleted(long actor_index, long object_index);
void swarm_spawn_slots_clear_object(long key);
void ai_players_unit_deleted(long unit_index);
extern s_record_pool *g_prop_trackings;

// Clears references to the deleted object from actors, squads, tracking records, joints, swarms and players.
// @retail 0x1c9f30
void __stdcall ai_on_object_deleted(long arg_0)
{
 if (g_ai_shared_state->active)
 {
  s_ai_cleanup_unit *local_0 = (s_ai_cleanup_unit *)object_get(arg_0);
  short local_1 = local_0->object_type;
  long local_2 = 1 << local_1;
  if ((local_2 & 0x1003) || (local_0->ai_flags & 2))
  {
   clump_on_object_deleted(arg_0);
   if (local_2 & 3)
   {
    s_ai_cleanup_unit *local_3 = (s_ai_cleanup_unit *)object_get(arg_0);
    if (local_3->mapping_index != NONE)
     simulation_unit_release_actor_slot(arg_0);
    if (local_3->actor_index != NONE)
     actor_release_and_unlink(local_3->actor_index, 0);
    if (local_3->object_type == 1 && local_3->squad_index != NONE)
     squad_unlink_vehicle_member(local_3->squad_index, arg_0);
    s_data_datum_iterator local_4;
    local_4.data = g_prop_trackings;
    local_4.index = NONE;
    local_4.datum_index = NONE;
    while (data_datum_iterator_next(&local_4))
    {
     s_ai_tracked_vehicle *local_5 = (s_ai_tracked_vehicle *)local_4.datum;
     if (local_5->vehicle_index == arg_0)
     {
      local_5->vehicle_index = NONE;
      local_5->drives_hazardous_vehicle = false;
      local_5->is_gunner = false;
     }
    }
    s_ai_unit_list *local_6 = (s_ai_unit_list *)g_ai_shared_state;
    for (short local_7 = 0; local_7 < local_6->unit_count; ++local_7)
    {
     long *local_8 = &local_6->unit_indices[local_7];
     if (*local_8 == arg_0)
     {
      --local_6->unit_count;
      if (local_6->unit_count > 0)
       *local_8 = local_6->unit_indices[local_6->unit_count];
     }
    }
    squad_on_object_deleted(arg_0);
   }
   else if (local_1 == 12)
    creature_controller_on_object_deleted(arg_0);
   vocalization_on_object_deleted(arg_0);
  }
  if (local_2 & 0x8c3)
  {
   path_on_machine_deleted(arg_0);
   joint_clear_references(arg_0);
  }
  if (local_1 != 5 || (local_0->ai_flags & 2))
  {
   s_actor_iterator local_9;
   actor_iterator_initialize(&local_9, false);
   while (actor_iterator_advance(&local_9))
    actor_on_object_deleted(local_9.actor_index, arg_0);
   swarm_spawn_slots_clear_object(arg_0);
  }
  ai_players_unit_deleted(arg_0);
 }
}
