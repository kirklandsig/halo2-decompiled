// @flags /O2 /arch:SSE /Gr
/* Keeps two sound effects running that can change the whole mix, one for damage to a local player and one for
   scripts. Each has a track, which remembers what started it and how long it has run. The scale is the strength of
   the effect. The damage track samples it from a curve at each update. The script track stores it.
   An active track can set effects of the sound processor, play extra sounds (its companion effect) and have the
   driver repeat a short curve (its impulse). A playback label, a string ID, selects the settings for all three
   from the scenario or else from the game globals. One special label selects no settings.
   For damage, the label, a duration and a scale curve come from a screen response. That is the part of a damage tag
   that also holds the flash and the rumble. camera_effects_on_damage picks the first one that suits the player's shields.
   sound_effect_start_damage_track and sound_effect_start_script_track start the tracks. sound_effect_tracks_update,
   at the end, runs both when game time advances, and once with no time passed after a load. */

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

#define k_minimum_curve_duration_seconds 0.001f	/* for the division by a response's duration */

enum e_sound_effect_track
{
	_sound_effect_track_damage,
	_sound_effect_track_script,
	k_sound_effect_track_count
};

// What one track runs. The damage track finds its label and scale in a screen response of a damage tag.
// The script track keeps both itself. A track can be active without a companion effect.
struct s_sound_track
{
	bool active;
	byte unknown01[3];
	long effect_index;	/* companion effect index or NONE. A load can leave the index of a deleted effect. */
	real elapsed_time;	/* seconds */
	union
	{
		long damage_tag_index;	/* _sound_effect_track_damage */
		long script_label;	/* _sound_effect_track_script */
	};
	union
	{
		long response_index;	/* _sound_effect_track_damage */
		real script_scale;	/* _sound_effect_track_script: 1 at the start, then what a script sets */
	};
};
CHECK_SIZE(s_sound_track, 0x14);

struct s_sound_effect_tracks
{
	s_sound_track tracks[k_sound_effect_track_count];
};

s_sound_effect_tracks *g_sound_effect_tracks;

// Allocates space for the two sound effect tracks in the game state, the memory that saved games keep.
// The allocator ignores both names.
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

/* A view of s_damage_definition that reads response_count and responses as one tag block. */
struct s_damage_responses_view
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
static inline s_damage_screen_response *damage_track_get_response(s_sound_track const *track)
{
	s_damage_screen_response *response = NULL;

	if (track->active)
	{
		// This gives &definition->responses[track->response_index] for the damage tag.
		response = (s_damage_screen_response *)tag_block_entry_address(
			&((s_damage_responses_view *)g_tag_instances[track->damage_tag_index & k_tag_index_mask].bytes)->screen_responses,
			track->response_index, sizeof(s_damage_screen_response));
	}
	return response;
}

/* Asks the driver to play the track's impulse, a short curve that it repeats, from the start at full volume.
   Each track has an impulse buffer of its own. The playback handle selects the settings that supply the curve.
   Without an impulse entry, the driver gets an invalid mix bin and ignores the request.
   With a valid bin, the driver samples the override curve or the entry's own curve.
   An empty curve gives each sample a value of zero. Only a curve with a new
   identifier makes the driver refill the buffer and resume a paused one. */
static inline void sound_track_start_impulse(long track_index, long handle)
{
	// The clamp leaves only a valid index unchanged.
	if (CLAMP_TO_RANGE(track_index, 0, k_sound_effect_track_count - 1) == track_index)
	{
		s_looping_impulse_parameters parameters;

		sound_effect_get_impulse_parameters(NONE, handle, &parameters);
		parameters.index = (short)track_index;
		sound_driver_trigger_impulse(&parameters);
	}
}

/* Restores active tracks after a load, requesting their impulses and updating with no time passed.
   sounds_after_load has already deleted all companion effects, and they do not start again.
   damage_track_get_response tests the damage track a second time to match the original's code. */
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
				label = damage_track_get_response(track)->sound_effect_label;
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

// Returns the scale at the start of a damage response, or 0 without a curve. The companion sounds start with it.
static inline real damage_response_get_initial_scale(s_function_data const *function)
{
	real scale;

	if (function->header && function->size > 0)
	{
		scale = tag_function_evaluate_fraction(function, 0.0f, 0.0f);
		s_function_header const *header = function->header;

		// Output kind zero (_function_output_scalar) spreads the result over the function's own bounds.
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

/* Starts the damage track with a screen response of a damage tag, replacing what it ran before.
   An empty or unknown label in the response leaves the track alone. The special label for no settings
   still replaces it. */
// @retail 0x225df0
void sound_effect_start_damage_track(long tag_index, long response_index)
{
	// This gives &definition->responses[response_index] for the damage tag.
	s_damage_screen_response *response = (s_damage_screen_response *)tag_block_entry_address(
		&((s_damage_responses_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->screen_responses,
		response_index, sizeof(s_damage_screen_response));
	long handle = sound_platform_playback_from_label(response->sound_effect_label);

	if (handle != NONE)
	{
		s_sound_track *track = &g_sound_effect_tracks->tracks[_sound_effect_track_damage];

		if (track->active && track->effect_index != NONE)
		{
			sound_effect_stop(track->effect_index);
		}
		real scale = damage_response_get_initial_scale(&response->sound_effect_scale);

		track->active = true;
		track->effect_index = sound_effect_start_standalone(handle, scale, _sound_flag_direct_bins);
		track->elapsed_time = 0.0f;
		track->damage_tag_index = tag_index;
		track->response_index = response_index;
		sound_track_start_impulse(_sound_effect_track_damage, handle);
	}
}

// Starts the script track at scale 1 with the settings of a playback label, replacing what it ran before.
// The track has no time limit. A script that gives the same label can change its scale (hs_sound_effect_set_scale).
// Empty and unknown labels do nothing. The special label for no settings still replaces the track.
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

// Returns the scale of a damage response at a fraction of its duration, possibly past 1, or 0 without a curve.
// The initial and later samples use separate helpers to match the original's code.
static inline real damage_response_get_scale_at(s_function_data const *function, real duration_fraction)
{
	real scale;
	if (function->header && function->size > 0)
	{
		scale = tag_function_evaluate_fraction(function, duration_fraction, 0.0f);
		s_function_header const *header = function->header;
		// Output kind zero (_function_output_scalar) spreads the result over the function's own bounds.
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

// Runs the active tracks: gives each companion effect its new scale and sends the sound processor the settings of
// one track, the last with a nonempty buffer, which gives the script track precedence.
// Each is sampled before elapsed seconds are added to its time. Damage stops after the first sample past its duration.
// Only the curve divisor has a minimum of 0.001 seconds.
// @retail 0x225b60
void __stdcall sound_effect_tracks_update(real elapsed)
{
	s_sound_effect_buffer output = {0};
	// These three locals share a record to match the original's code.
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

			// The damage track follows its curve. The script track keeps the scale that it was given last.
			switch (update.index)
			{
			case _sound_effect_track_damage:
				{
					s_damage_screen_response *response = damage_track_get_response(track);
					real duration = response->sound_effect_duration > k_minimum_curve_duration_seconds ?
						response->sound_effect_duration : k_minimum_curve_duration_seconds;
					update.scale = damage_response_get_scale_at(&response->sound_effect_scale, track->elapsed_time / duration);
					update.handle = sound_platform_playback_from_label(response->sound_effect_label);
					finished = track->elapsed_time > response->sound_effect_duration;
				}
				break;
			case _sound_effect_track_script:
				update.scale = track->script_scale;
				update.handle = sound_platform_playback_from_label(track->script_label);
				break;
			}

			// The companion effect takes the scale as it is. For the processor it is one of the inputs that the
			// curves of the settings can follow. The buffer stays empty unless the first template has a
			// definition and overrides. Even a component count of zero then takes up four bytes.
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

			// A finished damage track stops only here, after its last sample.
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
