// @flags /O2 /arch:SSE /Gr
/* Lets the actors around a unit hear its shots. */

#include "object_kinds.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "ai_dialogue_requests.h"
#include <string.h>
#include "ai_weapon_noise.h"
#include "ai_event_dispatch.h"

PRIVATE __forceinline s_unit_record *ai_noise_source_get(long object_index)
{
	return (s_unit_record *)physlib_object_get(object_index);
}

// Reports a unit's weapon noise to nearby actors, using the priority as the stimulus and loudness as the sound type.
// Equal or lower priorities must wait more than one second between reports.
// Each attached biped reports a vehicle's noise, but the vehicle keeps the timer.
// @retail 0x1ca130
void ai_report_weapon_noise(long unit_index, long priority, long loudness)
{
	if (g_ai_shared_state->active && unit_index != NONE && loudness > 0)
	{
		s_unit_record *source = ai_noise_source_get(unit_index);
		long last_priority = source->last_noise_priority;
		long current_time = g_game_time_globals->game_time;
		if (priority <= last_priority)
		{
			real repeat_delay = (real)g_game_time_globals->ticks_per_second;
			long repeat_delay_ticks;
			// Written this way to match the original's code.
			__asm
			{
				fld repeat_delay
			}
			__asm
			{
				fistp repeat_delay_ticks
			}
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
				s_unit_record *rider = ai_noise_source_get(rider_index);
				if (rider->object_type == _object_kind_biped)
					ai_event_dispatch(rider->actor_index, rider_index, _ai_dispatch_nearby_all, k_apply_hearing_test, &event);
				rider_index = rider->next_sibling_index;
			}
		}
		else if (source->object_type == _object_kind_biped)
			ai_event_dispatch(source->actor_index, unit_index, _ai_dispatch_nearby_all, k_apply_hearing_test, &event);
	}
}
