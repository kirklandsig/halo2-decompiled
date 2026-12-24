// @flags /O2 /Ob1 /Gr
/* SOUND_SOURCE_CALLBACKS.CPP: the sound source types (the callback tables at
   0x444afc..0x444b7c) and their callbacks built without /arch:SSE
   (sound_source_updates.cpp has the rest) */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include <string.h>

#define FALSE 0
#define TRUE 1

void unit_animation_clear_sound_trigger(long object_index, long value);
// Clears the unit animation trigger associated with the sound that stopped.
// @retail 0x18c8c0
void __stdcall sound_source_on_object_stop(long object_index, long source_index, long unused)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, 3))
	{
		s_looping_sound_source *source = (s_looping_sound_source *)g_sound_sources->data + (source_index & 0xffff);
		unit_animation_clear_sound_trigger(object_index, source->definition_index);
	}
}

// Clears the unit animation trigger if attached and frees the slot for the stopped impulse sound.
// @retail 0x18c910
void __stdcall sound_impulse_slot_release_on_completion(long object_index, long source_index, long unused)
{
	if (object_index != NONE)
	{
		sound_source_on_object_stop(object_index, source_index, unused);
	}

	for (long i = 0; i < 16; i++)
	{
		s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[i];
		if (slot->source_index == source_index)
		{
			slot->datum_index = NONE;
			slot->source_index = NONE;
			return;
		}
	}
}

// Checks whether two sound markers have identical contents.
// @retail 0x18c960
bool __stdcall sound_marker_is_equal(void const *a, void const *b)
{
	return memcmp(a, b, 0x28) == 0;
}


// Checks whether both weapon sounds identify the same unit as their holder.
// @retail 0x18c980
bool __stdcall sound_source_has_same_holder(long a, s_sound_source_state const *state_a, long b, s_sound_source_state const *state_b)
{
	return state_a->holder_index != NONE && state_b->holder_index != NONE && state_a->holder_index == state_b->holder_index;
}

// Applies spatial settings from the sound class or a directional override from the source marker.
// @retail 0x18c810
bool __stdcall sound_source_on_spatialization(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	if (source->flags & 1)
	{
		s_sound_tag *sound = (s_sound_tag *)((s_tag_instance_view *)g_tag_instances)[tag_index & 0xffff].data;
		s_sound_class_view *sound_class = &((s_sound_globals_view *)g_sound_globals_definition)->classes[sound->class_index];
		s_sound_class_spatialization *class_spatialization = sound_class_get_spatialization(sound_class);

		if (class_spatialization)
		{
			if (class_spatialization->flags & 1)
			{
				spatialization->flags |= 2;
			}
			if (TEST_FIELD_BIT(class_spatialization->bits.overrides_voice_gain))
			{
				spatialization->voice_gain = class_spatialization->voice_gain;
			}
			if (TEST_FIELD_BIT(class_spatialization->bits.overrides_nonspatial_gain))
			{
				spatialization->flags |= 1;
				spatialization->nonspatial_gain = class_spatialization->nonspatial_gain;
			}
		}
	}
	if (source->flags & 2)
	{
		spatialization->flags = 1;
		spatialization->nonspatial_gain = 0.0f;
		spatialization->voice_gain = -64.0f;
		spatialization->left_gain = source->left_gain;
		spatialization->right_gain = source->right_gain;
	}
	return source->flags != 0;
}

extern s_sound_source_callbacks const g_sound_source_object_callback_table = { sound_source_update_object, sound_source_on_voice_start, sound_source_on_voice_update, NULL, sound_source_on_object_stop, NULL, sound_marker_is_equal, NULL };
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table = { sound_source_update_object, sound_source_on_voice_start, sound_source_on_voice_update, NULL, sound_source_on_object_stop, NULL, sound_marker_is_equal, sound_source_has_same_holder };
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table = { sound_source_update_directional, sound_source_on_voice_start, sound_source_on_voice_update, sound_source_on_spatialization, sound_impulse_slot_release_on_completion, NULL, NULL, NULL };
extern s_sound_source_callbacks const g_sound_source_directional_callback_table = { sound_source_update_directional, sound_source_on_voice_start, sound_source_on_voice_update, sound_source_on_spatialization, sound_source_on_object_stop, NULL, NULL, NULL };
