// @flags /Od /arch:SSE /Gr
// The AI groups nearby projectile impacts and explosions to limit repeated alerts.
#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "globals.h"

// The dispatcher reads the start of this record as an s_ai_unit_event.
struct s_ai_projectile_event
{
 short stimulus_kind;
 short sound_type;
 short sample_count;
 short field_6;
 point3f position;
 long creation_time;
};

// The ring in g_ai_shared_state holds recent events from head_index up to but excluding tail_index.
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

// Callers pass 1 for unused. Positive noise types enter the history as impacts (2) or explosions (3).
// Repeats of the same kind less than one unit away are averaged through the first second. Later repeats
// replace the position and dispatch again. The original sound type and four-second expiry stay fixed.
// @retail 0x1ca690
void __stdcall ai_report_projectile_event(long projectile_index, void const *event_position, short event_kind, short noise_type, long unused)
{
 s_ai_projectile_event_search search;
 if (g_ai_shared_state->active)
 {
  search.current_time = game_time_clock_tick_count();
  // The empty loops here and below match the original's code.
  do {} while (false);
  do {} while (false);
  do {} while (false);
  if ((short)noise_type > 0)
  {
   search.alert_cutoff_time = search.current_time - game_time_seconds_to_ticks(1.0f);
   search.averaging_cutoff_time = search.current_time - game_time_seconds_to_ticks(1.0f);
   search.expiration_cutoff_time = search.averaging_cutoff_time - game_time_seconds_to_ticks(3.0f);
   search.selected_entry = NULL;
   search.can_notify = true;
   search.reusable_slot_index = NONE;
   search.slot_index = ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index;
   for (; search.slot_index != ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index; search.slot_index = (search.slot_index + 1) & 31)
   {
    search.is_nearby_match = false;
    if ((short)event_kind == ((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index].stimulus_kind &&
        distance_sq3f(&((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index].position, (point3f const *)event_position) < 1.0f)
     search.is_nearby_match = true;
    if (((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index].creation_time <= search.expiration_cutoff_time)
    {
     ((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index].stimulus_kind = NONE;
     if (search.slot_index == ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index)
      ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index = (search.slot_index + 1) & 31;
     else
      search.reusable_slot_index = search.slot_index;
    }
    else if (search.is_nearby_match)
    {
     search.selected_entry = &((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index];
     search.selected_entry->sample_count = (short)(search.selected_entry->sample_count + 1);
     search.can_notify = search.selected_entry->creation_time < search.alert_cutoff_time;
     if (search.selected_entry->creation_time < search.averaging_cutoff_time)
     {
      search.selected_entry->position = *(point3f const *)event_position;
      do {} while (false);
     }
     else
     {
      search.new_position_weight = 1.0f / search.selected_entry->sample_count;
      search.old_position_weight = 1.0f - search.new_position_weight;
      search.selected_entry->position.x = search.old_position_weight * search.selected_entry->position.x + search.new_position_weight * ((point3f const *)event_position)->x;
      search.selected_entry->position.y = search.old_position_weight * search.selected_entry->position.y + search.new_position_weight * ((point3f const *)event_position)->y;
      search.selected_entry->position.z = search.old_position_weight * search.selected_entry->position.z + search.new_position_weight * ((point3f const *)event_position)->z;
     }
     break;
    }
   }
   if (!search.selected_entry)
   {
    if (search.reusable_slot_index == NONE)
    {
     search.slot_index = ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index;
     ((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index = (((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index + 1) & 31;
     if (((s_ai_projectile_event_history *)g_ai_shared_state)->tail_index == ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index)
      ((s_ai_projectile_event_history *)g_ai_shared_state)->head_index = (((s_ai_projectile_event_history *)g_ai_shared_state)->head_index + 1) & 31;
    }
    else
     search.slot_index = search.reusable_slot_index;
    search.selected_entry = &((s_ai_projectile_event_history *)g_ai_shared_state)->events[search.slot_index];
    search.selected_entry->stimulus_kind = (short)event_kind;
    search.selected_entry->sound_type = (short)noise_type;
    search.selected_entry->sample_count = 1;
    search.selected_entry->position = *(point3f const *)event_position;
    search.selected_entry->creation_time = search.current_time;
   }
   if (search.can_notify)
    ai_event_dispatch(NONE, projectile_index, 3, 1, (s_ai_unit_event *)search.selected_entry);
  }
 }
}
