// @flags /O2 /arch:SSE /Gr
/* The core of the sound system. It starts sounds, gives them voices, updates their gain, pitch and place for
   the nearest listener each frame, and fades and stops them. A playing sound (g_sound_sources) is heard only
   while it has a voice (g_sound_voices), and a voice plays through a channel of the sound driver. */

#include "pool_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "object_tag_definitions.h"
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
#include "player_queries.h"
#include "matrix_transform.h"
#include "interpolate_linear.h"
#include "sound_listener_math.h"
#include "vector_products.h"

#define k_pi 3.14159274f
#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* Two records under one name. The first flags and the distances, cone angles and gain belong to the location
   of a playing sound (s_sound_source_location), where they override those of its class. The flags at 8 and
   0xa belong to a sound class and are read by sound_class_stops_without_source. The cone angles are
   compressed: 0xffff is half a turn. */
struct s_sound
{
	word flag0 : 1;
	word flag1 : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word override_inner_cone_angle : 1;
	word override_outer_cone_angle : 1;
	word override_outer_cone_gain : 1;
	word unknown00 : 9;
	byte unknown02[6];
	word flag8_0 : 1;
	word shares_object_voice : 1;
	word flag8_2 : 1;
	word stops_without_source : 1;
	word unknown08 : 12;
	word unknown0a_0 : 11;
	word stops_on_source_death : 1;
	word unknown0a : 4;
	byte unknown0c[0x28];
	real minimum_distance;
	real maximum_distance;
	word inner_cone_angle;
	word outer_cone_angle;
	long outer_cone_gain;
};

/* a sound class, in the sound globals (0x38 bytes); pitches are in cents */
struct s_sound_class
{
	real minimum_distance;
	real maximum_distance;
	real skip_fraction_scale;
	byte unknown0c[4];
	long gain_base;		/* decibels, as real bits */
	long gain_variance;
	short pitch_lower;
	short pitch_upper;
	real inner_cone_angle;
	real outer_cone_angle;
	long outer_cone_gain;
	byte unknown28[0x10];
};

struct s_sound_globals_classes_view
{
	byte unknown00[4];
	s_sound_class *classes;
};

/* How a sound class is made quieter while an ambience is set (16 bytes): by a gain in decibels that fades
   in, is held and fades out. The times are in seconds. */
struct s_sound_class_ducking
{
	s_decibels gain;
	real fade_in_time;
	real hold_time;
	real fade_out_time;
};

/* A sound class of the sound classes tag (sound_class_by_index, 0x5c bytes). The voice limits count the
   voices of one definition, in all and from one source; the preemption time is in milliseconds. There is
   one ducking for each ambience: 0 is a cutscene, 1 the time until ducking_end_time. */
struct s_sound_promotion_view
{
	short definition_voice_limit;
	short source_voice_limit;
	long preemption_time;
	byte unknown08[4];
	short priority;
	byte unknown0e[0xa];
	real minimum_distance;
	real maximum_distance;
	long gain_lower;
	long gain_upper;
	s_sound_class_ducking duckings[2];
	byte unknown48[0x14];
};

struct s_unknown_5c;
s_unknown_5c *sound_class_by_index(short index);

static inline s_sound_class *sound_globals_class_by_index(short class_index)
{
	return &((s_sound_globals_classes_view *)g_sound_globals_definition)->classes[class_index];
}

static inline s_decibels decibels_interpolate(s_decibels a, s_decibels b, real t)
{
	return (b.value - a.value) * t + a.value;
}

/* 0 to 0xffff as 0 to half a turn, in radians */
static inline real real_decompress_angle(long value)
{
	if (value == 0)
		return 0.f;
	if (value >= 0xffff)
		return k_pi;
	return ((0xffff - value) * 0.f + value * k_pi) * (1.f / 65535.f);
}

// Tells whether the sounds of a class must stop when their source is gone. The argument is a sound class.
// @retail 0x124f90
bool sound_class_stops_without_source(s_sound const *sound)
{
	return TEST_FIELD_BIT(sound->shares_object_voice) || TEST_FIELD_BIT(sound->stops_without_source) || TEST_FIELD_BIT(sound->stops_on_source_death);
}

// The sound's own distance comes first, then that of the definition's class: the class of the sound classes
// tag if definition flag 0x400 is set, or else the class of the sound globals.
// @retail 0x124fc0
real sound_get_minimum_distance(s_sound const *sound, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(sound->override_minimum_distance))
		return sound->minimum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & 0x400)
		return ((s_sound_promotion_view *)sound_class_by_index(definition->promotion_index))->minimum_distance;
	return sound_globals_class_by_index(definition->class_index)->minimum_distance;
}

/* As sound_get_minimum_distance, with definition flag 0x800. Marked inline to match the original's code. */
// @retail 0x125010
inline real sound_get_maximum_distance(s_sound const *sound, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(sound->override_maximum_distance))
		return sound->maximum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & 0x800)
		return ((s_sound_promotion_view *)sound_class_by_index(definition->promotion_index))->maximum_distance;
	return sound_globals_class_by_index(definition->class_index)->maximum_distance;
}

// Tells whether a sound is louder in one direction: it has cone angles of its own, or definition flag 0x1000
// is clear.
// @retail 0x125060
long sound_has_direction(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_inner_cone_angle) ||
		TEST_FIELD_BIT(sound->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & 0x1000))
	{
		return 1;
	}
	return 0;
}

// @retail 0x1250a0
real sound_get_inner_cone_angle(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_inner_cone_angle))
		return real_decompress_angle(sound->inner_cone_angle);
	return sound_globals_class_by_index(sound_definition_get(definition_index)->class_index)->inner_cone_angle;
}

// @retail 0x125120
real sound_get_outer_cone_angle(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_outer_cone_angle))
		return real_decompress_angle(sound->outer_cone_angle);
	return sound_globals_class_by_index(sound_definition_get(definition_index)->class_index)->outer_cone_angle;
}

// @retail 0x1251a0
long sound_get_outer_cone_gain(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_outer_cone_gain))
		return sound->outer_cone_gain;
	return sound_globals_class_by_index(sound_definition_get(definition_index)->class_index)->outer_cone_gain;
}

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

// Draws a gain in decibels (real bits) from the class: its base plus a random part of its variance.
// @retail 0x125260
long sound_definition_random_gain(s_sound_definition const *definition)
{
	s_sound_class *sound_class = sound_globals_class_by_index(definition->class_index);

	real volatile random_fraction = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
	return decibels_add_fraction(sound_class->gain_variance, sound_class->gain_base, &random_fraction);
}

// Draws a pitch in cents between the class's bounds.
// @retail 0x1252f0
real sound_definition_random_pitch(s_sound_definition const *definition, dword *seed)
{
	real pitch;
	s_sound_class *sound_class = sound_globals_class_by_index(definition->class_index);
	pitch = random_real_between(seed, __FILE__, __LINE__, (real)sound_class->pitch_lower, (real)sound_class->pitch_upper);
	return pitch;
}

/* the sound system's globals */

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;
extern s_record_pool *g_sound_sources;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_sound_driver_globals;

/* A sound environment the system fades in or out (0x1c bytes): the transition time in seconds, how far it
   has faded in (0 to 1), its tag, and the azimuths and scales that sound_portal_compute_angles gives. */
struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;
	real lower_azimuth;
	real upper_azimuth;
	real horizontal_scale;
	real vertical_scale;
};

/* A listener of the sound system, one per local player (0x48 bytes). The matrix is the listener's frame in
   the world; the other names view the same matrix, with velocity_scale as its scale. */
struct s_sound_listener
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte is_in_cluster_zone;
	union
	{
		transform4x3f matrix;
		struct
		{
			real velocity_scale;
			vector3f forward;
			vector3f left;
			vector3f up;
			point3f position;
		};
	};
	vector3f velocity;
};

/* The sound system's state, as these functions read it. The channel bits mark the sound driver's voice
   buffers in use. The time is in milliseconds and starts at 0 for each map. changing_pause also keeps
   sound_system_update_while_waiting out while an update runs. master_fade_delay is in milliseconds, or
   NONE while no fade out is due. */
struct s_sound_system_view
{
	byte unknown00[0x70];
	dword channel_bits[2];
	bool initialized;
	bool hardware_available;
	bool enabled;
	bool is_paused;
	byte updating_while_waiting;
	bool changing_pause;
	byte sources_updated[2];
	dword last_update_ticks;
	long time;
	s_sound_listener listeners[4];
	s_sound_environment environments[2];
	real elapsed_time;
	real master_fade;
	long master_fade_delay;
	vector3f master_fade_times;	/* delay, fade out and fade in, in seconds */
	long ambience_index;
	real ambience_fade;
	long previous_ambience_index;
	real previous_ambience_fade;
	short voice_count;
	short maximum_voice_count;
};

struct s_sound_channel_flags
{
	byte unknown00[3];
	byte flags;
};

/* a channel of the sound driver (0x34 bytes) */
struct s_sound_channel
{
	byte unknown00[0xc];
	s_sound_channel_flags state;
	byte unknown10[0x24];
};

static inline void flags_set_bit(word *flags, long bit, bool value)
{
	if (value)
		*flags |= (word)(1 << bit);
	else
		*flags &= ~(word)(1 << bit);
}

struct s_sound_permutation;

/* A voice (0x24 bytes): the sound it plays and the channel it plays on. A sound with a place in the world
   also has a driver voice, which other sounds from the same place can share, and that voice's buffer. The
   two chunks are the one playing and the one queued after it. Output flag 1 is the plain output, 2 the
   output with a position; crossfade_start_time holds the time in milliseconds as a long. */
struct s_sound_voice
{
	long sound_index;
	long driver_voice_index;
	byte definition_type;
	bool stream_reset;
	byte output_flags;
	byte previous_output_flags;
	short channel_index;
	short buffer_index;
	real playback_time;
	byte crossfade_start_time[4];
	short chunk_index;
	short next_chunk_index;
	s_sound_permutation const *permutation;
	s_sound_permutation const *next_permutation;
};

struct s_sound_reference_holder
{
	byte unknown00[8];
	long reference_index;
};

/* an entry of g_sound_cache_entries; the count here is the entry's lock count */
struct s_sound_reference
{
	byte unknown00[4];
	byte reference_count;
	byte unknown05[0xb];
};

/* The location of a playing sound. Spatialization 0 has no position, 1 is a place in the world and 2 a place
   relative to the listener. Type 0 is a point; type 1 is a column of the given height above the position. */
struct s_sound_location_source
{
	byte unknown00[2];
	char type;
	char spatialization : 4;
	char unknown03 : 4;
	byte unknown04[8];
	point3f position;
	byte unknown18[0x18];
	real height;
};

struct s_sound_definition_flags
{
	byte unknown00[4];
	byte type;
	byte format;
	byte unknown06[2];
	short pitch_range_index;
#if GAME_BUILD
	/* The level's data holds a count in this byte (2 in the first level's sounds). The original's code
	   takes any value but 0 for true; another compiler may test only the lowest bit of a bool, so the PC
	   version reads a byte. */
	byte has_pitch_ranges;
#else
	bool has_pitch_ranges;
#endif
};

struct s_sound_globals_entries_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[0xa];
		short count;
	} *pitch_ranges;
};

long g_sound_system_reference_count;
s_sound_voice *g_sound_voices;
void *g_looping_sounds;
s_record_pool *g_sound_voice_pool;
void *g_looping_sound_controllers;
void *g_sound_playback_fallback_controller;
void *g_sound_effects;
class c_wma_codec;
extern c_wma_codec g_sound_stream_wma_codec;

// The WMA codec holds its buffer at offset 0x14, NULL while there is no memory for it, and the capacity of
// its output at 0x10. sound_driver_initialize and sound_system_reset_for_map set the capacity.

void sound_cache_destroy_pools(void);
void sound_driver_dispose(void);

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

// @retail 0x125a60
long sound_system_available(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
		return 1;
	return 0;
}

// Takes back one lock from the cache entry of a chunk.
// @retail 0x125ef0
void sound_reference_release(s_sound_reference_holder *holder)
{
	s_sound_reference *reference = (s_sound_reference *)g_sound_cache_entries->data + (holder->reference_index & 0xffff);

	reference->reference_count--;
}

// Tells whether a sound has a format that can be played and permutations to choose from. Type 2 needs the
// buffer of the WMA codec; the other types need format 1.
// @retail 0x126bd0
long sound_definition_can_play(long definition_index)
{
	s_sound_definition_flags *definition = (s_sound_definition_flags *)g_tag_instances[definition_index & 0xffff].bytes;

	if ((definition->format == 1 && definition->type != 2) || (definition->type == 2 && (*(byte **)((byte *)&g_sound_stream_wma_codec + 0x14))))
	{
		if (definition->has_pitch_ranges &&
			((s_sound_globals_entries_view *)g_sound_globals_definition)->pitch_ranges[definition->pitch_range_index].count != 0)
		{
			return 1;
		}
	}
	return 0;
}

// Sets the ambience that ducks the sound classes, or NONE. An ambience that comes back while it is still the
// previous one continues with the time since it ended; sound_class_apply_ducking relies on that.
// @retail 0x1272c0
void sound_set_ambience(long ambience_index)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	if (ambience_index != sound_system->ambience_index)
	{
		if (ambience_index != NONE && ambience_index == sound_system->previous_ambience_index)
		{
			sound_system->ambience_index = sound_system->previous_ambience_index;
			sound_system->ambience_fade = sound_system->previous_ambience_fade;
			sound_system->previous_ambience_fade = 0.f;
		}
		else
		{
			sound_system->previous_ambience_index = sound_system->ambience_index;
			sound_system->ambience_index = ambience_index;
			sound_system->ambience_fade = 0.f;
			sound_system->previous_ambience_fade = 0.f;
		}
	}
}

// Marks the stream of a voice as having no more chunks to come.
// @retail 0x12a420
void sound_voice_mark_last_chunk(short voice_index)
{
	s_sound_channel_flags *state = &((s_sound_channel *)g_sound_driver_globals)[g_sound_voices[voice_index].channel_index].state;

	state->flags |= 8;
}

// Gets where a sound is for a listener: a column sounds from the listener's own height. The position is left
// alone for other types.
// @retail 0x12abe0
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position)
{
	switch (source->type)
	{
	case 0:
		*position = source->position;
		break;
	case 1:
		position->x = source->position.x;
		position->y = source->position.y;
		position->z = SOUND_SYSTEM->listeners[listener_index].position.z;
		break;
	}
}

real magnitude3d(vector3f const *v);

/* How far a sound is from a listener: 0 for a sound without a position, the square of the distance for one
   placed in the world, but the plain distance for one placed relative to the listener. A column counts on
   the ground plane only, and is FLT_MAX away from a listener above or below it. */
// @retail 0x127e20
real sound_source_get_listener_distance(long listener_index, s_sound_location_source const *source)
{
	real result;

	switch (source->spatialization)
	{
	case 0:
		result = 0.0f;
		break;
	case 1:
	{
		s_sound_listener const *listeners = SOUND_SYSTEM->listeners;
		real dz = listeners[listener_index].position.z - source->position.z;
		s_sound_listener const *listener = &listeners[listener_index];

		switch (source->type)
		{
		case 0:
		{
			real dx = listener->position.x - source->position.x;
			real dy = listener->position.y - source->position.y;

			result = dz * dz;
			result += dy * dy;
			result += dx * dx;
			break;
		}
		case 1:
		{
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
		result = magnitude3d((vector3f const *)&source->position);
		break;
	}
	return result;
}

// Marks a voice buffer of the sound driver as free again (see sound_channel_allocate).
// @retail 0x12af90
void sound_channel_clear(short channel_index)
{
	if (channel_index != NONE)
		SOUND_SYSTEM->channel_bits[channel_index >> 5] &= ~(1 << (channel_index & 31));
}

// Fills the whole words that hold a number of bits with one byte value.
// @retail 0x12afc0
void bit_vector_fill(dword *vector, long count, byte value)
{
	memset(vector, value, ((count + 31) >> 5) * sizeof(dword));
}

s_record_pool *record_pool_new_in_static_memory(long maximum_count, char const *name, long size);
void sound_cache_initialize(void);
bool looping_sound_controllers_initialize(void);
bool looping_sounds_initialize(void);
bool sound_effects_initialize(void);
struct s_sound_voice_settings;
bool sound_voices_initialize(s_sound_voice_settings const *settings);

/* How many channels, voices and driver voices to make. The bytes of per_type_voice_count are read as three
   shorts, the number of voices for each type of sound: 36, 36 and 1. */
struct s_sound_driver_counts
{
	short channels[3];
	byte per_type_voice_count[6];
	short voices;
};
bool sound_driver_initialize(s_sound_driver_counts const *counts);

/* Takes memory from the end of the game state block, aligned to 4 bytes. The block's checksum covers the size
   of each allocation. */
static __forceinline void *sound_static_allocate(long size)
{
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + size;

	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	return memory;
}

static __forceinline void sound_environment_clear(s_sound_environment *environment, real angle)
{
	environment->index = NONE;
	environment->lower_azimuth = 0.0f;
	environment->upper_azimuth = angle;
}

// Allocates the sound system, its voices and pools, and starts the driver, the first time it is called.
// @retail 0x1253d0
void sound_system_initialize(void)
{
	static s_sound_driver_counts const counts = { {40, 41, 1}, {36, 0, 36, 0, 1, 0}, 51 };
	if (g_sound_system_reference_count == 0)
	{
		s_sound_system_view *system = (s_sound_system_view *)sound_static_allocate(0x20c);
		memset(system, 0, 0x20c);
		g_sound_system_globals = (s_sound_system_clock_view *)system;
		system->hardware_available = true;
		system->changing_pause = false;
		sound_cache_initialize();
		sound_environment_clear(&SOUND_SYSTEM->environments[0], 2.0f * k_pi);
		sound_environment_clear(&SOUND_SYSTEM->environments[1], 0.0f);
		g_sound_sources = record_pool_new_in_static_memory(0x180, "sound sources", 0xbc);
		g_sound_voices = (s_sound_voice *)sound_static_allocate(0x1200);
		if (g_sound_sources && g_sound_voices)
		{
			g_sound_sources->valid = true;
			record_pool_release_all(g_sound_sources);
			memset(g_sound_voices, 0, 0x1200);
			if (looping_sound_controllers_initialize() && looping_sounds_initialize() &&
				sound_effects_initialize() && sound_voices_initialize((s_sound_voice_settings const *)&counts) &&
				sound_driver_initialize(&counts))
			{
				system = SOUND_SYSTEM;
				short voice_index = 0;
				bit_vector_fill((dword *)((byte *)system + 0x60), 0x80, 0);
				bit_vector_fill(system->channel_bits, 0x40, 0);
				for (short type = 0; type < 3; type++)
				{
					SOUND_SYSTEM->voice_count += ((short const *)counts.per_type_voice_count)[type];
					for (short i = 0; i < ((short const *)counts.per_type_voice_count)[type]; i++)
					{
						s_sound_voice *voice = &g_sound_voices[voice_index++];
						voice->sound_index = NONE;
						byte *definition_type = &voice->definition_type;
						*definition_type = (byte)type;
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
				SOUND_SYSTEM->maximum_voice_count = 0x33;
				SOUND_SYSTEM->initialized = true;
			}
		}
	}
	g_sound_system_reference_count++;
}

/* the flags of a sound class; disabled keeps the class's streams from being reset for a pause */
struct s_sound_promotion_flags
{
	byte unknown00[0xa];
	word disabled : 1;
	word unknown0a : 15;
};

struct s_sound_globals_tables_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[8];
		short first_permutation;
		short count;
	} *pitch_ranges;
	byte unknown28[4];
	struct
	{
		byte unknown00[0xc];
		short first_chunk;
		byte unknown0e[2];
	} *permutations;
	byte unknown30[0x14];
	struct
	{
		byte unknown00[8];
		long reference_index;
	} *chunks;
};

/* The channel sets of the sound system. free_bits are the idle channels and streaming_bits those that a voice
   has; first_channel and last_channel are the ranges for each type of sound. available_bits and used_bits
   are for the voice buffers. */
struct s_sound_system_channels_view
{
	dword free_bits[2];
	byte unknown08[0x38];
	long first_channel[3];
	long last_channel[3];
	dword available_bits[2];
	dword streaming_bits[2];
	byte unknown68[8];
	dword used_bits[2];
	byte unknown78[0x192];
	short channel_count;
};

// Unlocks the cached chunk that a playing sound holds.
// @retail 0x126960
void sound_playback_release_reference(s_sound_playback *sound)
{
	if (TEST_FIELD_BIT(sound->holds_reference))
	{
		long permutation_set = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		long permutation = ((s_sound_globals_tables_view *)g_sound_globals_definition)->pitch_ranges[permutation_set].first_permutation + sound->permutation_index;
		long chunk = ((s_sound_globals_tables_view *)g_sound_globals_definition)->permutations[permutation].first_chunk + sound->chunk_index;
		s_sound_reference *reference = (s_sound_reference *)g_sound_cache_entries->data + (((s_sound_globals_tables_view *)g_sound_globals_definition)->chunks[chunk].reference_index & 0xffff);

		reference->reference_count--;
		sound->holds_reference = false;
	}
}

// Tells whether the class of a voice's sound lets the voice be paused; a voice without a sound may be.
// @retail 0x129fe0
bool sound_voice_promotion_enabled(short voice_index)
{
	bool result = true;
	s_sound_voice *voice = g_sound_voices + voice_index;
	long sound_index = *(long const volatile *)&voice->sound_index;

	if (sound_index != NONE)
	{
		s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (sound_index & 0xffff);
		char promotion_index = sound_definition_get(sound->definition_index)->promotion_index;

		if ((promotion_index < 0 ? 0 : (promotion_index > 0x35 ? 0x35 : promotion_index)) == promotion_index)
		{
			short const &argument = promotion_index;
			result = !TEST_FIELD_BIT(((s_sound_promotion_flags *)sound_class_by_index(argument))->disabled);
		}
	}
	return result;
}

static inline bool sound_channel_bit_is_set(dword const *bits, long index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

// Takes a free voice buffer of the sound driver and marks it as used, or returns NONE.
// @retail 0x12af10
short sound_channel_allocate(void)
{
	short channel_count = ((s_sound_system_channels_view *)g_sound_system_globals)->channel_count;
	short result = NONE;

	for (short i = 0; i < channel_count; i++)
	{
		if (sound_channel_bit_is_set(((s_sound_system_channels_view *)g_sound_system_globals)->available_bits, i) &&
			!sound_channel_bit_is_set(((s_sound_system_channels_view *)g_sound_system_globals)->used_bits, i))
		{
			((s_sound_system_channels_view *)g_sound_system_globals)->used_bits[i >> 5] |= 1 << (i & 31);
			result = i;
			break;
		}
	}
	return result;
}

/* the sound driver's streams, one per channel (g_sound_driver_globals) */
struct s_sound_driver_streams_view
{
	byte unknown00[0xc];
	s_sound_stream streams[1];
};

#define SOUND_DRIVER_STREAMS ((s_sound_driver_streams_view *)g_sound_driver_globals)

/* a permutation of a pitch range (16 bytes) */
struct s_sound_permutation
{
	byte unknown00[4];
	char gain;	/* decibels added to the playing sound's gain */
	byte unknown05[7];
	short first_chunk;
	short chunk_count;
};

/* The tables of the sound globals, as the chunk lookups read them. A sound has pitch ranges, a pitch range
   has permutations and a permutation has chunks, each a run in its table. */
struct s_sound_globals_chunks_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[8];
		short first_permutation;
		short count;
	} *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[0x14];
	s_sound_chunk *chunks;
};

#define SOUND_GLOBALS_CHUNKS ((s_sound_globals_chunks_view *)g_sound_globals_definition)

/* What sound_cache_chunk_acquire_page returns. Its flags are 1 to wait for the chunk, 2 to load it if it is
   not in the cache and 4 to lock it. */
union s_sound_cache_request_result
{
	dword value;
	struct
	{
		dword loading : 1;
		dword loaded : 1;
		dword locked : 1;
		dword unknown03 : 29;
	};
};

/* Loads the first chunk of a sound's first permutation ahead of time. */
// @retail 0x125f10
void sound_definition_request_first_chunk(long definition_index)
{
	if (definition_index != NONE)
	{
		s_sound_definition *definition = sound_definition_get(definition_index);

		if (definition->pitch_range_count)
		{
			if (SOUND_GLOBALS_CHUNKS->pitch_ranges[definition->pitch_range_base].count != 0)
			{
				long permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[definition->pitch_range_base].first_permutation;
				long chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk;

				sound_cache_chunk_acquire_page(definition_index, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 2);
			}
		}
	}
}

// Locks the cached chunk that a playing sound is at, once.
// @retail 0x1268e0
void sound_playback_acquire_reference(s_sound_playback *sound)
{
	if (!TEST_FIELD_BIT(sound->holds_reference))
	{
		s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
		long permutation_set;
		long permutation;
		long chunk;

		flags->holds_reference = true;
		permutation_set = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[permutation_set].first_permutation + sound->permutation_index;
		chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk + sound->chunk_index;
		sound_cache_chunk_acquire_page(NONE, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 4);
	}
}

// Moves a playing sound to a chunk and unlocks the one it held.
// @retail 0x1286b0
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index, short chunk_index)
{
	s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (sound_index & 0xffff);

	sound_playback_release_reference(sound);
	sound->definition_index = definition_index;
	sound->pitch_range_index = pitch_range_index;
	sound->permutation_index = permutation_index;
	sound->chunk_index = chunk_index;
}

/* Queues a chunk on a voice's stream and locks it: as the current one if the voice has none, or else as the
   one to follow, in place of the chunk that was queued. */
// @retail 0x129f20
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_chunk *chunks = SOUND_GLOBALS_CHUNKS->chunks;
	s_sound_chunk *chunk = &chunks[permutation->first_chunk + chunk_index];

	if (voice->next_permutation)
	{
		s_sound_chunk *next_chunk = &chunks[voice->next_permutation->first_chunk + voice->next_chunk_index];
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(next_chunk->cache_index);

		entry->lock_count--;
		voice->next_chunk_index = NONE;
	}
	sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], chunk);
	sound_cache_chunk_acquire_page(NONE, chunk, 4);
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

	if (voice->channel_index != NONE && !voice->stream_reset && sound_voice_promotion_enabled(voice_index))
	{
		sound_stream_reset(&SOUND_DRIVER_STREAMS->streams[voice->channel_index]);
		voice->stream_reset = true;
	}
}

long sound_format_duration_to_bytes(long encoding, long compression, long sample_rate_index, real duration);
long sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation);
void sound_driver_reset_channel(long channel_index, long offset);

/* Restarts a stream that sound_voice_reset_stream stopped, from where it had played to: at its place in the
   current chunk and with its chunks queued again. */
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
			long offset = sound_format_duration_to_bytes((char)definition->format, (char)definition->type, (char)definition->sample_rate_index, voice->playback_time);

			offset -= sound_permutation_chunks_size(voice->chunk_index, voice->permutation);
			sound_driver_reset_channel(voice->channel_index, offset);
			sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], &SOUND_GLOBALS_CHUNKS->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			if (voice->next_permutation)
				sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], &SOUND_GLOBALS_CHUNKS->chunks[voice->next_permutation->first_chunk + voice->next_chunk_index]);
		}
		voice->stream_reset = false;
	}
}

struct s_permutation_group;
long sound_permutation_next_chunk(s_permutation_group *group, short index);
real sound_driver_channel_playback_rate(long channel_index, long mode);

/* Moves a voice on to its queued chunk once its stream has played the current one, and advances its play
   time, which starts again after a permutation's last chunk. A stream's state is 3 with two chunks to play, 2
   with one, and less when it runs out. */
// @retail 0x12a450
void sound_voice_update_chunks(short voice_index)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];

	if (voice->channel_index != NONE && !voice->stream_reset && voice->permutation)
	{
		short queued = SOUND_DRIVER_STREAMS->streams[voice->channel_index].state;

		if (voice->next_permutation && queued < 3)
		{
			s_sound_globals_chunks_view *tables = SOUND_GLOBALS_CHUNKS;
			s_sound_chunk *chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			s_sound_cache_request_result result;

			sound_reference_release((s_sound_reference_holder *)chunk);
			if ((short)sound_permutation_next_chunk((s_permutation_group *)voice->permutation, voice->chunk_index) == NONE)
				voice->playback_time = 0.0f;
			voice->permutation = voice->next_permutation;
			voice->chunk_index = voice->next_chunk_index;
			voice->next_permutation = NULL;
			voice->next_chunk_index = NONE;
			chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			result.value = sound_cache_chunk_acquire_page(NONE, chunk, 0);
			if (!TEST_FIELD_BIT(result.loaded))
				queued = 0;
		}
		if (voice->permutation && queued < 2)
		{
			sound_reference_release((s_sound_reference_holder *)&SOUND_GLOBALS_CHUNKS->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			voice->permutation = NULL;
			voice->chunk_index = NONE;
		}
		if (SOUND_DRIVER_STREAMS->streams[voice->channel_index].state > 0)
		{
			s_sound_playback *sound = (s_sound_playback *)g_sound_sources->data + (voice->sound_index & 0xffff);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);

			voice->playback_time += sound_driver_channel_playback_rate(voice->channel_index, (char)definition->sample_rate_index) * SOUND_SYSTEM->elapsed_time;
		}
	}
}

/* the part of the globals that names the sound mix tag */
struct s_globals_sound_view
{
	byte unknown00[0x14];
	long sound_mix_index;
};

/* The sound mix tag: the levels and settings of the effects processor, and the times of the master fade. */
struct s_sound_mix_view
{
	byte unknown00[0x18];
	dword levels_a[2];
	dword levels_b[2];
	byte settings[0x20];
	vector3f master_fade_times;
};

void __stdcall sound_driver_apply_mix(dword const *levels_a, dword const *levels_b, void const *settings);

/* Applies the sound mix that the globals name to the sound driver and the master fade. */
// @retail 0x125df0
void sound_mix_apply(void)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_globals_sound_view *header = (s_globals_sound_view *)(globals->header ? globals->header_alt : NULL);
	long sound_mix_index = header->sound_mix_index;

	if (sound_mix_index != NONE)
	{
		s_sound_mix_view *sound_mix = (s_sound_mix_view *)g_tag_instances[sound_mix_index & 0xffff].bytes;

		sound_driver_apply_mix(sound_mix->levels_a, sound_mix->levels_b, sound_mix->settings);
		SOUND_SYSTEM->master_fade_times.i = sound_mix->master_fade_times.i;
		SOUND_SYSTEM->master_fade_times.j = sound_mix->master_fade_times.j;
		SOUND_SYSTEM->master_fade_times.k = sound_mix->master_fade_times.k;
	}
}

// @retail 0x1290d0
void sound_voices_update_chunks(void)
{
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
		sound_voice_update_chunks(i);
}

void sound_voice_release(long voice_index);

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
		chunks = SOUND_GLOBALS_CHUNKS->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->next_permutation->first_chunk + voice->next_chunk_index].cache_index);
		entry->lock_count--;
		voice->next_permutation = NULL;
	}
	if (voice->permutation)
	{
		chunks = SOUND_GLOBALS_CHUNKS->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->permutation->first_chunk + voice->chunk_index].cache_index);
		entry->lock_count--;
		voice->permutation = NULL;
	}
	if (voice->channel_index != NONE)
	{
		short channel_index;

		sound_stream_flush(&SOUND_DRIVER_STREAMS->streams[voice->channel_index]);
		channel_index = voice->channel_index;
		((s_sound_system_channels_view *)g_sound_system_globals)->streaming_bits[channel_index >> 5] &= ~(1 << (channel_index & 31));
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

/* Counts a start against a sound's rate limit; true while the sound must not start. Each stage has a counter
   that falls by one for each millisecond and rises by the stage's increment. When it passes the stage's
   threshold, the next stage counts the start instead. A stage that is reached blocks starts at its own or a
   lower stage for its duration in seconds. The stage goes to *stage_index, or NONE without a limit. */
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

		if (limit->end_time <= sound_system->time)
		{
			limit->active_stage_index = NONE;
			limit->end_time = 0;
		}
		elapsed = sound_system->time - limit->previous_check_time;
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
		*stage_index = i;
		result = i <= limit->active_stage_index && sound_system->time < limit->end_time;
		if (i >= limit->active_stage_index && !result)
		{
			limit->active_stage_index = i;
			limit->end_time = (long)(limit->stages[i].duration * 1000.0f + sound_system->time);
		}
		limit->previous_check_time = sound_system->time;
	}
	else
	{
		*stage_index = NONE;
	}
	return result;
}

/* Asks the source of a playing sound where it is now. When the source is gone, source_updated is set and the
   sound may go on where it last was only if it is a one-shot sound (state 0) whose class does not stop
   without a source. States 1 to 4 (the mask 0x1e) are the sounds of a looping sound's tracks. */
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
		if (!((1 << SOUND_PLAYBACK_GET(sound_index)->state) & 0x1e) &&
			!sound_class_stops_without_source((s_sound const *)sound_class_by_index(definition->promotion_index)))
		{
			result = true;
			flags->source_updated = true;
		}
		else
		{
			result = false;
			flags->source_updated = true;
		}
	}
	return result;
}

/* Asks the source only once the sound has started, or while the system is paused. */
static __forceinline bool sound_playback_refresh_source(long sound_index, s_sound_playback *sound, s_sound_playback_flags *flags)
{
    bool result = true;
    s_sound_source_callbacks const *callbacks = sound->source;
    if (callbacks && callbacks->update && (sound->start_time < SOUND_SYSTEM->time || SOUND_SYSTEM->is_paused))
        result = sound_playback_update_source(sound_index, callbacks, flags);
    return result;
}

// Updates where a playing sound is; false when it has to stop because its source is gone.
// @retail 0x127fc0
bool sound_playback_update_location(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
	bool result = true;
	if (!TEST_FIELD_BIT(flags->has_distance_delay) && !TEST_FIELD_BIT(flags->source_updated))
		result = sound_playback_refresh_source(sound_index, sound, flags);
	return result;
}

/* Gains in decibels run from -64 (silence) to 0 and are mostly held as real bits in longs. */

long sound_definition_gain_lower(s_sound_definition const *definition);
long sound_definition_gain_upper(s_sound_definition const *definition);
real sound_decibels_to_gain(real decibels);
long sound_gain_to_decibels(real gain);

/* A sound class's gain in decibels: its fade, plus the ducking of the current ambience as it comes in and of
   the previous one as it goes out. The two indices are the same when an ambience came back; the difference of
   the two times is then how long it was away, and the ducking goes on from where its release had got to.
   Classes with their fade flag set are not ducked. */
// @retail 0x127010
long sound_class_apply_ducking(short class_index)
{
	s_decibels gain = g_sound_class_fades[class_index].current;

	if ((byte)~g_sound_class_fades[class_index].flags & 1)
	{
		s_sound_promotion_view *sound_class = (s_sound_promotion_view *)sound_class_by_index(class_index);
		s_sound_system_view *sound_system = SOUND_SYSTEM;

		if (sound_system->previous_ambience_index != NONE && sound_system->ambience_index == sound_system->previous_ambience_index)
		{
			real elapsed = sound_system->ambience_fade - sound_system->previous_ambience_fade;
			s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

			if (elapsed > ducking->hold_time)
			{
				if (ducking->fade_in_time >= 0.001f)
				{
					if (ducking->fade_out_time >= 0.001f && ducking->fade_out_time + ducking->hold_time > elapsed)
					{
						real overlap = ducking->fade_out_time * ((elapsed - ducking->hold_time) / ducking->fade_in_time);
						real t = 1.0f > (sound_system->ambience_fade - elapsed + overlap) / ducking->fade_in_time
							? (sound_system->ambience_fade - elapsed + overlap) / ducking->fade_in_time
							: 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
					}
					else
					{
						real time = (sound_system->ambience_fade - elapsed) / ducking->fade_in_time;
						real t = 1.0f > time ? time : 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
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
			if (sound_system->previous_ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->previous_ambience_index];

				if (ducking->fade_out_time >= 0.001f)
				{
					/* The hold time alone is divided by the fade time, so the release always takes one
					   second and starts after that quotient. This is how the original does it. */
					real time = sound_system->previous_ambience_fade - ducking->hold_time / ducking->fade_out_time;
					real t = 0.0f > time ? 0.0f : (time > 1.0f ? 1.0f : time);

					gain = gain + decibels_interpolate(ducking->gain, s_decibels(0ul), t);
				}
			}
			if (sound_system->ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

				if (ducking->fade_in_time >= 0.001f)
				{
					real time = sound_system->ambience_fade / ducking->fade_in_time;
					real t = 1.0f > time ? time : 1.0f;

					gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
				}
			}
		}
	}
	return *(long *)&gain;
}

/* The same as decibels_add, but reads both values in place. */
static inline long decibels_sum(long const &a, long const &b)
{
	real result = *(real const *)&a + *(real const *)&b;

	return *(long *)&result;
}

/* Declared inline to match the original's code. */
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
	long class_gain = sound_class_apply_ducking(definition->promotion_index);

	s_decibels sum = *(s_decibels *)&interpolated_decibels + (*(s_decibels *)&class_gain + *(s_decibels *)&gain);

	return *(long *)&sum;
}

struct s_looping_track_sound;

// Asks the sound cache for the chunk a playing sound is at, and locks it; true once it is loaded. The address
// of the parameter is taken to match the original's code.
// @retail 0x125e60
long __stdcall sound_playback_request_chunk(s_looping_track_sound *track)
{
	s_looping_track_sound *const *reference = &track;
	s_sound_playback *sound = (s_sound_playback *)*reference;
	long permutation_set = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
	long permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[permutation_set].first_permutation + sound->permutation_index;
	long chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk + sound->chunk_index;
	s_sound_cache_request_result result;

	result.value = sound_cache_chunk_acquire_page(sound->definition_index, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 2);
	if (result.value & 3)
		sound_playback_acquire_reference(sound);
	return result.loaded;
}

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

/* How loud a sound is at a distance, as linear gain: 1 inside its minimum distance, then falling as the
   inverse of the distance and linearly to nothing at its maximum distance. */
// @retail 0x12ac20
real sound_get_distance_gain(long definition_index, s_sound const *sound, real distance)
{
	real minimum_distance;
	real maximum_distance;
	real gain;

	/* Written this way to match the original's code: the first call is inline, the second is not. */
	if (sound_get_minimum_distance(sound, definition_index) > 0.001f)
	{
#pragma inline_depth(0)
		minimum_distance = sound_get_minimum_distance(sound, definition_index);
#pragma inline_depth()
	}
	else
	{
		minimum_distance = 0.001f;
	}
	maximum_distance = sound_get_maximum_distance(sound, definition_index);

	gain = real_inverse_lerp_clamped(maximum_distance, minimum_distance, distance, false);

	return (minimum_distance / MAXIMUM(minimum_distance, distance)) * gain;
}

real vector3f_normalize_get_length(vector3f *vector);
real unit_vector3f_angle_between(vector3f const *a, vector3f const *b);

// Gets how loud a sound is, as linear gain, from its distance and from the angle between its direction and
// the way to the listener: full inside the inner cone, down to the outer cone gain outside the outer cone.
// The offset is the sound's position in the listener's frame. Bit 9 of the location's flags turns the result
// around, so that the sound is loudest where it would be silent.
// @retail 0x12ad30
real sound_get_position_gain(s_sound const *sound, vector3f const *offset, long definition_index, vector3f const *direction)
{
#if GAME_BUILD
	/* The original rounds this sum at each step and takes the root of the rounded value. Other lengths add
	   their products unrounded, so the PC version keeps the sum in a variable here. */
	real offset_length_squared = length_sq3f(offset);
	real distance_gain = sound_get_distance_gain(definition_index, sound, (real)sqrt(offset_length_squared));
#else
	real distance_gain = sound_get_distance_gain(definition_index, sound, (real)sqrt(length_sq3f(offset)));
#endif
	real cone_gain = 1.0f;
	if ((TEST_FIELD_BIT(sound->override_inner_cone_angle) || TEST_FIELD_BIT(sound->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & 0x1000)) &&
		!(fabs(distance_gain) < 0.0001f) &&
		offset->j * offset->j + offset->k * offset->k + offset->i * offset->i >= 0.001f * 0.001f)
	{
		vector3f reverse = *offset;
		reverse.i = 0.0f - reverse.i;
		reverse.j = 0.0f - reverse.j;
		reverse.k = 0.0f - reverse.k;
		if (vector3f_normalize_get_length(&reverse) > 0.0f)
		{
			long gain = sound_get_outer_cone_gain(sound, definition_index);
			real angle = unit_vector3f_angle_between(direction, &reverse);
			real outer = sound_get_outer_cone_angle(sound, definition_index);
			real inner = sound_get_inner_cone_angle(sound, definition_index);
			real fraction = real_inverse_lerp_clamped(inner, outer, angle, true);
			cone_gain = (sound_decibels_to_gain(*(real *)&gain) - 1.0f) * fraction + 1.0f;
		}
	}
	real result = cone_gain * distance_gain;
	if ((bool)((*(word const *)sound >> 9) & 1))
		result = 1.0f - result;
	return result;
}

/* A controller that keeps looping sounds in step (g_looping_sound_controllers, looping_sounds.cpp). It counts
   the sounds that have not started yet. The four floats at 0xc are the doppler pitch for each listener. */
struct s_sound_controller_view
{
	byte unknown00[3];
	byte synch_count : 7;
	byte synch_playback : 1;
	long definition_index;
	byte unknown08[0x14];
};

void looping_sound_controller_release(long index);

/* Deletes a playing sound and gives back its controller. A sound that never started is taken off the
   controller's count of sounds that have yet to start. */
#pragma inline_depth(0)
// @retail 0x127390
void sound_playback_delete(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	if (sound->effect_index != NONE)
	{
		s_sound_controller_view *controller = (s_sound_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data + (sound->effect_index & 0xffff);
		if (sound->synch_count == NONE && controller->definition_index != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
		looping_sound_controller_release(sound->effect_index);
	}
	record_pool_release(g_sound_sources, sound_index);
}
#pragma inline_depth(255)

__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);

// Stops a playing sound: frees its voice and chunk, tells its source the reason and deletes it. The reasons:
// 2 it is finished, 3 its source is gone, 4 it has faded out, 5 and 6 its source or its definition has too
// many voices, 7 no voice or channel, 9 another sound outranks it, 10 all sounds are stopped, 13 another
// sound of the same object takes its voice, 14 its data is not loaded, 15 its rate limit has reached a later
// stage.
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

static inline short sound_definition_priority(s_sound_definition const *definition)
{
	return ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->priority;
}

/* Whether a playing sound should give way to another one, which is at the given listener distance. The
   other's class has a higher priority; or, at the same priority, the other is nearer. Between two of the same
   definition the later rate limit stage comes before the distance. */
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
			other->rate_limit_stage_index > sound->rate_limit_stage_index || other->rate_limit_stage_index == sound->rate_limit_stage_index &&
				sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location) > distance :
			sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location) > distance);
}

/* Finds a voice for a playing sound: a free one of its definition's type, or the one whose sound should give
   way to it the most. In the second case *reason is 9, for sound_playback_stop. */
// @retail 0x128920
short sound_voice_find(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	short result = NONE;
	long result_sound_index = NONE;
	real result_distance;
	real distance = sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location);

	*reason = 0;
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		s_sound_voice *voice = &g_sound_voices[i];

		if (definition->type == voice->definition_type)
		{
			if (voice->sound_index == NONE)
			{
				result = i;
				break;
			}
			if (sound_playback_outranks(sound_index, voice->sound_index, distance) &&
				(result == NONE || sound_playback_outranks(result_sound_index, voice->sound_index, result_distance)))
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

				*reason = 9;
				result_sound_index = voice->sound_index;
				result = i;
				result_distance = sound_source_get_listener_distance(other->listener_index, (s_sound_location_source const *)&other->location);
			}
		}
	}
	return result;
}


/* A gain in decibels (real bits) between silence and full, for a fraction from 0 to 1: linear in gain here,
   along its square root in the next function. */
static __forceinline long sound_gain_interpolate_linear(real t)
{
	real fraction = t;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > t)
		fraction = 0.0f;
	else if (t > 1.0f)
		fraction = 1.0f;
	lower_decibels = 0xc2800000;
	upper_decibels = 0;
	lower = sound_decibels_to_gain(*(real *)&lower_decibels);
	upper = sound_decibels_to_gain(*(real *)&upper_decibels);
	return sound_gain_to_decibels((upper - lower) * fraction + lower);
}

static __forceinline long sound_gain_interpolate_power(real t)
{
	real fraction = t;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > t)
		fraction = 0.0f;
	else if (t > 1.0f)
		fraction = 1.0f;
	lower_decibels = 0xc2800000;
	upper_decibels = 0;
	lower = sound_decibels_to_gain(*(real *)&lower_decibels);
	upper = sound_decibels_to_gain(*(real *)&upper_decibels);
	if (upper > lower)
		fraction = (real)sqrt(fraction);
	else
		fraction = 1.0f - (real)sqrt(1.0f - fraction);
	return sound_gain_to_decibels((upper - lower) * fraction + lower);
}

/* The gain in decibels of a value within a range: silent at 0 and full at the end of the range, or the other
   way round for a negative range. Curve 0 is linear in gain, curve 1 its square root. */
// @retail 0x12a6d0
long sound_curve_get_gain(short curve, real value, real range)
{
	real t = (real)fabs(value / range);
	long result;

	t = PIN(t, 0.0f, 1.0f);
	if (0.0f > range)
		t = 1.0f - t;
	switch (curve)
	{
	case 0:
		result = sound_gain_interpolate_linear(t);
		break;
	case 1:
		result = sound_gain_interpolate_power(t);
		break;
	}
	return result;
}

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

/* limits a gain in decibels (real bits) to the range from -64 to 0 */
static inline long decibels_pin(long decibels)
{
	long result;

	if (*(real *)&decibels < -64.0f)
		result = 0xc2800000;
	else if (*(real *)&decibels > 0.0f)
		result = 0;
	else
		result = decibels;
	return result;
}

/* the ends of a fade in decibels: full, and silence */
long g_sound_playback_full_gain_db = 0;
long g_sound_playback_silence_db = 0xc2800000;

/* A playing sound's fade in decibels. A fade is set with one time as NONE and the other as its length in
   milliseconds; the first call here makes both absolute, with NONE as the present. A fade in ends later than
   it starts and runs from the fade gain to full. A fade out has the later time as its start and runs from
   the fade gain to silence. */
// @retail 0x12a810
long sound_playback_get_fade_gain(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	long result = 0;

	if (TEST_FIELD_BIT(sound->fading))
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		long start;
		long end;
		long latest;
		real t;

		if (sound->fade_start_time == NONE || sound->fade_end_time == NONE)
		{
			sound->fade_start_time += sound_system->time + 1;
			sound->fade_end_time += sound_system->time + 1;
		}
		start = sound->fade_start_time;
		end = sound->fade_end_time;
		latest = start > end ? start : end;
		t = real_inverse_lerp_clamped((real)(start - latest), (real)(end - latest), (real)(sound_system->time - latest), start < end);
		{
			long lower = *(start < end ? &sound->fade_gain : &g_sound_playback_silence_db);
			long upper = *(start >= end ? &sound->fade_gain : &g_sound_playback_full_gain_db);

			switch (sound->fade_curve)
			{
			case 0:
			{
				real lower_gain = sound_decibels_to_gain(*(real *)&lower);
				real upper_gain = sound_decibels_to_gain(*(real *)&upper);

				result = sound_gain_to_decibels((upper_gain - lower_gain) * t + lower_gain);
				break;
			}
			case 1:
			{
				real lower_gain = sound_decibels_to_gain(*(real *)&lower);
				real upper_gain = sound_decibels_to_gain(*(real *)&upper);
				real fraction;

				if (upper_gain > lower_gain)
					fraction = (real)sqrt(t);
				else
					fraction = 1.0f - (real)sqrt(1.0f - t);
				result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
				break;
			}
			}
		}
		result = decibels_pin(result);
	}
	return result;
}

void word_flag_set(word *flags, long bit, bool value);

// Takes a playing one-shot sound from its source and fades it out over 300 ms from where its fade is.
// @retail 0x126360
void sound_playback_fade_out(long sound_index)
{
	if (datum_get_inlined(g_sound_sources, sound_index))
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);

		if (sound->state == 0)
		{
			if (sound->source && sound->source->detach)
				sound->source->detach(sound->object_index, sound_index);
			sound = SOUND_PLAYBACK_GET(sound_index);
			sound->fade_gain = sound_playback_get_fade_gain(sound_index);
			sound->fade_curve = 0;
			sound->fade_start_time = 300;
			sound->fade_end_time = NONE;
			word_flag_set(&sound->flags, 7, true);
		}
	}
}

/* Fades one playing sound in and another out over a duration in seconds, along a curve (0 linear in gain, 1
   its square root). Either sound can be NONE. A sound that is already fading goes on from its present
   gain. */
// @retail 0x126df0
void sound_playbacks_crossfade(short curve, long fade_in_index, long fade_out_index, real duration)
{
	if (fade_in_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_in_index);

		if (TEST_FIELD_BIT(sound->fading))
			sound->fade_gain = sound_playback_get_fade_gain(fade_in_index);
		else
			sound->fade_gain = 0xc2800000;
		sound->fade_curve = curve;
		sound->fade_start_time = NONE;
		sound->fade_end_time = (long)(duration * 1000.0f);
		word_flag_set(&sound->flags, 7, true);
	}
	if (fade_out_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_out_index);

		sound->fade_gain = sound_playback_get_fade_gain(fade_out_index);
		sound->fade_curve = curve;
		sound->fade_start_time = (long)(duration * 1000.0f);
		sound->fade_end_time = NONE;
		word_flag_set(&sound->flags, 7, true);
	}
}

/* Which of a list of voices to take over for a sound, or NONE: the one that has played longest, if that is at
   least the class's preemption time, or one whose sound has an earlier rate limit stage. */
// @retail 0x128a60
short sound_playback_choose_preempted_voice(long sound_index, short count, short const *voice_indices)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	long best_age = 0;
	short best = NONE;

	for (short i = 0; i < count; i++)
	{
		short voice_index = voice_indices[i];
		s_sound_playback *voice_sound = SOUND_PLAYBACK_GET(g_sound_voices[voice_index].sound_index);
		long age = SOUND_SYSTEM->time - voice_sound->start_time;

		if (age >= ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->preemption_time && age > best_age ||
			sound->rate_limit_stage_index > voice_sound->rate_limit_stage_index)
		{
			best = voice_index;
			best_age = age;
		}
	}
	return best;
}

/* The voices that play the same definition as a sound, and their limit. In the second group of
   s_looping_voice_counts are only those from the same source. */
struct s_sound_voice_group
{
	short count;
	short voice_indices[16];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

struct s_looping_voice_counts
{
	s_sound_voice_group definition;
	s_sound_voice_group source;
};

/* Counts the other voices that play a sound's definition, and those of them from the same source, and gets
   the limits of its class. started_this_tick is set if one from the same source has only just started. */
// @retail 0x128500
void sound_playback_count_matching_voices(long sound_index, s_looping_voice_counts *counts)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);

	counts->definition.started_this_tick = false;
	counts->definition.count = 0;
	counts->source.count = 0;
	counts->definition.limit = ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->definition_voice_limit;
	counts->source.limit = ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->source_voice_limit;
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		s_sound_voice *voice = &g_sound_voices[i];

		if (voice->sound_index != NONE && voice->sound_index != sound_index)
		{
			s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

			if (definition->type == voice->definition_type && sound->definition_index == other->definition_index)
			{
				counts->definition.voice_indices[counts->definition.count++] = i;
				if (sound->object_index != NONE && other->object_index != NONE && sound->source == other->source &&
					(sound->object_index == other->object_index ||
					sound->source->same_source && sound->source->same_source(sound->object_index, (s_sound_source_state const *)&sound->marker, other->object_index, (s_sound_source_state const *)&other->marker)))
				{
					counts->source.voice_indices[counts->source.count++] = i;
					if (SOUND_SYSTEM->time == other->start_time)
						counts->definition.started_this_tick = true;
				}
			}
		}
	}
}

struct s_sound_class_flags_view
{
	byte unknown00[8];
	word flag0 : 1;
	word shares_object_voice : 1;
	word unknown08 : 14;
};

/* Finds a voice for a playing sound, or NONE. A sound keeps the voice it has. A sound of a class that shares
   its object's voice takes over that of another such sound of the same object (reason 13). Any other sound
   has to stay within its class's voice limits: at a limit it takes over a voice of the same source (reason 5)
   or the same definition (reason 6). *reason is why the sound that has the voice now must stop. */
// @retail 0x128700
short sound_voice_acquire(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition;

	*reason = 0;
	if (sound->voice_index != NONE)
		return sound->voice_index;
	definition = sound_definition_get(sound->definition_index);
	if (TEST_FIELD_BIT(((s_sound_class_flags_view *)sound_class_by_index(definition->promotion_index))->shares_object_voice) && sound->object_index != NONE)
	{
		long taken_sound_index = NONE;
		short taken_voice_index = NONE;
		short voice_index = NONE;
		short voice_count = SOUND_SYSTEM->voice_count;

		for (short i = 0; i < voice_count; i++)
		{
			s_sound_voice *voice = &g_sound_voices[i];
			long other_index = voice->sound_index;

			if (other_index != NONE)
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(other_index);

				if (other->object_index == sound->object_index &&
					TEST_FIELD_BIT(((s_sound_class_flags_view *)sound_class_by_index(sound_definition_get(other->definition_index)->promotion_index))->shares_object_voice))
				{
					if (definition->type == voice->definition_type)
					{
						sound->location.audible = other->location.audible;
						*reason = 13;
						voice_index = i;
						break;
					}
					taken_voice_index = i;
					taken_sound_index = other_index;
				}
			}
		}
		if (voice_index == NONE)
			voice_index = sound_voice_find(sound_index, reason);
		if (voice_index != NONE && taken_sound_index != NONE)
		{
			sound_playback_stop(taken_sound_index, 13);
			sound_voice_free(taken_voice_index);
		}
		return voice_index;
	}
	else
	{
		s_looping_voice_counts counts;

		sound_playback_count_matching_voices(sound_index, &counts);
		if (counts.definition.started_this_tick)
		{
			*reason = 5;
			return NONE;
		}
		if (counts.source.count >= counts.source.limit)
		{
			*reason = 5;
			return sound_playback_choose_preempted_voice(sound_index, counts.source.count, counts.source.voice_indices);
		}
		if (counts.definition.count >= counts.definition.limit)
		{
			*reason = 6;
			return sound_playback_choose_preempted_voice(sound_index, counts.definition.count, counts.definition.voice_indices);
		}
		return sound_voice_find(sound_index, reason);
	}
}

bool main_has_pending_request(void);

/* Advances the sound system's clock and the times of the ambiences. While the game goes back to a checkpoint
   it fades the master gain out, after a delay, and it fades it in again once no request to the main loop is
   pending. Outside a running campaign game the master gain is always full. */
// @retail 0x1269f0
void sound_system_update_time(void)
{
	dword now = GetTickCount();
	long elapsed = now - SOUND_SYSTEM->last_update_ticks;

	SOUND_SYSTEM->last_update_ticks = now;
	SOUND_SYSTEM->elapsed_time = (real)elapsed / 1000.0f;
	real seconds = (real)elapsed * 0.001f;
	SOUND_SYSTEM->time += elapsed;
	SOUND_SYSTEM->ambience_fade += seconds;
	SOUND_SYSTEM->previous_ambience_fade += seconds;
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 1)
	{
		if (g_current_game_options->is_reverting)
		{
			if (SOUND_SYSTEM->master_fade_delay == NONE)
				SOUND_SYSTEM->master_fade_delay = (long)(SOUND_SYSTEM->master_fade_times.i * 1000.0f);
			if (SOUND_SYSTEM->master_fade_delay > 0)
			{
				SOUND_SYSTEM->master_fade_delay = SOUND_SYSTEM->master_fade_delay - elapsed > 0 ? SOUND_SYSTEM->master_fade_delay - elapsed : 0;
			}
			if (SOUND_SYSTEM->master_fade_delay == 0)
			{
				real step = SOUND_SYSTEM->elapsed_time / (0.001f > SOUND_SYSTEM->master_fade_times.j ? 0.001f : SOUND_SYSTEM->master_fade_times.j);

				sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 0.0f - SOUND_SYSTEM->master_fade, step);
			}
		}
		else if (!main_has_pending_request())
		{
			real step = SOUND_SYSTEM->elapsed_time / (0.001f > SOUND_SYSTEM->master_fade_times.k ? 0.001f : SOUND_SYSTEM->master_fade_times.k);

			sound_apply_limited_delta(&SOUND_SYSTEM->master_fade, 1.0f - SOUND_SYSTEM->master_fade, step);
			SOUND_SYSTEM->master_fade_delay = NONE;
		}
	}
	else
	{
		SOUND_SYSTEM->master_fade = 1.0f;
	}
}

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
void location_find_for_position(s_location *location, point3f const *point);
long record_pool_get_next_used_index(s_record_pool *data, long index);
void sound_voices_update_locations(void);
void looping_sound_update_locations(void);

/* the structure bsp's leaves (8 bytes) */
struct s_structure_bsp_leaves_view
{
	byte unknown00[0x30];
	struct
	{
		short cluster_index;
		byte unknown02[6];
	} *leaves;
};

/* Finds again where in the structure bsp the playing sounds, listeners, driver voices and looping sounds are.
   The game calls it when it enters a structure bsp. */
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
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);

			if (sound->location.audible == 1)
			{
				s_location location;

				location_find_for_position(&location, &sound->location.spatial.position);
				sound->location.spatial.location = location;
				sound_system = SOUND_SYSTEM;
			}
			sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
		}
		for (long i = 0; i < 4; i++)
		{
			s_sound_listener *listener = &sound_system->listeners[i];

			if (listener->active)
			{
				listener->leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &listener->position);
				listener->cluster_index = listener->leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_loaded_level_section)->leaves[listener->leaf_index].cluster_index : NONE;
			}
		}
		sound_voices_update_locations();
		looping_sound_update_locations();
	}
}

static inline void approach_angle(real *angle, real target, real maximum)
{
	real delta = target - *angle;

	sound_apply_limited_delta(angle, delta, maximum);
}

/* Moves the sound system's two environments toward the two requested ones. Each request takes the slot that
   already holds it, or a faded-out one, and fades in over its transition time in seconds; meanwhile its
   azimuths turn by at most half a turn per transition time. Slots that no request takes fade out. */
// @retail 0x126660
void sound_environments_update(s_sound_environment const *requests)
{
	dword used[1];
	long i;

	used[0] = 0;
	for (long request_index = 0; request_index < 2; request_index++)
	{
		s_sound_environment const *request = &requests[request_index];

		if (request->index != NONE)
		{
			long slot = NONE;

			for (i = 0; i < 2; i++)
			{
				if (!(used[i >> 5] & (1 << (i & 31))))
				{
					if (SOUND_SYSTEM->environments[i].index == request->index)
					{
						slot = i;
						break;
					}
					if (0.001f >= SOUND_SYSTEM->environments[i].fade)
						slot = i;
				}
			}
			if (slot != NONE)
			{
				real step = SOUND_SYSTEM->elapsed_time /
					(request->transition_time > 0.001f ? request->transition_time : 0.001f);
				s_sound_environment *environment = &SOUND_SYSTEM->environments[slot];

				if (0.001f >= environment->fade)
				{
					environment->lower_azimuth = request->lower_azimuth;
					environment->upper_azimuth = request->upper_azimuth;
				}
				else
				{
					real maximum = step * k_pi;

					approach_angle(&environment->lower_azimuth, request->lower_azimuth, maximum);
					approach_angle(&environment->upper_azimuth, request->upper_azimuth, maximum);
				}
				sound_apply_limited_delta(&environment->vertical_scale, request->vertical_scale - environment->vertical_scale, step);
				sound_apply_limited_delta(&environment->horizontal_scale, request->horizontal_scale - environment->horizontal_scale, step);
				sound_apply_limited_delta(&environment->fade, 1.0f - environment->fade, step);
				environment->transition_time = request->transition_time;
				environment->index = request->index;
				used[slot >> 5] |= 1 << (slot & 31);
			}
		}
	}
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	i = 0;
	do
	{
		if (!(used[i >> 5] & (1 << (i & 31))))
		{
			s_sound_environment *environment = &sound_system->environments[i];
			real transition_time = environment->transition_time > 0.001f ? environment->transition_time : 0.001f;
			real step = sound_system->elapsed_time / transition_time;

			sound_apply_limited_delta(&environment->fade, 0.0f - environment->fade, step);
		}
	} while (++i < 2);
}

long __stdcall sound_source_find_listener(s_sound_source_location const *source, real maximum_distance, real *distance);
short sound_definition_rate_limit_pitch_range(long stage_index, s_sound_definition const *definition);
struct s_looping_playback_definition;
short sound_definition_choose_pitch_range(s_looping_playback_definition *definition, short previous, real pitch);
short sound_pitch_range_next_permutation(short set_index, s_sound_definition const *definition);
struct s_sound_effect_request;
void sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);
long record_pool_allocate(s_record_pool *data);
long looping_sound_controller_find_and_reference(long definition_index);

struct s_sound_class_start_flags
{
	byte unknown00[0xa];
	word flag0 : 1;
	word flag1 : 1;
	word ignores_obstruction : 1;
	word unknown0a : 13;
};

/* the first flags of a playing sound's location, as a byte */
struct s_sound_location_byte_flags
{
	byte is_ambient : 1;
	byte unknown00 : 6;
	byte ignores_obstruction : 1;
};

/* Tests one bit of a flags word. Written this way to match the original's code. */
#define SOUND_FLAG(flags, bit) ((bool)(((dword)(flags) >> (bit)) & 1))

class c_synchronized_sound_group
{
public:
	void add_unstarted_sounds(long count);
};

c_synchronized_sound_group *looping_sound_controller_from_index(long index);

struct s_sound_transmission_view;
bool sound_listener_is_unreachable(long listener_index, s_sound_transmission_view const *sound, real scale);

/* How a sound's location is placed: 0 without a position, 1 in the world, 2 relative to the listener. */
struct s_sound_location_type_view
{
	byte unknown00[3];
	byte type : 4;
	byte unknown03 : 4;
};

static __forceinline long sound_local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Finds the listener nearest to a sound and how far it is, or NONE if the sound is beyond its maximum
   distance or cannot reach any. A sound that is not in the world gets the first local player's listener, and
   so does one with location flag 8 or 11 that reaches none. */
// @retail 0x127d00
long __stdcall sound_source_find_listener(s_sound_source_location const *source, real maximum_distance, real *distance)
{
	long listener_index = NONE;
	real result;

	if (((s_sound_location_type_view const *)source)->type != 1)
	{
		listener_index = sound_local_player_first_index();
		result = 0.0f;
	}
	else
	{
		real best = FLT_MAX;

		for (long i = 0; i < 4; i++)
		{
			if (SOUND_SYSTEM->listeners[i].active)
			{
				real listener_distance = sound_source_get_listener_distance(i, (s_sound_location_source const *)source);

				if (best > listener_distance)
				{
					listener_index = i;
					best = listener_distance;
				}
			}
		}
		result = (real)sqrt(best);
		if (sound_listener_is_unreachable(listener_index, (s_sound_transmission_view const *)source, result / maximum_distance))
			listener_index = NONE;
		if (!SOUND_FLAG(source->flags, 8) && !SOUND_FLAG(source->flags, 11))
		{
			if (best > maximum_distance * maximum_distance)
			{
				listener_index = NONE;
				result = FLT_MAX;
			}
		}
		else if (listener_index == NONE)
		{
			listener_index = sound_local_player_first_index();
		}
	}
	if (distance)
		*distance = result;
	return listener_index;
}

/* the milliseconds that sound takes for one world unit */
extern real const g_sound_milliseconds_per_unit;
real g_sound_delay_per_unit = g_sound_milliseconds_per_unit;

/* Whether a sound would be heard: its definition can play, the random skip lets it through, a listener is in
   range and it is louder than -64 dB, which location flags 8 and 11 make unnecessary. The nearest listener
   goes to *listener_index. *reason is 0, or why it would not play: 1 it is skipped at random, 4 it cannot be
   heard, 5 the sound system or the format is not available. */
// @retail 0x126c30
bool sound_can_be_heard(s_sound_play_state *state, long tag_index, long *listener_index, long *reason)
{
	s_sound_source_location *location = &state->location;
	bool result = false;
	long failure = 5;

	if (sound_system_available())
	{
		s_sound_definition *definition = sound_definition_get(tag_index);

		if ((definition->format == 1 && definition->type != 2) || (definition->type == 2 && (*(byte **)((byte *)&g_sound_stream_wma_codec + 0x14))))
		{
			failure = 1;
			real random = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
			real const *local_cc7843_2 = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].skip_fraction_lower;
			real lower = local_cc7843_2[0];
			real base_skip_chance = lower + (local_cc7843_2[1] - lower) * location->scale;

			if (random > base_skip_chance * sound_globals_class_by_index(definition->class_index)->skip_fraction_scale)
			{
				failure = 4;
				if ((byte)sound_definition_can_play(tag_index))
				{
					real distance = sound_get_maximum_distance((s_sound const *)location, tag_index);

					*listener_index = sound_source_find_listener(location, distance, &distance);
					if (*listener_index != NONE)
					{
						real distance_gain = sound_get_distance_gain(tag_index, (s_sound const *)location, distance);
						long gain = sound_definition_get_gain(definition, location->gain, location->scale);
						long distance_decibels = sound_gain_to_decibels(distance_gain);
						s_decibels inner(*(real *)&distance_decibels + *(real *)&gain);
						s_decibels gain_base(*(real *)&sound_globals_class_by_index(definition->class_index)->gain_base);
						s_decibels loudness = gain_base + inner;
						bool forced = SOUND_FLAG(location->flags, 11) || SOUND_FLAG(location->flags, 8);

						if (forced || loudness > s_decibels(-64.0f))
						{
							failure = 0;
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

/* Makes a playing sound from a play state, with the state's location, source and optional fields, and chooses
   its gain, pitch, pitch range and permutation. NONE if it would be too quiet or no record is free. A sound
   that needs more than 100 milliseconds to reach the listener starts that much later. */
// @retail 0x126000
long sound_playback_new(long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage)
{
	s_sound_definition *definition = sound_definition_get(tag_index);
	real const *base_gain = (state->flags & 0x80) ? &state->gain : (real const *)&g_sound_playback_full_gain_db;
	long gain = sound_definition_random_gain(definition);
	*(real *)&gain = *base_gain + *(real *)&gain;
	long definition_gain = sound_definition_get_gain(definition, state->location.gain, state->location.scale);
	long decibels = decibels_add(gain, definition_gain);
	long result = NONE;

	if (*(real *)&decibels > -64.0f)
	{
		sound_effect_set_request_routing(tag_index, (s_sound_effect_request *)state);
		result = record_pool_allocate(g_sound_sources);
		if (result != NONE)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(result);
			long delay = (long)(sqrt(sound_source_get_listener_distance(listener_index, (s_sound_location_source const *)&state->location)) * g_sound_delay_per_unit);
			long chunk_index;

			sound->state = 0;
			sound->voice_index = NONE;
			sound->priority = state->priority;
			sound->listener_index = (char)listener_index;
			sound->pitch = sound_definition_random_pitch(definition, &g_random_seeds->seed);
			*(long *)&sound->gain = gain;
			sound->seed = g_random_seeds->seed;
			sound->flags = (state->flags & 0x2) ? state->playback_flags : 0;
			sound->object_index = (state->flags & 0x8) ? state->object_index : NONE;
			sound->location = state->location;
			if (definition->flags & 0x8)
				((s_sound_location_byte_flags *)&sound->location)->is_ambient = true;
			if (TEST_FIELD_BIT(((s_sound_class_start_flags *)sound_class_by_index(definition->promotion_index))->ignores_obstruction))
				((s_sound_location_byte_flags *)&sound->location)->ignores_obstruction = true;
			sound->voice_effect_index = (char)((state->flags & 0x40) ? state->voice_effect_index : NONE);
			sound->mixbin = (state->flags & 0x200) ? state->mixbin : NONE;
			sound->platform_playback = (state->flags & 0x100) ? state->platform_playback : NONE;
			if (state->flags & 0x10)
			{
				sound->effect_index = looping_sound_controller_find_and_reference(state->effect_index);
				if (sound->effect_index != NONE)
					looping_sound_controller_from_index(sound->effect_index)->add_unstarted_sounds(1);
			}
			else
			{
				sound->effect_index = NONE;
			}
			sound->synch_count = NONE;
			if (state->flags & 0x20)
			{
				sound->source = state->source;
				memcpy(sound->source_data, state->source_data, (word)state->source_data_size > sizeof(sound->source_data) ? sizeof(sound->source_data) : state->source_data_size);
			}
			else
			{
				sound->source = NULL;
			}
			chunk_index = 0;
			if (state->flags & 0x400)
			{
				sound_playback_set_chunk(result, tag_index, state->variant0, state->variant1, (short)chunk_index);
			}
			else
			{
				short permutation_set;

				if (rate_limit_stage != NONE)
				{
					permutation_set = sound_definition_rate_limit_pitch_range(rate_limit_stage, definition);
				}
				else
				{
					short const *pitch_bounds = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].pitch_lower;
					real lower = (real)pitch_bounds[0];

					permutation_set = sound_definition_choose_pitch_range((s_looping_playback_definition *)definition, NONE, ((real)pitch_bounds[1] - lower) * state->location.scale + sound->pitch + lower);
				}
				short permutation = sound_pitch_range_next_permutation(permutation_set, definition);
				sound_playback_set_chunk(result, tag_index, (short)permutation_set, permutation, (short)chunk_index);
			}
			sound->rate_limit_stage_index = (char)rate_limit_stage;
			sound->fade_end_time = chunk_index;
			sound->fade_start_time = chunk_index;
			if (delay > 100 && !SOUND_FLAG(sound->location.flags, 8) && !SOUND_FLAG(sound->location.flags, 11))
			{
				s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
				sound->start_time = SOUND_SYSTEM->time + delay;
				flags->has_distance_delay = true;
			}
			else
			{
				sound->start_time = SOUND_SYSTEM->time;
			}
			sound_playback_request_chunk((s_looping_track_sound *)sound);
		}
	}
	return result;
}

struct s_looping_detail_request;

// Starts a sound if it would be heard and does not start too often, or returns NONE. *reason tells why it did
// not start: 2 for its rate limit, 3 if sound_playback_new made none, or a reason of sound_can_be_heard. The
// request is read as an s_sound_play_state.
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
				*reason = 2;
		}
		else
		{
			result = sound_playback_new(definition_index, listener_index, (s_sound_play_state *)request, rate_limit_stage);
			if (reason && result == NONE)
				*reason = 3;
		}
	}
	return result;
}

void sound_effects_restore_defaults(void);

/* the part of the globals that names the sound globals tag */
struct s_globals_sound_globals_view
{
	byte unknown00[0x20];
	long sound_globals_index;
};

/* Resets the sound system for a new map and enables it: the sound globals tag, the master fade, the clock,
   the ambiences, the environments, the listeners and the effects. The WMA codec gets the larger output of
   0x10000 in the main menu (state 3) and 0x4000 elsewhere. */
// @retail 0x125690
void sound_system_reset_for_map(void)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_globals_sound_globals_view *header = (s_globals_sound_globals_view *)(globals->header ? globals->header_alt : NULL);
	long i;

	g_sound_globals_definition = (s_sound_globals *)g_tag_instances[header->sound_globals_index & 0xffff].bytes;
	SOUND_SYSTEM->master_fade = 1.0f;
	SOUND_SYSTEM->enabled = true;
	SOUND_SYSTEM->last_update_ticks = GetTickCount();
	SOUND_SYSTEM->time = 0;
	SOUND_SYSTEM->ambience_index = NONE;
	SOUND_SYSTEM->previous_ambience_index = NONE;
	s_sound_environment *environments = SOUND_SYSTEM->environments;
	environments[0].fade = 0.0f;
	environments[0].index = NONE;
	environments[0].lower_azimuth = 0.0f;
	environments[0].upper_azimuth = 2.0f * k_pi;
	environments[1].fade = 0.0f;
	environments[1].index = NONE;
	environments[1].lower_azimuth = 0.0f;
	environments[1].upper_azimuth = 0.0f;
	for (i = 0; i < 4; i++)
		SOUND_SYSTEM->listeners[i].active = false;
	sound_mix_apply();
	sound_effects_restore_defaults();
	SOUND_DRIVER_GLOBALS->impulse_ids[0] = NONE;
	SOUND_DRIVER_GLOBALS->impulse_ids[1] = NONE;
	(*(long *)((byte *)&g_sound_stream_wma_codec + 0x10)) = g_current_game_options->state == 3 ? 0x10000 : 0x4000;
}

/* Normalizes a vector and returns its length. A vector shorter than 0.0001 is left as it is. */
static inline real sound_vector_normalize(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);

	real i = v->i;
	real j = v->j;
	real k = v->k;

	if (!(0.0001f > fabs(length)))
	{
		real inverse = 1.0f / length;

		v->i = inverse * i;
		v->j = j * inverse;
		v->k = k * inverse;
	}
	return length;
}

/* The doppler shift of a sound for a listener, in cents, from the speeds of the listener and the sound along
   the line between them. Sound travels 111.5 world units per second, and the frequency ratio is kept between
   1/8 and 4. */
// @retail 0x12a9d0
real sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position)
{
	s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
	vector3f direction;
	vector3f velocity;
	vector3f listener_velocity;
	real listener_speed;
	real source_speed;
	real ratio;

	vector3d_from_points3d(&listener->position, &position->position, &direction);
	sound_vector_normalize(&direction);
	/* the listener's scale, axes and position form a transform4x3f */
	transform4x3f const *matrix = (transform4x3f const *)&listener->velocity_scale;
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
	listener_speed = 0.0f - dot3f(&listener_velocity, &direction);
	source_speed = dot3f(&position->velocity, &direction) + 111.548553f;
	ratio = (111.548553f - listener_speed) / (source_speed > 0.001f ? source_speed : 0.001f);
	return (real)log(PIN(ratio, 0.125, 4.0f)) * 1731.234f;
}

void looping_sound_controllers_synchronize(bool initial_playback);
void sound_driver_pause_impulses(void);
void sound_driver_resume_impulses(void);
void sound_effects_delete_all(void);

#pragma inline_depth(0)
// Pauses all voices and impulse sounds for 0 or resumes them for 1; any other value only clears the paused
// flag. Does nothing if the system is already in that state.
// @retail 0x125a90
void sound_system_pause_or_resume(long value)
{
	bool paused = value == 0;

	if (paused != SOUND_SYSTEM->is_paused)
	{
		SOUND_SYSTEM->changing_pause = true;
		SOUND_SYSTEM->is_paused = paused;
		switch (value)
		{
		case 0:
			for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
				sound_voice_reset_stream((short)i);
			sound_driver_pause_impulses();
			break;
		case 1:
			for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
				sound_voice_restart_stream((short)i);
			looping_sound_controllers_synchronize(true);
			sound_driver_resume_impulses();
			SOUND_SYSTEM->last_update_ticks = GetTickCount();
			break;
		}
		SOUND_SYSTEM->changing_pause = false;
	}
}
#pragma inline_depth(255)

/* Deletes the sound effects and stops the one-shot sounds (state 0). The sounds of looping sounds go on. */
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
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);

			if (!sound->state)
			{
				sound_playback_stop(sound_index, 10);
				sounds = g_sound_sources;
			}
			sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
		}
	}
}

struct s_voice_playing_sound;
long sound_voice_find_or_create(s_voice_playing_sound const *sound);

struct s_driver_voice_index_view
{
	word identifier;
	short buffer_index;
	byte unknown04[0x6c - 4];
};

static __forceinline short sound_voice_find_available_channel(long type);

/* a channel for a type of sound that is idle and that no voice has, or NONE */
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

static __forceinline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound);

/* Finds a free channel and, where one is needed, a voice buffer for a voice and assigns them to it; false if
   either is missing. A sound that asks for a certain buffer gets it only while that buffer is not playing. A
   sound with flag 2 in its priority needs a position and gets the buffer of a driver voice, which it may
   share. */
static inline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound)
{
	short channel = sound_voice_find_available_channel((char)voice->definition_type);

	if (channel == NONE)
		return false;
	short buffer_index = NONE;
	long driver_index = NONE;
	char requested_buffer = (char)sound->voice_effect_index;

	if (requested_buffer != NONE)
	{
		DWORD status;
		IDirectSoundBuffer_GetStatus(SOUND_DRIVER_GLOBALS->voices[requested_buffer].buffer, &status);
		if ((byte)~status & DSBSTATUS_PLAYING)
			buffer_index = (char)sound->voice_effect_index;
	}
	else if (sound->priority & 2)
	{
		driver_index = sound_voice_find_or_create((s_voice_playing_sound const *)sound);
		if (driver_index != NONE)
			buffer_index = ((s_driver_voice_index_view *)g_sound_voice_pool->data)[driver_index & 0xffff].buffer_index;
	}
	if (buffer_index == NONE && ((sound->priority & 2) || (char)sound->voice_effect_index != NONE))
		return false;
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_sound_system_globals;
	voice->buffer_index = buffer_index;
	voice->channel_index = channel;
	voice->driver_voice_index = driver_index;
	bit_vector_set(system->streaming_bits, channel, true);
	bit_vector_set(system->free_bits, voice->channel_index, false);
	return true;
}

/* Makes sure that a voice has a channel and the buffer it needs. Otherwise stops its sound (reason 7), frees
   the voice and returns false. */
// @retail 0x1295e0
bool __stdcall sound_voice_ensure_channel(short voice_index)
{
	bool result = true;
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);

	if (voice->channel_index == NONE || ((sound->priority & 2) && voice->buffer_index == NONE))
	{
		result = sound_voice_assign_channel(voice, sound);
		if (!result)
		{
			sound_playback_stop(voice->sound_index, 7);
			sound_voice_free(voice_index);
		}
	}
	return result;
}

/* What the sound driver is told about a voice buffer. Flag 1 is set while the listener is in the zone of its
   cluster, flag 2 always. The rates are the largest changes in this frame. */
struct s_sound_driver_voice_parameters
{
	byte flags;
	byte unknown01[3];
	point3f position;
	real obstruction;
	real occlusion;
	real decibels;
	real occlusion_rate;
	real obstruction_rate;
};

bool sound_voice_update(s_voice_playing_sound const *sound, bool *orphaned, long voice_index);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
void sound_driver_voice_update(long voice_index, s_sound_driver_voice_parameters const *parameters);

/* Makes the next update of a voice buffer apply everything at once, without the limits on its changes. */
static __forceinline void sound_driver_voice_force_update(s_sound_driver_voice *voice)
{
	voice->flags &= ~2;
}

// Sends the position, obstruction and occlusion of a voice to the driver. The attenuation holds the
// obstruction, the portal attenuation and the occlusion that the listener's test found; the two parameters of
// the driver have the names of the first and the last swapped. The sound class has a base gain at 0x10, a
// scale for the three values at 0x50 and rates of change per second at 0x54 and 0x58. For a sound without a
// position, bit 12 of the location's flags makes the occlusion lower its scale, which is 0 in another
// structure bsp.
// @retail 0x129790
void sound_voice_update_position(short voice_index, vector3f const *attenuation)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	voice->previous_output_flags = voice->output_flags;
	voice->output_flags = 0;
	switch (sound->location.audible)
	{
	case 1:
	case 2:
		if (sound->priority & 2)
		{
			bool orphaned = true;
			if (voice->buffer_index != NONE && (voice->driver_voice_index == NONE ||
				sound_voice_update((s_voice_playing_sound const *)sound, &orphaned, voice->driver_voice_index)))
			{
				long listener_index = sound->listener_index;
				s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
				point3f position;
				if (sound->location.audible == 1)
				{
					sound_source_get_position((s_sound_location_source const *)&sound->location, listener_index, &position);
					matrix4x3_unapply_point((transform4x3f const *)&listener->velocity_scale, &position, &position);
				}
				else
					position = sound->location.spatial.position;
				if (orphaned)
					sound_driver_voice_force_update(SOUND_DRIVER_GLOBALS->voices + voice->buffer_index);
				s_sound_definition *definition = sound_definition_get(sound->definition_index);
				s_sound_driver_voice_parameters parameters;
				parameters.position = position;
				if (attenuation)
				{
					short index = definition->promotion_index;
					real scale = *(real *)((byte *)sound_class_by_index(index) + 0x50);
					real gain = 1.0f - attenuation->j * scale;
					parameters.occlusion = PIN(attenuation->i * scale, 0.0f, 1.0f);
					parameters.obstruction = PIN(attenuation->k * scale, 0.0f, 1.0f);
					long decibels = sound_gain_to_decibels(gain);
					long base = *(long *)((byte *)sound_class_by_index(index) + 0x10);
					parameters.decibels = *(real *)&base + *(real *)&decibels;
					parameters.obstruction_rate = *(real *)((byte *)sound_class_by_index(index) + 0x54) * SOUND_SYSTEM->elapsed_time;
					parameters.occlusion_rate = *(real *)((byte *)sound_class_by_index(index) + 0x58) * SOUND_SYSTEM->elapsed_time;
				}
				else
				{
					parameters.occlusion = 0.0f;
					parameters.obstruction = 0.0f;
					*(long *)&parameters.decibels = *(long *)((byte *)sound_class_by_index(definition->promotion_index) + 0x10);
					parameters.obstruction_rate = 0.0f;
					parameters.occlusion_rate = 0.0f;
				}
				dword flags;
				if (listener->is_in_cluster_zone != 0) flags = 1;
				else flags = 0;
				*(dword *)&parameters.flags = flags | 2;
				sound_driver_voice_update(voice->buffer_index, &parameters);
			}
		}
		break;
	case 0:
		if ((bool)(((dword)sound->location.flags >> 12) & 1))
		{
			if (attenuation)
			{
				real scale = *(real *)((byte *)sound_class_by_index(sound_definition_get(sound->definition_index)->promotion_index) + 0x50);
				sound->location.scale *= 1.0f - PIN(attenuation->k * scale, 0.0f, 1.0f);
			}
			else if (*(short *)((byte *)sound + 0x46) != g_scenario_loaded_structure)
				sound->location.scale = 0.0f;
		}
		break;
	}
}

// Updates every voice in use with the result of its obstruction test, or NULL where none was made. The values
// are listed by voice buffer and by channel, as sound_voices_gather_obstruction_tests fills them.
// @retail 0x129380
void sound_voices_apply_obstruction(vector3f const *const *voice_values, vector3f const *const *channel_values)
{
	for (long local_index = 0; local_index < SOUND_SYSTEM->voice_count; local_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)local_index];
		if (voice->sound_index != NONE && !voice->stream_reset)
		{
			if (voice->buffer_index != NONE)
				sound_voice_update_position((short)local_index, voice_values[voice->buffer_index]);
			else if (voice->channel_index != NONE)
				sound_voice_update_position((short)local_index, channel_values[voice->channel_index]);
		}
	}
}

// Stops the playing sounds that are finished, have lost their source or are held back by their rate limit,
// and finds the nearest listener of the others. A sound that goes out of range of every listener fades out
// over 2 seconds, and back in over half a second when it returns.
// @retail 0x128020
void sound_playbacks_update(void)
{
	s_record_pool *sounds = g_sound_sources;
	long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
	while (sound_index != NONE)
	{
		sounds = g_sound_sources;
		s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);
		s_sound_definition *definition = sound_definition_get(sound->definition_index);
		s_sound_rate_limit *limit = sound_rate_limit_get(definition->rate_limit_index);
		short voice_index = sound->voice_index;
		if (voice_index != NONE && g_sound_voices[voice_index].stream_reset)
			goto skip_to_next;
		if ((bool)(((dword)sound->flags >> 9) & 1) && TEST_FIELD_BIT(sound->stop_requested) &&
			!(*(byte *)((byte *)g_sound_driver_globals + g_sound_voices[voice_index].channel_index * 0x34 + 0xd) & 7))
		{
			sound_playback_stop(sound_index, 2);
			goto skip_to_next;
		}
		if (limit && sound->rate_limit_stage_index != NONE && sound->rate_limit_stage_index < limit->active_stage_index &&
			sound->start_time == limit->previous_check_time && sound->start_time < limit->end_time)
		{
			sound_playback_stop(sound_index, 0xf);
			goto skip_to_next;
		}
/* Not inline here or below, to match the original's code. */
#pragma inline_depth(0)
		if (!sound_playback_update_location(sound_index))
#pragma inline_depth()
		{
			sound_playback_stop(sound_index, 3);
			goto skip_to_next;
		}
		if (definition->flags & 8)
			((s_sound_location_byte_flags *)&sound->location)->is_ambient = true;
		{
			real maximum;
			s_sound_source_location *location = &sound->location;
			word location_flags = *(word *)location;
			if ((bool)((location_flags >> 3) & 1))
				maximum = *(real *)((byte *)location + 0x38);
			else
			{
				s_sound_definition *current = sound_definition_get(sound->definition_index);
				if (current->flags & 0x800)
				{
					maximum = *(real *)((byte *)sound_class_by_index(current->promotion_index) + 0x1c);
				}
				else
					maximum = sound_globals_class_by_index(current->class_index)->maximum_distance;
			}
			long listener = sound_source_find_listener(location, maximum, NULL);
			if (listener == NONE)
			{
				if (!TEST_FIELD_BIT(sound->has_no_listener))
				{
					sound_playbacks_crossfade(0, NONE, sound_index, 2.0f);
					sound->has_no_listener = true;
				}
			}
			else
			{
				sound->listener_index = (char)listener;
				if (TEST_FIELD_BIT(sound->has_no_listener))
				{
#pragma inline_depth(0)
					sound_playbacks_crossfade(0, sound_index, NONE, 0.5f);
#pragma inline_depth()
					sound->has_no_listener = false;
				}
			}
		}
	skip_to_next:
		sounds = g_sound_sources;
		sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
	}
}

/* The test of one voice for sound_listener_test_voice_obstruction. The result holds the obstruction, the
   portal attenuation and the occlusion; index is the sound's cluster and object its leaf. uses_cluster_gain
   marks a sound without a position. */
struct s_voice_position_entry
{
	long listener;
	byte unknown04[0x20];
	point3f position;
	vector3f result;
	long index;
	long object;
	bool uses_cluster_gain;
	bool has_obstruction_hits;
	bool flag46;
	bool skips_collision_traces;
};

struct s_voice_position_batch
{
	long count;
	s_voice_position_entry entries[0x48];
};

struct s_sound_class_obstruction_view
{
	byte unknown00[0xa];
	word unknown0a : 6;
	word skips_collision_traces : 1;
	word unknown0a7 : 9;
};

struct s_sound_location_flags_view
{
	word flag0 : 1;
	word unknown01 : 6;
	word ignores_obstruction : 1;
	word unknown08 : 8;
};

static inline void sound_buffer_mark_seen(dword *seen, long index)
{
	seen[index >> 5] |= 1 << (index & 31);
}

// Gives the voices their channels and lists the sounds to be tested for obstruction, at most 72 and only one
// for each voice buffer. Those without a position are listed only with bit 12 of their location's flags, for
// the gain of their cluster. The buffers and channels get pointers to where the results will be.
// @retail 0x129100
void sound_voices_gather_obstruction_tests(s_voice_position_batch *batch, vector3f **buffers, vector3f **channels)
{
	dword seen[3];

	memset(seen, 0, sizeof(seen));
	for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		if (batch->count == 0x48)
			break;
		s_sound_voice *voice = &g_sound_voices[(short)i];
		if (voice->sound_index == NONE || voice->stream_reset || !sound_voice_ensure_channel((short)i))
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
		s_sound_location_source *source = (s_sound_location_source *)&sound->location;
		byte *location = (byte *)&sound->location;
		s_sound_location_flags_view *location_flags = (s_sound_location_flags_view *)&sound->location;
		bool spatial = source->spatialization == 1 && !TEST_FIELD_BIT(sound->has_no_listener) &&
			!TEST_FIELD_BIT(location_flags->ignores_obstruction) && !TEST_FIELD_BIT(sound->location.is_ambient);
		bool local = source->spatialization == 0 && !TEST_FIELD_BIT(sound->has_no_listener) &&
			(bool)(((dword)*(word *)location >> 12) & 1) && *(short *)((byte *)sound + 0x46) == g_scenario_loaded_structure;
		if (spatial)
		{
			short buffer = voice->buffer_index;
			if (buffer == NONE || (seen[buffer >> 5] & (1 << (buffer & 31))))
				continue;
			sound_buffer_mark_seen(seen, buffer);
			batch->count++;
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			s_voice_position_entry *entry = &batch->entries[batch->count - 1];
			entry->listener = sound->listener_index;
			entry->position = *(point3f *)((byte *)sound + 0x24);
			entry->index = *(short *)((byte *)sound + 0x44);
			entry->object = *(long *)((byte *)sound + 0x40);
			entry->uses_cluster_gain = false;
			entry->flag46 = TEST_FIELD_BIT(location_flags->ignores_obstruction);
			entry->has_obstruction_hits = false;
			entry->skips_collision_traces = TEST_FIELD_BIT(((s_sound_class_obstruction_view *)sound_class_by_index(definition->promotion_index))->skips_collision_traces) || (definition->flags & 0x20);
			entry->result.i = 0.0f;
			entry->result.k = 0.0f;
			entry->result.j = 0.0f;
			buffers[voice->buffer_index] = &entry->result;
		}
		else if (local && voice->channel_index != NONE)
		{
			s_voice_position_entry *entry = &batch->entries[++batch->count - 1];
			entry->listener = sound->listener_index;
			entry->position = *g_real_math_origin3d;
			entry->index = *(short *)((byte *)sound + 0x44);
			entry->object = NONE;
			entry->uses_cluster_gain = true;
			entry->flag46 = true;
			entry->has_obstruction_hits = false;
			entry->skips_collision_traces = true;
			entry->result.i = 0.0f;
			entry->result.k = 0.0f;
			entry->result.j = 0.0f;
			channels[voice->channel_index] = &entry->result;
		}
	}
}

struct s_animation_ref;

/* A pitch range, which remembers the permutation it played last (a) and one held for the next time (b). */
struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void sound_set_previous_permutation(s_animation_ref *ref, byte value);
	void sound_set_pending_permutation(s_animation_ref *ref, short value);
};

long sound_get_pending_permutation(s_animation_state *state, s_animation_ref *ref);

// Gives a voice to every sound that is due and loaded, and stops those that get none. For a due sound whose
// data is not loaded, the short at 0xe of its class decides: 0 stops it and holds the permutation for the
// next time the sound plays; 1 lets it wait. A sound with waits_for_chunk always waits.
// @retail 0x1282d0
void sound_playbacks_assign_voices(void)
{
	s_record_pool *sounds = g_sound_sources;
	long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
	for (; sound_index != NONE;
	     sounds = g_sound_sources, sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1)))
	{
		s_sound_playback *pending = NULL;
		if (SOUND_PLAYBACK_GET(sound_index)->start_time <= SOUND_SYSTEM->time)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
			if ((byte)sound_playback_request_chunk((s_looping_track_sound *)sound))
			{
				long reason;
				short voice_index = sound_voice_acquire(sound_index, &reason);
				if (voice_index != NONE)
				{
					s_sound_voice *voice = &g_sound_voices[voice_index];
					if (voice->sound_index != sound_index)
					{
						if (voice->sound_index != NONE)
						{
							sound_playback_stop(voice->sound_index, reason);
							sound_voice_free(voice_index);
						}
						voice->sound_index = sound_index;
						sound->start_time = SOUND_SYSTEM->time;
						sound->voice_index = voice_index;
					}
					if (!TEST_FIELD_BIT(sound->source_updated) && sound->source && sound->source->proc1)
						sound->source->proc1(sound->object_index, sound->definition_index, sound_index, (long)&sound->marker);
				}
				else
					sound_playback_stop(sound_index, 7);
			}
			else if (sound->voice_index == NONE)
				pending = sound;
		}
		if (pending)
		{
			s_sound_definition *definition = sound_definition_get(pending->definition_index);
			short mode = TEST_FIELD_BIT(pending->waits_for_chunk) ? 1 : *(short *)((byte *)sound_class_by_index(definition->promotion_index) + 0xe);
			switch (mode)
			{
			case 0:
				{
					s_sound_pitch_range *range = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + pending->pitch_range_index];
					if (!(bool)((*(word *)((byte *)sound_class_by_index(definition->promotion_index) + 0xa) >> 5) & 1) &&
						(short)sound_get_pending_permutation((s_animation_state *)range, (s_animation_ref *)definition) == NONE)
						((s_animation_state *)range)->sound_set_pending_permutation((s_animation_ref *)definition, pending->permutation_index);
					sound_playback_stop(sound_index, 0xe);
				}
				break;
			case 1:
				continue;
			default:
				__assume(0);
			}
		}
	}
}

struct s_looping_channel_spatialization;

/* the gains of the four speakers */
struct s_sound_speaker_gains
{
	real field_0[4];
};

/* How a voice is placed this frame. The first five fields are the ones a source may change. The gains are in
   decibels (real bits), position_gain is linear, and the position is relative to the listener. */
struct s_sound_channel_spatial_state
{
	dword output_flags;
	long voice_gain;
	long nonspatial_gain;
	long left_gain;
	long right_gain;
	real doppler_scale;
	real position_gain;
	vector3f relative_position;
	s_sound_speaker_gains field_28;
};

vector3f *vector3d_decompress(dword compressed, vector3f *vector);

vector3f *matrix4x3_unapply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);

#pragma inline_depth(0)
// Works out where a voice is heard, its gain for distance and direction, and the gains of its two outputs:
// the plain one (output flag 1) and the one with a position (2). When a sound changes from one to the other
// they fade over 1000 milliseconds. Location flag 11 adds the plain output, with the class's gain at 0x14. A
// sound with a place but only the plain output has the gain for its place added to *gain. In the end the
// sound's source may change the result.
// @retail 0x129aa0
void sound_voice_spatialize(short voice_index, long *gain, s_looping_channel_spatialization *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_sound_channel_spatial_state *spatial_state = (s_sound_channel_spatial_state *)spatialization;
	voice->previous_output_flags = voice->output_flags;
	voice->output_flags = 0;
	switch (sound->location.audible)
	{
	case 1:
	case 2:
		{
			s_sound_listener *listener = &SOUND_SYSTEM->listeners[sound->listener_index];
			s_sound_position relative_source;
			vector3f direction = *g_real_math_zero_vector3d;
			if (sound->location.audible == 1)
			{
				sound_source_get_position((s_sound_location_source const *)&sound->location, sound->listener_index, &relative_source.position);
				matrix4x3_unapply_point((transform4x3f const *)&listener->velocity_scale, &relative_source.position, &relative_source.position);
				if ((byte)sound_has_direction((s_sound const *)&sound->location, sound->definition_index))
				{
					transform4x3f const *listener_matrix = (transform4x3f const *)&listener->velocity_scale;
					vector3f *world_direction = vector3d_decompress(sound->location.spatial.compressed_forward, &direction);
					real direction_i = world_direction->i;
					real direction_j = world_direction->j;
					real direction_k = world_direction->k;
					direction.i = listener_matrix->forward.k * direction_k + listener_matrix->forward.j * direction_j + listener_matrix->forward.i * direction_i;
					direction.j = listener_matrix->left.k * direction_k + listener_matrix->left.j * direction_j + listener_matrix->left.i * direction_i;
					direction.k = listener_matrix->up.k * direction_k + listener_matrix->up.j * direction_j + listener_matrix->up.i * direction_i;
				}
				matrix4x3_unapply_vector((transform4x3f const *)&listener->velocity_scale, &sound->location.spatial.velocity, &relative_source.velocity);
			}
			else
			{
				relative_source.position = sound->location.spatial.position;
				if ((byte)sound_has_direction((s_sound const *)&sound->location, sound->definition_index))
					vector3d_decompress(sound->location.spatial.compressed_forward, &direction);
				relative_source.velocity = sound->location.spatial.velocity;
			}
			if (sound->priority & 2)
			{
				spatial_state->position_gain = sound_get_position_gain((s_sound const *)&sound->location, (vector3f const *)&relative_source.position, sound->definition_index, &direction);
				voice->output_flags |= 2;
			}
			else
			{
				spatial_state->position_gain = sound_get_position_gain((s_sound const *)&sound->location, (vector3f const *)&relative_source.position, sound->definition_index, &direction);
				long class_gain = sound_gain_to_decibels(spatial_state->position_gain);
				real gain_sum = *(real const *)gain + *(real const *)&class_gain;
				*gain = *(long *)&gain_sum;
				voice->output_flags |= 1;
			}
			if (SOUND_FLAG(sound->location.flags, 11))
				voice->output_flags |= 1;
			spatial_state->relative_position = *(vector3f *)&relative_source.position;
		}
		break;
	case 0:
		/* Written this way to match the original's code. */
		g_sound_voices[voice_index].output_flags |= 1;
		if (SOUND_FLAG(sound->location.flags, 8))
			spatial_state->position_gain = 0.0f;
		else
			spatial_state->position_gain = 1.0f;
		spatial_state->relative_position = *(vector3f *)g_real_math_origin3d;
		break;
	}
	spatial_state->doppler_scale = (voice->output_flags & 1) ? 0.0f : 1.0f;
	long current_time = SOUND_SYSTEM->time;
	if (!voice->previous_output_flags)
	{
		*(long *)voice->crossfade_start_time = 0;
		spatial_state->nonspatial_gain = *((voice->output_flags & 1) ? &g_sound_playback_full_gain_db : &g_sound_playback_silence_db);
		/* Written this way to match the original's code. */
		long position_decibels;
		spatial_state->voice_gain = *((voice->output_flags & 2) ? (position_decibels = sound_gain_to_decibels(spatial_state->position_gain), &position_decibels) : &g_sound_playback_silence_db);
	}
	else
	{
		if (voice->previous_output_flags != voice->output_flags)
		{
			/* The old start time is subtracted here, not added. So once the clock is past the first second,
			   a crossfade that interrupts another starts from the beginning. */
			long fade_remainder = 1000 - *(long *)voice->crossfade_start_time;
			*(long *)voice->crossfade_start_time = current_time - PIN(fade_remainder - current_time, 0, 1000);
		}
		long fade_in_gain = 0;
		long fade_out_gain = 0xc2800000;
		if (*(long *)voice->crossfade_start_time > 0)
		{
			long elapsed = current_time - *(long *)voice->crossfade_start_time;
			if (elapsed > 1000)
				*(long *)voice->crossfade_start_time = 0;
			else
			{
				fade_in_gain = sound_curve_get_gain(1, (real)elapsed, 1000.0f);
				fade_out_gain = sound_curve_get_gain(1, (real)elapsed, -1000.0f);
			}
		}
		long doppler_fade = (voice->output_flags & 2) ? fade_in_gain : fade_out_gain;
		spatial_state->doppler_scale = sound_decibels_to_gain(*(real *)&doppler_fade);
		voice->previous_output_flags = voice->output_flags;
		spatial_state->nonspatial_gain = *((voice->output_flags & 1) ? &fade_in_gain : &fade_out_gain);
		long const *voice_fade = (voice->output_flags & 2) ? &fade_in_gain : &fade_out_gain;
		long voice_decibels = sound_gain_to_decibels(spatial_state->position_gain);
		*(real *)&voice_decibels += *(real const *)voice_fade;
		spatial_state->voice_gain = voice_decibels;
	}
	spatial_state->output_flags = voice->output_flags;
	spatial_state->left_gain = 0;
	spatial_state->right_gain = 0;
	if (SOUND_FLAG(sound->location.flags, 11))
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes;
		s_unknown_5c *sound_class = sound_class_by_index(definition->promotion_index);
		real definition_sum = *(real const *)((byte *)sound_class + 0x14) + *(real const *)&spatial_state->nonspatial_gain;
		spatial_state->nonspatial_gain = *(long *)&definition_sum;
	}
	if (!TEST_FIELD_BIT(sound->source_updated) && sound->source && sound->source->spatialize)
	{
		s_sound_channel_spatial_state adjusted_state = *spatial_state;
		if (sound->source->spatialize(sound->object_index, sound->definition_index, (s_sound_source_view const *)&sound->marker, (s_sound_spatialization_view *)&adjusted_state))
			*spatial_state = adjusted_state;
	}
}
#pragma inline_depth()

void sound_driver_begin_frame(void);
void sound_voices_update_output(void);
void sound_driver_end_frame(void);
void sound_cache_new_frame(void);

// Keeps the voices and streams going while the game waits, at most once in the time of a tick.
// @retail 0x125d60
void sound_system_update_while_waiting(void)
{
	long elapsed_ticks = SOUND_SYSTEM->last_update_ticks;
	elapsed_ticks = GetTickCount() - elapsed_ticks;
	if (g_current_game_options && g_current_game_options->is_running && (real)elapsed_ticks > g_game_time_globals->rate * 1000.0f)
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		sound_system->updating_while_waiting = true;
		if (!sound_system->changing_pause)
		{
			sound_system->changing_pause = true;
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
			sound_system->changing_pause = false;
		}
		sound_system->updating_while_waiting = false;
	}
}

void __stdcall sounds_after_load(dword flags);

/* Fades out every playing sound over 0.3 seconds, waits 300 milliseconds for that, then stops all sounds and
   disables the sound system until sound_system_reset_for_map. It does not fade while the system is paused. */
// @retail 0x1257b0
void sound_system_fade_out_and_stop_all(void)
{
	if (!SOUND_SYSTEM->is_paused && SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		long start_ticks = GetTickCount();
		s_record_pool *sounds = g_sound_sources;
		long sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, 0));
		if (sound_index != NONE)
		{
			do
			{
				sound_playbacks_crossfade(0, NONE, sound_index, 0.3f);
				sound_index = data_datum_index(sounds, record_pool_get_next_used_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
			} while (sound_index != NONE);
			real end_ticks = (real)start_ticks;
			end_ticks += 300.0f;
			bool waiting = true;
			while (waiting)
			{
				if (GetTickCount() < end_ticks)
					sound_system_update_while_waiting();
				else
					waiting = false;
			}
		}
	}
	sounds_after_load(0);
	SOUND_SYSTEM->enabled = false;
	if (g_looping_sounds)
		record_pool_release_all((s_record_pool *)g_looping_sounds);
	if (g_looping_sound_controllers)
		record_pool_release_all((s_record_pool *)g_looping_sound_controllers);
	g_sound_globals_definition = NULL;
	sound_effects_restore_defaults();
	for (short impulse = 0; impulse < 2; impulse++)
		SOUND_DRIVER_GLOBALS->impulse_ids[impulse] = NONE;
}

struct s_looping_channel_properties;
struct s_looping_effect_playback;
struct s_looping_impulse_parameters;
void sound_voice_build_channel_properties(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties);
void sound_driver_channel_prepare(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects);
void sound_driver_channel_update(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects, bool keep_pitch);
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *parameters);

/* The properties of a channel for the sound driver, the same as s_looping_channel_properties: 0x30 bytes of
   settings, then the routing, effects and impulse. */
struct s_sound_channel_settings
{
	dword field_0;
	long field_4;
	real pitch;
	long gain;
	byte field_10[0x1c];
	long controller_index;
	dword routing_flags;
	short speaker_mode;
	byte field_36[0x48 - 0x36];
	byte playback_effects[0x420];
	byte impulse_parameters[0x10];
};

// Sets the gain and pitch of a voice that plays a one-shot sound and queues its next chunk. The first call
// starts the channel (sound flag 9 is set from then on). Pitches are in cents; a sound with a position adds
// the doppler shift, from its controller if it has one, times the factor at 0x48 of its class.
// looping_sound_feed_voice does this for the sounds of looping sounds.
// @retail 0x128ca0
void sound_voice_update_one_shot(short voice_index, s_decibels output_gain, s_looping_channel_spatialization const *spatialization)
{
	s_sound_voice *voice = &g_sound_voices[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	s_sound_channel_settings settings;
	settings.field_0 = 0;
	memset((byte *)&settings + 4, 0, 0x2c);
	settings.routing_flags = 0;
	memset((byte *)&settings + 0x34, 0, 0x444);
	s_sound_playback_parameters *parameters = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index];
	real source_scale = sound->location.scale;
	short const *pitch_bounds = &parameters->pitch_lower;
	real lower = (real)pitch_bounds[0];
	real sound_pitch = ((real)pitch_bounds[1] - lower) * source_scale + sound->pitch + lower;
	s_decibels gain_sum = *(s_decibels *)&sound->location.gain + (*(s_decibels *)&sound->gain + output_gain);
	s_decibels total_gain((dword)sound_definition_get_gain(definition, *(long *)&gain_sum, source_scale));
	sound_voice_build_channel_properties(voice_index, (s_looping_track_sound *)sound, spatialization, (s_looping_channel_properties *)&settings);
	s_sound_pitch_range *pitch_range = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + sound->pitch_range_index];
	s_sound_permutation const *current_permutation = &SOUND_GLOBALS_CHUNKS->permutations[pitch_range->first_permutation + sound->permutation_index];
	settings.speaker_mode = 0;
	settings.controller_index = sound->effect_index;
	settings.pitch = sound_pitch - (real)SOUND_GLOBALS_DEFINITIONS->pitch_bounds[pitch_range->bounds_index].natural_pitch;
	if (sound->priority & 2)
	{
		s_unknown_5c *sound_class = sound_class_by_index(definition->promotion_index);
		real doppler_pitch;
		if (sound->effect_index != NONE)
		{
			s_sound_controller_view *controller = (s_sound_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data + (sound->effect_index & 0xffff);
			doppler_pitch = controller->definition_index != NONE ? ((real *)((byte *)controller + 0xc))[sound->listener_index] : 0.0f;
		}
		else
			doppler_pitch = sound_listener_get_doppler_pitch(sound->listener_index, &sound->location.spatial);
		settings.pitch += *(real *)((byte *)sound_class + 0x48) * ((s_sound_channel_spatial_state const *)spatialization)->doppler_scale * doppler_pitch;
	}
	if (!(bool)((sound->flags >> 9) & 1))
	{
		s_decibels start_gain;
		start_gain = s_decibels((real)current_permutation->gain);
		start_gain = start_gain + total_gain;
		settings.gain = decibels_pin(*(long *)&start_gain);
		sound_driver_channel_prepare(g_sound_voices[voice_index].channel_index, (s_looping_channel_properties *)&settings, (s_looping_effect_playback *)settings.playback_effects);
		sound_driver_trigger_impulse((s_looping_impulse_parameters *)settings.impulse_parameters);
		sound_voice_queue_chunk(voice_index, current_permutation, sound->chunk_index);
		char count = NONE;
		if (sound->effect_index != NONE)
		{
			s_sound_controller_view *synch_controller = (s_sound_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data + (sound->effect_index & 0xffff);
			if (synch_controller->definition_index != NONE)
			{
				count = synch_controller->synch_count;
				synch_controller->synch_count--;
				synch_controller->synch_playback = false;
			}
			sound->synch_count = count;
		}
		sound->flags |= 0x200;
	}
	else if (voice->permutation)
	{
		s_decibels update_gain;
		update_gain = s_decibels((real)voice->permutation->gain);
		update_gain = update_gain + total_gain;
		settings.gain = decibels_pin(*(long *)&update_gain);
		sound_driver_channel_update(g_sound_voices[voice_index].channel_index, (s_looping_channel_properties *)&settings, (s_looping_effect_playback *)settings.playback_effects, true);
	}
	if (!TEST_FIELD_BIT(sound->stop_requested))
	{
		if (TEST_FIELD_BIT(sound->transition_pending) && !voice->next_permutation && (byte)sound_playback_request_chunk((s_looping_track_sound *)sound))
		{
			sound_voice_queue_chunk(voice_index, current_permutation, sound->chunk_index);
			sound->transition_pending = false;
		}
		if (!TEST_FIELD_BIT(sound->transition_pending))
		{
			short next_chunk = (short)sound_permutation_next_chunk((s_permutation_group *)current_permutation, sound->chunk_index);
			if (next_chunk != NONE)
			{
				sound_playback_set_chunk(voice->sound_index, sound->definition_index, sound->pitch_range_index, sound->permutation_index, next_chunk);
				sound_playback_request_chunk((s_looping_track_sound *)sound);
				sound->transition_pending = true;
			}
			else
			{
				flags_set_bit(&sound->flags, 6, true);
				sound_voice_mark_last_chunk(voice_index);
			}
		}
	}
}

struct s_sound_driver_channel_usage;
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage);
void looping_sound_feed_voice(short voice_index, real gain, s_looping_channel_spatialization const *spatialization);

// Works out the fade, gain and place of every voice, updates its channel, and stops sounds that have faded
// out (reason 4). In the end the sound's source is told what plays and how far it has got.
// @retail 0x1293f0
void sound_voices_update_output(void)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;
	long master_gain = sound_gain_to_decibels(sound_system->master_fade);
	sound_driver_get_channel_usage((s_sound_driver_channel_usage *)sound_system);
	for (long voice_index = 0; voice_index < SOUND_SYSTEM->voice_count; voice_index++)
	{
		s_sound_voice *voice = &g_sound_voices[(short)voice_index];
		if (voice->sound_index == NONE || voice->stream_reset)
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
		long voice_gain = sound_playback_get_fade_gain(voice->sound_index);
		long fade_gain = voice_gain;
		if (*(real *)&fade_gain + *(real *)&sound->location.gain <= -64.0f)
		{
			s_sound_playback *silent_sound = SOUND_PLAYBACK_GET(voice->sound_index);
			if (TEST_FIELD_BIT(silent_sound->fading) && silent_sound->fade_start_time > silent_sound->fade_end_time)
			{
				sound_playback_stop(voice->sound_index, 4);
				voice->sound_index = NONE;
				continue;
			}
		}
		s_sound_playback *fading_sound = SOUND_PLAYBACK_GET(voice->sound_index);
		if (TEST_FIELD_BIT(fading_sound->fading) && fading_sound->fade_end_time > fading_sound->fade_start_time && SOUND_SYSTEM->time >= fading_sound->fade_end_time)
			flags_set_bit(&fading_sound->flags, 7, false);
		if (voice->channel_index == NONE)
			continue;
		s_sound_channel_spatial_state spatial_state;
		sound_voice_spatialize((short)voice_index, &voice_gain, (s_looping_channel_spatialization *)&spatial_state);
		*(real *)&voice_gain = *(real *)&voice_gain + *(real *)&master_gain;
		if ((1 << SOUND_PLAYBACK_GET(voice->sound_index)->state) & 0x1e)
			looping_sound_feed_voice((short)voice_index, *(real *)&voice_gain, (s_looping_channel_spatialization *)&spatial_state);
		else
			sound_voice_update_one_shot((short)voice_index, *(s_decibels *)&voice_gain, (s_looping_channel_spatialization *)&spatial_state);
		if (!TEST_FIELD_BIT(sound->source_updated) && sound->source && sound->source->proc2)
			sound->source->proc2(sound->object_index, (long)sound->source_data, sound->definition_index, sound->pitch_range_index, (long)voice->permutation, *(long *)&voice->playback_time);
	}
}

long camera_get_view_type(long local_player_index);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
void unit_locate_head(long unit_index, point3f *position);
void quaternion_from_two_directions(quaternionf *out, vector3f const *from, vector3f const *to);
void quaternion_blend_linear(quaternionf const *start, quaternionf const *end, quaternionf *out, real fraction);
extern quaternionf *g_real_math_identity_quaternion;
extern const s_sound_driver_reverb g_sound_driver_default_reverb;
void sound_driver_set_listener(s_sound_listener const *listener);

/* the view of a local player, the start of the state in g_camera_observer_cameras */
struct s_local_player_view
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward;
	vector3f up;
};

/* A seat of a unit's definition (0xb0 bytes). The blend moves the listener from the camera (0) to the head of
   the unit in the seat (1). */
struct s_listener_seat
{
	byte unknown00[0x40];
	real listener_blend;
	byte unknown44[0xb0 - 0x44];
};

struct s_listener_unit_definition
{
	byte unknown00[0x1cc];
	s_listener_seat *seats;
};

struct s_listener_unit
{
	long definition_index;
	byte unknown04[0x10];
	long parent_index;
	byte unknown18[0x180 - 0x18];
	vector3f looking;
	byte unknown18c[0x1fc - 0x18c];
	short seat_index;
};

struct s_listener_object_header
{
	byte unknown00[8];
	s_listener_unit *object;
};

struct s_sound_driver_environment
{
	s_sound_driver_reverb const *reverb;
	s_sound_driver_occlusion occlusion;
	real fade;
};

struct s_sound_driver_listener
{
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	long environment_count;
	s_sound_driver_environment const *environments;
};

PRIVATE inline s_listener_unit *listener_unit_get(long index)
{
	return ((s_listener_object_header *)g_object_headers->data)[index & 0xffff].object;
}


/* The view of a local player, or NULL when no structure bsp is loaded. The same as
   camera_observer_player_get_view_state, inline here to match the original's code. */
static inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		result = &g_camera_observer_cameras[local_index].state;
	}
	return result;
}

/* Rotates a vector by a unit quaternion. The result must not be the same vector. */
PRIVATE inline void quaternion_transform_vector(quaternionf const *q, vector3f const *v, vector3f *out)
{
	real m = 2.0f * q->w * q->w - 1.0f;
	real d = 2.0f * (q->j * v->j + q->k * v->k + q->i * v->i);
	real w2 = 2.0f * q->w;
	out->i = (q->j * v->k - q->k * v->j) * w2 + q->i * d;
	out->i += m * v->i;
	out->j = (q->k * v->i - q->i * v->k) * w2 + q->j * d;
	out->j += m * v->j;
	out->k = (q->i * v->j - q->j * v->i) * w2 + q->k * d;
	out->k += m * v->k;
}

/* Whether a point lies in the zone of its location's cluster. This is the test of location_point_is_submerged
   without the zone index: zone bit 0x80 means that only the points below the zone's plane are in it. The two
   places that set the result match the original's code. */
PRIVATE __forceinline bool location_point_in_cluster_zone(s_location const *location, point3f const *point)
{
	bool result = false;

	if (location->cluster_index != NONE)
	{
		s_location_zone_cluster *cluster = &((s_location_zone_bsp *)g_loaded_level_section)->clusters[location->cluster_index];

		if (cluster->zone != NONE)
		{
			s_location_zone *entry = &((s_location_zone_bsp *)g_loaded_level_section)->zones[cluster->zone & 0x7f];
			plane3f const *plane = &entry->plane;

			if (entry->index != NONE)
			{
				if (cluster->zone & 0x80)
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

// Places a listener at the view of each local player and tells the driver the sound environments. In view
// type 1, a player in a vehicle seat hears from between the camera and the unit's head, by the seat's blend.
// The driver's own listener stays at the origin, because sounds are sent to it relative to their listener.
// @retail 0x127400
void sound_listeners_update(bool update_driver)
{
	if (!g_current_game_options || !g_current_game_options->is_running)
		return;
	for (long i = 0; i < 4; i++)
	{
		s_sound_listener *listener = &SOUND_SYSTEM->listeners[i];
		if (local_player_is_active(i))
		{
			long unit_index = local_player_is_active(i) ? ((s_player_datum *)g_player_records->data)[g_local_player_assignments->entries[i] & 0xffff].unit_index : NONE;
			short mode = (short)camera_get_view_type(i);
			vector3f forward;
			vector3f up;
			point3f position;
			vector3f velocity;
			s_location location;
			if (unit_index != NONE && ((1 << camera_get_view_type(i)) & 3))
			{
				s_listener_unit const *unit = listener_unit_get(unit_index);
				s_local_player_view const *view = (s_local_player_view const *)local_player_state(i);
				if (unit->parent_index != NONE && unit->seat_index != NONE && mode != 0)
				{
					s_listener_unit_definition const *definition = (s_listener_unit_definition const *)g_tag_instances[listener_unit_get(unit->parent_index)->definition_index & 0xffff].bytes;
					s_listener_seat const *seat = &definition->seats[unit->seat_index];
					point3f eye;
					unit_locate_head(unit_index, &eye);
					position.x = interpolate_linear(view->position.x, eye.x, seat->listener_blend);
					position.y = interpolate_linear(view->position.y, eye.y, seat->listener_blend);
					position.z = interpolate_linear(view->position.z, eye.z, seat->listener_blend);
					quaternionf rotation;
					quaternion_from_two_directions(&rotation, &view->forward, &unit->looking);
					quaternion_blend_linear(g_real_math_identity_quaternion, &rotation, &rotation, seat->listener_blend);
					quaternion_transform_vector(&rotation, &view->forward, &forward);
					quaternion_transform_vector(&rotation, &view->up, &up);
					object_root_read_velocities(unit_index, &velocity, NULL);
					location_find_for_position(&location, &position);
					if (location.cluster_index == NONE)
						location = view->location;
				}
				else
				{
					forward = view->forward;
					up = view->up;
					position = view->position;
					velocity = view->velocity;
					location = view->location;
				}
			}
			else
			{
				s_local_player_view const *view = (s_local_player_view const *)local_player_state(i);
				forward = view->forward;
				up = view->up;
				position = view->position;
				velocity = view->velocity;
				location = view->location;
			}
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
	if (update_driver)
	{
		s_sound_driver_environment environments[2];
		for (long j = 0; j < 2; j++)
		{
			s_sound_environment *environment = &SOUND_SYSTEM->environments[j];
			environments[j].reverb = environment->index == NONE ? &g_sound_driver_default_reverb : (s_sound_driver_reverb *)g_tag_instances[environment->index & 0xffff].bytes;
			environments[j].occlusion = *(s_sound_driver_occlusion *)&environment->lower_azimuth;
			environments[j].fade = environment->fade;
		}
		s_sound_driver_listener driver_listener;
		driver_listener.forward = *g_real_math_forward3d;
		driver_listener.up = *g_real_math_up3d;
		driver_listener.position = *g_real_math_origin3d;
		driver_listener.velocity = *g_real_math_zero_vector3d;
		driver_listener.environment_count = 2;
		driver_listener.environments = environments;
		sound_driver_set_listener((s_sound_listener const *)&driver_listener);
	}
}

#include "physical_memory.h"
void sound_class_fades_update(real delta);
void looping_sound_controllers_update(void);
void looping_sounds_update(bool update);
long players_first_active_local_player(void);
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

/* Pointers to the results of the obstruction tests, for each voice buffer here and for each channel in the
   next table. The clearing function matches the original's code. */
struct s_voice_value_table
{
	vector3f *values[0x40];

	void clear()
	{
		memset(values, 0, sizeof(values));
	}
};

struct s_channel_value_table
{
	vector3f *values[0x80];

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
		SOUND_SYSTEM->changing_pause = true;
		sound_driver_begin_frame();
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		if (sound_system->enabled)
		{
			if (sound_system->is_paused && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
			{
				sound_system->changing_pause = true;
				sound_system->is_paused = false;
				for (long voice_index = 0; voice_index < SOUND_SYSTEM->voice_count; voice_index++)
					sound_voice_restart_stream((short)voice_index);
				looping_sound_controllers_synchronize(true);
				sound_driver_resume_impulses();
				dword ticks = GetTickCount();
				sound_system = SOUND_SYSTEM;
				sound_system->last_update_ticks = ticks;
				sound_system->changing_pause = false;
			}
			sound_driver_get_channel_usage((s_sound_driver_channel_usage *)sound_system);
			if (!sound_system->is_paused)
			{
				sound_system_update_time();
				sound_system = SOUND_SYSTEM;
			}
			sound_class_fades_update(sound_system->elapsed_time);
			sound_listeners_update(true);
			looping_sound_controllers_update();
			looping_sounds_update(*(bool *)&SOUND_SYSTEM->sources_updated[0]);
			sound_voices_update_chunks();
			sound_playbacks_update();
			sound_playbacks_assign_voices();
			s_voice_position_batch batch;
			batch.count = 0;
			s_voice_value_table voice_values;
			s_channel_value_table channel_values;
			voice_values.clear();
			channel_values.clear();
			sound_voices_gather_obstruction_tests(&batch, voice_values.values, channel_values.values);
			long local_player_index = players_first_active_local_player();
			while (local_player_index != NONE)
			{
				sound_listener_test_voice_obstruction(local_player_index, &batch);
				local_player_index = local_player_next_inline(local_player_index);
			}
			sound_voices_apply_obstruction(voice_values.values, channel_values.values);
			sound_voices_update_output();
			if (SOUND_SYSTEM->sources_updated[0])
				SOUND_SYSTEM->sources_updated[1]++;
		}
		sound_driver_end_frame();
		looping_sound_controllers_synchronize(false);
		SOUND_SYSTEM->sources_updated[0] = 0;
		SOUND_SYSTEM->changing_pause = false;
	}
	physical_memory_new_frame((s_physical_object *)g_sound_cache_allocator);
}
