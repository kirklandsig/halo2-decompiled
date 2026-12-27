// @flags /O2 /arch:SSE /Gr
/* One track plays the sound effect for damage to a local player, the other an effect that a script starts.
   A hit selects a screen response by the player's shield state. That response pairs the flash and
   controller rumble with a sound label, duration and scale curve.
   Each track can start an impulse, a short repeating curve, and change the sound processor settings
   for the whole mix. A playback label selects settings from the scenario or the game globals.
   sound_effect_start_damage_track and sound_effect_start_script_track start them. sound_effect_tracks_update,
   at the end of the file, runs both each frame and decides which one sets the processor. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "sound_effect_impulses.h"
#include <string.h>
#include "sound_effect_tracks.h"
#include "sound_playback_lookup.h"
#include "sound_effect_playback.h"
#include "tag_function.h"
#include "tag_function_data.h"
#include "damage_screen_response.h"
#include "damage.h"
#include "sound_playback.h"
#include "sound_transmission_and_effects.h"
#include "sound_driver_channels.h"
#include "layout_checks.h"

#define k_minimum_curve_duration_seconds 0.001f

enum e_sound_effect_track
{
	_sound_effect_track_damage,
	_sound_effect_track_script,
	k_sound_effect_track_count
};

// A track controls the sound processor and can also play companion sounds.
// The track stays active even if it has no companion effect. In that case effect_index is NONE.
// Damage selects a screen response from a tag. A script selects a playback label and a fixed scale.
struct s_sound_track
{
	bool active;
	byte unknown01[3];
	long effect_index;
	real elapsed_time;	/* seconds */
	union
	{
		long damage_tag_index;
		long script_label;
	};
	union
	{
		long entry_index;	/* _sound_effect_track_damage */
		real script_scale;	/* _sound_effect_track_script */
	};
};
CHECK_SIZE(s_sound_track, 0x14);

struct s_sound_effect_tracks
{
	s_sound_track tracks[k_sound_effect_track_count];
};

s_sound_effect_tracks *g_sound_effect_tracks;

// Allocates space in the game state for the two sound effect tracks.
// @retail 0x225a40
void sound_effect_tracks_allocate(void)
{
	g_sound_effect_tracks = (s_sound_effect_tracks *)game_state_reserve_block("unknown", "unknown", sizeof(s_sound_effect_tracks));
}

// Clears both sound effect tracks at the start of a map.
// @retail 0x225a80
void sound_effect_tracks_reset(void)
{
	memset(g_sound_effect_tracks, 0, sizeof(*g_sound_effect_tracks));
}

// A tag block holds a count and a pointer to an array, here an array of screen responses.
struct s_tag_block_view
{
	long count;
	void *address;
};

/* Reads the screen responses of a damage effect tag. In damage.h the count is
   s_damage_definition::response_count. Both calls to tag_block_entry_address below read
   the address of definition->responses[entry_index] from an s_damage_definition.
   camera_effects.cpp reads the rest of the tag. */
struct s_sound_track_definition
{
	byte damage_fields_before_responses[offsetof(s_damage_definition, response_count)];
	s_tag_block_view screen_responses;
};

// Returns the address of an element of a tag block. Its offset is computed in bytes to match the original's code.
static inline void *tag_block_entry_address(s_tag_block_view const *block, long index, long element_size)
{
	return (byte *)block->address + index * element_size;
}

/* Returns the damage track's screen response, or NULL while the track is inactive. */
static inline s_damage_screen_response *sound_track_definition_entry(s_sound_track const *track)
{
	s_damage_screen_response *entry = NULL;

	if (track->active)
	{
		// This gives &definition->responses[track->entry_index] for the damage tag.
		entry = (s_damage_screen_response *)tag_block_entry_address(
			&((s_sound_track_definition *)g_tag_instances[track->damage_tag_index & k_tag_index_mask].bytes)->screen_responses,
			track->entry_index, sizeof(s_damage_screen_response));
	}
	return entry;
}

/* Plays the impulse of a track, a short curve that the sound driver repeats. The track index selects the impulse
   buffer. The playback handle supplies the curve. */
static inline void sound_track_start_impulse(long index, long handle)
{
	if (CLAMP_TO_RANGE(index, 0, k_sound_effect_track_count - 1) == index)
	{
		s_looping_impulse_parameters parameters;

		sound_effect_get_impulse_parameters(NONE, handle, &parameters);
		parameters.index = (short)index;
		sound_driver_trigger_impulse(&parameters);
	}
}

/* Starts the impulse of each active track again after a saved state was loaded, then runs the update with no
   time passed. The track for damage is tested twice, to match the original's code. */
// @retail 0x225ab0
void sound_effect_tracks_restore(void)
{
	for (long i = 0; i < k_sound_effect_track_count; i++)
	{
		s_sound_track *track = &g_sound_effect_tracks->tracks[i];

		if (track->active)
		{
			long label;

			switch (i)
			{
			case _sound_effect_track_damage:
				label = sound_track_definition_entry(track)->label;
				break;
			case _sound_effect_track_script:
				label = track->script_label;
				break;
			default:
				continue;
			}

			long handle = sound_platform_playback_from_label(label);
			if (handle != NONE)
			{
				sound_track_start_impulse(i, handle);
			}
		}
	}
	sound_effect_tracks_update(0);
}

// Samples the initial scale of a damage response before its companion sounds start.
static inline real sound_track_function_evaluate(s_function_data const *function)
{
	real scale;

	if (function->header && function->size > 0)
	{
		scale = tag_function_evaluate_fraction(function, 0.0f, 0.0f);
		s_function_header const *header = function->header;

		// Output kind zero spreads the result over the function's own bounds.
		if (!(header->flags & k_function_output_kind_mask))
		{
			real lower = header->bounds.lo;
			real upper = header->bounds.hi;

			scale = lower + (upper - lower) * CLAMP_TO_RANGE(scale, 0.0f, 1.0f);
		}
	}
	else
	{
		scale = 0.0f;
	}
	return scale;
}

/* Replaces the damage track with the screen response at entry_index in the damage effect tag.
   If the response's playback label is unknown, the current track continues unchanged. */
// @retail 0x225df0
void sound_effect_start_damage_track(long tag_index, long entry_index)
{
	// This gives &definition->responses[entry_index] for the damage tag.
	s_damage_screen_response *entry = (s_damage_screen_response *)tag_block_entry_address(
		&((s_sound_track_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->screen_responses,
		entry_index, sizeof(s_damage_screen_response));
	long handle = sound_platform_playback_from_label(entry->label);

	if (handle != NONE)
	{
		s_sound_track *track = &g_sound_effect_tracks->tracks[_sound_effect_track_damage];

		if (track->active && track->effect_index != NONE)
		{
			sound_effect_stop(track->effect_index);
		}
		real scale = sound_track_function_evaluate(&entry->scale);

		track->active = true;
		track->effect_index = sound_effect_start_standalone(handle, scale, _sound_flag_direct_bins);
		track->elapsed_time = 0.0f;
		track->damage_tag_index = tag_index;
		track->entry_index = entry_index;
		sound_track_start_impulse(_sound_effect_track_damage, handle);
	}
}

// Replaces the script track at full scale. hs_sound_effect_set_scale can change it later by label.
// The track has no duration of its own. An unknown label leaves the current track alone.
// @retail 0x225ef0
void sound_effect_start_script_track(long label)
{
	long handle = sound_platform_playback_from_label(label);

	if (handle != NONE)
	{
		s_sound_track *track = &g_sound_effect_tracks->tracks[_sound_effect_track_script];

		if (track->active && track->effect_index != NONE)
		{
			sound_effect_stop(track->effect_index);
		}
		track->active = true;
		track->effect_index = sound_effect_start_standalone(handle, 1.0f, _sound_flag_direct_bins);
		track->elapsed_time = 0.0f;
		track->script_label = label;
		track->script_scale = 1.0f;
		sound_track_start_impulse(_sound_effect_track_script, handle);
	}
}

// Samples the scale of a damage response at a fraction of its duration. The initial and later samples use
// separate helpers to match the original's code.
static inline real sound_track_function_at_time(s_function_data const *function, real input)
{
	real scale;
	if (function->header && function->size > 0)
	{
		scale = tag_function_evaluate_fraction(function, input, 0.0f);
		s_function_header const *header = function->header;
		// Output kind zero spreads the result over the function's own bounds.
		if (!(header->flags & k_function_output_kind_mask))
		{
			real lower = header->bounds.lo;
			real upper = header->bounds.hi;
			scale = lower + (upper - lower) * CLAMP_TO_RANGE(scale, 0.0f, 1.0f);
		}
	}
	else
		scale = 0.0f;
	return scale;
}

// Samples both tracks before adding elapsed seconds. The damage track stops after a sample past its duration.
// Only the last nonempty parameter buffer goes to the sound processor, so the script track takes precedence.
// @retail 0x225b60
void __stdcall sound_effect_tracks_update(real elapsed)
{
	s_sound_effect_buffer output = {0};
	struct
	{
		real scale;
		long handle;
		long index;
	} update;

	for (update.index = 0; update.index < k_sound_effect_track_count; update.index++)
	{
		s_sound_track *track = &g_sound_effect_tracks->tracks[update.index];
		if (track->active)
		{
			bool finished = false;
			update.handle = NONE;

			// Damage follows a curve over its duration. The script holds a fixed scale.
			switch (update.index)
			{
			case _sound_effect_track_damage:
				{
					s_damage_screen_response *entry = sound_track_definition_entry(track);
					real duration = entry->duration > k_minimum_curve_duration_seconds ?
						entry->duration : k_minimum_curve_duration_seconds;
					update.scale = sound_track_function_at_time(&entry->scale, track->elapsed_time / duration);
					update.handle = sound_platform_playback_from_label(entry->label);
					finished = track->elapsed_time > entry->duration;
				}
				break;
			case _sound_effect_track_script:
				update.scale = track->script_scale;
				update.handle = sound_platform_playback_from_label(track->script_label);
				break;
			}

			// The companion sounds and the processor use the same scale.
			if (track->effect_index != NONE)
				((s_sound_effect *)((s_record_pool *)g_sound_effects)->data)[track->effect_index & k_record_pool_index_mask].scale = update.scale;
			if (sound_get_platform_playback(NONE, update.handle))
			{
				s_sound_effect_buffer buffer = {0};
				s_effect_inputs inputs;
				inputs.values[_effect_input_none] = 0.0f;
				inputs.values[_effect_input_time] = track->elapsed_time;
				inputs.values[_effect_input_scale] = update.scale;
				inputs.values[_effect_input_position_gain] = 1.0f;
				inputs.direction.xyz = *g_real_math_origin3d;
				sound_platform_build_effect_buffer(update.handle, &buffer, &inputs);
				if (buffer.size > 0)
					output = buffer;
			}

			// The final sample still contributes to this frame before the track stops.
			track->elapsed_time += elapsed;
			if (finished)
			{
				long finished_effect_index = track->effect_index;
				if (finished_effect_index != NONE)
				{
					/* sound_effect_stop is written out here to match the original's code. The effect is unmanaged
					   and stopped when its end entries play. sound_effects_update deletes it later. */
					s_sound_effect *effect =
						&((s_sound_effect *)((s_record_pool *)g_sound_effects)->data)[finished_effect_index & k_record_pool_index_mask];
					effect->source_stop_flags = k_sound_effect_source_stopped;
					sound_effect_play_entries(finished_effect_index, _sound_effect_ends);
					effect->flags |= (long)(1 << _sound_effect_pending_deletion_bit);
				}
				track->active = false;
			}
		}
	}
	sound_driver_apply_effect_blocks(output.size, (dword const *)output.data);
}
