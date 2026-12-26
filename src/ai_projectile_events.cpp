// @flags /Od /arch:SSE /Gr
// The AI groups nearby projectile impacts and explosions to limit repeated alerts.
#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "globals.h"
#include "ai_projectile_events.h"
#include "game_time_and_random.h"
#include "game_time_conversion.h"
#include "fullscreen_passes.h"
#include "ai_event_dispatch.h"

enum { k_projectile_event_wrap_mask = k_ai_projectile_event_count - 1 };

#define k_projectile_event_alert_seconds 1.0f
#define k_projectile_event_average_seconds 1.0f
#define k_projectile_event_retention_after_average_seconds 3.0f
#define k_projectile_event_match_distance_squared 1.0f

struct s_ai_projectile_event_search
{
	byte unknown00[0xc];
	real old_position_weight;
	real new_position_weight;
	byte unknown14[2];
	bool is_nearby_match;
	bool can_notify;
	long alert_cutoff_time;
	short slot_index;
	short unknown1e;
	long averaging_cutoff_time;
	s_ai_projectile_event *selected_entry;
	short reusable_slot_index;
	short unknown2a;
	long expiration_cutoff_time;
	long current_time;
};

CHECK_SIZE(s_ai_projectile_event_search, 0x34);

// Store audible impacts and explosions in one history.
// Repeats of the same kind less than one unit away are averaged through the first second. Later repeats
// replace the position and dispatch again. The original sound type and four-second expiry stay fixed.
// @retail 0x1ca690
void __stdcall ai_report_projectile_event(long projectile_index, void const *event_position,
	short event_kind, short noise_type, long unused)
{
	s_ai_projectile_event_search search;
	if (g_ai_shared_state->active)
	{
		search.current_time = game_time_clock_tick_count();
		// The empty loops here and below match the original's code.
		do
		{
		}
		while (false);
		do
		{
		}
		while (false);
		do
		{
		}
		while (false);
		if ((short)noise_type > 0)
		{
			search.alert_cutoff_time = search.current_time - game_time_seconds_to_ticks(k_projectile_event_alert_seconds);
			search.averaging_cutoff_time = search.current_time - game_time_seconds_to_ticks(k_projectile_event_average_seconds);
			search.expiration_cutoff_time = search.averaging_cutoff_time -
				game_time_seconds_to_ticks(k_projectile_event_retention_after_average_seconds);
			search.selected_entry = NULL;
			search.can_notify = true;
			search.reusable_slot_index = NONE;

			// Stop at the first live match. Expired entries at the head leave the ring.
			// Remember the last expired slot encountered elsewhere for reuse.
			search.slot_index = g_ai_shared_state->projectile_history.head_index;
			for (; search.slot_index != g_ai_shared_state->projectile_history.tail_index;
				search.slot_index = (search.slot_index + 1) & (long)k_projectile_event_wrap_mask)
			{
				search.is_nearby_match = false;
				if ((short)event_kind == g_ai_shared_state->projectile_history.events[search.slot_index].stimulus_kind &&
					distance_sq3f(&g_ai_shared_state->projectile_history.events[search.slot_index].position,
						(point3f const *)event_position) < k_projectile_event_match_distance_squared)
					search.is_nearby_match = true;
				if (g_ai_shared_state->projectile_history.events[search.slot_index].creation_time <= search.expiration_cutoff_time)
				{
					g_ai_shared_state->projectile_history.events[search.slot_index].stimulus_kind = NONE;
					if (search.slot_index == g_ai_shared_state->projectile_history.head_index)
						g_ai_shared_state->projectile_history.head_index = (search.slot_index + 1) & (long)k_projectile_event_wrap_mask;
					else
						search.reusable_slot_index = search.slot_index;
				}
				else if (search.is_nearby_match)
				{
					// A repeat updates the sample without restarting its lifetime.
					search.selected_entry = &g_ai_shared_state->projectile_history.events[search.slot_index];
					search.selected_entry->sample_count = (short)(search.selected_entry->sample_count + 1);
					search.can_notify = search.selected_entry->creation_time < search.alert_cutoff_time;
					if (search.selected_entry->creation_time < search.averaging_cutoff_time)
					{
						search.selected_entry->position = *(point3f const *)event_position;
						do
						{
						}
						while (false);
					}
					else
					{
						search.new_position_weight = 1.0f / search.selected_entry->sample_count;
						search.old_position_weight = 1.0f - search.new_position_weight;
						search.selected_entry->position.x = search.old_position_weight * search.selected_entry->position.x +
							search.new_position_weight * ((point3f const *)event_position)->x;
						search.selected_entry->position.y = search.old_position_weight * search.selected_entry->position.y +
							search.new_position_weight * ((point3f const *)event_position)->y;
						search.selected_entry->position.z = search.old_position_weight * search.selected_entry->position.z +
							search.new_position_weight * ((point3f const *)event_position)->z;
					}
					break;
				}
			}

			// Append only when there is no hole. A full ring drops its oldest event.
			if (!search.selected_entry)
			{
				if (search.reusable_slot_index == NONE)
				{
					search.slot_index = g_ai_shared_state->projectile_history.tail_index;
					g_ai_shared_state->projectile_history.tail_index =
						(g_ai_shared_state->projectile_history.tail_index + 1) & (long)k_projectile_event_wrap_mask;
					if (g_ai_shared_state->projectile_history.tail_index == g_ai_shared_state->projectile_history.head_index)
						g_ai_shared_state->projectile_history.head_index =
							(g_ai_shared_state->projectile_history.head_index + 1) & (long)k_projectile_event_wrap_mask;
				}
				else
					search.slot_index = search.reusable_slot_index;
				search.selected_entry = &g_ai_shared_state->projectile_history.events[search.slot_index];
				search.selected_entry->stimulus_kind = (short)event_kind;
				search.selected_entry->sound_type = (short)noise_type;
				search.selected_entry->sample_count = 1;
				search.selected_entry->position = *(point3f const *)event_position;
				search.selected_entry->creation_time = search.current_time;
			}

			// The stored position groups repeats. Dispatch reads the kind and sound type from
			// the first two shorts and gets the world position from the projectile itself.
			if (search.can_notify)
				ai_event_dispatch(NONE, projectile_index, _ai_dispatch_nearby_all,
					k_apply_hearing_test, (s_ai_unit_event *)search.selected_entry);
		}
	}
}
