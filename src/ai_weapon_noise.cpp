#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_dialogue_requests.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);
struct s_ai_noise_source
{
 byte field_0[0xc];
 long next_sibling_index;
 long first_child_index;
 byte field_14[0xaa - 0x14];
 byte object_type;
 byte field_ab[0x12c - 0xab];
 long actor_index;
 byte field_130[0xa];
 short last_noise_priority;
 byte field_13c[8];
 long last_noise_time;
};

PRIVATE __forceinline s_ai_noise_source *ai_noise_source_get(long arg_0)
{
 return (s_ai_noise_source *)havok_object_get(arg_0);
}

// The event block is filled in source order, with one memset of its data; this matches with ai_event_dispatch's real body live.
// @retail 0x1ca130
void ai_report_weapon_noise(long arg_0, long arg_1, long arg_2)
{
 if (g_ai_shared_state->active && arg_0 != NONE && arg_2 > 0)
 {
  s_ai_noise_source *local_0 = ai_noise_source_get(arg_0);
  long local_1 = local_0->last_noise_priority;
  long local_2 = g_game_time_globals->game_time;
  if (arg_1 <= local_1)
  {
   real local_3 = (real)g_game_time_globals->ticks_per_second;
   long local_4;
   __asm { fld local_3 }
   __asm { fistp local_4 }
   if (local_2 <= local_0->last_noise_time + local_4)
    return;
  }
  s_ai_unit_event local_5;
  local_5.stimulus_kind = (short)arg_1;
  local_5.sound_type = (short)arg_2;
  memset(&local_5.data, 0, sizeof(local_5.data));
  local_0->last_noise_time = local_2;
  local_0->last_noise_priority = (short)arg_1;
  if (local_0->object_type == 1)
  {
   long local_6 = local_0->first_child_index;
   while (local_6 != NONE)
   {
    s_ai_noise_source *local_7 = ai_noise_source_get(local_6);
    if (local_7->object_type == 0)
     ai_event_dispatch(local_7->actor_index, local_6, 3, 1, &local_5);
    local_6 = local_7->next_sibling_index;
   }
  }
  else if (local_0->object_type == 0)
   ai_event_dispatch(local_0->actor_index, arg_0, 3, 1, &local_5);
 }
}
