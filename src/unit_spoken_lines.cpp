// @flags /O2 /Ob1 /Gr
/* The lines a unit speaks: which dialogue definition it speaks with, whether a line may start, and
   starting and stopping it. Also the switch that makes a unit's eyes follow the player. */

#include "unit_dialogue_state.h"
#include "base_definitions.h"
#include "globals.h"
#include "machine_door_automation.h"
#include <string.h>
#include "unit_spoken_lines.h"
#include "sound_permutations.h"
#include "vocalization_selection.h"
#include "unit_animation_control.h"
#include "unit_record.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "vocalization_records.h"

// The vocalization queue applies the same interruption rules before starting a queued line.
enum
{
	k_unit_eyes_follow_player_flag = 0x1000000,
	k_first_protected_line_priority = 10,
	k_wait_for_notification_priority = 12,
	k_last_tie_interrupt_priority = 14,
	k_dead_speaker_priority = 15
};

#define UNIT_DIALOGUE_STATE(unit) ((s_unit_dialogue_state *)((byte *)(unit) + (unit)->dialogue_offset))
#define DIALOGUE_DEFINITION(index) ((s_dialogue_definition_sounds *)g_tag_instances[(index) & 0xffff].bytes)

// Sets whether the unit's eyes follow the first active local player's camera.
// Tracking requires both eye nodes. An explicit eye target takes precedence in unit_eyes_look_at_target.
// @retail 0x1130a0
void unit_eyes_set_follow_player(long unit_index, bool follow_player)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	if (follow_player && (unit->first_eye_node_index == NONE || unit->second_eye_node_index == NONE))
		follow_player = false;
	dword *flags = &unit->state_flags;
	follow_player ? (*flags |= k_unit_eyes_follow_player_flag) : (*flags &= ~k_unit_eyes_follow_player_flag);
}

// Returns the tag index of the dialogue definition the unit speaks with, or NONE.
// @retail 0x114480
long unit_dialogue_get_definition(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	return UNIT_DIALOGUE_STATE(unit)->tag_index;
}

PRIVATE __forceinline long *unit_dialogue_definition_pointer(s_unit_record *unit)
{
	return &UNIT_DIALOGUE_STATE(unit)->tag_index;
}

// Returns the name of the unit's dialogue definition, or 0 when it has none.
// @retail 0x114440
long unit_dialogue_get_name(long unit_index)
{
	long result = 0;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long const &index = *unit_dialogue_definition_pointer(unit);
	if (index != NONE)
		result = DIALOGUE_DEFINITION(index)->dialogue_name;
	return result;
}

// Looks up the sound for a unit's dialogue entry and returns true only if the sound is off cooldown.
// The output pointer is required. An initial value of zero suppresses the write.
// Otherwise *sound_tag_index receives the sound index even on cooldown, or NONE if there is no sound.
// @retail 0x1144a0
bool unit_dialogue_find_sound(long unit_index, short entry_index, long *sound_tag_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long const &index = *unit_dialogue_definition_pointer(unit);
	long found = NONE;
	bool result = false;
	if (index != NONE)
	{
		s_dialogue_definition_sounds *definition = DIALOGUE_DEFINITION(index);
		if (entry_index >= 0 && entry_index < definition->entry_count)
		{
			found = definition->entries[entry_index].sound_tag_index;
			if (found != NONE)
				result = !sound_is_on_cooldown(found);
		}
	}
	if (*sound_tag_index)
		*sound_tag_index = found;
	return result;
}

PRIVATE __forceinline void unit_dialogue_set_definition(long unit_index, long const &index)
{
	long dialogue_name = DIALOGUE_DEFINITION(index)->dialogue_name;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	state->tag_index = index;
	state->definition_name = dialogue_name;
}

// Gives the unit the dialogue definition of the model variant with the given name, or else the model's
// default. If the model has no default either, the first variant with a dialogue definition stands in.
// @retail 0x114ec0
void unit_dialogue_choose_definition(long unit_index, long variant_name)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	long model_index = ((s_object_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes)->model_tag_index;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
	// Only a variant selection below also writes the cached definition_name.
	state->tag_index = model->dialogue_tag_index;
	state->playback_label = model->playback_label;

	// A later exact match replaces the fallback dialogue but can inherit its playback label.
	for (short i = 0; i < model->variant_count; i++)
	{
		s_model_variant *variant = &model->variants[i];
		if (variant->name == variant_name && variant->dialogue_tag_index != NONE)
		{
			unit_dialogue_set_definition(unit_index, variant->dialogue_tag_index);
			if (variant->playback_label && variant->playback_label != NONE)
				state->playback_label = variant->playback_label;
			break;
		}
		if (variant->dialogue_tag_index != NONE && state->tag_index == NONE)
		{
			unit_dialogue_set_definition(unit_index, variant->dialogue_tag_index);
			if (variant->playback_label && variant->playback_label != NONE)
				state->playback_label = variant->playback_label;
		}
	}
}

// Tells whether the unit can start the requested line, interrupting any current line.
// A supplied sound bypasses lookup. Otherwise a requested entry needs a sound, even if on cooldown.
// Without an entry the unit can start a silent line. Both optional outputs are written even on refusal.
// @retail 0x114520
bool unit_dialogue_can_start(long unit_index, short entry_index, short priority,
	long *previous, long *sound_tag_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	bool result = false;
	long sound = NONE;
	if (sound_tag_index)
		sound = *sound_tag_index;
	if (sound == NONE && entry_index != NONE)
	{
		unit_dialogue_find_sound(unit_index, entry_index, &sound);
		if (sound == NONE)
			goto done;
	}
	if (!TEST_FIELD_BIT(unit->body_depleted) || priority == k_dead_speaker_priority)
	{
		// Higher priority wins. Priorities 13 and 14 also win ties. Pain cries (12) can interrupt
		// priorities 10 and 11 only after listeners have been notified.
		short current = state->request.priority;
		if (!current)
			result = true;
		else
		{
			switch (priority)
			{
			case k_wait_for_notification_priority:
				if (current >= k_first_protected_line_priority && !state->listeners_notified)
					result = false;
				else
					result = priority > current;
				break;
			case k_immediate_dialogue_priority:
			case k_last_tie_interrupt_priority:
				result = priority >= current;
				break;
			default:
				result = priority > current;
				break;
			}
		}
	}
done:
	if (sound_tag_index)
		*sound_tag_index = sound;
	if (previous)
		*previous = state->previous_output;
	return result;
}

// Marks the unit silent without stopping the sound. Tells the queue about the interruption if the line has a record.
// @retail 0x114e80
void unit_dialogue_stop(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	long record_index = state->request.record_index;
	if (record_index != NONE)
		vocalization_on_dialogue_stop(unit_index, record_index);
	state->request.priority = 0;
}

// Replace the current line without comparing priorities. The next update starts any pending sound
// and counts down the delays.
// @retail 0x114680
void unit_dialogue_start(long unit_index, s_unit_dialogue_request const *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	if (!TEST_FIELD_BIT(unit->body_depleted) || request->priority == k_dead_speaker_priority)
	{
		if (state->request.priority > 0)
			unit_dialogue_stop(unit_index);
		memcpy(&state->request, request, sizeof(state->request));
		state->pause_ticks = state->request.post_playback_delay_ticks;
		state->notification_ticks = state->request.notification_delay_ticks;
		state->started = 0;
		state->listeners_notified = 0;
		state->sound_finished = 0;
		state->playing_sound_index = NONE;
		state->sound_ticks = dialogue_sound_get_duration_ticks(state->request.sound_tag_index,
			&request->permutation, request->priority);
	}
}
