// @flags /O2 /arch:SSE /Gr
/* One track plays the sound effect for damage to a local player, the other an effect that a script starts.
   Each track can start an impulse and change the sound processor settings for the whole mix. */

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
#include "sound_playback.h"
#include "sound_transmission_and_effects.h"
#include "sound_driver_channels.h"
#include "layout_checks.h"

enum
{
	k_effect_buffer_word_count = 0x100
};
#define k_minimum_track_duration_seconds 0.001f

enum e_sound_effect_track
{
	_sound_effect_track_damage,
	_sound_effect_track_script,
	k_sound_effect_track_count
};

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

/* the sound part of a damage effect's screen response: the effect's name, how long it lasts in seconds, and
   its scale over that time */
struct s_sound_track_definition_entry
{
	byte unknown00[0x3c];
	long label;
	real duration;
	s_function_data scale;
};
CHECK_SIZE(s_sound_track_definition_entry, 0x4c);
CHECK_OFFSET(s_sound_track_definition_entry, scale, 0x44);

struct s_tag_block_view
{
	long count;
	void *address;
};

/* the damage effect tag; camera_effects.cpp reads the rest of it */
struct s_sound_track_definition
{
	byte unknown00[0x6c];
	s_tag_block_view entries;
};

// Keep the byte stride here. Direct indexing changes the code that samples the damage curve.
static inline void *tag_block_entry_address(s_tag_block_view const *block, long index, long element_size)
{
	return (byte *)block->address + index * element_size;
}

/* the screen response that the damage track plays, NULL while the track is not active */
static inline s_sound_track_definition_entry *sound_track_definition_entry(s_sound_track const *track)
{
	s_sound_track_definition_entry *entry = NULL;

	if (track->active)
	{
		entry = (s_sound_track_definition_entry *)tag_block_entry_address(
			&((s_sound_track_definition *)g_tag_instances[track->damage_tag_index & 0xffff].bytes)->entries,
			track->entry_index, sizeof(s_sound_track_definition_entry));
	}
	return entry;
}

/* The track index selects the impulse buffer. The playback handle supplies the curve. */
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

/* After loading a saved state, restart each active impulse and restore the mix at the saved time.
   The damage track gets its playback label from the screen response. The script track stores it directly. */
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

// Sample the initial scale of a damage response before starting its companion sounds.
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

/* Starts the damage track with a screen response of a damage effect, in place of what it plays. Does nothing if the
   effect's name is not found. */
// @retail 0x225df0
void sound_effect_start_damage_track(long tag_index, long entry_index)
{
	s_sound_track_definition_entry *entry = (s_sound_track_definition_entry *)tag_block_entry_address(
		&((s_sound_track_definition *)g_tag_instances[tag_index & 0xffff].bytes)->entries,
		entry_index, sizeof(s_sound_track_definition_entry));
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
// The track has no duration of its own.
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

/* parameter blocks for the effects of the sound processor, and their size in bytes */
struct s_sound_effect_buffer
{
	long data[k_effect_buffer_word_count];
	long size;
};

// Keep the variable-time sample separate from the initial sample for the original compiler.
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
					s_sound_track_definition_entry *entry = sound_track_definition_entry(track);
					real duration = entry->duration > k_minimum_track_duration_seconds ?
						entry->duration : k_minimum_track_duration_seconds;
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

			// Send the same scale to the companion sounds, if the track has any, and to the processor.
			if (track->effect_index != NONE)
				((s_sound_effect *)((s_record_pool *)g_sound_effects)->data)[track->effect_index & 0xffff].scale = update.scale;
			if (sound_get_platform_playback(NONE, update.handle))
			{
				s_sound_effect_buffer buffer = {0};
				s_effect_inputs inputs;
				inputs.values[_effect_input_none] = 0.0f;
				inputs.values[_effect_input_time] = track->elapsed_time;
				inputs.values[_effect_input_scale] = update.scale;
				inputs.values[_effect_input_position_gain] = 1.0f;
				inputs.direction = *(vector3f *)g_real_math_origin3d;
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
					/* sound_effect_stop, written out here to match the original's code. Mark the effect unmanaged and
					   stopped before playing its end entries, then leave deletion to sound_effects_update. */
					s_sound_effect *effect =
						&((s_sound_effect *)((s_record_pool *)g_sound_effects)->data)[finished_effect_index & 0xffff];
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
