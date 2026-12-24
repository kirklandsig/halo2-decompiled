// @flags /O2 /arch:SSE /Gr
/* Tells the ai that a biped stands on a unit. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index);

// Report contact to each unit that has an actor (+0x12c). Each actor can look at the other unit
// if it has a prop reference for it. The driver (+0x248) stands in for a vehicle that has one.
// @retail 0x1c9c00
void ai_on_unit_contact(long object_index, long biped_index)
{
 if (g_ai_shared_state->active && object_index != NONE)
 {
  byte *unit = (byte *)object_try_get(object_index, 3);
  if (unit)
  {
   long contact_unit_index = *(long *)(unit + 0x248) == NONE ? object_index : *(long *)(unit + 0x248);
   if (contact_unit_index != NONE)
   {
    byte *contact_unit = (byte *)havok_object_get(contact_unit_index);
    byte *biped = (byte *)havok_object_get(biped_index);
    if (*(long *)(biped + 0x12c) != NONE)
     ai_event_on_unit_contact(contact_unit_index, *(long *)(biped + 0x12c));
    if (*(long *)(contact_unit + 0x12c) != NONE)
     ai_event_on_unit_contact(biped_index, *(long *)(contact_unit + 0x12c));
   }
  }
 }
}
