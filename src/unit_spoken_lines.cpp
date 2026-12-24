// @flags /O2 /Ob1 /Gr
/* The lines a unit speaks: which dialogue definition it speaks with, whether a line may start, and
   starting and stopping it. Also the switch that makes a unit's eyes follow the player. */

#include "base_definitions.h"
#include "globals.h"
#include "machine_door_automation.h"
#include <string.h>

/* The unit fields that this file uses. The bit named frozen is set when the unit's body is depleted, so
   the unit is dead. state_offset leads to the state of the unit's speech. */
struct s_unit_dialogue_owner_view
{
	long definition_index;
	byte unknown004[0x10a - 4];
	word : 2;
	word frozen : 1;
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

bool sound_is_on_cooldown(long definition_index);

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

/* the start of the state of a unit's speech */
struct s_unit_dialogue_voice
{
	long tag_index;
	long definition_name;
	long playback_label;
};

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
	s_unit_dialogue_voice *state = (s_unit_dialogue_voice *)((byte *)unit + unit->state_offset);
	state->tag_index = index;
	state->definition_name = value;
}

// Gives the unit the dialogue definition of the model variant with the given name, or else the model's
// default. If the model has no default either, the first variant with a dialogue definition stands in.
// @retail 0x114ec0
void unit_dialogue_choose_definition(long unit_index, long name)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_dialogue_voice *state = (s_unit_dialogue_voice *)((byte *)unit + unit->state_offset);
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

/* From here on the speech state is read by its offsets:
   0x0c the request being spoken (0x30 bytes, see s_unit_dialogue_request); its first word is the priority,
        0 when the unit is silent
   0x48 the sound has started, 0x49 the listeners have been told, 0x4a the sound is over
   0x4c the ticks left of the sound, 0x4e the ticks until the listeners are told, 0x50 the ticks to wait after
        the sound
   0x54 the sound that plays */

// Tells whether a line of this priority may start now, which it may over a line of lower priority. 13 and 14
// also replace a line of their own priority. 12, the cries of pain, replaces lines of 10 and 11 only once
// their listeners have been told. 15, the cries of death, are the only lines that a dead unit can start.
// *tag_index may hold the sound; if it is NONE the sound of the entry is looked up, and a line without one is
// refused. *previous receives the value at 0x44 of the state.
// @retail 0x114520
bool unit_dialogue_can_start(long unit_index, short entry_index, short priority, long *previous, long *tag_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	byte *state = (byte *)unit + unit->state_offset;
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
	if (!TEST_FIELD_BIT(unit->frozen) || priority == 15)
	{
		short current = *(short *)(state + 0xc);
		if (!current)
			result = true;
		else
		{
			switch (priority)
			{
			case 12:
				if (current >= 10 && !state[0x49])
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
		*previous = *(long *)(state + 0x44);
	return result;
}

void vocalization_on_dialogue_stop(long object_index, long sound_index);
short dialogue_sound_get_duration_ticks(long definition_index, s_sound_permutation_reference const *reference, short type);

// Ends the line that the unit is saying and gives up its record in the queue of spoken lines, if it has one.
// @retail 0x114e80
void unit_dialogue_stop(long unit_index)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	byte *state = (byte *)unit + unit->state_offset;
	long sound_index = *(long *)(state + 0x1c);
	if (sound_index != NONE)
		vocalization_on_dialogue_stop(unit_index, sound_index);
	*(short *)(state + 0xc) = 0;
}

// Ends the line the unit is saying and starts the requested one (0x30 bytes that begin with the priority). A
// dead unit starts only lines of priority 15. The sound itself begins in unit_dialogue_spoken_line_advance.
// @retail 0x114680
void unit_dialogue_start(long unit_index, void const *request)
{
	s_unit_dialogue_owner_view *unit = ((s_unit_dialogue_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	byte *state = (byte *)unit + unit->state_offset;
	if (!TEST_FIELD_BIT(unit->frozen) || *(short const *)request == 15)
	{
		if (*(short *)(state + 0xc) > 0)
			unit_dialogue_stop(unit_index);
		memcpy(state + 0xc, request, 0x30);
		*(short *)(state + 0x50) = *(short *)(state + 0x16);
		*(short *)(state + 0x4e) = *(short *)(state + 0x14);
		state[0x48] = 0;
		state[0x49] = 0;
		state[0x4a] = 0;
		*(long *)(state + 0x54) = NONE;
		*(short *)(state + 0x4c) = dialogue_sound_get_duration_ticks(*(long *)(state + 0x10),
			(s_sound_permutation_reference const *)((byte const *)request + 0xc), *(short const *)request);
	}
}
