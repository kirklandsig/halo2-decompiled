#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "globals.h"
// @flags /Od /arch:SSE /Gr

struct s_ai_projectile_event
{
 short stimulus_kind;
 short sound_type;
 short sample_count;
 short field_6;
 point3f position;
 long creation_time;
};
struct s_ai_projectile_event_history
{
 byte field_0[0x3c];
 short head_index;
 short tail_index;
 s_ai_projectile_event events[32];
};
long game_time_clock_tick_count();
long game_time_seconds_to_ticks(real seconds);
real distance_sq3f(point3f const *a, point3f const *b);
void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);

struct s_ai_projectile_event_search
{
 byte field_0[0xc];
 real old_position_weight;
 real new_position_weight;
 byte field_14[2];
 bool is_nearby_match;
 bool can_notify;
 long alert_cutoff_time;
 short slot_index;
 short field_1e;
 long averaging_cutoff_time;
 s_ai_projectile_event *selected_entry;
 short reusable_slot_index;
 short field_2a;
 long expiration_cutoff_time;
 long current_time;
};

// Groups nearby impacts or blasts by type and suppresses repeat alerts within one second of the first.
// @retail 0x1ca690
void __stdcall ai_report_projectile_event(long arg_0, void const *arg_1, short arg_2, short arg_3, long arg_4)
{
 s_ai_projectile_event_search local_11;
 if (g_ai_shared_state->active)
 {
  local_11.current_time = game_time_clock_tick_count();
  do {} while (false);
  do {} while (false);
  do {} while (false);
  if ((short)arg_3 > 0)
  {
   local_11.alert_cutoff_time = local_11.current_time - game_time_seconds_to_ticks(1.0f);
   local_11.averaging_cutoff_time = local_11.current_time - game_time_seconds_to_ticks(1.0f);
   local_11.expiration_cutoff_time = local_11.averaging_cutoff_time - game_time_seconds_to_ticks(3.0f);
   local_11.selected_entry = NULL;
   local_11.can_notify = true;
   local_11.reusable_slot_index = NONE;
   local_11.slot_index = ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index;
   for (; local_11.slot_index != ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index; local_11.slot_index = (local_11.slot_index + 1) & 31)
   {
    local_11.is_nearby_match = false;
    if ((short)arg_2 == ((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index].stimulus_kind &&
        distance_sq3f(&((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index].position, (point3f const *)arg_1) < 1.0f)
     local_11.is_nearby_match = true;
    if (((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index].creation_time <= local_11.expiration_cutoff_time)
    {
     ((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index].stimulus_kind = NONE;
     if (local_11.slot_index == ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index)
      ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index = (local_11.slot_index + 1) & 31;
     else
      local_11.reusable_slot_index = local_11.slot_index;
    }
    else if (local_11.is_nearby_match)
    {
     local_11.selected_entry = &((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index];
     local_11.selected_entry->sample_count = (short)(local_11.selected_entry->sample_count + 1);
     local_11.can_notify = local_11.selected_entry->creation_time < local_11.alert_cutoff_time;
     if (local_11.selected_entry->creation_time < local_11.averaging_cutoff_time)
     {
      local_11.selected_entry->position = *(point3f const *)arg_1;
      do {} while (false);
     }
     else
     {
      local_11.new_position_weight = 1.0f / local_11.selected_entry->sample_count;
      local_11.old_position_weight = 1.0f - local_11.new_position_weight;
      local_11.selected_entry->position.x = local_11.old_position_weight * local_11.selected_entry->position.x + local_11.new_position_weight * ((point3f const *)arg_1)->x;
      local_11.selected_entry->position.y = local_11.old_position_weight * local_11.selected_entry->position.y + local_11.new_position_weight * ((point3f const *)arg_1)->y;
      local_11.selected_entry->position.z = local_11.old_position_weight * local_11.selected_entry->position.z + local_11.new_position_weight * ((point3f const *)arg_1)->z;
     }
     break;
    }
   }
   if (!local_11.selected_entry)
   {
    if (local_11.reusable_slot_index == NONE)
    {
     local_11.slot_index = ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index;
     ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index = (((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index + 1) & 31;
     if (((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index == ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index)
      ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index = (((s_ai_projectile_event_history *)g_ai_shared_state)->head_index + 1) & 31;
    }
    else
     local_11.slot_index = local_11.reusable_slot_index;
    local_11.selected_entry = &((s_ai_projectile_event_history *)g_ai_shared_state)->events[local_11.slot_index];
    local_11.selected_entry->stimulus_kind = (short)arg_2;
    local_11.selected_entry->sound_type = (short)arg_3;
    local_11.selected_entry->sample_count = 1;
    local_11.selected_entry->position = *(point3f const *)arg_1;
    local_11.selected_entry->creation_time = local_11.current_time;
   }
   if (local_11.can_notify)
    ai_event_dispatch(NONE, arg_0, 3, 1, (s_ai_unit_event *)local_11.selected_entry);
  }
 }
}
