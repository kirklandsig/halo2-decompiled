// @flags /O2 /Gr
// What the ai does when an object is deleted: everything that refers to the object lets go of it.
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor_traversal.h"
#include "globals.h"

// The object that is being deleted. Bit 1 of ai_flags is set once a clump has made a prop of the object.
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

// the list of units in g_ai_shared_state
struct s_ai_unit_list
{
 byte field_0[0x342];
 short unit_count;
 long unit_indices[1];
};

// a tracking record (g_prop_trackings), with the vehicle that the tracked unit is in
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
void creature_controller_on_object_deleted(long object_index);
void vocalization_on_object_deleted(long object_index);
void path_on_machine_deleted(long object_index);
void joint_clear_references(long joint_index);
void actor_on_object_deleted(long actor_index, long object_index);
void swarm_spawn_slots_clear_object(long key);
void ai_players_unit_deleted(long unit_index);
extern s_record_pool *g_prop_trackings;

// Clears a deleted object from clumps, actors, squads, tracking records, dynamic firing points, swarms and
// players. The type of the object decides which of them can refer to it: 0 is a biped, 1 a vehicle, 5 a
// projectile, 12 a creature. Projectiles matter only once a clump has made a prop of them.
// @retail 0x1c9f30
void __stdcall ai_on_object_deleted(long object_index)
{
 if (g_ai_shared_state->active)
 {
  s_ai_cleanup_unit *object = (s_ai_cleanup_unit *)object_get(object_index);
  short type = object->object_type;
  long type_bit = 1 << type;
  if ((type_bit & 0x1003) || (object->ai_flags & 2))
  {
   clump_on_object_deleted(object_index);
   if (type_bit & 3)
   {
    s_ai_cleanup_unit *unit = (s_ai_cleanup_unit *)object_get(object_index);
    if (unit->mapping_index != NONE)
     simulation_unit_release_actor_slot(object_index);
    if (unit->actor_index != NONE)
     actor_release_and_unlink(unit->actor_index, 0);
    if (unit->object_type == 1 && unit->squad_index != NONE)
     squad_unlink_vehicle_member(unit->squad_index, object_index);
    s_data_datum_iterator trackings;
    trackings.data = g_prop_trackings;
    trackings.index = NONE;
    trackings.datum_index = NONE;
    while (data_datum_iterator_next(&trackings))
    {
     s_ai_tracked_vehicle *tracking = (s_ai_tracked_vehicle *)trackings.datum;
     if (tracking->vehicle_index == object_index)
     {
      tracking->vehicle_index = NONE;
      tracking->drives_hazardous_vehicle = false;
      tracking->is_gunner = false;
     }
    }
    s_ai_unit_list *unit_list = (s_ai_unit_list *)g_ai_shared_state;
    for (short i = 0; i < unit_list->unit_count; ++i)
    {
     long *listed_unit = &unit_list->unit_indices[i];
     if (*listed_unit == object_index)
     {
      --unit_list->unit_count;
      if (unit_list->unit_count > 0)
       *listed_unit = unit_list->unit_indices[unit_list->unit_count];
     }
    }
    squad_on_object_deleted(object_index);
   }
   else if (type == 12)
    creature_controller_on_object_deleted(object_index);
   vocalization_on_object_deleted(object_index);
  }
  if (type_bit & 0x8c3)
  {
   path_on_machine_deleted(object_index);
   joint_clear_references(object_index);
  }
  if (type != 5 || (object->ai_flags & 2))
  {
   s_actor_iterator actors;
   actor_iterator_initialize(&actors, false);
   while (actor_iterator_advance(&actors))
    actor_on_object_deleted(actors.actor_index, object_index);
   swarm_spawn_slots_clear_object(object_index);
  }
  ai_players_unit_deleted(object_index);
 }
}
