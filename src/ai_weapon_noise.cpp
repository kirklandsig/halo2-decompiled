// @flags /O2 /arch:SSE /Gr
/* Lets the actors around a unit hear its shots. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_dialogue_requests.h"
#include <string.h>
#include "ai_weapon_noise.h"
#include "ai_event_dispatch.h"

/* a unit that makes a noise, with the time and priority of its last one */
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

PRIVATE __forceinline s_ai_noise_source *ai_noise_source_get(long object_index)
{
 return (s_ai_noise_source *)havok_object_get(object_index);
}

// Sends out the noise of a shot by a unit, with the priority as the kind of stimulus and the loudness as the
// type of sound. Through the tick exactly one second after a report, only a higher priority gets through.
// Each attached biped reports the vehicle's noise, but the vehicle keeps the time and priority.
// @retail 0x1ca130
void ai_report_weapon_noise(long unit_index, long priority, long loudness)
{
 if (g_ai_shared_state->active && unit_index != NONE && loudness > 0)
 {
  s_ai_noise_source *source = ai_noise_source_get(unit_index);
  long last_priority = source->last_noise_priority;
  long current_time = g_game_time_globals->game_time;
  if (priority <= last_priority)
  {
   real repeat_delay = (real)g_game_time_globals->ticks_per_second;
   long repeat_delay_ticks;
   // Written this way to match the original's code.
   __asm { fld repeat_delay }
   __asm { fistp repeat_delay_ticks }
   if (current_time <= source->last_noise_time + repeat_delay_ticks)
    return;
  }
  s_ai_unit_event event;
  event.stimulus_kind = (short)priority;
  event.sound_type = (short)loudness;
  memset(&event.data, 0, sizeof(event.data));
  source->last_noise_time = current_time;
  source->last_noise_priority = (short)priority;
  if (source->object_type == _object_kind_vehicle)
  {
   long rider_index = source->first_child_index;
   while (rider_index != NONE)
   {
    s_ai_noise_source *rider = ai_noise_source_get(rider_index);
    if (rider->object_type == _object_kind_biped)
     ai_event_dispatch(rider->actor_index, rider_index, 3, 1, &event);
    rider_index = rider->next_sibling_index;
   }
  }
  else if (source->object_type == _object_kind_biped)
   ai_event_dispatch(source->actor_index, unit_index, 3, 1, &event);
 }
}
