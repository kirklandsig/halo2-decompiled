// @flags /O2 /arch:SSE /Gr
/* The sound system starts sounds, gives them voices, updates their gain and position for the selected listener,
   and fades and stops them. A one-shot keeps its starting pitch. A looping track can change pitch as it plays.
   A playing sound (g_sound_sources) uses a voice
   (g_sound_voices) to play through a channel of the sound driver, which streams the samples to the device in chunks.
   A positional sound also needs one of the driver's voice buffers, which place sounds around the listener.
   The stream can fade out after the voice is freed.
   Start at sound_system_update, at the end, which calls the steps of a frame in order. sound_playback_start starts a
   sound. The listeners (sound_listeners_update), the reverbs that they hear (sound_environments_update) and the
   lowered volume of sound classes during a cutscene (sound_class_apply_ducking) are here too. The tracks of looping
   sounds use the same voices, but looping_sounds.cpp feeds them.
   A pitch range groups recordings for similar pitches. Each alternative recording is a permutation
   (sound_definition_records.h). Many gains travel as longs holding the bits of a real in decibels. */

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
	k_sound_cache_touch_only = 0,
	k_keep_no_sounds = 0,
	k_sound_mix_level_count = 2,
	k_sound_mix_settings_prefix_size = 0x20,
	_sound_speakers_from_sends = 0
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

// Tells whether the sounds of a class must stop when their source is gone.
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

// Returns the angle in radians from the sound's forward direction up to which it plays at full gain.
// A location override takes priority over the playback bounds.
// @retail 0x1250a0
real sound_get_inner_cone_angle(s_sound_location_overrides const *location, long definition_index)
{
	if (TEST_FIELD_BIT(location->override_inner_cone_angle))
		return real_decompress_angle(location->inner_cone_angle);
	return sound_playback_bounds_by_index(sound_definition_get(definition_index)->playback_bounds_index)->inner_cone_angle;
}

// Returns the angle in radians from the sound's forward direction from which it plays at its outer cone gain.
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
	real volatile random_fraction = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
	return decibels_add_fraction(playback_bounds->gain_variance, playback_bounds->gain_base, &random_fraction);
}

// Draws a pitch in cents between the playback bounds.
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
	long leaf_index;
	short cluster_index;
	bool active;
	byte is_in_cluster_zone;	/* in the fog of its cluster (location_point_in_cluster_zone) */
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

/* The sound system's state, as these functions read it. s_sound_system_channels_view below shows what lies in its
   first bytes. voice_buffer_bits marks the sound driver's voice buffers in use.
   playback_voice_count covers the 73 voices in g_sound_voices. standard_buffer_count covers the driver's
   51 standard voice buffers. Several playback voices can share one buffer.
   s_sound_system_clock_view resets the clock and ambiences on load.
   The clock starts at zero for each map. blocks_waiting_update guards against another update while the system
   updates sounds or changes the pause state. A pause alone does not block sound_system_update_while_waiting.
   master_fade_delay is in milliseconds, or NONE while no fade out is due. */
struct s_sound_system_view
{
	byte unknown00[0x70];
	dword voice_buffer_bits[k_sound_voice_words];
	bool initialized;
	bool hardware_available;
	bool enabled;
	bool is_paused;
	byte updating_while_waiting;
	bool blocks_waiting_update;
	bool sources_updated;
	byte source_update_count;
	dword last_update_ticks;
	long clock_milliseconds;
	s_sound_listener listeners[k_sound_listener_count];
	s_sound_environment environments[k_sound_environment_count];
	real elapsed_time;	/* seconds since the last update */
	real master_fade;	/* the gain of everything, 0 to 1 */
	long master_fade_delay;
	vector3f master_fade_times;	/* delay, fade out and fade in, in seconds */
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

// Sets or clears a bit of a word by its number. This setter narrows the mask to a word before complementing it.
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
	bool stream_reset;
	byte output_flags;	/* e_sound_output_flag */
	byte previous_output_flags;
	short channel_index;
	short buffer_index;	/* output_voice_index in the channel settings, or NONE */
	real playback_time;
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

// Shuts down the sound driver and forgets the pools when the last user of the sound system is gone.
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

// Returns 1 if sounds can play: the system is initialized, the device works and a map has enabled the system.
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
// WMA needs a decoder buffer. Other sounds must use the packed format.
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

// Sets the ambience, such as a cutscene, that ducks the sound classes, which means that it lowers their volume.
// NONE ends it. An ambience that comes back while it is still the previous one continues with the time since it
// ended; sound_class_apply_ducking relies on that.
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

/* Returns the squared distance to a world sound, the plain distance to a sound relative to the listener,
   or zero for a sound without a position. For a column, only horizontal distance counts.
   A listener above the top or below the base gives FLT_MAX. */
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

// Marks a voice buffer of the sound driver as free again (see sound_voice_buffer_allocate).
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

/* Takes memory from the end of the static memory pool, aligned to 4 bytes. The pool's checksum covers the size
   of each allocation. */
static __forceinline void *sound_static_allocate(long size)
{
	byte *top = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
	byte *memory = (byte *)(((dword)top + k_sound_allocation_mask) & ~k_sound_allocation_mask);
	long aligned_size = (memory - top) + size;

	g_static_memory_pool.size += aligned_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &aligned_size, sizeof(aligned_size));
	return memory;
}

/* Empties an environment slot and gives it the arc from zero to angle, in radians. */
static __forceinline void sound_environment_clear(s_sound_environment *environment, real angle)
{
	environment->index = NONE;
	environment->angles.lower_azimuth = 0.0f;
	environment->angles.upper_azimuth = angle;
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
						voice->stream_reset = false;
					}
				}
				SOUND_SYSTEM->standard_buffer_count = k_sound_driver_standard_voice_count;
				SOUND_SYSTEM->initialized = true;
			}
		}
	}
	g_sound_system_reference_count++;
}

// Unlocks the cached chunk that a playing sound holds.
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

// Tells whether the class of a voice's sound lets the voice be paused; a voice without a sound may be.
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

// Takes a free voice buffer of the sound driver and marks it as used, or returns NONE.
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

// Locks the cached chunk that a playing sound is at, once.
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

// Stops a voice's stream for a pause. sound_voice_restart_stream starts it again.
// @retail 0x12a060
void sound_voice_reset_stream(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && !voice->stream_reset && sound_voice_allows_pause(voice_index))
	{
		sound_stream_reset(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index]);
		voice->stream_reset = true;
	}
}

/* Requeues the current chunk and the one to follow after a pause. The driver uses the byte offset
   within the current chunk for ADPCM. WMA ignores it. */
// @retail 0x12a0b0
void sound_voice_restart_stream(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && voice->stream_reset)
	{
		if (voice->permutation)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			// The first argument indexes the channel tables and the second the format tables. The console swaps the two.
			long offset = sound_format_duration_to_bytes(
				PORT_OR_CONSOLE((char)definition->type, (char)definition->format), PORT_OR_CONSOLE((char)definition->format, (char)definition->type),
				(char)definition->sample_rate_index, voice->playback_time);

			offset -= sound_permutation_chunks_size(voice->chunk_index, voice->permutation);
			sound_driver_reset_channel(voice->channel_index, offset);
			sound_stream_add_chunk(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index],
				&g_sound_globals_definition->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			if (voice->next_permutation)
				sound_stream_add_chunk(&SOUND_DRIVER_GLOBALS->channels[voice->channel_index],
					&g_sound_globals_definition->chunks[voice->next_permutation->first_chunk + voice->next_chunk_index]);
		}
		voice->stream_reset = false;
	}
}

/* Moves a voice on to its queued chunk once its stream releases the current one, and advances its play
   time, which starts again after a permutation's last chunk. */
// @retail 0x12a450
void sound_voice_update_chunks(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && !voice->stream_reset && voice->permutation)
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

		// Release the last chunk when the stream runs dry.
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

/* The sound mix tag. The driver copies the block starting at settings, including the three fade times.
   The sound system also reads those times separately. The levels are in decibels, as real bits. */
struct s_sound_mix_view
{
	byte stereo_gains[0x18];	/* s_sound_mix_stereo_gains in sound_play_requests.cpp */
	dword direct_levels[k_sound_mix_level_count];	/* front and rear */
	dword split_levels[k_sound_mix_level_count];
	byte settings[k_sound_mix_settings_prefix_size];
	vector3f master_fade_times;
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
		SOUND_SYSTEM->master_fade_times.i = sound_mix->master_fade_times.i;
		SOUND_SYSTEM->master_fade_times.j = sound_mix->master_fade_times.j;
		SOUND_SYSTEM->master_fade_times.k = sound_mix->master_fade_times.k;
	}
}

// Moves every voice on through its chunks.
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
	voice->stream_reset = false;
	voice->channel_index = NONE;
	voice->buffer_index = NONE;
	voice->driver_voice_index = NONE;
}

/* Counts an attempt to start a sound against its rate limit and tells whether the limit blocks it. Returns 1 if the
   active stage blocks this start at the same or a lower stage, otherwise 0. An allowed start activates its stage for
   the duration in seconds. The selected stage goes to *stage_index, or NONE if the definition has no rate limit. */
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
		/* Counters lose one per millisecond. A stage with a positive count passes the attempt
		   to the next stage when its counter reaches the threshold. Only a stage that passes
		   the attempt on resets its counter. The last stage keeps its count. */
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

/* Returns the gain of a sound class in decibels, as real bits: the level of the class fade, lowered while an ambience
   such as a cutscene is on. This lowering is called ducking. The class fade can ignore it.
   Normally the ducking of the old ambience fades out as that of the new one fades in. An ambience that returns within
   its hold time resumes at full ducking. */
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
			// A returning ambience can still be in its hold or release period.
			real elapsed = sound_system->ambience_time - sound_system->previous_ambience_time;
			s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

			if (elapsed > ducking->hold_time)
			{
				if (ducking->fade_in_time >= k_minimum_sound_fade_seconds)
				{
					if (ducking->fade_out_time >= k_minimum_sound_fade_seconds &&
						ducking->fade_out_time + ducking->hold_time > elapsed)
					{
						real overlap = ducking->fade_out_time * ((elapsed - ducking->hold_time) / ducking->fade_in_time);
						real fraction = 1.0f > (sound_system->ambience_time - elapsed + overlap) / ducking->fade_in_time
							? (sound_system->ambience_time - elapsed + overlap) / ducking->fade_in_time
							: 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, fraction);
					}
					else
					{
						real progress = (sound_system->ambience_time - elapsed) / ducking->fade_in_time;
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

// Gets a sound's gain in decibels: a value between the bounds of its definition, interpolated as linear gain,
// plus the gain of its class and a given gain.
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

/* Returns the linear gain of a sound at a distance. It stays at 1 up to the minimum distance, which is at least 0.001
   world units. Beyond it, the minimum distance divided by the actual distance multiplies a linear fade to zero at the
   maximum. */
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

// Returns the linear gain of a sound for its position and direction. Multiplies the distance gain by a factor that
// falls from 1 inside the inner cone to the outer cone gain outside the outer cone.
// The offset is the sound's position in the listener's frame.
// A location with inverts_gain subtracts the combined linear gain from 1, making otherwise silent positions loudest.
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

/* Deletes a playing sound and gives back its controller. A sound that never started is taken off the
   controller's count of sounds that have yet to start. */
#pragma inline_depth(0)
// @retail 0x127390
void sound_playback_delete(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	if (sound->one_shot_controller_index != NONE)
	{
		c_synchronized_sound_group *controller =
			(c_synchronized_sound_group *)((s_record_pool *)g_looping_sound_controllers)->data +
			(sound->one_shot_controller_index & k_record_pool_index_mask);
		if (sound->synch_count == NONE && controller->owner_handle != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
		looping_sound_controller_release(sound->one_shot_controller_index);
	}
	record_pool_release(g_sound_sources, sound_index);
}
#pragma inline_depth(255)

// Frees the voice and chunk lock, tells the source why playback stopped (e_sound_stop_reason) and deletes the
// sound.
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

/* Returns true if other_index outranks sound_index for a voice. The caller supplies the listener
   distance of other_index, squared for a world sound. Higher class priority wins.
   For the same definition, a later rate limit stage wins next. A shorter distance breaks a tie. */
// @retail 0x128b90
bool sound_playback_outranks(long other_index, long sound_index, real distance)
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
					(s_sound_location_source const *)&sound->location) > distance :
			sound_source_get_listener_distance(sound->listener_index,
				(s_sound_location_source const *)&sound->location) > distance);
}

/* Returns a free voice of the sound's channel type or the lowest-ranking voice of that type that the
   sound outranks. Returns NONE if neither exists. Check for an occupant before using *reason.
   The search can set it for an occupied voice before finding a free one. */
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

// Returns the gain in decibels at the given elapsed time along a fade curve.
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

/* Returns the fade gain in decibels. On first use, NONE becomes the current time and the other offset
   in milliseconds is added to that time plus one. A later end time fades to full gain. A later start
   time reverses the interpolation so the sound fades from its saved gain to silence. */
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

// Detaches any effect from a playing one-shot sound and fades the sound out from its present gain.
// The fade uses a 300 ms offset. On first use, sound_playback_get_fade_gain adds the current
// time plus one millisecond to both endpoints, so they are 301 ms apart.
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

/* Fades one playing sound in and another out over a duration in seconds, along a curve. Either sound can be
   NONE. A sound that is already fading goes on from its present gain. */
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

/* Counts the other voices playing the same definition and the subset from the same source.
   Gets both limits from the sound's class. Sets definition.started_this_tick if a voice in the
   subset started at the current sound clock time. Leaves source.started_this_tick untouched. */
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
						(s_sound_source_state const *)&sound->marker, other->object_index,
						(s_sound_source_state const *)&other->marker)))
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
   another sharing sound on that object. A different voice type is stopped here once a replacement is found.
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

/* Advances the sound system's clock and the times of the ambiences. While the game goes back to a checkpoint
   it fades the master gain out, after a delay, and it fades it in again once no request to the main loop is
   pending. Outside a running campaign game the master gain is always full. */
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
	if (g_current_game && g_current_game->is_running && g_current_game->game_type == _game_state_campaign)
	{
		if (g_current_game->is_reverting)
		{
			if (SOUND_SYSTEM->master_fade_delay == NONE)
				SOUND_SYSTEM->master_fade_delay = (long)(SOUND_SYSTEM->master_fade_times.i * k_sound_milliseconds_per_second);
			if (SOUND_SYSTEM->master_fade_delay > 0)
			{
				SOUND_SYSTEM->master_fade_delay = SOUND_SYSTEM->master_fade_delay - elapsed > 0 ?
					SOUND_SYSTEM->master_fade_delay - elapsed : 0;
			}
			if (SOUND_SYSTEM->master_fade_delay == 0)
			{
				real step = SOUND_SYSTEM->elapsed_time /
					(k_minimum_sound_fade_seconds > SOUND_SYSTEM->master_fade_times.j ? k_minimum_sound_fade_seconds :
					SOUND_SYSTEM->master_fade_times.j);

				sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 0.0f - SOUND_SYSTEM->master_fade, step);
			}
		}
		else if (!main_has_pending_request())
		{
			real step = SOUND_SYSTEM->elapsed_time / (k_minimum_sound_fade_seconds > SOUND_SYSTEM->master_fade_times.k ?
				k_minimum_sound_fade_seconds : SOUND_SYSTEM->master_fade_times.k);

			sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 1.0f - SOUND_SYSTEM->master_fade, step);
			SOUND_SYSTEM->master_fade_delay = NONE;
		}
	}
	else
	{
		SOUND_SYSTEM->master_fade = 1.0f;
	}
}

/* Updates the locations of playing sounds, listeners, driver voices and looping sounds in the level's
   spatial partition (the structure BSP). The game calls it when it enters a structure BSP. */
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

/* Fades between the reverbs that the listener hears. requests names the k_sound_environment_count wanted ones.
   Each request takes its matching unused slot or a faded-out slot if one is available. A faded-out slot takes the
   requested angles immediately. Otherwise they move by at most half a turn per transition time in seconds.
   Used slots fade in and unused slots fade out. */
// @retail 0x126660
void sound_environments_update(s_sound_environment const *requests)
{
	dword used[(k_sound_environment_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits];
	long i;

	used[0] = 0;
	for (long request_index = 0; request_index < k_sound_environment_count; request_index++)
	{
		s_sound_environment const *request = &requests[request_index];

		if (request->index != NONE)
		{
			long slot = NONE;

			// Prefer the current environment over an empty slot.
			for (i = 0; i < k_sound_environment_count; i++)
			{
				if (!(used[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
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

				// Bring in the new mix at the same rate as the change in direction.
				sound_apply_limited_delta(&environment->angles.offset,
					request->angles.offset - environment->angles.offset, step);
				sound_apply_limited_delta(&environment->angles.scale,
					request->angles.scale - environment->angles.scale, step);
				sound_apply_limited_delta(&environment->fade, 1.0f - environment->fade, step);
				environment->transition_time = request->transition_time;
				environment->index = request->index;
				used[slot >> k_bit_vector_dword_shift] |= 1 << (slot & k_bit_vector_dword_mask);
			}
		}
	}

	// Let unclaimed slots fade at their previous rate.
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	i = 0;
	do
	{
		if (!(used[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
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
	byte unknown00[3];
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
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Chooses the local player who hears a sound, or returns NONE. Tests only the nearest active listener for a world
   sound, which must be reachable and in range. A location that forces audibility or adds the output without a
   position bypasses the range check and falls back to the first local player if unreachable, keeping the distance
   from the search.
   Sounds outside world space use the first local player at distance zero.
   If requested, distance receives the listener distance, or FLT_MAX when the range test fails. */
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

/* Selects a listener and returns true if the sound passes the initial audibility checks.
   The format must be playable, the sound must pass its random skip and a listener must hear it above -64 dB.
   A location that forces audibility or adds output without a position bypasses the range and loudness checks.
   The rate limit and final gain can still prevent playback. The optional reason is an e_sound_start_failure. */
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
			real skip_roll = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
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

					// The search takes distance as the range limit and replaces it with the listener distance.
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

// Creates a playing sound and returns its index, or NONE for a silent result or a full pool.
// Selects the first chunk and schedules its arrival at the listener. The delay uses the square root
// of the distance returned by sound_source_get_listener_distance. For a world sound this gives the
// distance in world units. For a listener-relative sound it takes the square root of a length.
// Effect routing can change the request even on allocation failure.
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
		sound_effect_set_request_routing(tag_index, (s_sound_effect_request *)state);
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
			sound->pitch = sound_definition_random_pitch(definition, &g_random_seeds->seed);
			*(long *)&sound->gain = gain;
			sound->seed = g_random_seeds->seed;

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

			// A controller waits until all of its sounds are ready to start.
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
			sound->synch_count = NONE;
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

			// Use the requested permutation or choose one by rate limit stage or pitch.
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
// Reads the request as an s_sound_play_state and may change its effect routing.
// An unavailable system leaves the optional reason, an e_sound_start_failure, untouched.
// @retail 0x125f70
long sound_playback_start(long definition_index, s_looping_detail_request *request, long *reason)
{
	long result = NONE;
	long listener_index;

	if (sound_system_available() && sound_can_be_heard((s_sound_play_state *)request, definition_index, &listener_index, reason))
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
			result = sound_playback_new(definition_index, listener_index, (s_sound_play_state *)request, rate_limit_stage);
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
	SOUND_WMA_CODEC->output_capacity = g_current_game->game_type == _game_loop_state_main_menu ?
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
// Pauses the sound system, resumes it or forgets the pause (e_sound_pause_request).
// Pause and resume affect streams whose sound class allows a pause. They also affect both impulse buffers,
// which repeat sound effect curves. Clearing pause after a load only changes the pause flag.
// A request that leaves the flag unchanged does nothing.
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

/* Deletes the sound effects and stops the sounds that play once, including overlapping loop intros and endings. */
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

/* an entry of g_sound_voice_pool (sound_voice_sharing.cpp) */
struct s_driver_voice_index_view
{
	word identifier;
	short buffer_index;
	byte unknown04[0x6c - 4];
};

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
	long driver_index = NONE;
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
		driver_index = sound_voice_find_or_create((s_voice_playing_sound const *)sound);
		if (driver_index != NONE)
			buffer_index = ((s_driver_voice_index_view *)g_sound_voice_pool->data)[driver_index & k_record_pool_index_mask].buffer_index;
	}
	if (buffer_index == NONE && ((sound->sound_flags & _sound_flag_positional) || (char)sound->requested_buffer_index != NONE))
		return false;
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_sound_system_globals;
	voice->buffer_index = buffer_index;
	voice->channel_index = channel;
	voice->driver_voice_index = driver_index;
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

// Where a voice is and how much of its sound is blocked, for sound_driver_voice_update. The rates limit this frame's
// changes. This view of s_sound_driver_voice_parameters in sound_driver_voices_and_fades.cpp has the reverb gain as a
// real, to which playback adds the portal loss.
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

// Sends a voice's position relative to the listener, its obstruction by walls and its occlusion by doors to the
// driver. attenuation holds the obstruction, portal loss and occlusion from 0 to 1 in i, j and k, or is NULL without
// a test result. The portal loss lowers the reverb gain. If a sound without a position asks for portal attenuation,
// the occlusion lowers its source scale instead.
// @retail 0x129790
void sound_voice_update_position(short voice_index, vector3f const *attenuation)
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
			// A shared voice can already have its position for this frame.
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

				// A newly placed buffer takes its settings immediately.
				if (first_update)
					sound_driver_voice_force_update(SOUND_DRIVER_GLOBALS->voices + voice->buffer_index);
				s_sound_definition *definition = sound_definition_get(sound->definition_index);
				s_sound_driver_voice_parameters parameters;
				parameters.position = position;

				// The sound class scales obstruction, portal loss and occlusion.
				if (attenuation)
				{
					short class_index = definition->sound_class_index;
					real scale = sound_class_by_index(class_index)->obstruction_attenuation_scale;
					real gain = 1.0f - attenuation->j * scale;
					parameters.obstruction = PIN(attenuation->i * scale, 0.0f, 1.0f);
					parameters.occlusion = PIN(attenuation->k * scale, 0.0f, 1.0f);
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

				// The driver treats a listener in the cluster's fog zone as submerged.
				dword flags;
				if (listener->is_in_cluster_zone != 0)
					flags = _sound_driver_voice_submerged_flag;
				else
					flags = 0;
				parameters.flags = flags | _sound_driver_voice_valid_flag;
				sound_driver_voice_update(voice->buffer_index, &parameters);
			}
		}
		break;
	case _sound_spatialization_none:
		// Plain output applies the cluster loss to the source scale.
		if (SOUND_FLAG(sound->location.flags, _sound_location_attenuates_across_portals_bit))
		{
			if (attenuation)
			{
				real scale = sound_class_by_index(sound_definition_get(sound->definition_index)->sound_class_index)->obstruction_attenuation_scale;
				sound->location.scale *= 1.0f - PIN(attenuation->k * scale, 0.0f, 1.0f);
			}
			// Without a test result, a sound in another structure BSP gets zero scale.
			else if (SOUND_SPATIAL_FIELD(sound, short, location.bsp_index) != g_scenario_loaded_structure)
				sound->location.scale = 0.0f;
		}
		break;
	}
}

// Updates the position of each unpaused voice that has a buffer or channel, with its obstruction result or NULL where
// none was gathered. The values are listed by voice buffer and by channel, as sound_voices_gather_obstruction_tests
// fills them.
// @retail 0x129380
void sound_voices_apply_obstruction(vector3f const *const *voice_values, vector3f const *const *channel_values)
{
	for (long voice_index = 0; voice_index < SOUND_SYSTEM->playback_voice_count; voice_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)voice_index];
		if (voice->sound_index != NONE && !voice->stream_reset)
		{
			if (voice->buffer_index != NONE)
				sound_voice_update_position((short)voice_index, voice_values[voice->buffer_index]);
			else if (voice->channel_index != NONE)
				sound_voice_update_position((short)voice_index, channel_values[voice->channel_index]);
		}
	}
}

// Stops finished sounds, sounds that require a lost source and starts superseded by a later rate limit
// stage. Losing the selected listener without finding a replacement starts a two-second fade out.
// Finding a listener again starts a half-second fade in.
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

		// The update skips paused streams. A stop request waits for the last chunk to drain.
		if (voice_index != NONE && g_sound_voices[voice_index].stream_reset)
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

			// The sound fades when it loses or regains its listener.
			long listener = sound_source_find_listener(location, maximum, NULL);
			if (listener == NONE)
			{
				if (!TEST_FIELD_BIT(sound->playback_flags.has_no_listener))
				{
					sound_playbacks_crossfade(_sound_fade_linear, NONE, sound_index, k_listener_lost_fade_seconds);
					sound->playback_flags.has_no_listener = true;
				}
			}
			else
			{
				sound->listener_index = (char)listener;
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

// Assigns channels to voices and gathers obstruction tests until the list fills. Stops sounds that get no channel.
// World sounds that need obstruction tests share a test per buffer. Plain sounds with a listener that need
// portal attenuation in the loaded structure get a cluster test per channel.
// @retail 0x129100
void sound_voices_gather_obstruction_tests(s_voice_position_batch *batch, vector3f **buffers, vector3f **channels)
{
	dword tested_buffers[k_tested_buffer_words];

	memset(tested_buffers, 0, sizeof(tested_buffers));
	for (long i = 0; i < SOUND_SYSTEM->playback_voice_count; i++)
	{
		if (batch->count == k_maximum_obstruction_tests)
			break;
		s_sound_voice *voice = &g_sound_voices[(short)i];
		if (voice->sound_index == NONE || voice->stream_reset || !sound_voice_ensure_channel((short)i))
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);

		// The location is read through separate views and byte addresses to match the original's code.
		s_sound_location_source *source = (s_sound_location_source *)&sound->location;
		byte *location = (byte *)&sound->location;
		s_sound_location_flags_view *location_flags = (s_sound_location_flags_view *)&sound->location;
		bool test_position = source->spatialization == _sound_spatialization_in_world &&
			!TEST_FIELD_BIT(sound->playback_flags.has_no_listener) &&
			!TEST_FIELD_BIT(location_flags->ignores_obstruction) && !TEST_FIELD_BIT(sound->location.is_ambient);
		bool test_cluster_gain = source->spatialization == _sound_spatialization_none &&
			!TEST_FIELD_BIT(sound->playback_flags.has_no_listener) &&
			SOUND_FLAG(*(word *)location, _sound_location_attenuates_across_portals_bit) &&
			SOUND_SPATIAL_FIELD(sound, short, location.bsp_index) == g_scenario_loaded_structure;
		if (test_position)
		{
			// Voices sharing a buffer also share one path to the listener.
			short buffer = voice->buffer_index;
			if (buffer == NONE || (tested_buffers[buffer >> k_bit_vector_dword_shift] & (1 << (buffer & k_bit_vector_dword_mask))))
				continue;
			sound_buffer_mark_tested(tested_buffers, buffer);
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
			buffers[voice->buffer_index] = &entry->result;
		}
		else if (test_cluster_gain && voice->channel_index != NONE)
		{
			// A plain channel needs only its cluster gain, without a collision trace.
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
			channels[voice->channel_index] = &entry->result;
		}
	}
}

#undef SOUND_SPATIAL_FIELD

// Assigns voices to loaded sounds when due and stops those that get none. If the first chunk is missing, the
// class says whether the sound stops or waits. A sound with waits_for_chunk always waits.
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
			short mode = TEST_FIELD_BIT(pending->playback_flags.waits_for_chunk) ? _sound_class_pending_wait :
				sound_class_by_index(definition->sound_class_index)->pending_mode;
			switch (mode)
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
// Computes distance and direction gain for plain and positional output. A positioned sound using only plain
// output adds that gain to *gain. A location with adds_nonspatial_output adds plain output with the class's
// nonspatial_gain. The source can adjust the result.
// @retail 0x129aa0
void sound_voice_spatialize(short voice_index, long *gain, s_looping_channel_spatialization *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_looping_channel_spatialization *spatial_state = spatialization;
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

			// Plain output folds the distance and cone gain into the sound itself.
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
		// A change between known outputs uses a crossfade.
		if (voice->previous_output_flags != voice->output_flags)
		{
			/* The old start time is subtracted here, not added. So once the clock is past the first second,
			   a crossfade that interrupts another starts from the beginning. */
			long fade_remainder = k_sound_output_crossfade_milliseconds - voice->crossfade_start_time;
			voice->crossfade_start_time = current_time - PIN(fade_remainder - current_time, 0,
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

	// The extra plain output has its own class gain.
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
		s_looping_channel_spatialization adjusted_state = *spatial_state;
		if (sound->source->spatialize(sound->object_index, sound->definition_index,
			(s_sound_source_view const *)&sound->marker, (s_sound_spatialization_view *)&adjusted_state))
			*spatial_state = adjusted_state;
	}
}
#pragma inline_depth()

void sound_voices_update_output(void);

// Keeps the voices and streams going while the game waits, at most once in the time of a tick.
// @retail 0x125d60
void sound_system_update_while_waiting(void)
{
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

/* Stops all sounds and disables the sound system until sound_system_reset_for_map.
   If playback is available and unpaused and at least one sound exists, first requests a 0.3-second
   fade out and waits 300 milliseconds. Only a running game advances the fade during the wait. */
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

			// Keep feeding streams until 300 ms have passed since the shutdown timer started.
		// The fade starts on its first update and can still be in progress at the deadline.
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

/* One-shot sounds clear the settings and effects by offset. The loop in looping_sounds.cpp
   groups the same fields in s_looping_channel_properties for its two initializers. */
struct s_sound_channel_settings
{
	dword flags;
	long sample_rate_index;	/* e_sound_sample_rate */
	real pitch;
	long gain_bits;
	short sound_class;
	short mixbin;
	long level_offset;
	long nonspatial_gain;
	long left_gain;
	long right_gain;
	short output_voice_index;
	byte unknown26[2];
	long voice_gain;
	long controller_index;
	dword routing_flags;	/* e_channel_property_flag */
	short speaker_mode;
	byte unknown36[2];
	long speaker_gains[k_sound_corner_speaker_count];
	s_looping_effect_playback playback_effects;
	s_looping_impulse_parameters impulse_parameters;
};
CHECK_SIZE(s_sound_channel_settings, 0x478);
CHECK_OFFSET(s_sound_channel_settings, routing_flags, 0x30);
CHECK_OFFSET(s_sound_channel_settings, playback_effects, 0x48);
CHECK_OFFSET(s_sound_channel_settings, impulse_parameters, 0x468);

// Starts or updates the channel of a sound that plays once and queues its chunks.
// For a positional sound, the starting pitch includes the Doppler shift in cents from its controller
// or listener, scaled by the output mix and the class. Later updates compute the pitch again but
// tell the driver to keep the starting pitch. looping_sound_feed_voice feeds looping tracks.
// @retail 0x128ca0
void sound_voice_update_one_shot(short voice_index, s_decibels output_gain, s_looping_channel_spatialization const *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	s_sound_channel_settings settings;
	/* The two parts are cleared separately to match the original's code. */
	settings.flags = 0;
	memset((byte *)&settings + offsetof(s_sound_channel_settings, sample_rate_index), 0,
		offsetof(s_sound_channel_settings, routing_flags) - offsetof(s_sound_channel_settings, sample_rate_index));
	settings.routing_flags = 0;
	memset((byte *)&settings + offsetof(s_sound_channel_settings, speaker_mode), 0,
		sizeof(s_sound_channel_settings) - offsetof(s_sound_channel_settings, speaker_mode));

	// The source scale interpolates the playback parameters. The random pitch and gain were drawn at startup.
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
		(s_looping_channel_properties *)&settings);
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
			c_synchronized_sound_group *controller =
				(c_synchronized_sound_group *)((s_record_pool *)g_looping_sound_controllers)->data +
				(sound->one_shot_controller_index & k_record_pool_index_mask);
			// The address of doppler_pitches is made from bytes to match the original's code.
			doppler_pitch = controller->owner_handle != NONE ? ((real *)((byte *)controller +
				offsetof(c_synchronized_sound_group, doppler_pitches)))[sound->listener_index] : 0.0f;
		}
		else
			doppler_pitch = sound_listener_get_doppler_pitch(sound->listener_index, &sound->location.spatial);
		settings.pitch += sound_class->doppler_scale * spatialization->doppler_scale * doppler_pitch;
	}

	// Start the channel and its impulse once. Later updates follow the playing permutation.
	if (!(bool)((sound->flags >> _sound_playback_channel_initialized_bit) & 1))
	{
		s_decibels start_gain;
		start_gain = s_decibels((real)selected_permutation->gain);
		start_gain = start_gain + total_gain;
		settings.gain_bits = decibels_pin(*(long *)&start_gain);
		sound_driver_channel_prepare(g_sound_voices[voice_index].channel_index, (s_looping_channel_properties *)&settings,
			&settings.playback_effects);
		sound_driver_trigger_impulse(&settings.impulse_parameters);
		sound_voice_queue_chunk(voice_index, selected_permutation, sound->chunk_index);
		char unstarted_count = NONE;
		if (sound->one_shot_controller_index != NONE)
		{
			// Record how many members were waiting when this sound became ready.
			c_synchronized_sound_group *synch_controller =
				(c_synchronized_sound_group *)((s_record_pool *)g_looping_sound_controllers)->data +
				(sound->one_shot_controller_index & k_record_pool_index_mask);
			if (synch_controller->owner_handle != NONE)
			{
				unstarted_count = synch_controller->synch_count;
				synch_controller->synch_count--;
				synch_controller->synch_playback = false;
			}
			sound->synch_count = unstarted_count;
		}
		sound->flags |= 1 << _sound_playback_channel_initialized_bit;
	}
	else if (voice->permutation)
	{
		s_decibels update_gain;
		update_gain = s_decibels((real)voice->permutation->gain);
		update_gain = update_gain + total_gain;
		settings.gain_bits = decibels_pin(*(long *)&update_gain);
		sound_driver_channel_update(g_sound_voices[voice_index].channel_index, (s_looping_channel_properties *)&settings,
			&settings.playback_effects, true);
	}

	// Queue the pending chunk once loaded, then request the next one.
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

// Updates each active channel and reports the permutation and playback time to the source if requested.
// A fading-out sound stops when its fade and location gains sum to -64 dB or less.
// @retail 0x1293f0
void sound_voices_update_output(void)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;
	long master_gain = sound_gain_to_decibels(sound_system->master_fade);
	sound_driver_get_channel_usage((s_sound_driver_channel_usage *)sound_system);
	for (long voice_index = 0; voice_index < SOUND_SYSTEM->playback_voice_count; voice_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)voice_index];
		if (voice->sound_index == NONE || voice->stream_reset)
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
		s_looping_channel_spatialization spatial_state;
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
static inline s_camera_observer_view *local_player_state(long local_index)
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
PRIVATE __forceinline bool location_point_in_cluster_zone(s_location const *location, point3f const *point)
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

// Places each local listener at the camera and optionally sends the two reverbs to the driver. In the following view,
// a player in a vehicle seat hears from between the camera and the unit's head, by the seat's blend.
// The driver's own listener stays at the origin, because sounds are sent to it relative to their listener.
// An empty player slot keeps its listener's active flag.
// The camera stores its s_location as bytes.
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
				((s_player_datum *)g_player_records->data)[g_local_player_assignments->entries[i] & k_record_pool_index_mask].unit_index : NONE;
			short mode = (short)camera_get_view_type(i);
			vector3f forward;
			vector3f up;
			point3f position;
			vector3f velocity;
			s_location location;
			if (unit_index != NONE && ((1 << camera_get_view_type(i)) & k_camera_own_unit_view_mask))
			{
				s_listener_unit const *unit = listener_unit_get(unit_index);
				s_camera_observer_view const *view = local_player_state(i);

				// In a following view the seat blends both position and facing toward the rider.
				if (unit->parent_index != NONE && unit->seat_index != NONE && mode != _camera_view_first_person)
				{
					s_listener_unit_definition const *definition =
						(s_listener_unit_definition const *)g_tag_instances[listener_unit_get(unit->parent_index)->definition_index & k_tag_index_mask].bytes;
					s_listener_seat const *seat = &definition->seats[unit->seat_index];
					point3f eye;
					unit_locate_head(unit_index, &eye);
					position.x = interpolate_linear(view->position.x, eye.x, seat->listener_blend);
					position.y = interpolate_linear(view->position.y, eye.y, seat->listener_blend);
					position.z = interpolate_linear(view->position.z, eye.z, seat->listener_blend);

					// Turn the camera axes partway toward the unit's look direction.
					quaternionf rotation;
					quaternion_from_two_directions(&rotation, &view->forward, &unit->looking);
					quaternion_blend_linear(g_real_math_identity_quaternion, &rotation, &rotation, seat->listener_blend);
					quaternion_transform_vector(&rotation, &view->forward, &forward);
					quaternion_transform_vector(&rotation, &view->up, &up);

					// Use the vehicle motion and fall back to the camera cluster outside the map.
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
				s_camera_observer_view const *view = local_player_state(i);
				forward = view->forward;
				up = view->up;
				position = view->position;
				velocity = view->velocity;
				location = *(s_location const *)view->location;
			}

			// Store velocity in the same frame the driver uses for relative positions.
			listener->active = true;
			listener->is_in_cluster_zone = location_point_in_cluster_zone(&location, &position);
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
			environments[j].scale = environment->fade;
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

/* Pointers to the results of the obstruction tests, one for each voice buffer. The clearing function matches the
   original's code. */
struct s_voice_value_table
{
	vector3f *values[k_sound_driver_voice_count];

	void clear()
	{
		memset(values, 0, sizeof(values));
	}
};

/* the same for each channel */
struct s_channel_value_table
{
	vector3f *values[k_sound_driver_channel_count];

	void clear()
	{
		memset(values, 0, sizeof(values));
	}
};

// Runs the sound system for a frame: listeners, looping sounds, playing sounds, voices and driver. A paused
// system resumes here once the game time is no longer active or no longer paused.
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
			// Paused streams restart together. Reset the timestamp so this frame does not count
			// the time since the last clock update. The clock can advance while the game waits.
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

			// The clock and listener frames update before any sounds move.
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

			// Voices share the results of each listener's obstruction tests.
			s_voice_position_batch batch;
			batch.count = 0;
			s_voice_value_table voice_values;
			s_channel_value_table channel_values;
			voice_values.clear();
			channel_values.clear();
			sound_voices_gather_obstruction_tests(&batch, voice_values.values, channel_values.values);
			long local_player_index = first_user_with_a_player();
			while (local_player_index != NONE)
			{
				sound_listener_test_voice_obstruction(local_player_index, &batch);
				local_player_index = local_player_next_inline(local_player_index);
			}
			sound_voices_apply_obstruction(voice_values.values, channel_values.values);

			// The final mix goes out before each controller synchronizes its streams.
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
