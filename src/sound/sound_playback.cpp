// @flags /O2 /arch:SSE /Gr
/* The sound system starts sounds, assigns voices, adjusts gain and position for the listener, and fades and stops
   sounds. Start at sound_system_update for a frame or sound_playback_start for a new sound.
   The file also places the listeners at the local cameras, fades the reverbs around them, lowers whole classes of
   sounds for an ambience such as a cutscene, and handles pauses, map changes and waits such as loads.

   A sound in g_sound_sources can wait for its start or first chunk without a voice. A chunk is a piece of a recording
   that the sound cache loads and locks as one. Voices in g_sound_voices stream chunks through driver channels.
   Positional sounds also need a voice buffer to place them around the listener. A stream can outlast its voice.
   This file feeds one-shots, which keep their starting channel pitch setting. An oscillator can still vary their pitch.
   looping_sounds.cpp feeds looping states, which can change pitch. A pitch range groups alternative recordings
   called permutations. Many gains travel as longs holding the
   bits of a real in decibels. */

#include "static_memory_pool_state.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "data_array.h"
#include "sound_cache.h"
#include "sound_stream_codecs.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"
#include "sound_mixbins.h"
#include "bit_vector.h"
#include "sound_class_definitions.h"
#include "sound_driver.h"
#include "crc.h"
#include "location_zones.h"
#include <xtl.h>
#include <string.h>
#include <float.h>
#include <math.h>
#include "player_datum.h"
#include "object_queries.h"
#include "matrix_transform.h"
#include "interpolate_linear.h"
#include "sound_listener_math.h"
#include "record_pool.h"
#include "local_cameras.h"
#include "sound_sources.h"
#include "sound_cache_dispose.h"
#include "sound_driver_channels.h"
#include "sound_driver_listener.h"
#include "vector_magnitudes.h"
#include "static_memory_pool.h"
#include "looping_sounds.h"
#include "sound_effect_playback.h"
#include "sound_voice_sharing.h"
#include "sound_driver_initialization.h"
#include "sound_permutation_selection.h"
#include "sound_definition_bounds.h"
#include "sound_gain_curves.h"
#include "clamped_inverse_lerp.h"
#include "vector_angle_and_perpendicular.h"
#include "main_requests.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "sound_permutation_playback.h"
#include "sound_transmission_and_effects.h"
#include "sound_effects_image.h"
#include "matrix_products.h"
#include "sound_driver_voices_and_fades.h"
#include "vector3d_compression.h"
#include "game_state_module_callbacks.h"
#include "sound_driver_channel_properties.h"
#include "camera_modes.h"
#include "local_player_lookup.h"
#include "unit_object_type.h"
#include "vector_basis_and_quaternion.h"
#include "quaternion_and_segment_math.h"
#include "matrix4x3.h"
#include "player_lifecycle.h"
#include "physical_memory.h"
#include "sound_speaker_gains.h"
#include "sound_effect_impulses.h"
#include "port_differences.h"

enum
{
	k_sound_channel_words = (k_sound_driver_channel_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits,
	k_sound_voice_words = (k_sound_driver_voice_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits,
	k_tested_buffer_words = 3,	/* a bit for each voice buffer. Two words would hold them all, the original has three */
	k_sound_allocation_mask = 3,	/* four-byte alignment */
	k_sound_mono_channels = 40,
	k_sound_stereo_channels = 41,
	k_sound_wma_channels = 1,
	k_sound_mono_voices = 36,
	k_sound_stereo_voices = 36,
	k_sound_wma_voices = 1,
	k_compressed_half_turn = 0xffff,
	k_sound_class_ignores_ducking_flag = 1,
	k_sound_cache_touch_only = 0,	/* sound_cache_chunk_acquire_page neither loads nor locks the chunk */
	k_keep_no_sounds = 0,	/* sounds_after_load stops everything */
	k_sound_mix_level_count = 2,
	k_sound_mix_settings_prefix_size = 0x20
};

#define k_pi 3.1415927f
#define k_compressed_half_turn_real 65535.f
#define k_sound_milliseconds_per_second 1000.0f
#define k_sound_seconds_per_millisecond 0.001f
#define k_minimum_sound_fade_seconds 0.001f
#define k_environment_silent_fade 0.001f
#define k_listener_lost_fade_seconds 2.0f
#define k_listener_found_fade_seconds 0.5f
#define k_sound_shutdown_fade_seconds 0.3f
#define k_sound_shutdown_wait_milliseconds 300.0f
#define k_output_crossfade_milliseconds_real 1000.0f

#define k_minimum_sound_distance 0.001f
#define k_minimum_cone_distance_gain 0.0001f
#define k_minimum_direction_length 0.0001f
#define k_sound_speed 111.54855f	/* world units per second */
#define k_minimum_doppler_denominator 0.001f
#define k_minimum_doppler_ratio 0.125
#define k_maximum_doppler_ratio 4.0f
#define k_cents_per_natural_log_unit 1731.234f	/* 1200 cents per octave, divided by log(2) */

#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* The part of a sound's location (s_sound_source_location) that can override the distances and the cone of its
   definition. The packed angles are read as unsigned words here. */
struct s_sound_location_overrides
{
	word is_ambient : 1;
	word has_no_position : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word override_inner_cone_angle : 1;
	word override_outer_cone_angle : 1;
	word override_outer_cone_gain : 1;
	word : 2;
	word inverts_gain : 1;
	word : 6;
	byte unknown02[0x32];
	real minimum_distance;
	real maximum_distance;
	word inner_cone_angle;
	word outer_cone_angle;
	long outer_cone_gain;
};
CHECK_OFFSET(s_sound_location_overrides, minimum_distance, 0x34);

/* Returns the playback bounds at the index selected by a sound tag.
   They set the attenuation, random gain and pitch limits. */
static inline s_sound_playback_bounds *sound_playback_bounds_by_index(short playback_bounds_index)
{
	return &g_sound_globals_definition->playback_bounds[playback_bounds_index];
}

/* Interpolates between two levels, evenly in decibels. */
static inline s_decibels decibels_interpolate(s_decibels start, s_decibels end, real fraction)
{
	return (end.value - start.value) * fraction + start.value;
}

// Turns a packed angle from 0 through 65535 into radians from zero through half a turn. The interpolation includes
// the zero term to match the original's code.
static inline real real_decompress_angle(long encoded_angle)
{
	if (encoded_angle == 0)
		return 0.f;
	if (encoded_angle >= k_compressed_half_turn)
		return k_pi;
	return ((k_compressed_half_turn - encoded_angle) * 0.f + encoded_angle * k_pi) * (1.f / k_compressed_half_turn_real);
}

// Returns true if a one-shot must stop on a failed source update. Loops always stop.
// @retail 0x124f90
bool sound_class_stops_without_source(s_sound_class_settings const *sound_class)
{
	return TEST_FIELD_BIT(sound_class->shares_object_voice) || TEST_FIELD_BIT(sound_class->stops_without_source) ||
		TEST_FIELD_BIT(sound_class->stops_on_source_death);
}

// Returns the sound's minimum distance. A location override takes priority over the class or playback bounds.
// @retail 0x124fc0
real sound_get_minimum_distance(s_sound_location_overrides const *location, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(location->override_minimum_distance))
		return location->minimum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & _sound_definition_class_minimum_distance_flag)
		return sound_class_by_index(definition->sound_class_index)->minimum_distance;
	return sound_playback_bounds_by_index(definition->playback_bounds_index)->minimum_distance;
}

/* Returns the sound's maximum distance. A location override takes priority over the class or playback bounds.
   Marked inline to match the original's code. */
// @retail 0x125010
inline real sound_get_maximum_distance(s_sound_location_overrides const *location, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(location->override_maximum_distance))
		return location->maximum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & _sound_definition_class_maximum_distance_flag)
		return sound_class_by_index(definition->sound_class_index)->maximum_distance;
	return sound_playback_bounds_by_index(definition->playback_bounds_index)->maximum_distance;
}

// Tells whether the sound uses a cone to vary its gain with direction.
// A location can supply cone angles even if the sound definition disables its own cone.
// @retail 0x125060
long sound_has_direction(s_sound_location_overrides const *location, long definition_index)
{
	if (TEST_FIELD_BIT(location->override_inner_cone_angle) ||
		TEST_FIELD_BIT(location->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & _sound_definition_no_cone_flag))
	{
		return 1;
	}
	return 0;
}

// Returns the angle in radians from the sound's forward direction within which the cone leaves gain unchanged.
// A location override takes priority over the playback bounds.
// @retail 0x1250a0
real sound_get_inner_cone_angle(s_sound_location_overrides const *location, long definition_index)
{
	if (TEST_FIELD_BIT(location->override_inner_cone_angle))
		return real_decompress_angle(location->inner_cone_angle);
	return sound_playback_bounds_by_index(sound_definition_get(definition_index)->playback_bounds_index)->inner_cone_angle;
}

// Returns the angle in radians from the sound's forward direction at which the outer cone gain applies.
// A location override takes priority over the playback bounds.
// @retail 0x125120
real sound_get_outer_cone_angle(s_sound_location_overrides const *location, long definition_index)
{
	if (TEST_FIELD_BIT(location->override_outer_cone_angle))
		return real_decompress_angle(location->outer_cone_angle);
	return sound_playback_bounds_by_index(sound_definition_get(definition_index)->playback_bounds_index)->outer_cone_angle;
}

// Returns the gain outside the outer cone, in decibels as real bits. A location override takes priority over the
// playback bounds.
// @retail 0x1251a0
long sound_get_outer_cone_gain(s_sound_location_overrides const *location, long definition_index)
{
	if (TEST_FIELD_BIT(location->override_outer_cone_gain))
		return location->outer_cone_gain;
	return sound_playback_bounds_by_index(sound_definition_get(definition_index)->playback_bounds_index)->outer_cone_gain;
}

/* a level in decibels, for decibels_add_fraction */
struct s_decibel_value
{
	real gain;
};

// Adds a fraction of the variance to a base gain; both are decibels as real bits. The volatile zero is
// written this way to match the original's code.
static __forceinline long decibels_add_fraction(long variance, long base_gain, real const volatile *fraction)
{
	long bits = variance;
	s_decibel_value sum;
	sum.gain = *(real *)&bits;
	long volatile zero_bits = 0;
	real zero = *(real const *)&zero_bits;
	sum.gain = (sum.gain - zero) * *fraction + zero;
	bits = base_gain;
	sum.gain += *(real *)&bits;
	*(real *)&bits = sum.gain;
	return bits;
}

// Adds a random part of the variance to the base playback gain in decibels.
// @retail 0x125260
long sound_definition_random_gain(s_sound_definition const *definition)
{
	s_sound_playback_bounds *playback_bounds = sound_playback_bounds_by_index(definition->playback_bounds_index);

	// Store the random fraction at single precision before applying it to the gain.
	real volatile random_fraction = random_next_real(&g_random_seeds->local_seed, __FILE__, __LINE__);
	return decibels_add_fraction(playback_bounds->gain_variance, playback_bounds->gain_base, &random_fraction);
}

// Draws a pitch between the playback bounds, in cents (1200 to an octave).
// @retail 0x1252f0
real sound_definition_random_pitch(s_sound_definition const *definition, dword *seed)
{
	real pitch;
	s_sound_playback_bounds *playback_bounds = sound_playback_bounds_by_index(definition->playback_bounds_index);
	pitch = random_real_between(seed, __FILE__, __LINE__, (real)playback_bounds->pitch.lower, (real)playback_bounds->pitch.upper);
	return pitch;
}

/* The ears of a local player: a frame in world space and a velocity in that frame. Other files read this record as
   s_local_camera (local_cameras.h). */
struct s_sound_listener
{
	long leaf_index;	/* small convex part of the level's space, NONE outside the level */
	short cluster_index;	/* region of the level, joined to others by openings called portals */
	bool active;
	byte is_in_fog;	/* inside the fog of its cluster, and the fog has a material */
	union
	{
		transform4x3f matrix;
		struct
		{
			real transform_scale;
			vector3f forward;
			vector3f left;
			vector3f up;
			point3f position;
		};
	};
	vector3f velocity;
};

/* How the master gain fades out for a checkpoint revert and in again after it, in seconds. */
struct s_master_fade_times
{
	real delay;	/* before the fade out */
	real fade_out;
	real fade_in;
};

/* The sound system's state. s_sound_system_channels_view shows its first bytes.
   voice_buffer_bits marks reservations by sound_voice_buffer_allocate, separate from driver use.
   The 73 configured playback voices can share the driver's 51 standard buffers.
   The clock starts at zero for each map. Loading resets the clock and clears both ambiences.
   blocks_waiting_update normally prevents waiting updates during a sound update or pause change.
   Automatic resume clears it for the rest of the frame. A pause alone does not block waiting updates.
   master_fade_delay starts at zero and counts down in milliseconds before a checkpoint fade out.
   NONE tells the next revert to load the delay from master_fade_times. */
struct s_sound_system_view
{
	byte unknown00[0x70];
	dword voice_buffer_bits[k_sound_voice_words];
	bool initialized;
	bool hardware_available;
	bool enabled;
	bool is_paused;
	byte updating_while_waiting;	/* nothing reads it */
	bool blocks_waiting_update;
	bool sources_updated;	/* set by game_looping_sounds_update when game time advances, cleared after the frame */
	byte source_update_count;	/* frames with sources_updated set, starting over after 255 */
	dword last_update_ticks;
	long clock_milliseconds;
	s_sound_listener listeners[k_sound_listener_count];
	s_sound_environment environments[k_sound_environment_count];
	real elapsed_time;	/* seconds between the last two sound clock readings */
	real master_fade;	/* the gain of everything, 0 to 1 */
	long master_fade_delay;
	s_master_fade_times master_fade_times;	/* from the sound mix */
	long ambience_index;	/* e_sound_ambience or NONE */
	real ambience_time;	/* seconds since selection, plus the time away if the previous ambience returns */
	long previous_ambience_index;
	real previous_ambience_time;	/* seconds since the previous ambience ended, reset when it returns */
	short playback_voice_count;
	short standard_buffer_count;
};

/* The start of the same state, with a bit for each channel and voice buffer of the driver.
   sound_driver_get_channel_usage fills the part before streaming_bits. The first group of channel bits holds stopped
   streams. A channel stays reserved until sound_voice_free clears its streaming bit. */
struct s_sound_system_channels_view
{
	dword free_bits[k_sound_channel_words];
	dword other_states[k_sound_stream_state_count - 1][k_sound_channel_words];
	long first_channel[k_sound_channel_type_count];
	long last_channel[k_sound_channel_type_count];
	dword available_bits[k_sound_voice_words];
	dword streaming_bits[k_sound_channel_words];
	dword voice_buffer_bits[k_sound_voice_words];
	byte unknown78[0x192];
	short standard_buffer_count;
};
CHECK_OFFSET(s_sound_system_channels_view, streaming_bits, 0x60);
CHECK_OFFSET(s_sound_system_channels_view, voice_buffer_bits, 0x70);
CHECK_OFFSET(s_sound_system_channels_view, standard_buffer_count, 0x20a);
CHECK_OFFSET(s_sound_system_view, voice_buffer_bits, 0x70);
CHECK_OFFSET(s_sound_system_view, source_update_count, 0x7f);
CHECK_OFFSET(s_sound_system_view, listeners, 0x88);
CHECK_OFFSET(s_sound_system_view, standard_buffer_count, 0x20a);

enum
{
	k_stream_state_byte = 1,	/* state follows voice_index in s_sound_stream */
	k_stream_state_mask = 0x7
};

// Sets or clears a bit of a word by its number. Unlike word_flags_set, it narrows the mask to a word before
// complementing it.
static inline void flags_set_bit(word *flags, long bit, bool enabled)
{
	if (enabled)
		*flags |= (word)(1 << bit);
	else
		*flags &= ~(word)(1 << bit);
}

/* A voice tracks the current and queued chunks. The sound can request its own buffer
   or share a driver voice and buffer with matching sounds. */
struct s_sound_voice
{
	long sound_index;
	long driver_voice_index;	/* handle in g_sound_voice_pool for a shared voice */
	byte channel_type;	/* e_sound_channel_type */
	bool stream_paused;	/* set while a pause holds the stream back. Restarting it or freeing the voice clears this. */
	byte output_flags;	/* e_sound_output_flag */
	byte previous_output_flags;
	short channel_index;
	short buffer_index;	/* output_voice_index in the channel settings, or NONE */
	real playback_time;	/* seconds from the start of the current permutation */
	long crossfade_start_time;	/* milliseconds */
	short chunk_index;
	short next_chunk_index;
	s_sound_permutation const *permutation;
	s_sound_permutation const *next_permutation;
};
CHECK_OFFSET(s_sound_voice, crossfade_start_time, 0x14);

/* The location of a playing sound (s_sound_source_location). A column has the given height above the
   position. */
struct s_sound_location_source
{
	byte unknown00[2];
	char distance_mode;	/* e_sound_distance_mode */
	char spatialization : 4;	/* e_sound_spatialization */
	char requested_spatialization : 4;
	byte unknown04[8];
	point3f position;
	byte unknown18[0x18];
	real height;
};

long g_sound_system_reference_count;
s_sound_voice *g_sound_voices;
void *g_looping_sounds;
s_record_pool *g_sound_voice_pool;

// A controller holds a group's streams until the sounds can start together.
// synch_count counts the sounds the controller still waits for. A sound normally leaves the count
// when it queues its first chunk or stops. A synchronized track sound that plays once stays in
// the count until it stops. At zero, looping_sound_controllers_synchronize can start the streams
// together and set synch_playback. The shared fallback has no owner and skips this wait.
void *g_looping_sound_controllers;
void *g_sound_playback_fallback_controller;
void *g_sound_effects;

#define SOUND_SYSTEM ((s_sound_system_view *)g_sound_system_globals)

// Releases one user of the sound system. The last release frees the pools of the sound cache, shuts down the driver
// and clears the pointers to the other pools. program_dispose frees their static memory at shutdown.
// @retail 0x125600
void sound_system_dispose(void)
{
	if (--g_sound_system_reference_count == 0)
	{
		sound_cache_destroy_pools();
		sound_driver_dispose();
		if (g_sound_effects)
			g_sound_effects = NULL;
		if (g_sound_voice_pool)
		{
			g_sound_voice_pool->valid = false;
			g_sound_voice_pool = NULL;
		}
		if (g_looping_sounds)
			g_looping_sounds = NULL;
		if (g_looping_sound_controllers)
			g_looping_sound_controllers = NULL;
		if (g_sound_playback_fallback_controller)
			g_sound_playback_fallback_controller = NULL;
		if (g_sound_system_globals)
			g_sound_system_globals = NULL;
		if (g_sound_sources)
		{
			g_sound_sources->valid = false;
			g_sound_sources = NULL;
		}
		if (g_sound_voices)
			g_sound_voices = NULL;
	}
}

// Returns 1 if the system is initialized, hardware_available is set and a map has enabled playback, otherwise 0.
// sound_system_initialize sets hardware_available before it starts the driver. A failed start shows in initialized.
// @retail 0x125a60
long sound_system_available(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
		return 1;
	return 0;
}

// Takes back one lock from the cache entry of a chunk.
// @retail 0x125ef0
void sound_reference_release(s_sound_chunk *chunk)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);

	entry->lock_count--;
}

// Tells whether the sound has a playable format and at least one permutation in its first pitch range.
// WMA, a compressed format, needs the decoder's buffer. Other sounds must use the packed format, which the device plays
// straight from the cache.
// @retail 0x126bd0
long sound_definition_can_play(long definition_index)
{
	s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

	if ((definition->format == _sound_format_packed && definition->type != _sound_channel_type_wma) ||
			(definition->type == _sound_channel_type_wma && SOUND_WMA_CODEC->decoded_samples))
	{
		if (definition->pitch_range_count &&
			g_sound_globals_definition->pitch_ranges[definition->pitch_range_base].permutation_count != 0)
		{
			return 1;
		}
	}
	return 0;
}

// Selects the ambience that ducks sound classes, lowering their volume. NONE ends the selection.
// The previous ambience can still duck sounds as it fades out. If it returns, its timer
// starts at the time it spent away.
// @retail 0x1272c0
void sound_set_ambience(long ambience_index)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	if (ambience_index != sound_system->ambience_index)
	{
		if (ambience_index != NONE && ambience_index == sound_system->previous_ambience_index)
		{
			sound_system->ambience_index = sound_system->previous_ambience_index;
			sound_system->ambience_time = sound_system->previous_ambience_time;
			sound_system->previous_ambience_time = 0.f;
		}
		else
		{
			sound_system->previous_ambience_index = sound_system->ambience_index;
			sound_system->ambience_index = ambience_index;
			sound_system->ambience_time = 0.f;
			sound_system->previous_ambience_time = 0.f;
		}
	}
}

// Marks the stream of a voice as having no more chunks to come.
// @retail 0x12a420
void sound_voice_mark_last_chunk(short voice_index)
{
	s_sound_stream *stream = &SOUND_DRIVER_GLOBALS->channels[g_sound_voices[voice_index].channel_index];

	stream->is_last_chunk = true;
}

// Gets the point from which a listener hears a sound. A point uses its own position. A column uses the listener's
// height at the column's horizontal position. Other types leave the output unchanged.
// @retail 0x12abe0
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position)
{
	switch (source->distance_mode)
	{
	case _sound_distance_from_point:
		*position = source->position;
		break;
	case _sound_distance_from_column:
		position->x = source->position.x;
		position->y = source->position.y;
		position->z = SOUND_SYSTEM->listeners[listener_index].position.z;
		break;
	}
}

/* Returns squared distance to a world sound, plain distance to a listener-relative sound,
   or zero for a sound without a position. A world column gives squared horizontal distance
   within its height and FLT_MAX above the top or below the base. */
// @retail 0x127e20
real sound_source_get_listener_distance(long listener_index, s_sound_location_source const *source)
{
	real result;

	switch (source->spatialization)
	{
	case _sound_spatialization_none:
		result = 0.0f;
		break;
	case _sound_spatialization_in_world:
	{
		s_sound_listener const *listeners = SOUND_SYSTEM->listeners;
		real dz = listeners[listener_index].position.z - source->position.z;
		s_sound_listener const *listener = &listeners[listener_index];

		switch (source->distance_mode)
		{
		case _sound_distance_from_point:
		{
			real dx = listener->position.x - source->position.x;
			real dy = listener->position.y - source->position.y;

			result = dz * dz;
			result += dy * dy;
			result += dx * dx;
			break;
		}
		case _sound_distance_from_column:
		{
			// Height decides whether the listener is within the column's reach.
			real clamped = 0.0f;

			if (!(0.0f > dz))
			{
				clamped = dz > source->height ? source->height : dz;
			}
			if (clamped == dz)
			{
				real dy = source->position.y - listener->position.y;
				real dx = source->position.x - listener->position.x;

				result = dx * dx + dy * dy;
			}
			else
			{
				result = FLT_MAX;
			}
			break;
		}
		default:
			__assume(0);
		}
		break;
	}
	default:
		// The listener is already the origin for a relative sound.
		result = magnitude3d((vector3f const *)&source->position);
		break;
	}
	return result;
}

// Releases a voice buffer reservation. NONE does nothing. The driver may still use the buffer.
// @retail 0x12af90
void sound_voice_buffer_free(short buffer_index)
{
	if (buffer_index != NONE)
		SOUND_SYSTEM->voice_buffer_bits[buffer_index >> k_bit_vector_dword_shift] &= ~(1 << (buffer_index & k_bit_vector_dword_mask));
}

// Fills the whole words that hold a number of bits with one byte value.
// @retail 0x12afc0
void bit_vector_fill(dword *vector, long bit_count, byte fill_byte)
{
	memset(vector, fill_byte, ((bit_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
}

/* Takes memory from the end of the static memory pool and returns it, aligned to 4 bytes. The pool's checksum covers
   the size of each allocation, including the bytes skipped for the alignment. */
static __forceinline void *sound_static_allocate(long size)
{
	byte *top = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
	byte *memory = (byte *)(((dword)top + k_sound_allocation_mask) & ~k_sound_allocation_mask);
	long allocation_size = (memory - top) + size;

	g_static_memory_pool.size += allocation_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &allocation_size, sizeof(allocation_size));
	return memory;
}

/* Marks the environment slot empty and sets its arc from zero to upper_azimuth, in radians. */
static __forceinline void sound_environment_clear(s_sound_environment *environment, real upper_azimuth)
{
	environment->index = NONE;
	environment->angles.lower_azimuth = 0.0f;
	environment->angles.upper_azimuth = upper_azimuth;
}

// Allocates the sound system, its voices and pools, and starts the driver on the first call.
// Even a failed start counts as a user.
// @retail 0x1253d0
void sound_system_initialize(void)
{
	static s_sound_driver_counts const counts =
	{
		{ k_sound_mono_channels, k_sound_stereo_channels, k_sound_wma_channels },
		{ k_sound_mono_voices, 0, k_sound_stereo_voices, 0, k_sound_wma_voices, 0 },
		k_sound_driver_standard_voice_count
	};

	if (g_sound_system_reference_count == 0)
	{
		// Reserve the state once, even when several callers use the sound system.
		s_sound_system_view *system = (s_sound_system_view *)sound_static_allocate(sizeof(s_sound_system_view));
		memset(system, 0, sizeof(s_sound_system_view));
		g_sound_system_globals = (s_sound_system_clock_view *)system;
		system->hardware_available = true;
		system->blocks_waiting_update = false;
		sound_cache_initialize();

		// Both environment slots start empty; the first gets a full-circle arc and the second zero.
		sound_environment_clear(&SOUND_SYSTEM->environments[0], 2.0f * k_pi);
		sound_environment_clear(&SOUND_SYSTEM->environments[1], 0.0f);

		g_sound_sources = record_pool_new_in_static_memory(k_maximum_sound_sources, "sound sources", sizeof(s_sound_playback));
		g_sound_voices = (s_sound_voice *)sound_static_allocate(k_maximum_sound_voices * sizeof(s_sound_voice));
		if (g_sound_sources && g_sound_voices)
		{
			g_sound_sources->valid = true;
			record_pool_release_all(g_sound_sources);
			memset(g_sound_voices, 0, k_maximum_sound_voices * sizeof(s_sound_voice));
			if (looping_sound_controllers_initialize() && looping_sounds_initialize() &&
				sound_effects_initialize() && sound_voices_initialize((s_sound_voice_settings const *)&counts) &&
				sound_driver_initialize(&counts))
			{
				system = SOUND_SYSTEM;
				short voice_index = 0;

				// Mark all channels and buffers unused before assigning a type to each voice.
				bit_vector_fill(((s_sound_system_channels_view *)system)->streaming_bits,
					k_sound_driver_channel_count, 0);
				bit_vector_fill(system->voice_buffer_bits, k_sound_driver_voice_count, 0);
				// The counts are little-endian pairs of bytes, one short per channel type.
				for (short type = 0; type < k_sound_channel_type_count; type++)
				{
					SOUND_SYSTEM->playback_voice_count += ((short const *)counts.per_type_voice_count)[type];
					for (short i = 0; i < ((short const *)counts.per_type_voice_count)[type]; i++)
					{
						s_sound_voice *voice = &g_sound_voices[voice_index++];
						voice->sound_index = NONE;
						// The type is stored through a pointer to match the original's code.
						byte *channel_type = &voice->channel_type;
						*channel_type = (byte)type;
						voice->output_flags = 0;
						voice->previous_output_flags = 0;
						voice->channel_index = NONE;
						voice->buffer_index = NONE;
						voice->driver_voice_index = NONE;
						voice->permutation = NULL;
						voice->next_permutation = NULL;
						voice->stream_paused = false;
					}
				}
				SOUND_SYSTEM->standard_buffer_count = k_sound_driver_standard_voice_count;
				SOUND_SYSTEM->initialized = true;
			}
		}
	}
	g_sound_system_reference_count++;
}

// Releases the sound's chunk lock. The voice can still hold its own lock.
// @retail 0x126960
void sound_playback_release_reference(s_sound_playback *sound)
{
	if (TEST_FIELD_BIT(sound->playback_flags.holds_reference))
	{
		long pitch_range_index = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		long permutation = g_sound_globals_definition->pitch_ranges[pitch_range_index].first_permutation + sound->permutation_index;
		long chunk = g_sound_globals_definition->permutations[permutation].first_chunk + sound->chunk_index;
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(g_sound_globals_definition->chunks[chunk].cache_index);

		entry->lock_count--;
		sound->playback_flags.holds_reference = false;
	}
}

// Returns true if the voice has no sound or its sound class allows a pause. A class index outside the table also
// gives true.
// @retail 0x129fe0
bool sound_voice_allows_pause(short voice_index)
{
	bool result = true;
	s_sound_voice *voice = g_sound_voices + voice_index;
	// The index is read once before the class lookup to match the original's code.
	long sound_index = *(long const volatile *)&voice->sound_index;

	if (sound_index != NONE)
	{
		s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (sound_index & k_record_pool_index_mask);
		char sound_class_index = sound_definition_get(sound->definition_index)->sound_class_index;

		if ((sound_class_index < 0 ? 0 : (sound_class_index > k_sound_class_count - 1 ? k_sound_class_count - 1 :
			sound_class_index)) == sound_class_index)
		{
			// The class index passes through a short to match the original's code.
			short const &class_index = sound_class_index;
			result = !TEST_FIELD_BIT(sound_class_by_index(class_index)->plays_through_pause);
		}
	}
	return result;
}

// Reserves the first standard voice buffer that no active stream uses and no other sound has reserved. Returns its
// index or NONE.
// @retail 0x12af10
short sound_voice_buffer_allocate(void)
{
	short standard_buffer_count = ((s_sound_system_channels_view *)g_sound_system_globals)->standard_buffer_count;
	short result = NONE;

	for (short i = 0; i < standard_buffer_count; i++)
	{
		if (bit_vector_test(((s_sound_system_channels_view *)g_sound_system_globals)->available_bits, i) &&
			!bit_vector_test(((s_sound_system_channels_view *)g_sound_system_globals)->voice_buffer_bits, i))
		{
			((s_sound_system_channels_view *)g_sound_system_globals)->voice_buffer_bits[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
			result = i;
			break;
		}
	}
	return result;
}

/* Returns true if the channel's stream is stopped. This tests
   SOUND_DRIVER_GLOBALS->channels[channel_index].state == _sound_stream_stopped.
   The state occupies the low three bits of the second byte.
   Written this way to match the original's code. */
#define SOUND_CHANNEL_IS_STOPPED(channel_index) (!(*(byte *)((byte *)g_sound_driver_globals + \
	(channel_index) * (long)sizeof(s_sound_stream) + (offsetof(s_sound_driver_globals, channels) + \
		k_stream_state_byte)) & k_stream_state_mask))

/* what sound_cache_chunk_acquire_page returns (e_sound_cache_result) */
union s_sound_cache_request_result
{
	dword value;
	struct
	{
		dword loading : 1;
		dword read_finished : 1;
		dword locked : 1;
		dword unknown03 : 29;
	};
};

/* Requests the first chunk of a sound's first permutation ahead of time without waiting for it. */
// @retail 0x125f10
void sound_definition_request_first_chunk(long definition_index)
{
	if (definition_index != NONE)
	{
		s_sound_definition *definition = sound_definition_get(definition_index);

		if (definition->pitch_range_count)
		{
			if (g_sound_globals_definition->pitch_ranges[definition->pitch_range_base].permutation_count != 0)
			{
				long permutation = g_sound_globals_definition->pitch_ranges[definition->pitch_range_base].first_permutation;
				long chunk = g_sound_globals_definition->permutations[permutation].first_chunk;

				sound_cache_chunk_acquire_page(definition_index, &g_sound_globals_definition->chunks[chunk], _sound_cache_load_flag);
			}
		}
	}
}

// Locks the chunk that a playing sound has selected in the sound cache, unless the sound holds that lock already.
// @retail 0x1268e0
void sound_playback_acquire_reference(s_sound_playback *sound)
{
	if (!TEST_FIELD_BIT(sound->playback_flags.holds_reference))
	{
		s_sound_playback_flags *flags = &sound->playback_flags;
		long pitch_range_index;
		long permutation;
		long chunk;

		flags->holds_reference = true;
		pitch_range_index = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		permutation = g_sound_globals_definition->pitch_ranges[pitch_range_index].first_permutation + sound->permutation_index;
		chunk = g_sound_globals_definition->permutations[permutation].first_chunk + sound->chunk_index;
		sound_cache_chunk_acquire_page(NONE, &g_sound_globals_definition->chunks[chunk], _sound_cache_lock_flag);
	}
}

// Moves a playing sound to a chunk and unlocks the one it held.
// @retail 0x1286b0
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index,
	short chunk_index)
{
	s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (sound_index & k_record_pool_index_mask);

	sound_playback_release_reference(sound);
	sound->definition_index = definition_index;
	sound->pitch_range_index = pitch_range_index;
	sound->permutation_index = permutation_index;
	sound->chunk_index = chunk_index;
}

/* Locks a chunk and records it as the voice's current chunk or its next one. A full stream keeps its
   queued chunk even when the voice replaces its own record of it. */
// @retail 0x129f20
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_chunk *chunks = g_sound_globals_definition->chunks;
	s_sound_chunk *chunk = &chunks[permutation->first_chunk + chunk_index];

	if (voice->next_permutation)
	{
		s_sound_chunk *next_chunk = &chunks[voice->next_permutation->first_chunk + voice->next_chunk_index];
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(next_chunk->cache_index);

		entry->lock_count--;
		voice->next_chunk_index = NONE;
	}
	sound_stream_add_chunk(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index], chunk);
	sound_cache_chunk_acquire_page(NONE, chunk, _sound_cache_lock_flag);
	if (voice->permutation)
	{
		voice->next_chunk_index = chunk_index;
		voice->next_permutation = permutation;
	}
	else
	{
		voice->chunk_index = chunk_index;
		voice->permutation = permutation;
		voice->playback_time = 0.0f;
	}
}

// Holds back a voice's stream during a pause by resetting it, if the voice allows a pause. An empty stream stops
// immediately. A stream with chunks fades out. The voice keeps its chunks for the restart.
// @retail 0x12a060
void sound_voice_reset_stream(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && !voice->stream_paused && sound_voice_allows_pause(voice_index))
	{
		sound_stream_reset(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index]);
		voice->stream_paused = true;
	}
}

/* Restarts a paused stream by requeuing the current chunk and any queued successor.
   ADPCM, the packed format, goes on at the byte offset in the current chunk, adjusted to fit a packet. WMA
   ignores the offset.
   With no current chunk, only stream_paused is cleared. */
// @retail 0x12a0b0
void sound_voice_restart_stream(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && voice->stream_paused)
	{
		if (voice->permutation)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			// The first argument indexes the channel tables and the second the format tables. The console swaps the two.
			long offset = sound_format_duration_to_bytes(
				PORT_OR_CONSOLE((char)definition->type, (char)definition->format),
				PORT_OR_CONSOLE((char)definition->format, (char)definition->type),
				(char)definition->sample_rate_index, voice->playback_time);

			offset -= sound_permutation_chunks_size(voice->chunk_index, voice->permutation);
			sound_driver_reset_channel(voice->channel_index, offset);
			sound_stream_add_chunk(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index],
				&g_sound_globals_definition->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			if (voice->next_permutation)
				sound_stream_add_chunk(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index],
					&g_sound_globals_definition->chunks[voice->next_permutation->first_chunk + voice->next_chunk_index]);
		}
		voice->stream_paused = false;
	}
}

/* Advances a running voice's play time and releases chunks the stream consumes.
   Taking the queued chunk resets play time if the old chunk ends its permutation. */
// @retail 0x12a450
void sound_voice_update_chunks(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && !voice->stream_paused && voice->permutation)
	{
		short stream_state = SOUND_DRIVER_GLOBALS->channels[voice->channel_index].state;

		// Once the stream has consumed the first chunk, release its lock and promote the queued one.
		if (voice->next_permutation && stream_state < _sound_stream_two_chunks)
		{
			s_sound_globals *tables = g_sound_globals_definition;
			s_sound_chunk *chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			s_sound_cache_request_result result;

			sound_reference_release(chunk);
			if ((short)sound_permutation_next_chunk((s_sound_permutation *)voice->permutation, voice->chunk_index) == NONE)
				voice->playback_time = 0.0f;
			voice->permutation = voice->next_permutation;
			voice->chunk_index = voice->next_chunk_index;
			voice->next_permutation = NULL;
			voice->next_chunk_index = NONE;
			chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			result.value = sound_cache_chunk_acquire_page(NONE, chunk, k_sound_cache_touch_only);
			if (!TEST_FIELD_BIT(result.read_finished))
				stream_state = _sound_stream_stopped;
		}

		// Release the last chunk if the stream runs dry or the new chunk is still loading.
		if (voice->permutation && stream_state < _sound_stream_one_chunk)
		{
			sound_reference_release(&g_sound_globals_definition->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			voice->permutation = NULL;
			voice->chunk_index = NONE;
		}

		// Playback time follows the channel pitch.
		if (SOUND_DRIVER_GLOBALS->channels[voice->channel_index].state > _sound_stream_stopped)
		{
			s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (voice->sound_index & k_record_pool_index_mask);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);

			voice->playback_time += sound_driver_channel_playback_rate(voice->channel_index,
				(char)definition->sample_rate_index) * SOUND_SYSTEM->elapsed_time;
		}
	}
}

/* The part of the sound globals block that names the sound mix and the tables of playable sounds. */
struct s_globals_sound_view
{
	byte unknown00[0x14];
	long sound_mix_index;
	byte unknown18[8];
	long sound_globals_index;
};
CHECK_OFFSET(s_globals_sound_view, sound_globals_index, 0x20);

/* The levels and fade times of the game's sound mix, read from its tag.
   The driver copies the block starting at settings, including the three fade times.
   The sound system also reads those times separately. The levels are in decibels, as real bits. */
struct s_sound_mix_view
{
	byte stereo_gains[0x18];	/* s_sound_mix_stereo_gains in sound_play_requests.cpp */
	dword direct_levels[k_sound_mix_level_count];	/* front and rear */
	dword split_levels[k_sound_mix_level_count];
	byte settings[k_sound_mix_settings_prefix_size];
	s_master_fade_times master_fade_times;
};
CHECK_OFFSET(s_sound_mix_view, master_fade_times, 0x48);

/* Applies the sound mix that the globals name to the sound driver and the master fade. */
// @retail 0x125df0
void sound_mix_apply(void)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_globals_sound_view *sound_globals = (s_globals_sound_view *)(globals->sound_globals_present ? globals->sound_globals_head : NULL);
	long sound_mix_index = sound_globals->sound_mix_index;

	if (sound_mix_index != NONE)
	{
		s_sound_mix_view *sound_mix = (s_sound_mix_view *)g_tag_instances[sound_mix_index & k_tag_index_mask].bytes;

		sound_driver_apply_mix(sound_mix->direct_levels, sound_mix->split_levels, sound_mix->settings);
		SOUND_SYSTEM->master_fade_times.delay = sound_mix->master_fade_times.delay;
		SOUND_SYSTEM->master_fade_times.fade_out = sound_mix->master_fade_times.fade_out;
		SOUND_SYSTEM->master_fade_times.fade_in = sound_mix->master_fade_times.fade_in;
	}
}

// Checks every playback voice for chunks to release or advance.
// @retail 0x1290d0
void sound_voices_update_chunks(void)
{
	for (short i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
		sound_voice_update_chunks(i);
}

/* Frees a voice: unlocks its chunks, flushes its stream, and gives back its channel and its share of the
   driver voice. */
// @retail 0x12a5d0
void sound_voice_free(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_chunk *chunks;
	s_sound_cache_entry *entry;

	voice->sound_index = NONE;
	if (voice->next_permutation)
	{
		chunks = g_sound_globals_definition->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->next_permutation->first_chunk + voice->next_chunk_index].cache_index);
		entry->lock_count--;
		voice->next_permutation = NULL;
	}
	if (voice->permutation)
	{
		chunks = g_sound_globals_definition->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->permutation->first_chunk + voice->chunk_index].cache_index);
		entry->lock_count--;
		voice->permutation = NULL;
	}
	if (voice->channel_index != NONE)
	{
		short channel_index;

		sound_stream_flush(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index]);
		channel_index = voice->channel_index;
		((s_sound_system_channels_view *)g_sound_system_globals)->streaming_bits[channel_index >> k_bit_vector_dword_shift] &= ~(1 << (channel_index & k_bit_vector_dword_mask));
	}
	if (voice->driver_voice_index != NONE)
		sound_voice_release(voice->driver_voice_index);
	voice->output_flags = 0;
	voice->previous_output_flags = 0;
	voice->stream_paused = false;
	voice->channel_index = NONE;
	voice->buffer_index = NONE;
	voice->driver_voice_index = NONE;
}

/* Counts an attempt to start a sound against its rate limit and tells whether the limit blocks it. Attempts in quick
   succession reach later stages of the limit, and each stage can name a pitch range of its own.
   Returns 1 if the active stage blocks this start at the same or a lower stage, otherwise 0. An allowed start
   activates its stage for the duration in seconds. The selected stage goes to *stage_index, or NONE if the
   definition has no rate limit. */
// @retail 0x126ec0
long sound_definition_rate_limited(long definition_index, long *stage_index)
{
	long result = 0;
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_rate_limit *limit = sound_rate_limit_get(definition->rate_limit_index);
	long i = 0;

	if (limit)
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		long elapsed;

		if (limit->end_time <= sound_system->clock_milliseconds)
		{
			limit->active_stage_index = NONE;
			limit->end_time = 0;
		}
		/* Counters lose one per millisecond, down to zero. A stage passes the attempt to the next one if there is one,
		   its count is positive and its counter reaches the threshold. Passing it on resets the counter. */
		elapsed = sound_system->clock_milliseconds - limit->previous_check_time;
		for (i = 0; i < limit->counter_count; i++)
		{
			long *counter = &limit->counters[i];

			*counter -= elapsed;
			*counter = *counter < 0 ? 0 : *counter;
		}
		for (i = 0; i < limit->stage_count; i++)
		{
			long *counter = &limit->counters[i];
			s_sound_rate_limit_stage *stage = &limit->stages[i];

			*counter += stage->increment;
			if (stage->count <= 0 || *counter < stage->threshold || i >= limit->stage_count - 1)
				break;
			*counter = 0;
		}

		// Even a blocked start contributes to the next attempt.
		*stage_index = i;
		result = i <= limit->active_stage_index && sound_system->clock_milliseconds < limit->end_time;
		if (i >= limit->active_stage_index && !result)
		{
			limit->active_stage_index = i;
			limit->end_time = (long)(limit->stages[i].duration * k_sound_milliseconds_per_second + sound_system->clock_milliseconds);
		}
		limit->previous_check_time = sound_system->clock_milliseconds;
	}
	else
	{
		*stage_index = NONE;
	}
	return result;
}

/* Updates the sound's location from its source and returns true if playback may continue.
   A NULL source leaves the location unchanged and returns true. A failed update sets source_lost.
   The sound can then continue at its last location only if it plays once and its class allows it. */
// @retail 0x127f10
bool sound_playback_update_source(long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	long definition_index = sound->definition_index;
	bool result = true;
	s_sound_definition *definition = sound_definition_get(definition_index);

	if (source)
	{
		if (source->update(sound->object_index, definition_index, &sound->marker, &sound->location))
			return true;
		if (!((1 << SOUND_PLAYBACK_GET(sound_index)->state) & k_sound_looping_state_mask) &&
			!sound_class_stops_without_source(sound_class_by_index(definition->sound_class_index)))
		{
			result = true;
			flags->source_lost = true;
		}
		else
		{
			result = false;
			flags->source_lost = true;
		}
	}
	return result;
}

// Refreshes the sound's location and returns true if playback may continue.
// Calls the source's update function, if present, after the sound's start time or during a pause.
// Returns false only if the update fails and the sound must stop. A loop can fail the update
// while its controller holds back playback.
static __forceinline bool sound_playback_refresh_source(long sound_index, s_sound_playback *sound, s_sound_playback_flags *flags)
{
	bool result = true;
	s_sound_source_callbacks const *callbacks = sound->source;
	if (callbacks && callbacks->update && (sound->start_time < SOUND_SYSTEM->clock_milliseconds || SOUND_SYSTEM->is_paused))
		result = sound_playback_update_source(sound_index, callbacks, flags);
	return result;
}

// Updates the sound's location and returns true if playback may continue.
// A distance delay or an already lost source skips the update. A failed update can make the sound stop.
// @retail 0x127fc0
bool sound_playback_update_location(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_playback_flags *flags = &sound->playback_flags;
	bool result = true;
	if (!TEST_FIELD_BIT(flags->has_distance_delay) && !TEST_FIELD_BIT(flags->source_lost))
		result = sound_playback_refresh_source(sound_index, sound, flags);
	return result;
}

/* Returns the level of a sound class in decibels as real bits. This is the class's own fade, which scripts set,
   lowered by an ambience such as a cutscene unless the class ignores it. The lowering is called ducking.
   Normally the old ducking fades out as the new one fades in. A ducking whose fade is shorter than
   k_minimum_sound_fade_seconds is left out. If the previous ambience returns within its hold time, it resumes at
   full ducking, whatever its fade. */
// @retail 0x127010
long sound_class_apply_ducking(short class_index)
{
	s_decibels gain = g_sound_class_fades[class_index].current;

	if ((byte)~g_sound_class_fades[class_index].flags & k_sound_class_ignores_ducking_flag)
	{
		s_sound_class_settings *sound_class = sound_class_by_index(class_index);
		s_sound_system_view *sound_system = SOUND_SYSTEM;

		if (sound_system->previous_ambience_index != NONE && sound_system->ambience_index == sound_system->previous_ambience_index)
		{
			// A returning ambience can still be in its hold or release period. ambience_time counts the time that it was
			// away too, so ambience_time - time_away is the time since its return.
			real time_away = sound_system->ambience_time - sound_system->previous_ambience_time;
			s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

			if (time_away > ducking->hold_time)
			{
				if (ducking->fade_in_time >= k_minimum_sound_fade_seconds)
				{
					if (ducking->fade_out_time >= k_minimum_sound_fade_seconds &&
						ducking->fade_out_time + ducking->hold_time > time_away)
					{
						real overlap = ducking->fade_out_time * ((time_away - ducking->hold_time) / ducking->fade_in_time);
						real fraction = 1.0f > (sound_system->ambience_time - time_away + overlap) / ducking->fade_in_time
							? (sound_system->ambience_time - time_away + overlap) / ducking->fade_in_time
							: 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, fraction);
					}
					else
					{
						real progress = (sound_system->ambience_time - time_away) / ducking->fade_in_time;
						real fraction = 1.0f > progress ? progress : 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, fraction);
					}
				}
			}
			else
			{
				gain = gain + ducking->gain;
			}
		}
		else
		{
			// Release the previous ambience while the new one takes effect.
			if (sound_system->previous_ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->previous_ambience_index];

				if (ducking->fade_out_time >= k_minimum_sound_fade_seconds)
				{
					/* The hold time alone is divided by the fade time, so the release always takes one
					   second and starts after that quotient. This is how the original does it. */
					real progress = sound_system->previous_ambience_time - ducking->hold_time / ducking->fade_out_time;
					real fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);

					gain = gain + decibels_interpolate(ducking->gain, s_decibels(0ul), fraction);
				}
			}
			if (sound_system->ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

				if (ducking->fade_in_time >= k_minimum_sound_fade_seconds)
				{
					real progress = sound_system->ambience_time / ducking->fade_in_time;
					real fraction = 1.0f > progress ? progress : 1.0f;

					gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, fraction);
				}
			}
		}
	}
	return *(long *)&gain;
}

/* Computes a sound's gain from its definition, its class and the supplied gain.
   Declared inline to match the original's code. */
inline long sound_definition_get_gain(void const *definition_pointer, long gain, real interpolation);

// Returns the sound's gain in decibels as real bits. Interpolates in linear gain without
// clamping the factor. The conversions limit the bounds and result to -64 through 0 dB
// before the class fade, ducking and supplied gain are added.
// @retail 0x1251e0
long sound_definition_get_gain(void const *definition_pointer, long gain, real interpolation)
{
	s_sound_definition const *definition = (s_sound_definition const *)definition_pointer;
	long upper_decibels = sound_definition_gain_upper(definition);
	long lower_decibels = sound_definition_gain_lower(definition);
	real lower = sound_decibels_to_gain(*(real *)&lower_decibels);
	real upper = sound_decibels_to_gain(*(real *)&upper_decibels);
	long interpolated_decibels = sound_gain_to_decibels((upper - lower) * interpolation + lower);
	long class_gain = sound_class_apply_ducking(definition->sound_class_index);

	s_decibels sum = *(s_decibels *)&interpolated_decibels + (*(s_decibels *)&class_gain + *(s_decibels *)&gain);

	return *(long *)&sum;
}

// Requests the current chunk and returns 1 when the read finishes, even for a short read.
// The sound holds a lock while the chunk is loading or loaded.
// Looping tracks and one-shots share the storage of s_sound_playback. The address of the parameter is taken to
// match the original's code.
// @retail 0x125e60
long __stdcall sound_playback_request_chunk(s_looping_track_sound *playing_sound)
{
	s_looping_track_sound *const *reference = &playing_sound;
	s_sound_playback *sound = (s_sound_playback *)*reference;
	long pitch_range_index = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
	long permutation = g_sound_globals_definition->pitch_ranges[pitch_range_index].first_permutation + sound->permutation_index;
	long chunk = g_sound_globals_definition->permutations[permutation].first_chunk + sound->chunk_index;
	s_sound_cache_request_result result;

	result.value = sound_cache_chunk_acquire_page(sound->definition_index, &g_sound_globals_definition->chunks[chunk],
		_sound_cache_load_flag);
	if (result.value & (_sound_cache_loading_flag | _sound_cache_read_finished_flag))
		sound_playback_acquire_reference(sound);
	return result.read_finished;
}

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))

/* Returns linear gain at a distance. The fade runs from 1 at the minimum (at least 0.001 world
   units) to zero at the maximum, even for reversed limits. Limits less than 0.0001 units apart
   give a step at the maximum. Beyond the minimum the gain is also multiplied by minimum distance over distance. */
// @retail 0x12ac20
real sound_get_distance_gain(long definition_index, s_sound_location_overrides const *location, real distance)
{
	real minimum_distance;
	real maximum_distance;
	real gain;

	/* Written this way to match the original's code: the first call is inline, the second is not. */
	if (sound_get_minimum_distance(location, definition_index) > k_minimum_sound_distance)
	{
#pragma inline_depth(0)
		minimum_distance = sound_get_minimum_distance(location, definition_index);
#pragma inline_depth()
	}
	else
	{
		minimum_distance = k_minimum_sound_distance;
	}
	maximum_distance = sound_get_maximum_distance(location, definition_index);

	gain = real_inverse_lerp_clamped(maximum_distance, minimum_distance, distance, false);

	return (minimum_distance / MAXIMUM(minimum_distance, distance)) * gain;
}

// Returns linear gain for a sound's position and direction. The offset is in the listener's frame.
// When applicable, the cone scales distance gain from 1 at the inner angle to the outer cone gain
// at the outer angle. Angles less than 0.0001 radians apart give a step at the inner angle.
// inverts_gain subtracts the result from 1, making otherwise silent positions loudest.
// @retail 0x12ad30
real sound_get_position_gain(s_sound_location_overrides const *location, vector3f const *offset, long definition_index,
	vector3f const *direction)
{
	real distance_gain = sound_get_distance_gain(definition_index, location, (real)sqrt(length_sq3f(offset)));
	real cone_gain = 1.0f;
	if ((TEST_FIELD_BIT(location->override_inner_cone_angle) || TEST_FIELD_BIT(location->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & _sound_definition_no_cone_flag)) &&
		!(fabs(distance_gain) < k_minimum_cone_distance_gain) &&
		offset->j * offset->j + offset->k * offset->k +
			offset->i * offset->i >= k_minimum_sound_distance * k_minimum_sound_distance)
	{
		vector3f reverse = *offset;
		reverse.i = 0.0f - reverse.i;
		reverse.j = 0.0f - reverse.j;
		reverse.k = 0.0f - reverse.k;
		if (vector3f_normalize_get_length(&reverse) > 0.0f)
		{
			long gain = sound_get_outer_cone_gain(location, definition_index);
			real angle = unit_vector3f_angle_between(direction, &reverse);
			real outer = sound_get_outer_cone_angle(location, definition_index);
			real inner = sound_get_inner_cone_angle(location, definition_index);
			real fraction = real_inverse_lerp_clamped(inner, outer, angle, true);
			cone_gain = (sound_decibels_to_gain(*(real *)&gain) - 1.0f) * fraction + 1.0f;
		}
	}
	real result = cone_gain * distance_gain;
	if (TEST_FIELD_BIT(location->inverts_gain))
		result = 1.0f - result;
	return result;
}

/* Deletes a sound and releases its one-shot controller reference, if any.
   If the sound has yet to queue its first chunk, an owned controller stops counting it as waiting. */
#pragma inline_depth(0)
// @retail 0x127390
void sound_playback_delete(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	if (sound->one_shot_controller_index != NONE)
	{
		c_looping_sound_control *controller =
			(c_looping_sound_control *)((s_record_pool *)g_looping_sound_controllers)->data +
			(sound->one_shot_controller_index & k_record_pool_index_mask);
		if (sound->one_shot_synch_count == NONE && controller->owner_handle != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
		looping_sound_controller_release(sound->one_shot_controller_index);
	}
	record_pool_release(g_sound_sources, sound_index);
}
#pragma inline_depth(255)

// Frees the voice and chunk lock, tells the source why playback stopped (e_sound_stop_reason)
// if it has a stop callback, and deletes the sound.
// @retail 0x127320
void __stdcall sound_playback_stop(long sound_index, long reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);

	if (sound->voice_index != NONE)
	{
		sound_voice_free(sound->voice_index);
		sound->voice_index = NONE;
	}
	sound_playback_release_reference(sound);
	if (sound->source && sound->source->stop)
		sound->source->stop(sound->object_index, sound_index, reason);
	sound_playback_delete(sound_index);
}

/* Returns the class priority used to rank this sound for a voice. */
static inline short sound_definition_priority(s_sound_definition const *definition)
{
	return sound_class_definition_get(definition->sound_class_index)->priority;
}

/* Returns true if other_index outranks sound_index for a voice. Higher class priority wins,
   then a later rate limit stage for the same definition, then the smaller listener distance.
   other_distance is the result of sound_source_get_listener_distance for other_index. That result is squared for
   sounds in the world and plain for the others, so between the two kinds the nearer sound need not win. */
// @retail 0x128b90
bool sound_playback_outranks(long other_index, long sound_index, real other_distance)
{
	s_sound_playback *other = SOUND_PLAYBACK_GET(other_index);
	s_sound_definition *other_definition = sound_definition_get(other->definition_index);
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	long other_priority = sound_definition_priority(other_definition);
	long priority = sound_definition_priority(definition);

	return other_priority > priority ||
		other_priority == priority &&
		(other->definition_index == sound->definition_index ?
			other->rate_limit_stage_index > sound->rate_limit_stage_index ||
				other->rate_limit_stage_index == sound->rate_limit_stage_index &&
				sound_source_get_listener_distance(sound->listener_index,
					(s_sound_location_source const *)&sound->location) > other_distance :
			sound_source_get_listener_distance(sound->listener_index,
				(s_sound_location_source const *)&sound->location) > other_distance);
}

/* Returns the first free voice of the sound's channel type or one of that type it outranks.
   Returns NONE if neither exists. Search order can affect which occupied voice loses.
   Check for an occupant before using *reason. A later free voice can leave an earlier reason. */
// @retail 0x128920
short sound_voice_find(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	short candidate_voice_index = NONE;
	long candidate_sound_index = NONE;
	real candidate_distance;
	real distance = sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location);

	*reason = _sound_stop_none;
	for (short i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
	{
		s_sound_voice *voice = &g_sound_voices[i];

		if (definition->type == voice->channel_type)
		{
			if (voice->sound_index == NONE)
			{
				candidate_voice_index = i;
				break;
			}
			if (sound_playback_outranks(sound_index, voice->sound_index, distance) &&
				(candidate_voice_index == NONE || sound_playback_outranks(candidate_sound_index, voice->sound_index,
					candidate_distance)))
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

				*reason = _sound_stop_outranked;
				candidate_sound_index = voice->sound_index;
				candidate_voice_index = i;
				candidate_distance = sound_source_get_listener_distance(other->listener_index,
					(s_sound_location_source const *)&other->location);
			}
		}
	}
	return candidate_voice_index;
}

// Returns the decibels, as real bits, at a progress from silence (0) to full gain (1). The interpolation is even in
// linear gain here. The next function takes the square root of the progress first.
static __forceinline long sound_gain_interpolate_linear(real progress)
{
	real fraction = progress;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > progress)
		fraction = 0.0f;
	else if (progress > 1.0f)
		fraction = 1.0f;
	lower_decibels = k_sound_silence_bits;
	upper_decibels = 0;
	lower = sound_decibels_to_gain(*(real *)&lower_decibels);
	upper = sound_decibels_to_gain(*(real *)&upper_decibels);
	return sound_gain_to_decibels((upper - lower) * fraction + lower);
}

/* Returns the gain in decibels as real bits for a fade from silence at zero to full gain at one.
   The square root of the progress makes the gain change faster at the quieter end. */
static __forceinline long sound_gain_interpolate_power(real progress)
{
	real fraction = progress;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > progress)
		fraction = 0.0f;
	else if (progress > 1.0f)
		fraction = 1.0f;
	lower_decibels = k_sound_silence_bits;
	upper_decibels = 0;
	lower = sound_decibels_to_gain(*(real *)&lower_decibels);
	upper = sound_decibels_to_gain(*(real *)&upper_decibels);
	if (upper > lower)
		fraction = (real)sqrt(fraction);
	else
		fraction = 1.0f - (real)sqrt(1.0f - fraction);
	return sound_gain_to_decibels((upper - lower) * fraction + lower);
}

// Returns the fade gain in decibels as real bits at the given elapsed time.
// curve must be linear or square root (e_sound_fade_curve). duration must not be zero and has the units of elapsed.
// A positive duration fades in from silence. A negative duration fades out from full volume.
// @retail 0x12a6d0
long sound_curve_get_gain(short curve, real elapsed, real duration)
{
	real progress = (real)fabs(elapsed / duration);
	long result;

	progress = PIN(progress, 0.0f, 1.0f);
	if (0.0f > duration)
		progress = 1.0f - progress;
	switch (curve)
	{
	case _sound_fade_linear:
		result = sound_gain_interpolate_linear(progress);
		break;
	case _sound_fade_square_root:
		result = sound_gain_interpolate_power(progress);
		break;
	}
	return result;
}

/* limits a gain in decibels (real bits) to the range from -64 to 0 */
static inline long decibels_pin(long decibels)
{
	long result;

	if (*(real *)&decibels < k_sound_silence_db)
		result = k_sound_silence_bits;
	else if (*(real *)&decibels > 0.0f)
		result = 0;
	else
		result = decibels;
	return result;
}

/* the ends of a fade in decibels: full, and silence */
long g_sound_playback_full_gain_db = 0;
long g_sound_playback_silence_db = k_sound_silence_bits;

/* Returns the fade gain in decibels as real bits, or 0 dB without a fade.
   On first use, NONE becomes the current time and the other offset is added to that time plus one millisecond.
   A later end fades to full gain. A later start fades from the saved gain to silence. */
// @retail 0x12a810
long sound_playback_get_fade_gain(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	long result = 0;

	if (TEST_FIELD_BIT(sound->playback_flags.fading))
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		long start;
		long end;
		long latest;
		real progress;

		// Convert relative times on the first update so the fade starts now.
		if (sound->fade_start_time == NONE || sound->fade_end_time == NONE)
		{
			sound->fade_start_time += sound_system->clock_milliseconds + 1;
			sound->fade_end_time += sound_system->clock_milliseconds + 1;
		}
		start = sound->fade_start_time;
		end = sound->fade_end_time;

		// Measure from the later endpoint before converting the clock to floats.
		latest = start > end ? start : end;
		progress = real_inverse_lerp_clamped((real)(start - latest), (real)(end - latest),
			(real)(sound_system->clock_milliseconds - latest), start < end);
		{
			// For a fade out the fraction runs backwards from the saved gain to silence.
			long lower = *(start < end ? &sound->fade_gain : &g_sound_playback_silence_db);
			long upper = *(start >= end ? &sound->fade_gain : &g_sound_playback_full_gain_db);

			switch (sound->fade_curve)
			{
			case _sound_fade_linear:
			{
				real lower_gain = sound_decibels_to_gain(*(real *)&lower);
				real upper_gain = sound_decibels_to_gain(*(real *)&upper);

				result = sound_gain_to_decibels((upper_gain - lower_gain) * progress + lower_gain);
				break;
			}
			case _sound_fade_square_root:
			{
				real lower_gain = sound_decibels_to_gain(*(real *)&lower);
				real upper_gain = sound_decibels_to_gain(*(real *)&upper);
				real fraction;

				if (upper_gain > lower_gain)
					fraction = (real)sqrt(progress);
				else
					fraction = 1.0f - (real)sqrt(1.0f - progress);
				result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
				break;
			}
			}
		}
		result = decibels_pin(result);
	}
	return result;
}

// Detaches any effect and fades out a one-shot from its current fade gain over 301 ms.
// @retail 0x126360
void sound_playback_fade_out(long sound_index)
{
	if (datum_get_inlined(g_sound_sources, sound_index))
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);

		if (sound->state == _sound_plays_once)
		{
			if (sound->source && sound->source->detach)
				sound->source->detach(sound->object_index, sound_index);
			sound = SOUND_PLAYBACK_GET(sound_index);
			sound->fade_gain = sound_playback_get_fade_gain(sound_index);
			sound->fade_curve = _sound_fade_linear;
			sound->fade_start_time = k_sound_fade_out_milliseconds;
			sound->fade_end_time = NONE;
			word_flag_set(&sound->flags, _sound_playback_fading_bit, true);
		}
	}
}

/* Fades one sound in and another out along the given curve (e_sound_fade_curve). Either can be NONE.
   Existing fades continue from their current gain. Each fade starts on its first update and lasts duration seconds,
   cut to whole milliseconds, plus one millisecond, since the endpoint NONE counts as -1. */
// @retail 0x126df0
void sound_playbacks_crossfade(short curve, long fade_in_index, long fade_out_index, real duration)
{
	if (fade_in_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_in_index);

		if (TEST_FIELD_BIT(sound->playback_flags.fading))
			sound->fade_gain = sound_playback_get_fade_gain(fade_in_index);
		else
			sound->fade_gain = k_sound_silence_bits;
		sound->fade_curve = curve;
		sound->fade_start_time = NONE;
		sound->fade_end_time = (long)(duration * k_sound_milliseconds_per_second);
		word_flag_set(&sound->flags, _sound_playback_fading_bit, true);
	}
	if (fade_out_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_out_index);

		sound->fade_gain = sound_playback_get_fade_gain(fade_out_index);
		sound->fade_curve = curve;
		sound->fade_start_time = (long)(duration * k_sound_milliseconds_per_second);
		sound->fade_end_time = NONE;
		word_flag_set(&sound->flags, _sound_playback_fading_bit, true);
	}
}

/* Chooses a voice to take over, or NONE. An older sound replaces the current choice once it reaches
   the class's preemption time. A sound at an earlier rate limit stage than the incoming sound always
   replaces the current choice, regardless of age. */
// @retail 0x128a60
short sound_playback_choose_preempted_voice(long sound_index, short voice_count, short const *voice_indices)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	long best_age = 0;
	short best = NONE;

	for (short i = 0; i < voice_count; i++)
	{
		short voice_index = voice_indices[i];
		s_sound_playback *voice_sound = SOUND_PLAYBACK_GET(g_sound_voices[voice_index].sound_index);
		long age = SOUND_SYSTEM->clock_milliseconds - voice_sound->start_time;

		if (age >= sound_class_definition_get(definition->sound_class_index)->preemption_time && age > best_age ||
			sound->rate_limit_stage_index > voice_sound->rate_limit_stage_index)
		{
			best = voice_index;
			best_age = age;
		}
	}
	return best;
}

/* Counts other voices of the same definition and channel type and, among them, those from the same source. Two sounds
   share a source if both have an object and the same callbacks, and the objects are equal or same_source accepts them.
   The sound class supplies both limits. Only definition.started_this_tick records whether a
   voice from the same source started at the current sound clock time. source.started_this_tick stays untouched. */
// @retail 0x128500
void sound_playback_count_matching_voices(long sound_index, s_sound_voice_counts *counts)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);

	counts->definition.started_this_tick = false;
	counts->definition.count = 0;
	counts->source.count = 0;
	counts->definition.limit = sound_class_definition_get(definition->sound_class_index)->definition_voice_limit;
	counts->source.limit = sound_class_definition_get(definition->sound_class_index)->source_voice_limit;
	for (short i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
	{
		s_sound_voice *voice = &g_sound_voices[i];

		if (voice->sound_index != NONE && voice->sound_index != sound_index)
		{
			s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

			if (definition->type == voice->channel_type && sound->definition_index == other->definition_index)
			{
				counts->definition.voice_indices[counts->definition.count++] = i;
				if (sound->object_index != NONE && other->object_index != NONE && sound->source == other->source &&
					(sound->object_index == other->object_index ||
					sound->source->same_source && sound->source->same_source(sound->object_index,
						(s_sound_marker_holder_view const *)&sound->marker, other->object_index,
						(s_sound_marker_holder_view const *)&other->marker)))
				{
					counts->source.voice_indices[counts->source.count++] = i;
					if (SOUND_SYSTEM->clock_milliseconds == other->start_time)
						counts->definition.started_this_tick = true;
				}
			}
		}
	}
}

/* Keeps an assigned voice or tries to acquire one. Classes that share an object's voice can replace
   another sharing sound on that object. If that sound has another channel type, it stops here once the new sound
   has found a voice elsewhere.
   Returns NONE on failure. On takeover, *reason tells the caller why to stop the previous sound. */
// @retail 0x128700
short sound_voice_acquire(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition;

	*reason = _sound_stop_none;
	if (sound->voice_index != NONE)
		return sound->voice_index;
	definition = sound_definition_get(sound->definition_index);

	// For a sharing class, look for a voice on this object before checking the pool.
	if (TEST_FIELD_BIT(sound_class_by_index(definition->sound_class_index)->shares_object_voice) && sound->object_index != NONE)
	{
		long taken_sound_index = NONE;
		short taken_voice_index = NONE;
		short voice_index = NONE;
		short playback_voice_count = SOUND_SYSTEM->playback_voice_count;

		for (short i = 0; i < playback_voice_count; i++)
		{
			s_sound_voice *voice = &g_sound_voices[i];
			long other_index = voice->sound_index;

			if (other_index != NONE)
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(other_index);

				if (other->object_index == sound->object_index &&
					TEST_FIELD_BIT(sound_class_by_index(sound_definition_get(other->definition_index)->sound_class_index)->shares_object_voice))
				{
					if (definition->type == voice->channel_type)
					{
						sound->location.spatialization = other->location.spatialization;
						*reason = _sound_stop_replaced_on_object;
						voice_index = i;
						break;
					}
					// A different channel type needs a replacement before we stop this voice.
					taken_voice_index = i;
					taken_sound_index = other_index;
				}
			}
		}

		// The old sound keeps playing if there is no suitable voice.
		if (voice_index == NONE)
			voice_index = sound_voice_find(sound_index, reason);
		if (voice_index != NONE && taken_sound_index != NONE)
		{
			sound_playback_stop(taken_sound_index, _sound_stop_replaced_on_object);
			sound_voice_free(taken_voice_index);
		}
		return voice_index;
	}
	else
	{
		s_sound_voice_counts counts;

		sound_playback_count_matching_voices(sound_index, &counts);
		/* Reject a duplicate start from the same source this tick. At a voice limit, try to
		   replace a sound from the same source or definition. */
		if (counts.definition.started_this_tick)
		{
			*reason = _sound_stop_source_voice_limit;
			return NONE;
		}
		if (counts.source.count >= counts.source.limit)
		{
			*reason = _sound_stop_source_voice_limit;
			return sound_playback_choose_preempted_voice(sound_index, counts.source.count, counts.source.voice_indices);
		}
		if (counts.definition.count >= counts.definition.limit)
		{
			*reason = _sound_stop_definition_voice_limit;
			return sound_playback_choose_preempted_voice(sound_index, counts.definition.count, counts.definition.voice_indices);
		}
		return sound_voice_find(sound_index, reason);
	}
}

/* Advances the sound clock and ambience timers. A campaign checkpoint revert fades the master
   gain out after a delay. It fades back in when the revert ends and no main loop request is
   pending. Outside a running campaign game the master gain is full. */
// @retail 0x1269f0
void sound_system_update_time(void)
{
	dword now = GetTickCount();
	long elapsed = now - SOUND_SYSTEM->last_update_ticks;

	SOUND_SYSTEM->last_update_ticks = now;
	// Keep the division and multiplication separate so each clock rounds as before.
	SOUND_SYSTEM->elapsed_time = (real)elapsed / k_sound_milliseconds_per_second;
	real seconds = (real)elapsed * k_sound_seconds_per_millisecond;
	SOUND_SYSTEM->clock_milliseconds += elapsed;
	SOUND_SYSTEM->ambience_time += seconds;
	SOUND_SYSTEM->previous_ambience_time += seconds;

	// A checkpoint revert can mute all channels through the master gain.
	if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_campaign_level)
	{
		if (g_current_game->is_reverting)
		{
			if (SOUND_SYSTEM->master_fade_delay == NONE)
				SOUND_SYSTEM->master_fade_delay = (long)(SOUND_SYSTEM->master_fade_times.delay * k_sound_milliseconds_per_second);
			if (SOUND_SYSTEM->master_fade_delay > 0)
			{
				SOUND_SYSTEM->master_fade_delay = SOUND_SYSTEM->master_fade_delay - elapsed > 0 ?
					SOUND_SYSTEM->master_fade_delay - elapsed : 0;
			}
			if (SOUND_SYSTEM->master_fade_delay == 0)
			{
				real step = SOUND_SYSTEM->elapsed_time /
					(k_minimum_sound_fade_seconds > SOUND_SYSTEM->master_fade_times.fade_out ? k_minimum_sound_fade_seconds :
					SOUND_SYSTEM->master_fade_times.fade_out);

				sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 0.0f - SOUND_SYSTEM->master_fade, step);
			}
		}
		else if (!main_has_pending_request())
		{
			real step = SOUND_SYSTEM->elapsed_time / (k_minimum_sound_fade_seconds > SOUND_SYSTEM->master_fade_times.fade_in ?
				k_minimum_sound_fade_seconds : SOUND_SYSTEM->master_fade_times.fade_in);

			sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 1.0f - SOUND_SYSTEM->master_fade, step);
			SOUND_SYSTEM->master_fade_delay = NONE;
		}
	}
	else
	{
		SOUND_SYSTEM->master_fade = 1.0f;
	}
}

/* Finds the leaf and cluster of world sounds, active listeners, driver voices and world loops again in the level's
   spatial partition (the structure BSP). The game calls it on entry to a structure BSP.
   Does nothing without an available sound system. */
// @retail 0x125920
void sound_update_locations(void)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	if (sound_system->initialized && sound_system->hardware_available && sound_system->enabled)
	{
		s_record_pool *sounds = g_sound_sources;
		long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));

		while (sound_index != NONE)
		{
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & k_record_pool_index_mask);

			if (sound->location.spatialization == _sound_spatialization_in_world)
			{
				s_location location;

				location_find_for_position(&location, &sound->location.spatial.position);
				sound->location.spatial.location = location;
				sound_system = SOUND_SYSTEM;
			}
			sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ?
				0 : (sound_index & k_record_pool_index_mask) + 1));
		}
		for (long i = 0; i < k_sound_listener_count; i++)
		{
			s_sound_listener *listener = &sound_system->listeners[i];

			if (listener->active)
			{
				listener->leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &listener->position);
				listener->cluster_index = listener->leaf_index != NONE ?
					g_loaded_level_section->leaves[listener->leaf_index].cluster_index : NONE;
			}
		}
		sound_voices_update_locations();
		looping_sound_update_locations();
	}
}

/* Moves an angle toward the target by at most maximum. */
static inline void approach_angle(real *angle, real target, real maximum)
{
	real delta = target - *angle;

	sound_apply_limited_delta(angle, delta, maximum);
}

/* Fades between the reverbs around the listeners. Each of k_sound_environment_count requests other than NONE
   claims a matching free slot or a silent one if available. Unclaimed slots fade out.
   Silent slots take the new azimuths at once. Others turn by at most half a turn per transition time in seconds. */
// @retail 0x126660
void sound_environments_update(s_sound_environment const *requests)
{
	dword claimed_slots[(k_sound_environment_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits];
	long i;

	claimed_slots[0] = 0;
	for (long request_index = 0; request_index < k_sound_environment_count; request_index++)
	{
		s_sound_environment const *request = &requests[request_index];

		if (request->index != NONE)
		{
			long slot = NONE;

			// Prefer the current environment over an empty slot.
			for (i = 0; i < k_sound_environment_count; i++)
			{
				if (!(claimed_slots[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
				{
					if (SOUND_SYSTEM->environments[i].index == request->index)
					{
						slot = i;
						break;
					}
					if (k_environment_silent_fade >= SOUND_SYSTEM->environments[i].fade)
						slot = i;
				}
			}
			if (slot != NONE)
			{
				real step = SOUND_SYSTEM->elapsed_time /
					(request->transition_time > k_minimum_sound_fade_seconds ? request->transition_time :
						k_minimum_sound_fade_seconds);
				s_sound_environment *environment = &SOUND_SYSTEM->environments[slot];

				// A silent slot can change direction immediately without a limit.
				if (k_environment_silent_fade >= environment->fade)
				{
					environment->angles.lower_azimuth = request->angles.lower_azimuth;
					environment->angles.upper_azimuth = request->angles.upper_azimuth;
				}
				else
				{
					real maximum = step * k_pi;

					approach_angle(&environment->angles.lower_azimuth, request->angles.lower_azimuth, maximum);
					approach_angle(&environment->angles.upper_azimuth, request->angles.upper_azimuth, maximum);
				}

				// Even silent slots change offset, scale and fade by at most one unit per transition time.
				sound_apply_limited_delta(&environment->angles.offset,
					request->angles.offset - environment->angles.offset, step);
				sound_apply_limited_delta(&environment->angles.scale,
					request->angles.scale - environment->angles.scale, step);
				sound_apply_limited_delta(&environment->fade, 1.0f - environment->fade, step);
				environment->transition_time = request->transition_time;
				environment->index = request->index;
				claimed_slots[slot >> k_bit_vector_dword_shift] |= 1 << (slot & k_bit_vector_dword_mask);
			}
		}
	}

	// Let unclaimed slots fade at their previous rate.
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	i = 0;
	do
	{
		if (!(claimed_slots[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
		{
			s_sound_environment *environment = &sound_system->environments[i];
			real transition_time = environment->transition_time > k_minimum_sound_fade_seconds ?
				environment->transition_time : k_minimum_sound_fade_seconds;
			real step = sound_system->elapsed_time / transition_time;

			sound_apply_limited_delta(&environment->fade, 0.0f - environment->fade, step);
		}
	} while (++i < k_sound_environment_count);
}

/* Tests a flag by its bit number. Written this way to match the original's code. */
#define SOUND_FLAG(flags, bit) ((bool)(((dword)(flags) >> (bit)) & 1))

/* The listener test reads source->spatialization as an unsigned four-bit value through this view.
   The same field in s_sound_source_location uses signed char. */
struct s_sound_location_type_view
{
	byte flags_and_distance_mode[3];
	byte spatialization : 4;
	byte requested_spatialization : 4;
};

// Returns the first local slot that has a player, or NONE.
// Keep this search inlined here. The general iterator changes the generated code.
static __forceinline long sound_local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < k_sound_listener_count; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Returns the local player who hears the sound, or NONE. World sounds test only the nearest active listener.
   Forced audibility or added nonspatial output skips the range test. If no reachable listener remains,
   it falls back to the first local player and keeps the search distance. A failed range test gives FLT_MAX.
   Other spatialization modes use the first player at zero distance. */
// @retail 0x127d00
long __stdcall sound_source_find_listener(s_sound_source_location const *source, real maximum_distance, real *distance)
{
	long listener_index = NONE;
	real listener_distance;

	// The unsigned view tests all four bits of source->spatialization without sign extension.
	if (((s_sound_location_type_view const *)source)->spatialization != _sound_spatialization_in_world)
	{
		listener_index = sound_local_player_first_index();
		listener_distance = 0.0f;
	}
	else
	{
		real nearest_distance_squared = FLT_MAX;

		for (long i = 0; i < k_sound_listener_count; i++)
		{
			if (SOUND_SYSTEM->listeners[i].active)
			{
				real distance_squared = sound_source_get_listener_distance(i, (s_sound_location_source const *)source);

				if (nearest_distance_squared > distance_squared)
				{
					listener_index = i;
					nearest_distance_squared = distance_squared;
				}
			}
		}

		// Test reachability only after choosing the nearest listener.
		listener_distance = (real)sqrt(nearest_distance_squared);
		if (sound_listener_is_unreachable(listener_index, (s_sound_transmission_view const *)source, listener_distance /
			maximum_distance))
			listener_index = NONE;
		if (!SOUND_FLAG(source->flags, _sound_location_forces_audibility_bit) &&
			!SOUND_FLAG(source->flags, _sound_location_adds_nonspatial_output_bit))
		{
			if (nearest_distance_squared > maximum_distance * maximum_distance)
			{
				listener_index = NONE;
				listener_distance = FLT_MAX;
			}
		}
		else if (listener_index == NONE)
		{
			listener_index = sound_local_player_first_index();
		}
	}
	if (distance)
		*distance = listener_distance;
	return listener_index;
}

/* the milliseconds that sound takes for one world unit */
extern real const g_sound_milliseconds_per_unit;
real g_sound_delay_per_unit = g_sound_milliseconds_per_unit;

/* Selects a listener and returns true if the sound can be heard. The system must be available, the format
   playable and the first pitch range nonempty. The sound must pass its random skip, find a listener and have
   an estimated loudness above -64 dB. Forced audibility or added nonspatial output skips the range and loudness
   tests but still needs a listener. Optional reason receives an e_sound_start_failure even on success. */
// @retail 0x126c30
bool sound_can_be_heard(s_sound_play_state *state, long tag_index, long *listener_index, long *reason)
{
	s_sound_source_location *location = &state->location;
	bool result = false;
	long failure = _sound_start_failure_unavailable;

	if (sound_system_available())
	{
		s_sound_definition *definition = sound_definition_get(tag_index);

		if ((definition->format == _sound_format_packed && definition->type != _sound_channel_type_wma) ||
			(definition->type == _sound_channel_type_wma && SOUND_WMA_CODEC->decoded_samples))
		{
			// Roll for a random skip before checking the pitch ranges.
			failure = _sound_start_failure_skipped;
			real skip_roll = random_next_real(&g_random_seeds->local_seed, __FILE__, __LINE__);
			// The skip fraction at scale zero is skip_fractions[0] and at scale one skip_fractions[1], which is
			// skip_fraction_upper. The pointer into the middle of the record matches the original's code.
			real const *skip_fractions =
				&g_sound_globals_definition->playback_parameters[definition->playback_index].skip_fraction_lower;
			real lower = skip_fractions[0];
			real base_skip_chance = lower + (skip_fractions[1] - lower) * location->scale;

			if (skip_roll > base_skip_chance * sound_playback_bounds_by_index(definition->playback_bounds_index)->skip_fraction_scale)
			{
				failure = _sound_start_failure_inaudible;
				if ((byte)sound_definition_can_play(tag_index))
				{
					real distance = sound_get_maximum_distance((s_sound_location_overrides const *)location, tag_index);

					// The search replaces the range limit with its distance, even on fallback.
					*listener_index = sound_source_find_listener(location, distance, &distance);
					if (*listener_index != NONE)
					{
						// Estimate loudness at that distance before drawing the random gain.
						real distance_gain = sound_get_distance_gain(tag_index,
							(s_sound_location_overrides const *)location, distance);
						long gain = sound_definition_get_gain(definition, location->gain, location->scale);
						long distance_decibels = sound_gain_to_decibels(distance_gain);
						s_decibels attenuated_gain(*(real *)&distance_decibels + *(real *)&gain);
						s_decibels gain_base(*(real *)&sound_playback_bounds_by_index(definition->playback_bounds_index)->gain_base);
						s_decibels loudness = gain_base + attenuated_gain;
						bool forced = SOUND_FLAG(location->flags, _sound_location_adds_nonspatial_output_bit) ||
							SOUND_FLAG(location->flags, _sound_location_forces_audibility_bit);

						if (forced || loudness > s_decibels(k_sound_silence_db))
						{
							failure = _sound_start_failure_none;
							result = true;
						}
					}
				}
			}
		}
	}
	if (reason)
		*reason = failure;
	return result;
}

enum
{
	k_longest_ignored_sound_delay = 100	/* milliseconds */
};

// Creates a playing sound, selects its first chunk and schedules its arrival at the listener.
// Returns its index or NONE for silence or a full pool. Effect routing can change the request even on failure.
// The delay uses the square root of sound_source_get_listener_distance, even for a listener-relative length or FLT_MAX.
// @retail 0x126000
long sound_playback_new(long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage)
{
	// Test the combined gain before allocating a record.
	s_sound_definition *definition = sound_definition_get(tag_index);
	real const *base_gain = (state->flags & _sound_play_state_has_gain_flag) ?
		&state->gain : (real const *)&g_sound_playback_full_gain_db;
	long gain = sound_definition_random_gain(definition);
	*(real *)&gain = *base_gain + *(real *)&gain;
	long definition_gain = sound_definition_get_gain(definition, state->location.gain, state->location.scale);
	long decibels = decibels_add(gain, definition_gain);
	long sound_index = NONE;

	if (*(real *)&decibels > k_sound_silence_db)
	{
		sound_effect_set_request_routing(tag_index, state);
		sound_index = record_pool_allocate(g_sound_sources);
		if (sound_index != NONE)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
			long delay = (long)(sqrt(sound_source_get_listener_distance(listener_index,
				(s_sound_location_source const *)&state->location)) * g_sound_delay_per_unit);
			long chunk_index;

			// Save the starting pitch and gain for later updates as the source moves.
			sound->state = _sound_plays_once;
			sound->voice_index = NONE;
			sound->sound_flags = state->sound_flags;
			sound->listener_index = (char)listener_index;
			sound->pitch = sound_definition_random_pitch(definition, &g_random_seeds->local_seed);
			*(long *)&sound->gain = gain;
			sound->seed = g_random_seeds->local_seed;

			// Combine the requested location with the class and definition overrides.
			sound->flags = (state->flags & _sound_play_state_has_flags_flag) ? state->playback_flags : 0;
			sound->object_index = (state->flags & _sound_play_state_has_object_flag) ? state->object_index : NONE;
			sound->location = state->location;
			// Both overrides set bits in the low byte of the location flags.
			if (definition->flags & _sound_definition_ambient_flag)
				sound->location.is_ambient = true;
			if (TEST_FIELD_BIT(sound_class_by_index(definition->sound_class_index)->ignores_obstruction))
				sound->location.ignores_obstruction = true;
			sound->requested_buffer_index = (char)((state->flags & _sound_play_state_has_requested_buffer_flag) ?
				state->requested_buffer_index : NONE);
			sound->mixbin = (state->flags & _sound_play_state_has_mixbin_flag) ? state->mixbin : NONE;
			sound->platform_playback = (state->flags & _sound_play_state_has_platform_playback_flag) ?
				state->platform_playback : NONE;

			// The group waits for each sound to queue its first chunk or stop.
			if (state->flags & _sound_play_state_has_controller_flag)
			{
				sound->one_shot_controller_index =
					looping_sound_controller_find_and_reference(state->controller_owner_key);
				if (sound->one_shot_controller_index != NONE)
					looping_sound_controller_from_index(sound->one_shot_controller_index)->add_unstarted_sounds(1);
			}
			else
			{
				sound->one_shot_controller_index = NONE;
			}
			sound->one_shot_synch_count = NONE;
			if (state->flags & _sound_play_state_has_source_flag)
			{
				sound->source = state->source;
				memcpy(sound->source_data, state->source_data, (word)state->source_data_size > sizeof(sound->source_data) ?
					sizeof(sound->source_data) : state->source_data_size);
			}
			else
			{
				sound->source = NULL;
			}

			// Unless supplied, choose the range by rate limit stage or pitch and the permutation by history.
			chunk_index = 0;
			if (state->flags & _sound_play_state_has_permutation_flag)
			{
				sound_playback_set_chunk(sound_index, tag_index, state->pitch_range_index, state->permutation_index,
					(short)chunk_index);
			}
			else
			{
				short pitch_range_index;

				if (rate_limit_stage != NONE)
				{
					pitch_range_index = sound_definition_rate_limit_pitch_range(rate_limit_stage, definition);
				}
				else
				{
					s_short_bounds const *pitch_bounds =
						&g_sound_globals_definition->playback_parameters[definition->playback_index].pitch;
					real lower = (real)pitch_bounds->lower;

					pitch_range_index = sound_definition_choose_pitch_range(definition,
						NONE, ((real)pitch_bounds->upper - lower) * state->location.scale + sound->pitch + lower);
				}
				short permutation = sound_pitch_range_next_permutation(pitch_range_index, definition);
				sound_playback_set_chunk(sound_index, tag_index, (short)pitch_range_index, permutation, (short)chunk_index);
			}
			sound->rate_limit_stage_index = (char)rate_limit_stage;
			// The initial chunk index doubles as zero for both fade times.
			sound->fade_end_time = chunk_index;
			sound->fade_start_time = chunk_index;

			// Ignore short travel times and skip the delay for forced audibility or added nonspatial output.
			if (delay > k_longest_ignored_sound_delay && !SOUND_FLAG(sound->location.flags,
				_sound_location_forces_audibility_bit) &&
				!SOUND_FLAG(sound->location.flags, _sound_location_adds_nonspatial_output_bit))
			{
				s_sound_playback_flags *flags = &sound->playback_flags;
				sound->start_time = SOUND_SYSTEM->clock_milliseconds + delay;
				flags->has_distance_delay = true;
			}
			else
			{
				sound->start_time = SOUND_SYSTEM->clock_milliseconds;
			}

			// Ask for the samples now, even if the listener will hear them later.
			sound_playback_request_chunk((s_looping_track_sound *)sound);
		}
	}
	return sound_index;
}

// Tries to start a sound if it can be heard and passes its rate limit. Returns the new sound index or NONE.
// May change the effect routing in the request.
// An unavailable system leaves the optional reason, an e_sound_start_failure, untouched.
// @retail 0x125f70
long sound_playback_start(long definition_index, s_sound_play_state *request, long *reason)
{
	long result = NONE;
	long listener_index;

	if (sound_system_available() && sound_can_be_heard(request, definition_index, &listener_index, reason))
	{
		long rate_limit_stage;

		if (sound_definition_rate_limited(definition_index, &rate_limit_stage))
		{
			result = NONE;
			if (reason)
				*reason = _sound_start_failure_rate_limited;
		}
		else
		{
			result = sound_playback_new(definition_index, listener_index, request, rate_limit_stage);
			if (reason && result == NONE)
				*reason = _sound_start_failure_not_created;
		}
	}
	return result;
}

/* Resets the sound system for a new map and enables it: the sound globals tag, the master fade, the clock,
   the ambiences, the environments, the listeners and the effects. The WMA codec gets a larger output in the
   main menu. */
// @retail 0x125690
void sound_system_reset_for_map(void)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_globals_sound_view *sound_globals = (s_globals_sound_view *)(globals->sound_globals_present ? globals->sound_globals_head : NULL);
	long i;

	g_sound_globals_definition = (s_sound_globals *)g_tag_instances[sound_globals->sound_globals_index & k_tag_index_mask].bytes;
	SOUND_SYSTEM->master_fade = 1.0f;
	SOUND_SYSTEM->enabled = true;
	SOUND_SYSTEM->last_update_ticks = GetTickCount();
	SOUND_SYSTEM->clock_milliseconds = 0;
	SOUND_SYSTEM->ambience_index = NONE;
	SOUND_SYSTEM->previous_ambience_index = NONE;
	s_sound_environment *environments = SOUND_SYSTEM->environments;
	environments[0].fade = 0.0f;
	environments[0].index = NONE;
	environments[0].angles.lower_azimuth = 0.0f;
	environments[0].angles.upper_azimuth = 2.0f * k_pi;
	environments[1].fade = 0.0f;
	environments[1].index = NONE;
	environments[1].angles.lower_azimuth = 0.0f;
	environments[1].angles.upper_azimuth = 0.0f;
	for (i = 0; i < k_sound_listener_count; i++)
		SOUND_SYSTEM->listeners[i].active = false;
	sound_mix_apply();
	sound_effects_restore_defaults();
	SOUND_DRIVER_GLOBALS->impulse_ids[0] = NONE;
	SOUND_DRIVER_GLOBALS->impulse_ids[1] = NONE;
	SOUND_WMA_CODEC->output_capacity = g_current_game->game_mode == _game_mode_main_menu ?
		k_wma_main_menu_output_capacity : k_wma_output_capacity;
}

// Normalizes a vector and returns its former length. A vector shorter than k_minimum_direction_length stays as it is.
// Unlike normalize_inline, this sums the squares in axis order and returns the length even for tiny vectors.
static inline real sound_vector_normalize(vector3f *vector)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);

	real i = vector->i;
	real j = vector->j;
	real k = vector->k;

	if (!(k_minimum_direction_length > fabs(length)))
	{
		real inverse = 1.0f / length;

		vector->i = inverse * i;
		vector->j = j * inverse;
		vector->k = k * inverse;
	}
	return length;
}

/* Returns the pitch change caused by motion along the line between the listener and the sound.
   This Doppler shift is in cents, with 1200 cents per octave. Sound travels 111.5 world units per
   second. The frequency ratio stays between 1/8 and 4. */
// @retail 0x12a9d0
real sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position)
{
	s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
	vector3f direction;
	vector3f velocity;
	vector3f listener_velocity;
	real listener_speed;
	real doppler_denominator;
	real ratio;

	vector3d_from_points3d(&listener->position, &position->position, &direction);
	sound_vector_normalize(&direction);

	// Convert the listener velocity back to world space before comparing radial speeds.
	transform4x3f const *matrix = &listener->matrix;
	velocity.i = listener->velocity.i;
	velocity.j = listener->velocity.j;
	velocity.k = listener->velocity.k;
	if (matrix->scale != 1.0f)
	{
		velocity.i = matrix->scale * velocity.i;
		velocity.j = matrix->scale * velocity.j;
		velocity.k = matrix->scale * velocity.k;
	}
	matrix3x3_rotate_vector(&matrix->rotation, &velocity, &listener_velocity);

	// Clamp the frequency ratio before converting it to cents.
	listener_speed = 0.0f - dot3f(&listener_velocity, &direction);
	doppler_denominator = dot3f(&position->velocity, &direction) + k_sound_speed;
	ratio = (k_sound_speed - listener_speed) / (doppler_denominator > k_minimum_doppler_denominator ?
		doppler_denominator : k_minimum_doppler_denominator);
	return (real)log(PIN(ratio, k_minimum_doppler_ratio, k_maximum_doppler_ratio)) * k_cents_per_natural_log_unit;
}

#pragma inline_depth(0)
// Pauses or resumes streams whose sound class allows a pause (e_sound_pause_request).
// Both impulse buffers, which repeat sound effect curves, pause and resume with them.
// Forget clears the pause after a load without restarting playback. An unchanged pause flag does nothing.
// @retail 0x125a90
void sound_system_pause_or_resume(long request)
{
	bool paused = request == _sound_pause_request_pause;

	if (paused != SOUND_SYSTEM->is_paused)
	{
		SOUND_SYSTEM->blocks_waiting_update = true;
		SOUND_SYSTEM->is_paused = paused;
		switch (request)
		{
		case _sound_pause_request_pause:
			for (long i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
				sound_voice_reset_stream((short)i);
			sound_driver_pause_impulses();
			break;
		case _sound_pause_request_resume:
			for (long i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
				sound_voice_restart_stream((short)i);
			looping_sound_controllers_synchronize(true);
			sound_driver_resume_impulses();
			SOUND_SYSTEM->last_update_ticks = GetTickCount();
			break;
		}
		SOUND_SYSTEM->blocks_waiting_update = false;
	}
}
#pragma inline_depth(255)

/* Deletes sound effects and stops one-shots, including overlapping loop intros and endings.
   Does nothing before the sound system is initialized. */
// @retail 0x126400
void sound_playbacks_stop_one_shots(void)
{
	if (SOUND_SYSTEM->initialized)
	{
		sound_effects_delete_all();
		s_record_pool *sounds = g_sound_sources;
		long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));

		while (sound_index != NONE)
		{
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & k_record_pool_index_mask);

			if (sound->state == _sound_plays_once)
			{
				sound_playback_stop(sound_index, _sound_stop_group_dropped);
				sounds = g_sound_sources;
			}
			sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ?
				0 : (sound_index & k_record_pool_index_mask) + 1));
		}
	}
}

enum { k_shared_driver_voice_size = 0x6c };	/* bytes in an s_shared_driver_voice (sound_voice_sharing.cpp) */

/* The start of an s_shared_driver_voice, an entry in g_sound_voice_pool. Only the buffer index is read here. */
struct s_driver_voice_index_view
{
	short salt;
	short buffer_index;
	byte unknown04[k_shared_driver_voice_size - 0x4];
};
CHECK_SIZE(s_driver_voice_index_view, k_shared_driver_voice_size);

// Finds the first idle channel of the requested type that no voice holds, or returns NONE.
// The separate declaration forces the original compiler to inline this helper.
static __forceinline short sound_voice_find_available_channel(long type);

/* Returns the first idle channel of this type that no voice holds, or NONE. */
static inline short sound_voice_find_available_channel(long type)
{
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_sound_system_globals;
	short result = NONE;

	for (long i = system->first_channel[type]; i <= system->last_channel[type]; i++)
	{
		if (bit_vector_test(system->free_bits, i) && !bit_vector_test(system->streaming_bits, i))
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

// Assigns a channel and returns true if the voice gets the channel and any required buffer.
// The separate declaration forces the original compiler to inline this helper.
static __forceinline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound);

/* Returns true if the voice gets an idle channel and any required buffer.
   An explicit buffer request takes precedence and requires an idle buffer. Otherwise a positional sound
   gets a driver voice whose buffer it may share. Returns false if either required resource is unavailable. */
static inline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound)
{
	short channel = sound_voice_find_available_channel((char)voice->channel_type);

	if (channel == NONE)
		return false;
	short buffer_index = NONE;
	long driver_voice_index = NONE;
	char requested_buffer = (char)sound->requested_buffer_index;

	if (requested_buffer != NONE)
	{
		DWORD status;
		IDirectSoundBuffer_GetStatus(SOUND_DRIVER_GLOBALS->voices[requested_buffer].buffer, &status);
		if ((byte)~status & DSBSTATUS_PLAYING)
			buffer_index = (char)sound->requested_buffer_index;
	}
	else if (sound->sound_flags & _sound_flag_positional)
	{
		driver_voice_index = sound_voice_find_or_create((s_voice_playing_sound const *)sound);
		if (driver_voice_index != NONE)
			buffer_index = ((s_driver_voice_index_view *)g_sound_voice_pool->data)[driver_voice_index & k_record_pool_index_mask].buffer_index;
	}
	if (buffer_index == NONE && ((sound->sound_flags & _sound_flag_positional) || (char)sound->requested_buffer_index != NONE))
		return false;
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_sound_system_globals;
	voice->buffer_index = buffer_index;
	voice->channel_index = channel;
	voice->driver_voice_index = driver_voice_index;
	bit_vector_set(system->streaming_bits, channel, true);
	bit_vector_set(system->free_bits, voice->channel_index, false);
	return true;
}

/* Returns true if the voice has or obtains a channel and any required buffer.
   Otherwise stops its sound, frees the voice and returns false. */
// @retail 0x1295e0
bool __stdcall sound_voice_ensure_channel(short voice_index)
{
	bool result = true;
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);

	if (voice->channel_index == NONE || ((sound->sound_flags & _sound_flag_positional) && voice->buffer_index == NONE))
	{
		result = sound_voice_assign_channel(voice, sound);
		if (!result)
		{
			sound_playback_stop(voice->sound_index, _sound_stop_no_voice);
			sound_voice_free(voice_index);
		}
	}
	return result;
}

// Voice position and attenuation for sound_driver_voice_update. This is a view of s_sound_driver_voice_parameters in
// sound_driver_voices_and_fades.cpp, with flags as a dword and reverb_gain as a real. The #define gives it that
// name, which sound_driver_voice_update expects. A positive rate limits how far obstruction or occlusion can change in
// this update. Forced updates and changes in submersion bypass both limits. Playback adds the portal attenuation to the
// reverb gain, a real in decibels.
#define s_sound_voice_update_view s_sound_driver_voice_parameters
struct s_sound_voice_update_view
{
	dword flags;	/* e_sound_driver_voice_flag */
	point3f position;
	real occlusion;
	real obstruction;
	real reverb_gain;
	real occlusion_rate;
	real obstruction_rate;
};
#undef s_sound_voice_update_view

/* Makes the next update of a voice buffer apply everything at once, without the limits on its changes. */
static __forceinline void sound_driver_voice_force_update(s_sound_driver_voice *voice)
{
	voice->flags &= ~_sound_driver_voice_valid_flag;
}

// Spatial fields are read by byte address to match the original's code. Direct reads change the load order.
#define SOUND_SPATIAL_FIELD(sound, type, member) \
	(*(type *)((byte *)(sound) + offsetof(s_sound_playback, location.spatial.member)))

// Updates a voice's positional buffer in listener space. losses is the result of the voice's obstruction test, or NULL
// without one. Obstruction, portal attenuation and occlusion each range from 0 to 1.
// Portal attenuation lowers reverb gain, though that change alone does not trigger a driver update.
// Unpositioned sounds requesting portal attenuation use door occlusion to lower source scale.
// @retail 0x129790
void sound_voice_update_position(short voice_index, s_sound_transmission_losses const *losses)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	voice->previous_output_flags = voice->output_flags;
	voice->output_flags = 0;
	switch (sound->location.spatialization)
	{
	case _sound_spatialization_in_world:
	case _sound_spatialization_relative_to_listener:
		if (sound->sound_flags & _sound_flag_positional)
		{
			// A shared voice takes the first position supplied for each value of last_update_ticks.
			bool first_update = true;
			if (voice->buffer_index != NONE && (voice->driver_voice_index == NONE ||
				sound_voice_update((s_voice_playing_sound const *)sound, &first_update, voice->driver_voice_index)))
			{
				long listener_index = sound->listener_index;
				s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
				point3f position;

				// The driver receives positions in listener space.
				if (sound->location.spatialization == _sound_spatialization_in_world)
				{
					sound_source_get_position((s_sound_location_source const *)&sound->location, listener_index, &position);
					matrix4x3_unapply_point(&listener->matrix, &position, &position);
				}
				else
					position = sound->location.spatial.position;

				// Apply settings immediately on the first shared placement and every placement of a requested buffer.
				if (first_update)
					sound_driver_voice_force_update(SOUND_DRIVER_GLOBALS->voices + voice->buffer_index);
				s_sound_definition *definition = sound_definition_get(sound->definition_index);
				s_sound_driver_voice_parameters parameters;
				parameters.position = position;

				// The sound class scales all three losses.
				if (losses)
				{
					short class_index = definition->sound_class_index;
					real scale = sound_class_by_index(class_index)->obstruction_attenuation_scale;
					real gain = 1.0f - losses->portal_attenuation * scale;
					parameters.obstruction = PIN(losses->obstruction * scale, 0.0f, 1.0f);
					parameters.occlusion = PIN(losses->occlusion * scale, 0.0f, 1.0f);
					long decibels = sound_gain_to_decibels(gain);
					// This form stands to match the original's code.
					long base_reverb_gain = sound_class_by_index(class_index)->base_reverb_gain_bits;
					parameters.reverb_gain = *(real *)&base_reverb_gain + *(real *)&decibels;
					parameters.obstruction_rate = sound_class_by_index(class_index)->obstruction_rate * SOUND_SYSTEM->elapsed_time;
					parameters.occlusion_rate = sound_class_by_index(class_index)->occlusion_rate * SOUND_SYSTEM->elapsed_time;
				}
				else
				{
					parameters.obstruction = 0.0f;
					parameters.occlusion = 0.0f;
					// Copying base_reverb_gain as bits keeps the integer load and store.
					*(long *)&parameters.reverb_gain = sound_class_by_index(definition->sound_class_index)->base_reverb_gain_bits;
					parameters.obstruction_rate = 0.0f;
					parameters.occlusion_rate = 0.0f;
				}

				// The driver treats a listener in the fog as submerged.
				dword flags;
				if (listener->is_in_fog != 0)
					flags = _sound_driver_voice_submerged_flag;
				else
					flags = 0;
				parameters.flags = flags | _sound_driver_voice_valid_flag;
				sound_driver_voice_update(voice->buffer_index, &parameters);
			}
		}
		break;
	case _sound_spatialization_none:
		// Without a position, the loss through doors lowers the source scale.
		if (SOUND_FLAG(sound->location.flags, _sound_location_attenuates_across_portals_bit))
		{
			if (losses)
			{
				real scale = sound_class_by_index(sound_definition_get(sound->definition_index)->sound_class_index)->obstruction_attenuation_scale;
				sound->location.scale *= 1.0f - PIN(losses->occlusion * scale, 0.0f, 1.0f);
			}
			// Without a test result, a sound in another structure BSP gets zero scale.
			else if (SOUND_SPATIAL_FIELD(sound, short, location.bsp_index) != g_scenario_loaded_structure)
				sound->location.scale = 0.0f;
		}
		break;
	}
}

// Updates the position of each unpaused voice that has a buffer or channel.
// Uses the obstruction result for its buffer or, without a buffer, its channel. NULL means no test.
// @retail 0x129380
void sound_voices_apply_obstruction(s_sound_transmission_losses const *const *buffer_results,
	s_sound_transmission_losses const *const *channel_results)
{
	for (long voice_index = 0; voice_index < SOUND_SYSTEM->playback_voice_count; voice_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)voice_index];
		if (voice->sound_index != NONE && !voice->stream_paused)
		{
			if (voice->buffer_index != NONE)
				sound_voice_update_position((short)voice_index, buffer_results[voice->buffer_index]);
			else if (voice->channel_index != NONE)
				sound_voice_update_position((short)voice_index, channel_results[voice->channel_index]);
		}
	}
}

// Stops finished sounds, sounds missing a required source and starts superseded by a later
// rate limit stage. Updates the remaining sources and listeners. Losing the last listener
// schedules a 2001 ms fade out. Regaining one schedules a 501 ms fade in.
// @retail 0x128020
void sound_playbacks_update(void)
{
	s_record_pool *sounds = g_sound_sources;
	long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
	while (sound_index != NONE)
	{
		sounds = g_sound_sources;
		s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & k_record_pool_index_mask);
		s_sound_definition *definition = sound_definition_get(sound->definition_index);
		s_sound_rate_limit *limit = sound_rate_limit_get(definition->rate_limit_index);
		short voice_index = sound->voice_index;

		// Skip paused streams. A requested stop counts as finished when the initialized channel stops.
		if (voice_index != NONE && g_sound_voices[voice_index].stream_paused)
			goto skip_to_next;
		if (SOUND_FLAG(sound->flags, _sound_playback_channel_initialized_bit) &&
			TEST_FIELD_BIT(sound->playback_flags.stop_requested) &&
			SOUND_CHANNEL_IS_STOPPED(g_sound_voices[voice_index].channel_index))
		{
			sound_playback_stop(sound_index, _sound_stop_finished);
			goto skip_to_next;
		}

		// A higher stage can supersede a start at the same sound time.
		if (limit && sound->rate_limit_stage_index != NONE && sound->rate_limit_stage_index < limit->active_stage_index &&
			sound->start_time == limit->previous_check_time && sound->start_time < limit->end_time)
		{
			sound_playback_stop(sound_index, _sound_stop_later_rate_limit_stage);
			goto skip_to_next;
		}

		// Some sounds stop when they lose their source.
		/* Not inline here or below, to match the original's code. */
#pragma inline_depth(0)
		if (!sound_playback_update_location(sound_index))
#pragma inline_depth()
		{
			sound_playback_stop(sound_index, _sound_stop_source_lost);
			goto skip_to_next;
		}
		if (definition->flags & _sound_definition_ambient_flag)
			sound->location.is_ambient = true;
		{
			// Read location->flags and, for an override, location->spatial_overrides.maximum_distance.
			// The range lookup is written out with byte addresses to match the original's code.
			real maximum;
			s_sound_source_location *location = &sound->location;
			word location_flags = *(word *)location;
			if ((bool)((location_flags >> _sound_location_overrides_maximum_distance_bit) & 1))
				maximum = *(real *)((byte *)location + offsetof(s_sound_source_location, spatial_overrides.maximum_distance));
			else
			{
				s_sound_definition *current = sound_definition_get(sound->definition_index);
				if (current->flags & _sound_definition_class_maximum_distance_flag)
				{
					maximum = sound_class_by_index(current->sound_class_index)->maximum_distance;
				}
				else
					maximum = sound_playback_bounds_by_index(current->playback_bounds_index)->maximum_distance;
			}

			// Losing or regaining a listener starts a fade. Switching listeners does not.
			long listener_index = sound_source_find_listener(location, maximum, NULL);
			if (listener_index == NONE)
			{
				if (!TEST_FIELD_BIT(sound->playback_flags.has_no_listener))
				{
					sound_playbacks_crossfade(_sound_fade_linear, NONE, sound_index, k_listener_lost_fade_seconds);
					sound->playback_flags.has_no_listener = true;
				}
			}
			else
			{
				sound->listener_index = (char)listener_index;
				if (TEST_FIELD_BIT(sound->playback_flags.has_no_listener))
				{
#pragma inline_depth(0)
					sound_playbacks_crossfade(_sound_fade_linear, sound_index, NONE, k_listener_found_fade_seconds);
#pragma inline_depth()
					sound->playback_flags.has_no_listener = false;
				}
			}
		}
	skip_to_next:
		sounds = g_sound_sources;
		sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & k_record_pool_index_mask) + 1));
	}
}

/* the first flags of a playing sound's location, as a word */
struct s_sound_location_flags_view
{
	word is_ambient : 1;
	word unknown01 : 6;
	word ignores_obstruction : 1;
	word unknown08 : 8;
};

/* Marks a voice buffer as tested. */
static inline void sound_buffer_mark_tested(dword *tested_buffers, long index)
{
	tested_buffers[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
}

// Assigns channels to unpaused voices and gathers obstruction tests until the batch fills.
// Stops sounds that get no channel or required buffer. World sounds share a test per buffer.
// Sounds without a position that request portal attenuation get a test per channel for the loss through doors only.
// They need a listener and a source in the loaded structure.
// The two tables receive pointers to the results, which the tests fill in later.
// @retail 0x129100
void sound_voices_gather_obstruction_tests(s_voice_position_batch *batch, s_sound_transmission_losses **buffer_results,
	s_sound_transmission_losses **channel_results)
{
	dword tested_buffers[k_tested_buffer_words];

	memset(tested_buffers, 0, sizeof(tested_buffers));
	for (long i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
	{
		if (batch->count == k_maximum_obstruction_tests)
			break;
		s_sound_voice *voice = &g_sound_voices[(short)i];
		if (voice->sound_index == NONE || voice->stream_paused || !sound_voice_ensure_channel((short)i))
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);

		// The location is read through separate views and byte addresses to match the original's code.
		s_sound_location_source *source = (s_sound_location_source *)&sound->location;
		byte *location = (byte *)&sound->location;
		s_sound_location_flags_view *location_flags = (s_sound_location_flags_view *)&sound->location;
		bool test_position = source->spatialization == _sound_spatialization_in_world &&
			!TEST_FIELD_BIT(sound->playback_flags.has_no_listener) &&
			!TEST_FIELD_BIT(location_flags->ignores_obstruction) && !TEST_FIELD_BIT(sound->location.is_ambient);
		bool test_doors_only = source->spatialization == _sound_spatialization_none &&
			!TEST_FIELD_BIT(sound->playback_flags.has_no_listener) &&
			SOUND_FLAG(*(word *)location, _sound_location_attenuates_across_portals_bit) &&
			SOUND_SPATIAL_FIELD(sound, short, location.bsp_index) == g_scenario_loaded_structure;
		if (test_position)
		{
			// Voices sharing a buffer also share one path to the listener.
			short buffer_index = voice->buffer_index;
			if (buffer_index == NONE || (tested_buffers[buffer_index >> k_bit_vector_dword_shift] & (1 << (buffer_index & k_bit_vector_dword_mask))))
				continue;
			sound_buffer_mark_tested(tested_buffers, buffer_index);
			batch->count++;
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			s_sound_voice_obstruction_test *entry = &batch->entries[batch->count - 1];
			entry->listener_index = sound->listener_index;
			entry->position = SOUND_SPATIAL_FIELD(sound, point3f, position);
			entry->cluster_index = SOUND_SPATIAL_FIELD(sound, short, location.cluster_index);
			entry->leaf_index = SOUND_SPATIAL_FIELD(sound, long, location.leaf_index);
			entry->is_non_spatial = false;
			entry->ignores_obstruction = TEST_FIELD_BIT(location_flags->ignores_obstruction);
			entry->has_obstruction_hits = false;
			entry->skips_collision_traces =
				TEST_FIELD_BIT(sound_class_by_index(definition->sound_class_index)->skips_collision_traces) ||
				(definition->flags & _sound_definition_skips_collision_traces_flag);
			entry->obstruction = 0.0f;
			entry->occlusion = 0.0f;
			entry->portal_attenuation = 0.0f;
			buffer_results[voice->buffer_index] = &entry->result;
		}
		else if (test_doors_only && voice->channel_index != NONE)
		{
			// A sound without a position needs only the loss through doors, without a collision trace.
			s_sound_voice_obstruction_test *entry = &batch->entries[++batch->count - 1];
			entry->listener_index = sound->listener_index;
			entry->position = *g_real_math_origin3d;
			entry->cluster_index = SOUND_SPATIAL_FIELD(sound, short, location.cluster_index);
			entry->leaf_index = NONE;
			entry->is_non_spatial = true;
			entry->ignores_obstruction = true;
			entry->has_obstruction_hits = false;
			entry->skips_collision_traces = true;
			entry->obstruction = 0.0f;
			entry->occlusion = 0.0f;
			entry->portal_attenuation = 0.0f;
			channel_results[voice->channel_index] = &entry->result;
		}
	}
}

#undef SOUND_SPATIAL_FIELD

// Assigns voices to loaded sounds when due and stops those that get none. A missing chunk
// leaves an existing voice in place. Without a voice, the sound waits if waits_for_chunk is set.
// Otherwise the class decides whether to stop or wait.
// @retail 0x1282d0
void sound_playbacks_assign_voices(void)
{
	s_record_pool *sounds = g_sound_sources;
	long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
	for (; sound_index != NONE;
		sounds = g_sound_sources,
		sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & k_record_pool_index_mask) + 1)))
	{
		s_sound_playback *pending = NULL;

		// A delayed sound competes for a voice only when it reaches the listener.
		if (SOUND_PLAYBACK_GET(sound_index)->start_time <= SOUND_SYSTEM->clock_milliseconds)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
			if ((byte)sound_playback_request_chunk((s_looping_track_sound *)sound))
			{
				long reason;
				short voice_index = sound_voice_acquire(sound_index, &reason);
				if (voice_index != NONE)
				{
					s_sound_voice *voice = &g_sound_voices[voice_index];
					// Stop the previous occupant before binding a new sound.
					if (voice->sound_index != sound_index)
					{
						if (voice->sound_index != NONE)
						{
							sound_playback_stop(voice->sound_index, reason);
							sound_voice_free(voice_index);
						}
						voice->sound_index = sound_index;
						sound->start_time = SOUND_SYSTEM->clock_milliseconds;
						sound->voice_index = voice_index;
					}

					// Notify the source even when it kept the same voice.
					if (!TEST_FIELD_BIT(sound->playback_flags.source_lost) && sound->source && sound->source->on_voice_start)
						sound->source->on_voice_start(sound->object_index, sound->definition_index, sound_index,
							(long)&sound->marker);
				}
				else
					sound_playback_stop(sound_index, _sound_stop_no_voice);
			}
			else if (sound->voice_index == NONE)
				pending = sound;
		}

		// Use the class policy only if the request did not explicitly ask to wait.
		if (pending)
		{
			s_sound_definition *definition = sound_definition_get(pending->definition_index);
			short pending_mode = TEST_FIELD_BIT(pending->playback_flags.waits_for_chunk) ? _sound_class_pending_wait :
				sound_class_by_index(definition->sound_class_index)->pending_mode;
			switch (pending_mode)
			{
			case _sound_class_pending_stop:
				{
					// Save the missed permutation for next time only if the class uses this
					// pitch range's history and no permutation is already pending.
					s_sound_pitch_range *range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base +
						pending->pitch_range_index];
					if (!(bool)((sound_class_by_index(definition->sound_class_index)->flags >> _sound_class_uses_separate_history_bit) & 1) &&
						(short)sound_get_pending_permutation(range, definition) == NONE)
						range->sound_set_pending_permutation(definition, pending->permutation_index);
					sound_playback_stop(sound_index, _sound_stop_data_missing);
				}
				break;
			case _sound_class_pending_wait:
				continue;
			default:
				__assume(0);
			}
		}
	}
}

#pragma inline_depth(0)
// Chooses plain and positional outputs and computes their gains. A positioned sound using only plain
// output adds distance and cone gain to *gain in decibels. adds_nonspatial_output applies the class's
// nonspatial_gain even if plain output is already selected. The source can adjust the result.
// @retail 0x129aa0
void sound_voice_spatialize(short voice_index, long *gain, s_sound_channel_spatialization *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_sound_channel_spatialization *spatial_state = spatialization;	// The same record under a second name.
	voice->previous_output_flags = voice->output_flags;
	voice->output_flags = 0;
	switch (sound->location.spatialization)
	{
	case _sound_spatialization_in_world:
	case _sound_spatialization_relative_to_listener:
		{
			// Both kinds of sound use the listener's frame.
			s_sound_listener *listener = &SOUND_SYSTEM->listeners[sound->listener_index];
			s_sound_position relative_source;
			vector3f direction = *g_real_math_zero_vector3d;
			if (sound->location.spatialization == _sound_spatialization_in_world)
			{
				sound_source_get_position((s_sound_location_source const *)&sound->location, sound->listener_index,
					&relative_source.position);
				matrix4x3_unapply_point(&listener->matrix, &relative_source.position,
					&relative_source.position);
				if ((byte)sound_has_direction((s_sound_location_overrides const *)&sound->location, sound->definition_index))
				{
					transform4x3f const *listener_matrix = &listener->matrix;
					vector3f *world_direction = vector3d_decompress(sound->location.spatial.compressed_forward, &direction);
					real direction_i = world_direction->i;
					real direction_j = world_direction->j;
					real direction_k = world_direction->k;
					direction.i = listener_matrix->forward.k * direction_k + listener_matrix->forward.j * direction_j +
						listener_matrix->forward.i * direction_i;
					direction.j = listener_matrix->left.k * direction_k + listener_matrix->left.j * direction_j +
						listener_matrix->left.i * direction_i;
					direction.k = listener_matrix->up.k * direction_k + listener_matrix->up.j * direction_j +
						listener_matrix->up.i * direction_i;
				}
				matrix4x3_unapply_vector(&listener->matrix,
					&sound->location.spatial.velocity, &relative_source.velocity);
			}
			else
			{
				relative_source.position = sound->location.spatial.position;
				if ((byte)sound_has_direction((s_sound_location_overrides const *)&sound->location, sound->definition_index))
					vector3d_decompress(sound->location.spatial.compressed_forward, &direction);
				relative_source.velocity = sound->location.spatial.velocity;
			}

			// Only positional output keeps distance and cone gain separate.
			if (sound->sound_flags & _sound_flag_positional)
			{
				spatial_state->position_gain =
					sound_get_position_gain((s_sound_location_overrides const *)&sound->location,
					(vector3f const *)&relative_source.position, sound->definition_index, &direction);
				voice->output_flags |= _sound_output_positional_flag;
			}
			else
			{
				spatial_state->position_gain =
					sound_get_position_gain((s_sound_location_overrides const *)&sound->location,
					(vector3f const *)&relative_source.position, sound->definition_index, &direction);
				long position_gain_db = sound_gain_to_decibels(spatial_state->position_gain);
				real gain_sum = *(real const *)gain + *(real const *)&position_gain_db;
				*gain = *(long *)&gain_sum;
				voice->output_flags |= _sound_output_plain_flag;
			}
			if (SOUND_FLAG(sound->location.flags, _sound_location_adds_nonspatial_output_bit))
				voice->output_flags |= _sound_output_plain_flag;
			spatial_state->relative_position.xyz = relative_source.position;
		}
		break;
	case _sound_spatialization_none:
		/* Written this way to match the original's code. */
		g_sound_voices[voice_index].output_flags |= _sound_output_plain_flag;
		if (SOUND_FLAG(sound->location.flags, _sound_location_forces_audibility_bit))
			spatial_state->position_gain = 0.0f;
		else
			spatial_state->position_gain = 1.0f;
		spatial_state->relative_position.xyz = *g_real_math_origin3d;
		break;
	}

	// A normal frame clears output_flags in sound_voice_update_position, so both gains apply immediately.
	// sound_system_update_while_waiting skips that step and can carry the previous outputs into a crossfade.
	spatial_state->doppler_scale = (voice->output_flags & _sound_output_plain_flag) ? 0.0f : 1.0f;
	long current_time = SOUND_SYSTEM->clock_milliseconds;
	if (!voice->previous_output_flags)
	{
		voice->crossfade_start_time = 0;
		spatial_state->nonspatial_gain = *((voice->output_flags & _sound_output_plain_flag) ?
			&g_sound_playback_full_gain_db : &g_sound_playback_silence_db);
		/* Written this way to match the original's code. */
		long position_decibels;
		spatial_state->voice_gain = *((voice->output_flags & _sound_output_positional_flag) ? (position_decibels =
			sound_gain_to_decibels(spatial_state->position_gain), &position_decibels) : &g_sound_playback_silence_db);
	}
	else
	{
		// An output change skips the crossfade if its start time is zero or negative.
		if (voice->previous_output_flags != voice->output_flags)
		{
			/* The old start time is subtracted here, not added. So once the clock is past the first second,
			   a crossfade that interrupts another starts from the beginning. */
			long duration_minus_old_start = k_sound_output_crossfade_milliseconds - voice->crossfade_start_time;
			voice->crossfade_start_time = current_time - PIN(duration_minus_old_start - current_time, 0,
				k_sound_output_crossfade_milliseconds);
		}
		long fade_in_gain = 0;
		long fade_out_gain = k_sound_silence_bits;
		if (voice->crossfade_start_time > 0)
		{
			long elapsed = current_time - voice->crossfade_start_time;
			if (elapsed > k_sound_output_crossfade_milliseconds)
				voice->crossfade_start_time = 0;
			else
			{
				fade_in_gain = sound_curve_get_gain(_sound_fade_square_root, (real)elapsed, k_output_crossfade_milliseconds_real);
				fade_out_gain = sound_curve_get_gain(_sound_fade_square_root, (real)elapsed, -k_output_crossfade_milliseconds_real);
			}
		}

		// The Doppler shift fades with the positioned voice.
		long doppler_fade = (voice->output_flags & _sound_output_positional_flag) ? fade_in_gain : fade_out_gain;
		spatial_state->doppler_scale = sound_decibels_to_gain(*(real *)&doppler_fade);
		voice->previous_output_flags = voice->output_flags;
		spatial_state->nonspatial_gain = *((voice->output_flags & _sound_output_plain_flag) ? &fade_in_gain : &fade_out_gain);
		long const *voice_fade = (voice->output_flags & _sound_output_positional_flag) ? &fade_in_gain : &fade_out_gain;
		long voice_decibels = sound_gain_to_decibels(spatial_state->position_gain);
		*(real *)&voice_decibels += *(real const *)voice_fade;
		spatial_state->voice_gain = voice_decibels;
	}

	// adds_nonspatial_output applies the class gain even to plain output alone.
	spatial_state->output_flags = voice->output_flags;
	spatial_state->left_gain = 0;
	spatial_state->right_gain = 0;
	if (SOUND_FLAG(sound->location.flags, _sound_location_adds_nonspatial_output_bit))
	{
		// The sound_definition_get lookup is written out here to match the original's code.
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes;
		s_sound_class_settings *sound_class = sound_class_by_index(definition->sound_class_index);
		real combined_gain = sound_class->nonspatial_gain + *(real const *)&spatial_state->nonspatial_gain;
		spatial_state->nonspatial_gain = *(long *)&combined_gain;
	}

	// The source's changes to the mix apply only if its callback returns true.
	if (!TEST_FIELD_BIT(sound->playback_flags.source_lost) && sound->source && sound->source->spatialize)
	{
		s_sound_channel_spatialization adjusted_state = *spatial_state;
		if (sound->source->spatialize(sound->object_index, sound->definition_index,
			(s_sound_marker_gains_view const *)&sound->marker, (s_sound_spatialization_view *)&adjusted_state))
			*spatial_state = adjusted_state;
	}
}
#pragma inline_depth()

void sound_voices_update_output(void);

// Services the cache and feeds available streams while the running game waits.
// More than one tick must have passed since the last sound clock update.
// @retail 0x125d60
void sound_system_update_while_waiting(void)
{
	// elapsed_milliseconds first holds the time of the last update and then the time since.
	long elapsed_milliseconds = SOUND_SYSTEM->last_update_ticks;
	elapsed_milliseconds = GetTickCount() - elapsed_milliseconds;
	if (g_current_game && g_current_game->is_running &&
		(real)elapsed_milliseconds > g_game_time_globals->seconds_per_tick * k_sound_milliseconds_per_second)
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		sound_system->updating_while_waiting = true;
		if (!sound_system->blocks_waiting_update)
		{
			sound_system->blocks_waiting_update = true;
			if ((byte)sound_system_available())
			{
				sound_driver_begin_frame();
				sound_system_update_time();
				sound_voices_update_chunks();
				sound_voices_update_output();
				sound_driver_end_frame();
				sound_system = SOUND_SYSTEM;
			}
			sound_cache_new_frame();
			sound_system->blocks_waiting_update = false;
		}
		sound_system->updating_while_waiting = false;
	}
}

/* Stops all sounds and disables playback until sound_system_reset_for_map.
   If playback is available and unpaused and any sounds exist, starts a 300 ms timer before
   requesting a 0.3-second fade out for each sound. Only a running game advances the fades during the wait. */
// @retail 0x1257b0
void sound_system_fade_out_and_stop_all(void)
{
	if (!SOUND_SYSTEM->is_paused && SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		long start_milliseconds = GetTickCount();
		s_record_pool *sounds = g_sound_sources;
		long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
		if (sound_index != NONE)
		{
			do
			{
				sound_playbacks_crossfade(_sound_fade_linear, NONE, sound_index, k_sound_shutdown_fade_seconds);
				sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ?
					0 : (sound_index & k_record_pool_index_mask) + 1));
			} while (sound_index != NONE);

			// Fades start on their first update and can outlast the deadline.
			real end_milliseconds = (real)start_milliseconds;
			end_milliseconds += k_sound_shutdown_wait_milliseconds;
			bool waiting = true;
			while (waiting)
			{
				if (GetTickCount() < end_milliseconds)
					sound_system_update_while_waiting();
				else
					waiting = false;
			}
		}
	}

	// Discard even the music and loops that can survive a checkpoint load.
	sounds_after_load(k_keep_no_sounds);
	SOUND_SYSTEM->enabled = false;
	if (g_looping_sounds)
		record_pool_release_all((s_record_pool *)g_looping_sounds);
	if (g_looping_sound_controllers)
		record_pool_release_all((s_record_pool *)g_looping_sound_controllers);
	g_sound_globals_definition = NULL;
	sound_effects_restore_defaults();
	for (short impulse = 0; impulse < k_sound_driver_impulse_count; impulse++)
		SOUND_DRIVER_GLOBALS->impulse_ids[impulse] = NONE;
}

/* What a one-shot sends to its channel: gains, pitch, routing, effects and an impulse, a curve that the driver plays
   when the sound starts. sound_voice_update_one_shot clears the two parts by offset. looping_sounds.cpp has the same
   record as s_driver_channel_properties, with a member for the second part. */
struct s_sound_channel_settings
{
	dword unknown00;	/* cleared, and read by nothing */
	long sample_rate_index;	/* e_sound_sample_rate */
	real pitch;
	long gain_bits;
	short sound_class;
	short mixbin;
	long level_offset;	/* reverb level from the sound class, in decibels as real bits */
	long nonspatial_gain;
	long left_gain;
	long right_gain;
	short output_voice_index;
	byte unknown26[2];
	long voice_gain;
	long controller_index;
	dword routing_flags;	/* e_channel_property_flag */
	short speaker_mode;	/* e_sound_speaker_mode */
	byte unknown36[2];
	long speaker_gains[k_sound_corner_speaker_count];
	s_looping_effect_playback playback_effects;
	s_looping_impulse_parameters impulse_parameters;
};
CHECK_SIZE(s_sound_channel_settings, 0x478);
CHECK_OFFSET(s_sound_channel_settings, routing_flags, 0x30);
CHECK_OFFSET(s_sound_channel_settings, playback_effects, 0x48);
CHECK_OFFSET(s_sound_channel_settings, impulse_parameters, 0x468);

// Starts or updates a one-shot channel and queues its chunks.
// Positional sounds take their Doppler shift in cents from the controller or listener. A controller without an owner
// gives none. The mix and class scale the shift. Later updates recompute pitch but tell the driver to keep the
// starting pitch.
// @retail 0x128ca0
void sound_voice_update_one_shot(short voice_index, s_decibels output_gain, s_sound_channel_spatialization const *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	s_sound_channel_settings settings;
	/* The two parts are cleared separately to match the original's code. */
	settings.unknown00 = 0;
	memset((byte *)&settings + offsetof(s_sound_channel_settings, sample_rate_index), 0,
		offsetof(s_sound_channel_settings, routing_flags) - offsetof(s_sound_channel_settings, sample_rate_index));
	settings.routing_flags = 0;
	memset((byte *)&settings + offsetof(s_sound_channel_settings, speaker_mode), 0,
		sizeof(s_sound_channel_settings) - offsetof(s_sound_channel_settings, speaker_mode));

	// Source scale interpolates pitch and gain. sound->pitch and sound->gain are set when the sound is created.
	// For a one-shot of a looping track they hold the lower pitch bound and the track's base gain.
	s_sound_playback_parameters *parameters = &g_sound_globals_definition->playback_parameters[definition->playback_index];
	real source_scale = sound->location.scale;
	s_short_bounds const *pitch_bounds = &parameters->pitch;
	real lower_pitch = (real)pitch_bounds->lower;
	real sound_pitch = ((real)pitch_bounds->upper - lower_pitch) * source_scale + sound->pitch + lower_pitch;
	s_decibels gain_sum = *(s_decibels *)&sound->location.gain + (*(s_decibels *)&sound->gain + output_gain);
	s_decibels total_gain((dword)sound_definition_get_gain(definition, *(long *)&gain_sum, source_scale));

	// Build the sends and effects, then measure pitch relative to the recorded samples.
	// A send routes a copy of the sound to a speaker or an effect input at a chosen level.
	sound_voice_build_channel_properties(voice_index, (s_looping_track_sound *)sound, spatialization,
		(s_driver_channel_properties *)&settings);
	s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base +
		sound->pitch_range_index];
	s_sound_permutation const *selected_permutation = &g_sound_globals_definition->permutations[pitch_range->first_permutation +
		sound->permutation_index];
	settings.speaker_mode = _sound_speakers_from_sends;
	settings.controller_index = sound->one_shot_controller_index;
	settings.pitch = sound_pitch - (real)g_sound_globals_definition->pitch_bounds[pitch_range->bounds_index].natural_pitch;

	// A synchronized group shares the Doppler shift for this listener.
	if (sound->sound_flags & _sound_flag_positional)
	{
		s_sound_class_settings *sound_class = sound_class_by_index(definition->sound_class_index);
		real doppler_pitch;
		if (sound->one_shot_controller_index != NONE)
		{
			c_looping_sound_control *controller =
				(c_looping_sound_control *)((s_record_pool *)g_looping_sound_controllers)->data +
				(sound->one_shot_controller_index & k_record_pool_index_mask);
			// The address of doppler_pitches is made from bytes to match the original's code.
			doppler_pitch = controller->owner_handle != NONE ? ((real *)((byte *)controller +
				offsetof(c_looping_sound_control, doppler_pitches)))[sound->listener_index] : 0.0f;
		}
		else
			doppler_pitch = sound_listener_get_doppler_pitch(sound->listener_index, &sound->location.spatial);
		settings.pitch += sound_class->doppler_scale * spatialization->doppler_scale * doppler_pitch;
	}

	// Prepare the channel and trigger any impulse once. Controlled channels start paused for synchronization.
	if (!(bool)((sound->flags >> _sound_playback_channel_initialized_bit) & 1))
	{
		s_decibels start_gain;
		start_gain = s_decibels((real)selected_permutation->gain);
		start_gain = start_gain + total_gain;
		settings.gain_bits = decibels_pin(*(long *)&start_gain);
		sound_driver_channel_prepare(g_sound_voices[voice_index].channel_index, (s_driver_channel_properties *)&settings,
			&settings.playback_effects);
		sound_driver_trigger_impulse(&settings.impulse_parameters);
		sound_voice_queue_chunk(voice_index, selected_permutation, sound->chunk_index);
		char unstarted_count = NONE;
		if (sound->one_shot_controller_index != NONE)
		{
			// Record how many members were waiting when this sound became ready.
			c_looping_sound_control *synch_controller =
				(c_looping_sound_control *)((s_record_pool *)g_looping_sound_controllers)->data +
				(sound->one_shot_controller_index & k_record_pool_index_mask);
			if (synch_controller->owner_handle != NONE)
			{
				unstarted_count = synch_controller->synch_count;
				synch_controller->synch_count--;
				synch_controller->synch_playback = false;
			}
			sound->one_shot_synch_count = unstarted_count;
		}
		sound->flags |= 1 << _sound_playback_channel_initialized_bit;
	}
	else if (voice->permutation)
	{
		s_decibels update_gain;
		update_gain = s_decibels((real)voice->permutation->gain);
		update_gain = update_gain + total_gain;
		settings.gain_bits = decibels_pin(*(long *)&update_gain);
		sound_driver_channel_update(g_sound_voices[voice_index].channel_index, (s_driver_channel_properties *)&settings,
			&settings.playback_effects, true);
	}

	// Unless the sound is to stop, queue the pending chunk once it is loaded and the voice has no other chunk waiting.
	// Then request the next one or mark the last.
	if (!TEST_FIELD_BIT(sound->playback_flags.stop_requested))
	{
		if (TEST_FIELD_BIT(sound->playback_flags.transition_pending) && !voice->next_permutation &&
			(byte)sound_playback_request_chunk((s_looping_track_sound *)sound))
		{
			sound_voice_queue_chunk(voice_index, selected_permutation, sound->chunk_index);
			sound->playback_flags.transition_pending = false;
		}
		if (!TEST_FIELD_BIT(sound->playback_flags.transition_pending))
		{
			short next_chunk = (short)sound_permutation_next_chunk((s_sound_permutation *)selected_permutation, sound->chunk_index);
			if (next_chunk != NONE)
			{
				sound_playback_set_chunk(voice->sound_index, sound->definition_index, sound->pitch_range_index,
					sound->permutation_index, next_chunk);
				sound_playback_request_chunk((s_looping_track_sound *)sound);
				sound->playback_flags.transition_pending = true;
			}
			else
			{
				flags_set_bit(&sound->flags, _sound_playback_stop_requested_bit, true);
				sound_voice_mark_last_chunk(voice_index);
			}
		}
	}
}

// Updates voice fades and channel output. The source callback gets the playback time and
// permutation pointer, which can be NULL. A fade-out stops the sound when fade and location
// gains sum to -64 dB or less, even without a channel.
// @retail 0x1293f0
void sound_voices_update_output(void)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;
	long master_gain = sound_gain_to_decibels(sound_system->master_fade);
	sound_driver_get_channel_usage((s_sound_driver_channel_usage *)sound_system);
	for (long voice_index = 0; voice_index < SOUND_SYSTEM->playback_voice_count; voice_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)voice_index];
		if (voice->sound_index == NONE || voice->stream_paused)
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
		long output_gain = sound_playback_get_fade_gain(voice->sound_index);
		// Stop a fade out at silence and clear a completed fade in.
		long fade_gain = output_gain;
		if (*(real *)&fade_gain + *(real *)&sound->location.gain <= k_sound_silence_db)
		{
			s_sound_playback *silent_sound = SOUND_PLAYBACK_GET(voice->sound_index);
			// Keep the separate sound lookups so the compiler reloads the flags here.
			if (TEST_FIELD_BIT(silent_sound->playback_flags.fading) && silent_sound->fade_start_time > silent_sound->fade_end_time)
			{
				sound_playback_stop(voice->sound_index, _sound_stop_faded_out);
				voice->sound_index = NONE;
				continue;
			}
		}
		s_sound_playback *fading_sound = SOUND_PLAYBACK_GET(voice->sound_index);
		if (TEST_FIELD_BIT(fading_sound->playback_flags.fading) &&
			fading_sound->fade_end_time > fading_sound->fade_start_time && SOUND_SYSTEM->clock_milliseconds >= fading_sound->fade_end_time)
			flags_set_bit(&fading_sound->flags, _sound_playback_fading_bit, false);
		if (voice->channel_index == NONE)
			continue;

		// Combine the fade with the listener mix and master volume.
		s_sound_channel_spatialization spatial_state;
		sound_voice_spatialize((short)voice_index, &output_gain, &spatial_state);
		*(real *)&output_gain = *(real *)&output_gain + *(real *)&master_gain;
		if ((1 << SOUND_PLAYBACK_GET(voice->sound_index)->state) & k_sound_looping_state_mask)
			looping_sound_feed_voice((short)voice_index, *(real *)&output_gain, &spatial_state);
		else
			sound_voice_update_one_shot((short)voice_index, *(s_decibels *)&output_gain,
				&spatial_state);

		// A loop can end during the update. The callback check still reads the old record.
		if (!TEST_FIELD_BIT(sound->playback_flags.source_lost) && sound->source && sound->source->on_voice_update)
			sound->source->on_voice_update(sound->object_index, (long)sound->source_data, sound->definition_index,
				sound->pitch_range_index, (long)voice->permutation, *(long *)&voice->playback_time);
	}
}

/* A seat of a unit's definition (0xb0 bytes). The blend moves the listener from the camera (0) to the head of
   the unit in the seat (1). */
struct s_listener_seat
{
	byte unknown00[0x40];
	real listener_blend;
	byte unknown44[0xb0 - 0x44];
};

/* the part of a unit's tag with its seats */
struct s_listener_unit_definition
{
	byte unknown00[0x1cc];
	s_listener_seat *seats;
};

/* the part of a unit that places the listener */
struct s_listener_unit
{
	long definition_index;
	byte unknown04[0x10];
	long parent_index;	/* the vehicle, or NONE */
	byte unknown18[0x180 - 0x18];
	vector3f looking;
	byte unknown18c[0x1fc - 0x18c];
	short seat_index;
};

/* an entry of g_object_headers */
struct s_listener_object_header
{
	byte unknown00[8];
	s_listener_unit *object;
};

/* Returns the unit at the given object index. */
PRIVATE inline s_listener_unit *listener_unit_get(long index)
{
	return ((s_listener_object_header *)g_object_headers->data)[index & k_record_pool_index_mask].object;
}

/* Returns the camera view for a local player slot. Returns NULL for NONE or when no structure BSP
   is loaded. This is the same as camera_observer_player_get_view_state, inline here to match the
   original's code. */
static inline s_camera_observer_view *local_player_get_observer_view(long local_index)
{
	s_camera_observer_view *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		result = &g_camera_observer_cameras[local_index].view;
	}
	return result;
}

/* Rotates a vector by a unit quaternion. The result must not be the same vector. */
PRIVATE inline void quaternion_transform_vector(quaternionf const *rotation, vector3f const *vector, vector3f *result)
{
	real vector_scale = 2.0f * rotation->w * rotation->w - 1.0f;
	real axis_scale = 2.0f * (rotation->j * vector->j + rotation->k * vector->k + rotation->i * vector->i);
	real cross_scale = 2.0f * rotation->w;
	result->i = (rotation->j * vector->k - rotation->k * vector->j) * cross_scale + rotation->i * axis_scale;
	result->i += vector_scale * vector->i;
	result->j = (rotation->k * vector->i - rotation->i * vector->k) * cross_scale + rotation->j * axis_scale;
	result->j += vector_scale * vector->j;
	result->k = (rotation->i * vector->j - rotation->j * vector->i) * cross_scale + rotation->k * axis_scale;
	result->k += vector_scale * vector->k;
}

/* Returns true if the point lies in its cluster's fog and the fog has a material.
   This uses the test from location_point_is_submerged and leaves out the material type from the result.
   With k_fog_reference_plane_flag only the points below the plane are in the fog. The two places that set the result
   match the original's code. */
PRIVATE __forceinline bool location_point_in_fog(s_location const *location, point3f const *point)
{
	bool result = false;

	if (location->cluster_index != NONE)
	{
		s_level_cluster *cluster = &g_loaded_level_section->clusters[location->cluster_index];

		if (cluster->fog_reference != NONE)
		{
			s_bsp_fog_plane *entry = &g_loaded_level_section->fog_planes[cluster->fog_reference & k_fog_reference_index_mask];
			plane3f const *plane = &entry->plane;

			if (entry->material_type != NONE)
			{
				if (cluster->fog_reference & k_fog_reference_plane_flag)
				{
					if (0.0f > plane->k * point->z + plane->j * point->y + plane->i * point->x - plane->d)
						result = true;
				}
				else
					result = true;
			}
		}
	}
	return result;
}

// Places local listeners at their cameras and optionally sends both reverbs to the driver. Does nothing unless a game
// is running. A slot without a player only loses its leaf and cluster.
// In a following view, the seat blends position and facing toward the rider's head and gaze.
// The driver's listener stays at the origin because sound positions are relative to each listener.
// @retail 0x127400
void sound_listeners_update(bool update_driver)
{
	if (!g_current_game || !g_current_game->is_running)
		return;
	for (long i = 0; i < k_sound_listener_count; i++)
	{
		s_sound_listener *listener = &SOUND_SYSTEM->listeners[i];
		if (local_player_is_active(i))
		{
			// Keep the repeated player and view queries so the compiler preserves their order.
			long unit_index = local_player_is_active(i) ?
				((s_player_datum *)g_player_records->data)[g_local_player_assignments->players_by_user[i] & k_record_pool_index_mask].unit_index : NONE;
			short view_type = (short)camera_get_view_type(i);
			vector3f forward;
			vector3f up;
			point3f position;
			vector3f velocity;
			s_location location;
			if (unit_index != NONE && ((1 << camera_get_view_type(i)) & k_camera_own_unit_view_mask))
			{
				s_listener_unit const *unit = listener_unit_get(unit_index);
				// The view stores its s_location as bytes, so each branch below reads it through a cast.
				s_camera_observer_view const *view = local_player_get_observer_view(i);

				// In a following view the seat blends both position and facing toward the rider.
				if (unit->parent_index != NONE && unit->seat_index != NONE && view_type != _camera_view_first_person)
				{
					s_listener_unit_definition const *vehicle_tag_record =
						(s_listener_unit_definition const *)g_tag_instances[listener_unit_get(unit->parent_index)->definition_index & k_tag_index_mask].bytes;
					s_listener_seat const *seat = &vehicle_tag_record->seats[unit->seat_index];
					point3f head_position;
					unit_locate_head(unit_index, &head_position);
					position.x = interpolate_linear(view->position.x, head_position.x, seat->listener_blend);
					position.y = interpolate_linear(view->position.y, head_position.y, seat->listener_blend);
					position.z = interpolate_linear(view->position.z, head_position.z, seat->listener_blend);

					// Turn the camera axes partway toward the unit's look direction.
					quaternionf rotation;
					quaternion_from_two_directions(&rotation, &view->forward, &unit->looking);
					quaternion_blend_linear(g_real_math_identity_quaternion, &rotation, &rotation, seat->listener_blend);
					quaternion_transform_vector(&rotation, &view->forward, &forward);
					quaternion_transform_vector(&rotation, &view->up, &up);

					// Use the root object's velocity and fall back to the camera's location outside known clusters.
					object_root_read_velocities(unit_index, &velocity, NULL);
					location_find_for_position(&location, &position);
					if (location.cluster_index == NONE)
						location = *(s_location const *)view->location;
				}
				else
				{
					forward = view->forward;
					up = view->up;
					position = view->position;
					velocity = view->velocity;
					location = *(s_location const *)view->location;
				}
			}
			else
			{
				s_camera_observer_view const *view = local_player_get_observer_view(i);
				forward = view->forward;
				up = view->up;
				position = view->position;
				velocity = view->velocity;
				location = *(s_location const *)view->location;
			}

			// Store velocity in the same frame the driver uses for relative positions.
			listener->active = true;
			listener->is_in_fog = location_point_in_fog(&location, &position);
			matrix4x3_from_point_and_axes_inline(&listener->matrix, &position, &forward, &up);
			world_vector_to_listener(&listener->matrix, &velocity, &listener->velocity);
			listener->leaf_index = location.leaf_index;
			listener->cluster_index = location.cluster_index;
		}
		else
		{
			listener->leaf_index = NONE;
			listener->cluster_index = NONE;
		}
	}

	// The driver blends both reverbs around a stationary listener at the origin.
	if (update_driver)
	{
		s_sound_driver_environment environments[k_sound_environment_count];
		for (long j = 0; j < k_sound_environment_count; j++)
		{
			s_sound_environment *environment = &SOUND_SYSTEM->environments[j];
			environments[j].reverb = environment->index == NONE ? &g_sound_driver_default_reverb :
				(s_sound_driver_reverb *)g_tag_instances[environment->index & k_tag_index_mask].bytes;
			environments[j].angles = environment->angles;
			environments[j].fade = environment->fade;
		}
		s_sound_driver_listener driver_listener;
		driver_listener.forward = *g_real_math_forward3d;
		driver_listener.up = *g_real_math_up3d;
		driver_listener.position = *g_real_math_origin3d;
		driver_listener.velocity = *g_real_math_zero_vector3d;
		driver_listener.environment_count = k_sound_environment_count;
		driver_listener.environments = environments;
		sound_driver_set_listener(&driver_listener);
	}
}

/* Pointers to the results of the obstruction tests, one for each voice buffer. NULL means no test. The clearing
   function matches the original's code. */
struct s_buffer_obstruction_results
{
	s_sound_transmission_losses *results[k_sound_driver_voice_count];

	void clear()
	{
		memset(results, 0, sizeof(results));
	}
};

/* the same for each channel */
struct s_channel_obstruction_results
{
	s_sound_transmission_losses *results[k_sound_driver_channel_count];

	void clear()
	{
		memset(results, 0, sizeof(results));
	}
};

// Runs one frame of sound playback. Playback resumes when game time is inactive or unpaused.
// The sound cache advances even when playback is unavailable.
// @retail 0x125b40
void sound_system_update(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		SOUND_SYSTEM->blocks_waiting_update = true;
		sound_driver_begin_frame();
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		if (sound_system->enabled)
		{
			// Restart paused streams that have a current chunk. Start each ready group's streams together.
			// Skip the time since the last clock update. Waiting updates can advance the clock during a pause.
			// This clears blocks_waiting_update for the rest of the frame.
			if (sound_system->is_paused && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
			{
				sound_system->blocks_waiting_update = true;
				sound_system->is_paused = false;
				for (long voice_index = 0; voice_index < SOUND_SYSTEM->playback_voice_count; voice_index++)
					sound_voice_restart_stream((short)voice_index);
				looping_sound_controllers_synchronize(true);
				sound_driver_resume_impulses();
				dword ticks = GetTickCount();
				sound_system = SOUND_SYSTEM;
				sound_system->last_update_ticks = ticks;
				sound_system->blocks_waiting_update = false;
			}

			// While paused, class fades still use the last elapsed time.
			sound_driver_get_channel_usage((s_sound_driver_channel_usage *)sound_system);
			if (!sound_system->is_paused)
			{
				sound_system_update_time();
				sound_system = SOUND_SYSTEM;
			}
			sound_class_fades_update(sound_system->elapsed_time);
			sound_listeners_update(true);

			// Loops advance and finished sounds release their voices before new assignments.
			looping_sound_controllers_update();
			looping_sounds_update(SOUND_SYSTEM->sources_updated);
			sound_voices_update_chunks();
			sound_playbacks_update();
			sound_playbacks_assign_voices();

			// Test obstruction by listener. Voices sharing a buffer share its result. NULL means no test.
			s_voice_position_batch batch;
			batch.count = 0;
			s_buffer_obstruction_results buffer_results;
			s_channel_obstruction_results channel_results;
			buffer_results.clear();
			channel_results.clear();
			sound_voices_gather_obstruction_tests(&batch, buffer_results.results, channel_results.results);
			long local_player_index = first_user_with_a_player();
			while (local_player_index != NONE)
			{
				sound_listener_test_voice_obstruction(local_player_index, &batch);
				local_player_index = local_player_next_inline(local_player_index);
			}
			sound_voices_apply_obstruction(buffer_results.results, channel_results.results);

			// Send the final mix before starting newly ready groups together.
			sound_voices_update_output();
			if (SOUND_SYSTEM->sources_updated)
				SOUND_SYSTEM->source_update_count++;
		}
		sound_driver_end_frame();
		looping_sound_controllers_synchronize(false);
		SOUND_SYSTEM->sources_updated = 0;
		SOUND_SYSTEM->blocks_waiting_update = false;
	}
	physical_memory_new_frame((s_page_cache_allocator *)g_sound_cache_allocator);
}
