// @flags /O2 /Ob1 /Gr
/* Defines the callbacks for object, weapon, impulse and directional sounds. The tables are at the end.
   The callbacks here compare sources for voice sharing and voice limits, adjust the mix and clean up
   when a sound stops. The callbacks that find the sound's position and move its unit's animation
   are in sound_source_updates.cpp. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"
#include <string.h>
#include "sound_source_callbacks.h"
#include "unit_accessors.h"
#include "object_queries.h"

// Clears a sound that stopped from the animation state of the unit that made it.
// @retail 0x18c8c0
void __stdcall sound_source_on_object_stop(long object_index, long sound_index, long reason)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
		unit_animation_clear_sound_trigger(object_index, sound->definition_index);
	}
}

// Frees the slot of an impulse sound that stopped. Impulse sounds are the ones that scripts and dialogue play once
// (sound_impulse_playback.cpp). If the sound has a source unit, also clears it from the unit's animation state.
// A slot holds the playing sound's index, or a unit's index instead if tracks_unit_animation is set.
// The index is NONE when playback fails or the slot is free.
// @retail 0x18c910
void __stdcall sound_impulse_slot_release_on_completion(long object_index, long sound_index, long reason)
{
	if (object_index != NONE)
	{
		sound_source_on_object_stop(object_index, sound_index, reason);
	}

	for (long i = 0; i < k_impulse_sound_slot_count; i++)
	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[i];
		if (slot->unit_or_sound_index == sound_index)
		{
			slot->tag_index = NONE;
			slot->unit_or_sound_index = NONE;
			return;
		}
	}
}

// Tells whether two sound markers are equal for voice sharing. The comparison includes unused bytes and stereo gains.
// @retail 0x18c960
bool __stdcall sound_marker_is_equal(void const *left_marker, void const *second_marker)
{
	return memcmp(left_marker, second_marker, sizeof(s_sound_marker)) == 0;
}

// Tells whether the two weapon sounds record the same holder. The limits on how many voices one
// source may use then count them as one source.
// @retail 0x18c980
bool __stdcall sound_source_has_same_holder(long first_object_index, s_sound_marker_holder_view const *first,
	long second_object_index, s_sound_marker_holder_view const *second)
{
	return first->holder_index != NONE && second->holder_index != NONE && first->holder_index == second->holder_index;
}

// Adjusts the voice's mix and returns true if playback should keep the changes.
// Any nonzero marker flags give true. The marker's own stereo gains override the definition's
// placement and turn off positional output.
// @retail 0x18c810
bool __stdcall sound_source_on_spatialization(long object_index, long tag_index, s_sound_marker_gains_view const *marker,
	s_sound_spatialization_view *spatialization)
{
	if (marker->flags & _sound_marker_definition_placement_flag)
	{
		s_sound_definition *sound = sound_definition_get(tag_index);
		s_sound_playback_bounds *playback_bounds =
			&g_sound_globals_definition->playback_bounds[sound->playback_bounds_index];
		s_sound_spatialization_settings *placement = sound_bounds_get_spatialization(playback_bounds);

		if (placement)
		{
			if (placement->flags & _sound_placement_angle_flag)
			{
				spatialization->flags |= _sound_output_positional_flag;
			}
			if (TEST_FIELD_BIT(placement->bits.overrides_voice_gain))
			{
				spatialization->voice_gain = placement->voice_gain;
			}
			if (TEST_FIELD_BIT(placement->bits.overrides_nonspatial_gain))
			{
				spatialization->flags |= _sound_output_plain_flag;
				spatialization->nonspatial_gain = placement->nonspatial_gain;
			}
		}
	}
	if (marker->flags & _sound_marker_own_gains_flag)
	{
		spatialization->flags = _sound_output_plain_flag;
		spatialization->nonspatial_gain = 0.0f;
		spatialization->voice_gain = k_sound_silence_db;
		spatialization->left_gain = marker->left_gain;
		spatialization->right_gain = marker->right_gain;
	}
	return marker->flags != 0;
}

/* The tables list the members of s_sound_source_callbacks in order: update, on_voice_start, on_voice_update,
   spatialize, stop, detach, compare and same_source.
   Object and weapon sources compare markers for voice sharing. Impulse and directional sources can use the
   definition's placement and marker gains. Only impulse sources release a slot on completion. */
extern s_sound_source_callbacks const g_sound_source_object_callback_table =
{
	sound_source_update_object,
	sound_source_on_voice_start,
	sound_source_on_voice_update,
	NULL,
	sound_source_on_object_stop,
	NULL,
	sound_marker_is_equal,
	NULL
};

extern s_sound_source_callbacks const g_sound_source_weapon_callback_table =
{
	sound_source_update_object,
	sound_source_on_voice_start,
	sound_source_on_voice_update,
	NULL,
	sound_source_on_object_stop,
	NULL,
	sound_marker_is_equal,
	sound_source_has_same_holder
};

extern s_sound_source_callbacks const g_sound_source_impulse_callback_table =
{
	sound_source_update_directional,
	sound_source_on_voice_start,
	sound_source_on_voice_update,
	sound_source_on_spatialization,
	sound_impulse_slot_release_on_completion,
	NULL,
	NULL,
	NULL
};

extern s_sound_source_callbacks const g_sound_source_directional_callback_table =
{
	sound_source_update_directional,
	sound_source_on_voice_start,
	sound_source_on_voice_update,
	sound_source_on_spatialization,
	sound_source_on_object_stop,
	NULL,
	NULL,
	NULL
};
