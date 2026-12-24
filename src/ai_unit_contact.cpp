#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
void __stdcall ai_event_on_unit_contact(long arg_0, long arg_1);

// Alerts both actors when a biped stands on a unit, using the driver for a driven vehicle.
// @retail 0x1c9c00
void ai_on_unit_contact(long arg_0, long arg_1)
{
 if (g_ai_shared_state->active && arg_0 != NONE)
 {
  byte *local_0 = (byte *)object_try_get(arg_0, 3);
  if (local_0)
  {
   long local_1 = *(long *)(local_0 + 0x248) == NONE ? arg_0 : *(long *)(local_0 + 0x248);
   if (local_1 != NONE)
   {
    byte *local_2 = (byte *)havok_object_get(local_1);
    byte *local_3 = (byte *)havok_object_get(arg_1);
    if (*(long *)(local_3 + 0x12c) != NONE)
     ai_event_on_unit_contact(local_1, *(long *)(local_3 + 0x12c));
    if (*(long *)(local_2 + 0x12c) != NONE)
     ai_event_on_unit_contact(arg_1, *(long *)(local_2 + 0x12c));
   }
  }
 }
}
