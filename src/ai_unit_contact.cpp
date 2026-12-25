// @flags /O2 /arch:SSE /Gr
/* Tells the ai that a biped stands on a unit. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_unit_contact.h"
#include "object_queries.h"
#include "ai_event_dispatch.h"

// Report contact to each unit that has an actor (+0x12c). Each actor can look at the other unit
// if it has a prop reference for it. The driver (+0x248) stands in for a vehicle that has one.
// @retail 0x1c9c00
void ai_on_unit_contact(long object_index, long biped_index)
{
 if (g_ai_shared_state->active && object_index != NONE)
 {
  s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
  if (unit)
  {
   long contact_unit_index = unit->driver_index == NONE ? object_index : unit->driver_index;
   if (contact_unit_index != NONE)
   {
    s_unit_record *contact_unit = (s_unit_record *)havok_object_get(contact_unit_index);
    s_unit_record *biped = (s_unit_record *)havok_object_get(biped_index);
    if (biped->actor_index != NONE)
     ai_event_on_unit_contact(contact_unit_index, biped->actor_index);
    if (contact_unit->actor_index != NONE)
     ai_event_on_unit_contact(biped_index, contact_unit->actor_index);
   }
  }
 }
}
