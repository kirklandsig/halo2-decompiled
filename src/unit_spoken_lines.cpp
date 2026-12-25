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

/* body_depleted marks a dead unit. state_offset leads to the unit's speech state. */
struct s_unit_dialogue_owner_view
{
	long definition_index;
	byte unknown004[0x10a - 4];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x134 - 0x10c];
	dword unit_flags;
	byte unknown138[0x1f6 - 0x138];
	char left_eye_node_index;
	char right_eye_node_index;
	byte unknown1f8[0x342 - 0x1f8];
	short state_offset;
};

struct s_unit_dialogue_object_header
{
	byte unknown00[8];
	s_unit_dialogue_owner_view *object;
};

// Makes the unit's eyes follow the camera of the first local player, or stops them. A unit that lacks one of
// its two eye nodes cannot follow.
// @retail 0x1130a0
void unit_eyes_set_follow_player(long unit_index, bool flag)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	if (flag && (unit->left_eye_node_index == NONE || unit->right_eye_node_index == NONE))
		flag = false;
	dword *flags = &unit->unit_flags;
	flag ? (*flags |= 0x1000000) : (*flags &= ~0x1000000);
}

// Returns the tag index of the dialogue definition the unit speaks with, or NONE.
// @retail 0x114480
long unit_dialogue_get_definition(long unit_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	return *(long *)((byte *)unit + unit->state_offset);
}

PRIVATE __forceinline long *unit_dialogue_definition_pointer(s_unit_dialogue_owner_view *unit)
{
	return (long *)((byte *)unit + unit->state_offset);
}

// Returns the name of the unit's dialogue definition, or 0 when it has none.
// @retail 0x114440
long unit_dialogue_get_name(long unit_index)
{
	long result = 0;
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	long const &index = *unit_dialogue_definition_pointer(unit);
	if (index != NONE)
		result = *(long *)(g_tag_instances[index & 0xffff].bytes + 0x14);
	return result;
}

struct s_dialogue_definition_entry
{
	byte unknown00[0xc];
	long tag_index;
};

struct s_dialogue_definition_sounds
{
	byte unknown00[0xc];
	long count;
	s_dialogue_definition_entry *entries;
};

// Gets the sound that the unit's dialogue has for an entry and tells whether it can be used now, which it
// cannot while it is on cooldown. *tag_index receives the sound or NONE, but only if it is not 0 before the
// call.
// @retail 0x1144a0
bool unit_dialogue_find_sound(long unit_index, short entry_index, long *tag_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	long const &index = *unit_dialogue_definition_pointer(unit);
	long found = NONE;
	bool result = false;
	if (index != NONE)
	{
		s_dialogue_definition_sounds *tag = (s_dialogue_definition_sounds *)g_tag_instances[index & 0xffff].bytes;
		if (entry_index >= 0 && entry_index < tag->count)
		{
			found = tag->entries[entry_index].tag_index;
			if (found != NONE)
				result = !sound_is_on_cooldown(found);
		}
	}
	if (*tag_index)
		*tag_index = found;
	return result;
}

/* the dialogue of a model variant; value is the playback label */
struct s_model_variant_dialogue_view
{
	long name;
	byte unknown04[0x2c - 4];
	long value;
	byte unknown30[4];
	long tag_index;
};

/* the dialogue of a model, for units whose variant has none of its own */
struct s_model_dialogue_view
{
	byte unknown00[0x50];
	long variant_count;
	s_model_variant_dialogue_view *variants;
	byte unknown58[0x90 - 0x58];
	long tag_index;
	byte unknown94[0xa0 - 0x94];
	long value;
};

PRIVATE __forceinline void unit_dialogue_set_definition(long unit_index, long const &index)
{
	long value = *(long *)(g_tag_instances[index & 0xffff].bytes + 0x14);
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + unit->state_offset);
	state->tag_index = index;
	state->definition_name = value;
}

// Gives the unit the dialogue definition of the model variant with the given name, or else the model's
// default. If the model has no default either, the first variant with a dialogue definition stands in.
// @retail 0x114ec0
void unit_dialogue_choose_definition(long unit_index, long name)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + unit->state_offset);
	long model_index = *(long *)(g_tag_instances[unit->definition_index & 0xffff].bytes + 0x38);
	s_model_dialogue_view *model = (s_model_dialogue_view *)g_tag_instances[model_index & 0xffff].bytes;
	state->tag_index = model->tag_index;
	state->playback_label = model->value;
	for (short i = 0; i < model->variant_count; i++)
	{
		s_model_variant_dialogue_view *variant = &model->variants[i];
		if (variant->name == name && variant->tag_index != NONE)
		{
			unit_dialogue_set_definition(unit_index, variant->tag_index);
			if (variant->value && variant->value != NONE)
				state->playback_label = variant->value;
			break;
		}
		if (variant->tag_index != NONE && state->tag_index == NONE)
		{
			unit_dialogue_set_definition(unit_index, variant->tag_index);
			if (variant->value && variant->value != NONE)
				state->playback_label = variant->value;
		}
	}
}

// A supplied sound bypasses lookup. Otherwise a specified entry must have a sound, even if on cooldown.
// With no entry, no sound is required. Optional outputs return the sound in *tag_index and the value
// at speech offset 0x44 in *previous. Only death cries (priority 15) can start on a dead unit.
// @retail 0x114520
bool unit_dialogue_can_start(long unit_index, short entry_index, short priority, long *previous, long *tag_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + unit->state_offset);
	bool result = false;
	long tag = NONE;
	if (tag_index)
		tag = *tag_index;
	if (tag == NONE && entry_index != NONE)
	{
		unit_dialogue_find_sound(unit_index, entry_index, &tag);
		if (tag == NONE)
			goto done;
	}
	if (!TEST_FIELD_BIT(unit->body_depleted) || priority == 15)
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
			case 12:
				if (current >= 10 && !state->listeners_notified)
					result = false;
				else
					result = priority > current;
				break;
			case 13:
			case 14:
				result = priority >= current;
				break;
			default:
				result = priority > current;
				break;
			}
		}
	}
done:
	if (tag_index)
		*tag_index = tag;
	if (previous)
		*previous = state->unknown44;
	return result;
}

// Marks the unit silent and tells the vocalization queue about the interruption if the line has a record.
// @retail 0x114e80
void unit_dialogue_stop(long unit_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + unit->state_offset);
	long sound_index = state->request.record_index;
	if (sound_index != NONE)
		vocalization_on_dialogue_stop(unit_index, sound_index);
	state->request.priority = 0;
}

// Ends the line the unit is saying and starts the requested one (0x30 bytes that begin with the priority). A
// dead unit starts only lines of priority 15. The sound itself begins in unit_dialogue_spoken_line_advance.
// @retail 0x114680
void unit_dialogue_start(long unit_index, void const *request_data)
{
	s_unit_dialogue_request const *request = (s_unit_dialogue_request const *)request_data;
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + unit->state_offset);
	if (!TEST_FIELD_BIT(unit->body_depleted) || request->priority == 15)
	{
		if (state->request.priority > 0)
			unit_dialogue_stop(unit_index);
		memcpy(&state->request, request, 0x30);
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
