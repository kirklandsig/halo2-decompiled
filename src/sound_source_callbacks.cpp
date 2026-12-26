// @flags /O2 /Ob1 /Gr
/* The kinds of source that a sound can have. Each is a table of callbacks that a playing sound calls to find
   its position, to move its unit's animation and to clean up when it stops. The callbacks that find the
   position and move the animation are in sound_source_updates.cpp. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"
#include <string.h>
#include "sound_source_callbacks.h"
#include "object_surface_lighting.h"
#include "object_queries.h"

// Clears a sound that stopped from the animation state of the unit that made it.
// @retail 0x18c8c0
void __stdcall sound_source_on_object_stop(long object_index, long source_index, long reason)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_playback *source = SOUND_PLAYBACK_GET(source_index);
		unit_animation_clear_sound_trigger(object_index, source->definition_index);
	}
}

// Does the same for an impulse sound, if it has an object, and frees the slot that the sound played in.
// @retail 0x18c910
void __stdcall sound_impulse_slot_release_on_completion(long object_index, long source_index, long reason)
{
	if (object_index != NONE)
	{
		sound_source_on_object_stop(object_index, source_index, reason);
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

// Tells whether two sound markers are equal for voice sharing. The comparison includes unused bytes and stereo gains.
// @retail 0x18c960
bool __stdcall sound_marker_is_equal(void const *first_marker, void const *second_marker)
{
	return memcmp(first_marker, second_marker, sizeof(s_sound_marker)) == 0;
}

// Tells whether the two weapon sounds record the same holder. The limits on how many voices one
// source may use then count them as one source.
// @retail 0x18c980
bool __stdcall sound_source_has_same_holder(long first_object_index, s_sound_source_state const *first,
	long second_object_index, s_sound_source_state const *second)
{
	return first->holder_index != NONE && second->holder_index != NONE && first->holder_index == second->holder_index;
}

// Adjusts a sound's output and gains as its marker requests. The marker's own stereo gains override
// the definition's placement and turn off positional output. Any marker flag tells the caller to keep the result.
// @retail 0x18c810
bool __stdcall sound_source_on_spatialization(long object_index, long tag_index, s_sound_source_view const *source,
	s_sound_spatialization_view *spatialization)
{
	if (source->flags & _sound_marker_definition_placement_flag)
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
	if (source->flags & _sound_marker_own_gains_flag)
	{
		spatialization->flags = _sound_output_plain_flag;
		spatialization->nonspatial_gain = 0.0f;
		spatialization->voice_gain = k_sound_silence_db;
		spatialization->left_gain = source->left_gain;
		spatialization->right_gain = source->right_gain;
	}
	return source->flags != 0;
}

/* Object and weapon sources compare markers for voice sharing. Impulse and directional sources can
   use the definition's placement and marker gains. Only impulse sources release a slot on completion. */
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
