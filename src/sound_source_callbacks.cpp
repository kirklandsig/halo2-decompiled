// @flags /O2 /Ob1 /Gr
/* The kinds of source that a sound can have. Each is a table of callbacks that a playing sound calls to find
   its position, to move its unit's animation and to clean up when it stops. The callbacks that find the
   position and move the animation are in sound_source_updates.cpp. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_playback.h"
#include <string.h>
#include "sound_source_callbacks.h"
#include "object_surface_lighting.h"
#include "object_queries.h"

// Clears a sound that stopped from the animation state of the unit that made it.
// @retail 0x18c8c0
void __stdcall sound_source_on_object_stop(long object_index, long source_index, long unused)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		s_looping_sound_source *source = (s_looping_sound_source *)g_sound_sources->data + (source_index & 0xffff);
		unit_animation_clear_sound_trigger(object_index, source->definition_index);
	}
}

// Does the same for an impulse sound, if it has an object, and frees the slot that the sound played in.
// @retail 0x18c910
void __stdcall sound_impulse_slot_release_on_completion(long object_index, long source_index, long unused)
{
	if (object_index != NONE)
	{
		sound_source_on_object_stop(object_index, source_index, unused);
	}

	for (long i = 0; i < k_impulse_sound_slot_count; i++)
	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[i];
		if (slot->source_index == source_index)
		{
			slot->tag_index = NONE;
			slot->source_index = NONE;
			return;
		}
	}
}

// Tells whether two sound markers are the same in every byte. Sounds on equal markers can share a voice.
// @retail 0x18c960
bool __stdcall sound_marker_is_equal(void const *a, void const *b)
{
	return memcmp(a, b, sizeof(s_sound_marker)) == 0;
}

// Tells whether the same unit holds the weapons that make two sounds. The limits on how many voices one
// source may use then count them as one source.
// @retail 0x18c980
bool __stdcall sound_source_has_same_holder(long a, s_sound_source_state const *state_a, long b, s_sound_source_state const *state_b)
{
	return state_a->holder_index != NONE && state_b->holder_index != NONE && state_a->holder_index == state_b->holder_index;
}

// Changes the gains of a sound as its marker asks: to those of its definition, or to the output without a
// position at full gain, with the marker's own left and right gains. Returns whether the marker asks for any.
// @retail 0x18c810
bool __stdcall sound_source_on_spatialization(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	if (source->flags & _sound_marker_definition_placement_flag)
	{
		s_sound_tag *sound = (s_sound_tag *)((s_tag_instance_view *)g_tag_instances)[tag_index & 0xffff].data;
		s_sound_bounds_spatialization_view *playback_bounds = &((s_sound_globals_view *)g_sound_globals_definition)->playback_bounds[sound->playback_bounds_index];
		s_sound_spatialization_settings *class_spatialization = sound_bounds_get_spatialization(playback_bounds);

		if (class_spatialization)
		{
			if (class_spatialization->flags & _sound_placement_angle_flag)
			{
				spatialization->flags |= _sound_output_positional_flag;
			}
			if (TEST_FIELD_BIT(class_spatialization->bits.overrides_voice_gain))
			{
				spatialization->voice_gain = class_spatialization->voice_gain;
			}
			if (TEST_FIELD_BIT(class_spatialization->bits.overrides_nonspatial_gain))
			{
				spatialization->flags |= _sound_output_plain_flag;
				spatialization->nonspatial_gain = class_spatialization->nonspatial_gain;
			}
		}
	}
	if (source->flags & _sound_marker_own_gains_flag)
	{
		spatialization->flags = _sound_output_plain_flag;
		spatialization->nonspatial_gain = 0.0f;
		spatialization->voice_gain = -64.0f;
		spatialization->left_gain = source->left_gain;
		spatialization->right_gain = source->right_gain;
	}
	return source->flags != 0;
}

/* Object and weapon sources compare markers for voice sharing. Impulse and directional sources can
   use the class angle and marker gains. Only impulse sources release a slot on completion. */
extern s_sound_source_callbacks const g_sound_source_object_callback_table = { sound_source_update_object, sound_source_on_voice_start, sound_source_on_voice_update, NULL, sound_source_on_object_stop, NULL, sound_marker_is_equal, NULL };
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table = { sound_source_update_object, sound_source_on_voice_start, sound_source_on_voice_update, NULL, sound_source_on_object_stop, NULL, sound_marker_is_equal, sound_source_has_same_holder };
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table = { sound_source_update_directional, sound_source_on_voice_start, sound_source_on_voice_update, sound_source_on_spatialization, sound_impulse_slot_release_on_completion, NULL, NULL, NULL };
extern s_sound_source_callbacks const g_sound_source_directional_callback_table = { sound_source_update_directional, sound_source_on_voice_start, sound_source_on_voice_update, sound_source_on_spatialization, sound_source_on_object_stop, NULL, NULL, NULL };
