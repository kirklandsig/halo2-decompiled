// @flags /O2 /arch:SSE /Gr
#include "pool_storage.h"
/* SOUND_PLAYBACK.CPP: the playing sounds and their definitions: per-sound
   overrides of the definition's class (distances, cone angles and gain) and
   the random gain and pitch drawn from the class. */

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

/* a sound being played */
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

/* a sound class, in the sound globals (0x38 bytes) */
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

/* how a sound class is ducked while an ambience plays (16 bytes): its gain
   in decibels (real bits), faded in, held, and faded out */
struct s_sound_class_ducking
{
	s_decibels gain;
	real fade_in_time;
	real hold_time;
	real fade_out_time;
};

/* a sound class of the sound classes tag (sound_class_by_index, 0x5c bytes) */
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

static inline real real_decompress_angle(long value)
{
	if (value == 0)
		return 0.f;
	if (value >= 0xffff)
		return k_pi;
	return ((0xffff - value) * 0.f + value * k_pi) * (1.f / 65535.f);
}

// Tells whether the sounds of a class must stop when their source is gone.
// @retail 0x124f90
bool sound_class_stops_without_source(s_sound const *sound)
{
	return TEST_FIELD_BIT(sound->shares_object_voice) || TEST_FIELD_BIT(sound->stops_without_source) || TEST_FIELD_BIT(sound->stops_on_source_death);
}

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

/* inline: callers that keep it out of line (looping_sound_inspect_ranges) then save their scratch
   registers around it, as retail does */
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

// Tells whether a sound is louder in one direction, by its own cone angles or by its definition.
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

// volatile, as retail does it: the zero is stored to the stack and loaded back
// as a float, and the scale is read through its pointer at the point of use
static __forceinline long decibels_add_fraction(long arg_0, long arg_1, real const volatile *arg_2)
{
    long local_0 = arg_0;
    s_decibel_value local_1;
    local_1.gain = *(real *)&local_0;
    long volatile local_2 = 0;
    real local_3 = *(real const *)&local_2;
    local_1.gain = (local_1.gain - local_3) * *arg_2 + local_3;
    local_0 = arg_1;
    local_1.gain += *(real *)&local_0;
    *(real *)&local_0 = local_1.gain;
    return local_0;
}

// @retail 0x125260
long sound_definition_random_gain(s_sound_definition const *definition)
{
	s_sound_class *sound_class = sound_globals_class_by_index(definition->class_index);

	real volatile local_0 = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
	return decibels_add_fraction(sound_class->gain_variance, sound_class->gain_base, &local_0);
}

// @retail 0x1252f0
real sound_definition_random_pitch(s_sound_definition const *definition, dword *seed)
{
	real local_0;
	s_sound_class *sound_class = sound_globals_class_by_index(definition->class_index);
	local_0 = random_real_between(seed, __FILE__, __LINE__, (real)sound_class->pitch_lower, (real)sound_class->pitch_upper);
	return local_0;
}

/* ---- the sound system's globals ---- */

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;
extern s_record_pool *g_sound_sources;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_sound_driver_globals;

/* an environment the sound system fades between (0x1c bytes): how long it
   takes, how far it has faded in, which it is and its settings */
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

/* a listener of the sound system (0x48 bytes) */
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

/* the sound system's state, as these functions read it */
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

/* 0x34 bytes */
struct s_sound_channel
{
	byte unknown00[0xc];
	s_sound_channel_flags state;
	byte unknown10[0x24];
};

/* sets or clears one bit of a flags word */
static inline void flags_set_bit(word *flags, long bit, bool value)
{
	if (value)
		*flags |= (word)(1 << bit);
	else
		*flags &= ~(word)(1 << bit);
}

struct s_sound_permutation;

/* 0x24 bytes */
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

/* a playing sound's reference count, in the g_sound_cache_entries array */
struct s_sound_reference
{
	byte unknown00[4];
	byte reference_count;
	byte unknown05[0xb];
};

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
	/* the level's data keeps a count here (2 in the first level's sounds), which
	   the console's test of the whole byte takes for true; a bool is 0 or 1 to
	   another compiler, which may test its lowest bit alone */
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

// The codec stores the packet buffer pointer at offset 0x14.
// At 0x10 it keeps the bytes of a sound address the driver's buffers take, which sound_driver_initialize also sets.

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

// @retail 0x125ef0
void sound_reference_release(s_sound_reference_holder *holder)
{
	s_sound_reference *reference = (s_sound_reference *)g_sound_cache_entries->data + (holder->reference_index & 0xffff);

	reference->reference_count--;
}

// Tells whether a sound has a format that can be played and permutations to choose from.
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

/* how far a sound is from a listener: none for a sound without a position,
   the square of the distance for one placed in the world (on the ground
   plane, unless the listener is out of its height range), the distance from
   the listener for one attached to it */
real magnitude3d(vector3f const *v);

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

// @retail 0x12af90
void sound_channel_clear(short channel_index)
{
	if (channel_index != NONE)
		SOUND_SYSTEM->channel_bits[channel_index >> 5] &= ~(1 << (channel_index & 31));
}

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
struct s_sound_driver_counts
{
	short channels[3];
	byte per_type_voice_count[6];
	short voices;
};
bool sound_driver_initialize(s_sound_driver_counts const *counts);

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

// Lets go of the cached chunk a playing sound holds.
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

// @retail 0x129fe0
bool sound_voice_promotion_enabled(short voice_index)
{
	bool result = true;
	s_sound_voice *local_0 = g_sound_voices + voice_index;
	long sound_index = *(long const volatile *)&local_0->sound_index;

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

/* the tables of the sound globals, as the chunk lookups read them */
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

/* what the sound cache request (sound_cache_chunk_acquire_page) returns */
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

/* requests the first chunk of a sound's first permutation */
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

/* queues a chunk on a voice's stream: the first one, or the one after it */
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

/* restarts a voice's reset stream where it had played to: its position in
   the current chunk and its chunks queued again */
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

/* moves a voice on to its queued chunk once its stream has played the
   current one, and advances its play time */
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

/* the sound mix tag the globals name (0x14), as the sound system reads it */
struct s_globals_sound_view
{
	byte unknown00[0x14];
	long sound_mix_index;
};

struct s_sound_mix_view
{
	byte unknown00[0x18];
	dword levels_a[2];
	dword levels_b[2];
	byte settings[0x20];
	vector3f master_fade_times;
};

void __stdcall sound_driver_apply_mix(dword const *levels_a, dword const *levels_b, void const *settings);

/* applies the globals' sound mix to the sound driver */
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

/* moves every voice on to its queued chunk */
// @retail 0x1290d0
void sound_voices_update_chunks(void)
{
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
		sound_voice_update_chunks(i);
}

void sound_voice_release(long voice_index);

/* frees a voice: unlocks its chunks, flushes its stream and releases its
   driver voice */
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

/* ---- how often a sound may start (the sound globals' rate limits) ---- */

/* advances a sound's rate limit to the current time; true while the sound
   must not start */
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

/* asks a playing sound's source where it is; a sound whose source is gone
   keeps playing only while it may be heard */

/* the third caller of 0x127f10, sound_effect_can_update (sound effects),
   passes the flags as the address of a local: retail passes them on
   the stack and the source in edi */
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
static __forceinline bool sound_playback_refresh_source(long arg_0, s_sound_playback *arg_1, s_sound_playback_flags *arg_2)
{
    bool local_1 = true;
    s_sound_source_callbacks const *local_0 = arg_1->source;
    if (local_0 && local_0->update && (arg_1->start_time < SOUND_SYSTEM->time || SOUND_SYSTEM->is_paused))
        local_1 = sound_playback_update_source(arg_0, local_0, arg_2);
    return local_1;
}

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

/* ---- gains in decibels, held as real bits ---- */

long sound_definition_gain_lower(s_sound_definition const *definition);
long sound_definition_gain_upper(s_sound_definition const *definition);
real sound_decibels_to_gain(real decibels);
long sound_gain_to_decibels(real gain);

/* a sound class's gain in decibels: its fade, ducked by the current and the
   previous ambience */
// Matched via s_decibels::operator+(s_decibels const &) and uniform 1.0f > t ternaries.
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

/* decibels_add on the values in place: retail reads both operands where they are */
static inline long decibels_sum(long const &a, long const &b)
{
	real result = *(real const *)&a + *(real const *)&b;

	return *(long *)&result;
}

/* a sound's gain in decibels: between its definition's bounds, with its
   class's and the caller's */
inline long sound_definition_get_gain(void const *definition_pointer, long gain, real interpolation);
// Gets a sound gain in decibels: between the bounds of its definition, plus its class and a given gain.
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

/* requests the chunk a playing sound is at; true once it is loaded. Retail
   keeps the sound on the stack (ret 4): its address is taken */
struct s_looping_track_sound;

// Asks the sound cache for the chunk a playing sound is at; true once it is loaded.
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

/* how loud a sound is at a distance: 1 inside its minimum distance, falling
   off with the distance and to nothing at its maximum distance */
// @retail 0x12ac20
real sound_get_distance_gain(long definition_index, s_sound const *sound, real distance)
{
	real minimum_distance;
	real maximum_distance;
	real gain;

	/* the getter is expanded inline for the test and called for the value */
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

// Gets how loud a sound is from its distance and from the angle between it and its direction.
// @retail 0x12ad30
real sound_get_position_gain(s_sound const *sound, vector3f const *offset, long definition_index, vector3f const *direction)
{
#if GAME_BUILD
	/* retail adds this sum one rounded step at a time and takes the root of the real: the other roots of a length add
	   their products unrounded (port/README.md, "Host differences") */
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
			/* the angle between the two is symmetric; the direction goes first */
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

/* a looping sound's controller (g_looping_sound_controllers, looping_sounds.cpp), as a
   playing sound's deletion reads it (0x1c bytes): deleting a synchronized
   sound counts it down and clears the controller's playback flag */
struct s_sound_controller_view
{
	byte unknown00[3];
	byte synch_count : 7;
	byte synch_playback : 1;
	long definition_index;
	byte unknown08[0x14];
};

void looping_sound_controller_release(long index);

/* deletes a playing sound, letting go of its looping sound's controller */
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

/* stops a playing sound: frees its voice, lets go of its chunk, tells its
   source why it stopped and deletes it */
__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);
// Stops a playing sound: frees its voice and chunk, tells its source the reason and deletes it.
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

/* whether a playing sound should give way to another: the other's class has
   a higher priority, or the same sound plays it louder, or this one is
   farther than a distance */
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

/* finds a voice for a playing sound: a free one of its definition's type,
   or the one whose sound should give way to it the most (reason 9) */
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


/* a gain in decibels between two gains in decibels (real bits), along a
   curve: linear in gain, or its power */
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

/* the gain in decibels of a value within a range, along a curve; a negative
   range runs the other way */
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

/* a gain in decibels (real bits) pinned to [-64, 0] */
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

/* a playing sound's fade in decibels: from its fade gain to silence or from
   silence to it, between its fade's start and end times */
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

/* fades a playing sound out over 300 ms from where its fade is, after
   telling its source it is going */
void word_flag_set(word *flags, long bit, bool value);

// Takes a playing one-shot sound from its source and fades it out over 300 ms.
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

/* fades one playing sound in and another out over a duration in seconds,
   along a curve */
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

/* which of a sound's voices to take over for another sound: the one playing
   longest past its class's preemption time, or one of a quieter sound */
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

/* a sound's voices playing the same definition, and those of them from the
   same source (looping_sounds.cpp has the full structures) */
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

/* counts the other voices playing a sound's definition, and those of them
   from the same source, against its class's limits */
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

/* the flags of a sound class of the sound classes tag */
struct s_sound_class_flags_view
{
	byte unknown00[8];
	word flag0 : 1;
	word shares_object_voice : 1;
	word unknown08 : 14;
};

/* finds a voice for a playing sound: the one it already has; for a class
   whose sounds share their object's voice, a voice of another such sound of
   the same object (reason 13, stopping that sound); otherwise within its
   class's voice limits (reasons 5 and 6 when it must take over one of its
   definition's or its source's voices) */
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

/* advances the sound system's clock and the ambience fades, and fades the
   master gain out while the game asks for it (after its delay) and back in
   once nothing is busy */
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

/* the structure bsp's leaves (8 bytes), as the listeners' locations read them */
struct s_structure_bsp_leaves_view
{
	byte unknown00[0x30];
	struct
	{
		short cluster_index;
		byte unknown02[6];
	} *leaves;
};

/* finds where in the structure bsp the playing sounds and the listeners are */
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

/* moves an angle toward a target, by at most maximum */
static inline void approach_angle(real *angle, real target, real maximum)
{
	real delta = target - *angle;

	sound_apply_limited_delta(angle, delta, maximum);
}

/* moves the sound system's two environments toward the two requested:
   each request takes the slot already holding it or a faded-out one and
   fades it in over its transition time; slots no request takes fade out */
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

/* ---- starting a sound ---- */

long __stdcall sound_source_find_listener(s_sound_source_location const *source, real maximum_distance, real *distance);
short sound_definition_rate_limit_pitch_range(long stage_index, s_sound_definition const *definition);
struct s_looping_playback_definition;
short sound_definition_choose_pitch_range(s_looping_playback_definition *definition, short previous, real pitch);
short sound_pitch_range_next_permutation(short set_index, s_sound_definition const *definition);
struct s_sound_effect_request;
void sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);
long record_pool_allocate(s_record_pool *data);
long looping_sound_controller_find_and_reference(long definition_index);

/* a sound class of the sound classes tag, as starting a sound reads it */
struct s_sound_class_start_flags
{
	byte unknown00[0xa];
	word flag0 : 1;
	word flag1 : 1;
	word ignores_obstruction : 1;
	word unknown0a : 13;
};

/* the flags a playing sound's location starts with, as bytes */
struct s_sound_location_byte_flags
{
	byte is_ambient : 1;
	byte unknown00 : 6;
	byte ignores_obstruction : 1;
};

/* a flag bit of a word, tested on its zero-extended value */
#define SOUND_FLAG(flags, bit) ((bool)(((dword)(flags) >> (bit)) & 1))

class c_synchronized_sound_group
{
public:
	void add_unstarted_sounds(long count);
};

c_synchronized_sound_group *looping_sound_controller_from_index(long index);

struct s_sound_transmission_view;
bool sound_listener_is_unreachable(long listener_index, s_sound_transmission_view const *sound, real scale);

/* the type of a sound's location (1: in the world) */
struct s_sound_location_type_view
{
	byte unknown00[3];
	byte type : 4;
	byte unknown03 : 4;
};

/* the first local player in use, or NONE */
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

/* the listener nearest a sound within its maximum distance, and how far it
   is; any local player's for a sound not in the world */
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

/* how far sound travels in a millisecond, inverted (g_sound_delay_per_unit) */
extern real const g_45e634;
real g_sound_delay_per_unit = g_45e634;

/* whether a sound would be heard: its definition can play, the random skip
   fraction lets it, a listener is in range and it is loud enough; the
   listener goes to *listener_index and why it would not play to *reason */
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

/* starts a sound from a play state: a new sound with the state's location,
   gain, pitch and source, at a pitch range and permutation; NONE if it would
   be too quiet or none is free */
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

/* starts a looping sound's track: as a sound is started from a play state,
   with why it did not start in *reason */
struct s_looping_detail_request;

// Starts a sound if it would be heard and is not started too often, and tells why it did not start.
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

/* the sound globals tag the globals name (0x20) */
struct s_globals_sound_globals_view
{
	byte unknown00[0x20];
	long sound_globals_index;
};

/* resets the sound system for a new map: the sound globals tag, the master
   fade, the clock, the ambiences, the environments and the listeners */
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

/* normalizes a vector, returning its length (left alone when it is near zero) */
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

/* the doppler shift of a sound for a listener, in cents: from the speeds of
   the listener and the sound toward each other, the speed of sound 111.5
   world units a second, the frequency ratio between 1/8 and 4 */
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
	/* the listener's scale, axes and position form a transform4x3f, as at the matrix4x3_unapply_point call below */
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

/* pauses or resumes the voices and impulse buffers together */
#pragma inline_depth(0)
// Pauses all voices for 0 or resumes them for 1; any other value only clears the paused flag.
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

/* clears the effects and stops sounds in the initial playback state */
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

/* finds a free channel and a buffer for a voice and assigns them to it; false
   when there is no channel, or no buffer where one is needed. Retail tests the low
   byte of the complemented buffer status for the playing bit, and sign-extends the
   voice's type byte straight from memory (the search takes a long). */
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

/* assigns a free channel and, when needed, a shared driver voice.
   Retail's three results are separate values: true at the entry (returned by the
   paths that need no channel), the step's false kept across the two failure calls,
   and the step's true after the stores; so the search, the buffer choice and the
   stores are one inlined step whose result is assigned here. */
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

static __forceinline void sound_driver_voice_force_update(s_sound_driver_voice *arg_0)
{
	arg_0->flags &= ~2;
}

// Sends the position, obstruction and occlusion of a voice to the driver.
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

// Updates the position of every voice in use with the result of its obstruction test.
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

// Ends playing sounds that are finished or lost their source, and fades those out of range out or in.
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
/* retail calls these two out of line */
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

/* the class flag 0x129100 reads (bit 6 of byte +0xa of a sound class) */
struct s_sound_class_obstruction_view
{
	byte unknown00[0xa];
	word unknown0a : 6;
	word skips_collision_traces : 1;
	word unknown0a7 : 9;
};

/* the first flags of a playing sound's location, as a word */
struct s_sound_location_flags_view
{
	word flag0 : 1;
	word unknown01 : 6;
	word ignores_obstruction : 1;
	word unknown08 : 8;
};

/* marks a voice buffer as seen */
static inline void sound_buffer_mark_seen(dword *seen, long index)
{
	seen[index >> 5] |= 1 << (index & 31);
}

// Gives the voices their channels and lists the sound positions to be tested for obstruction.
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

// Gives a voice to every sound that is due and loaded, and stops those that get none.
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

struct s_sound_speaker_gains
{
	real field_0[4];
};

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

vector3f *vector3d_decompress(dword arg_0, vector3f *arg_1);

vector3f *matrix4x3_unapply_vector(transform4x3f const *arg_0, vector3f const *arg_1, vector3f *arg_2);

#pragma inline_depth(0)
// Works out a voice position, distance gain and the gains of its two outputs, fading between them.
// @retail 0x129aa0
void sound_voice_spatialize(short arg_0, long *arg_1, s_looping_channel_spatialization *arg_2)
{
	s_sound_voice *local_0 = &g_sound_voices[arg_0];
	s_sound_playback *local_1 = SOUND_PLAYBACK_GET(local_0->sound_index);
	s_sound_channel_spatial_state *local_2 = (s_sound_channel_spatial_state *)arg_2;
	local_0->previous_output_flags = local_0->output_flags;
	local_0->output_flags = 0;
	switch (local_1->location.audible)
	{
	case 1:
	case 2:
		{
			s_sound_listener *local_3 = &SOUND_SYSTEM->listeners[local_1->listener_index];
			s_sound_position local_5;
			vector3f local_4 = *g_real_math_zero_vector3d;
			if (local_1->location.audible == 1)
			{
				sound_source_get_position((s_sound_location_source const *)&local_1->location, local_1->listener_index, &local_5.position);
				matrix4x3_unapply_point((transform4x3f const *)&local_3->velocity_scale, &local_5.position, &local_5.position);
				if ((byte)sound_has_direction((s_sound const *)&local_1->location, local_1->definition_index))
				{
					transform4x3f const *local_18 = (transform4x3f const *)&local_3->velocity_scale;
					vector3f *local_7 = vector3d_decompress(local_1->location.spatial.compressed_forward, &local_4);
					real local_8 = local_7->i;
					real local_9 = local_7->j;
					real local_10 = local_7->k;
					local_4.i = local_18->forward.k * local_10 + local_18->forward.j * local_9 + local_18->forward.i * local_8;
					local_4.j = local_18->left.k * local_10 + local_18->left.j * local_9 + local_18->left.i * local_8;
					local_4.k = local_18->up.k * local_10 + local_18->up.j * local_9 + local_18->up.i * local_8;
				}
				matrix4x3_unapply_vector((transform4x3f const *)&local_3->velocity_scale, &local_1->location.spatial.velocity, &local_5.velocity);
			}
			else
			{
				local_5.position = local_1->location.spatial.position;
				if ((byte)sound_has_direction((s_sound const *)&local_1->location, local_1->definition_index))
					vector3d_decompress(local_1->location.spatial.compressed_forward, &local_4);
				local_5.velocity = local_1->location.spatial.velocity;
			}
			if (local_1->priority & 2)
			{
				local_2->position_gain = sound_get_position_gain((s_sound const *)&local_1->location, (vector3f const *)&local_5.position, local_1->definition_index, &local_4);
				local_0->output_flags |= 2;
			}
			else
			{
				local_2->position_gain = sound_get_position_gain((s_sound const *)&local_1->location, (vector3f const *)&local_5.position, local_1->definition_index, &local_4);
				long class_gain = sound_gain_to_decibels(local_2->position_gain);
				real gain_sum = *(real const *)arg_1 + *(real const *)&class_gain;
				*arg_1 = *(long *)&gain_sum;
				local_0->output_flags |= 1;
			}
			if (SOUND_FLAG(local_1->location.flags, 11))
				local_0->output_flags |= 1;
			local_2->relative_position = *(vector3f *)&local_5.position;
		}
		break;
	case 0:
		/* retail ors the byte: it does not fold this into a store of 1 after the 0 above */
		g_sound_voices[arg_0].output_flags |= 1;
		if (SOUND_FLAG(local_1->location.flags, 8))
			local_2->position_gain = 0.0f;
		else
			local_2->position_gain = 1.0f;
		local_2->relative_position = *(vector3f *)g_real_math_origin3d;
		break;
	}
	local_2->doppler_scale = (local_0->output_flags & 1) ? 0.0f : 1.0f;
	long local_11 = SOUND_SYSTEM->time;
	if (!local_0->previous_output_flags)
	{
		*(long *)local_0->crossfade_start_time = 0;
		local_2->nonspatial_gain = *((local_0->output_flags & 1) ? &g_sound_playback_full_gain_db : &g_sound_playback_silence_db);
		/* retail selects the gain's address, calling only when the bit is set */
		long local_19;
		local_2->voice_gain = *((local_0->output_flags & 2) ? (local_19 = sound_gain_to_decibels(local_2->position_gain), &local_19) : &g_sound_playback_silence_db);
	}
	else
	{
		if (local_0->previous_output_flags != local_0->output_flags)
		{
			long local_26 = 1000 - *(long *)local_0->crossfade_start_time;
			*(long *)local_0->crossfade_start_time = local_11 - PIN(local_26 - local_11, 0, 1000);
		}
		long local_13 = 0;
		long local_14 = 0xc2800000;
		if (*(long *)local_0->crossfade_start_time > 0)
		{
			long local_15 = local_11 - *(long *)local_0->crossfade_start_time;
			if (local_15 > 1000)
				*(long *)local_0->crossfade_start_time = 0;
			else
			{
				local_13 = sound_curve_get_gain(1, (real)local_15, 1000.0f);
				local_14 = sound_curve_get_gain(1, (real)local_15, -1000.0f);
			}
		}
		long local_16 = (local_0->output_flags & 2) ? local_13 : local_14;
		local_2->doppler_scale = sound_decibels_to_gain(*(real *)&local_16);
		local_0->previous_output_flags = local_0->output_flags;
		local_2->nonspatial_gain = *((local_0->output_flags & 1) ? &local_13 : &local_14);
		long const *local_21 = (local_0->output_flags & 2) ? &local_13 : &local_14;
		long local_24 = sound_gain_to_decibels(local_2->position_gain);
		*(real *)&local_24 += *(real const *)local_21;
		local_2->voice_gain = local_24;
	}
	local_2->output_flags = local_0->output_flags;
	local_2->left_gain = 0;
	local_2->right_gain = 0;
	if (SOUND_FLAG(local_1->location.flags, 11))
	{
		s_sound_definition *local_22 = (s_sound_definition *)g_tag_instances[local_1->definition_index & 0xffff].bytes;
		s_unknown_5c *local_23 = sound_class_by_index(local_22->promotion_index);
		real definition_sum = *(real const *)((byte *)local_23 + 0x14) + *(real const *)&local_2->nonspatial_gain;
		local_2->nonspatial_gain = *(long *)&definition_sum;
	}
	if (!TEST_FIELD_BIT(local_1->source_updated) && local_1->source && local_1->source->spatialize)
	{
		s_sound_channel_spatial_state local_17 = *local_2;
		if (local_1->source->spatialize(local_1->object_index, local_1->definition_index, (s_sound_source_view const *)&local_1->marker, (s_sound_spatialization_view *)&local_17))
			*local_2 = local_17;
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
	long local_0 = SOUND_SYSTEM->last_update_ticks;
	local_0 = GetTickCount() - local_0;
	if (g_current_game_options && g_current_game_options->is_running && (real)local_0 > g_game_time_globals->rate * 1000.0f)
	{
		s_sound_system_view *local_1 = SOUND_SYSTEM;
		local_1->updating_while_waiting = true;
		if (!local_1->changing_pause)
		{
			local_1->changing_pause = true;
			if ((byte)sound_system_available())
			{
				sound_driver_begin_frame();
				sound_system_update_time();
				sound_voices_update_chunks();
				sound_voices_update_output();
				sound_driver_end_frame();
				local_1 = SOUND_SYSTEM;
			}
			sound_cache_new_frame();
			local_1->changing_pause = false;
		}
		local_1->updating_while_waiting = false;
	}
}

void __stdcall sounds_after_load(dword arg_0);

/* stops every playing sound with a 0.3 s fade, waits up to 300 ms for the fades, then
   shuts the sound system down and forgets the impulse sounds */
// @retail 0x1257b0
void sound_system_fade_out_and_stop_all(void)
{
	if (!SOUND_SYSTEM->is_paused && SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		long local_0 = GetTickCount();
		s_record_pool *local_1 = g_sound_sources;
		long local_2 = data_datum_index(local_1, record_pool_get_next_used_index(local_1, 0));
		if (local_2 != NONE)
		{
			do
			{
				sound_playbacks_crossfade(0, NONE, local_2, 0.3f);
				local_2 = data_datum_index(local_1, record_pool_get_next_used_index(local_1, local_2 == NONE ? 0 : (local_2 & 0xffff) + 1));
			} while (local_2 != NONE);
			real local_4 = (real)local_0;
			local_4 += 300.0f;
			bool waiting = true;
			while (waiting)
			{
				if (GetTickCount() < local_4)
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
void sound_voice_build_channel_properties(short arg_0, s_looping_track_sound *arg_1, s_looping_channel_spatialization const *arg_2, s_looping_channel_properties *arg_3);
void sound_driver_channel_prepare(long arg_0, s_looping_channel_properties const *arg_1, s_looping_effect_playback const *arg_2);
void sound_driver_channel_update(long arg_0, s_looping_channel_properties const *arg_1, s_looping_effect_playback const *arg_2, bool arg_3);
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *arg_0);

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

// Sets the gain and pitch of a voice that plays a plain sound and queues the next chunk of it.
// @retail 0x128ca0
void sound_voice_update_one_shot(short arg_0, s_decibels arg_1, s_looping_channel_spatialization const *arg_2)
{
	s_sound_voice *local_0 = &g_sound_voices[arg_0];
	s_sound_playback *local_1 = SOUND_PLAYBACK_GET(local_0->sound_index);
	s_sound_definition *local_2 = sound_definition_get(local_1->definition_index);
	s_sound_channel_settings local_3;
	local_3.field_0 = 0;
	memset((byte *)&local_3 + 4, 0, 0x2c);
	local_3.routing_flags = 0;
	memset((byte *)&local_3 + 0x34, 0, 0x444);
	s_sound_playback_parameters *local_4 = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[local_2->playback_index];
	real local_17 = local_1->location.scale;
	short const *pitch_bounds = &local_4->pitch_lower;
	real lower = (real)pitch_bounds[0];
	real local_5 = ((real)pitch_bounds[1] - lower) * local_17 + local_1->pitch + lower;
	s_decibels gain_sum = *(s_decibels *)&local_1->location.gain + (*(s_decibels *)&local_1->gain + arg_1);
	s_decibels local_6((dword)sound_definition_get_gain(local_2, *(long *)&gain_sum, local_17));
	sound_voice_build_channel_properties(arg_0, (s_looping_track_sound *)local_1, arg_2, (s_looping_channel_properties *)&local_3);
	s_sound_pitch_range *local_7 = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[local_2->pitch_range_base + local_1->pitch_range_index];
	s_sound_permutation const *local_8 = &SOUND_GLOBALS_CHUNKS->permutations[local_7->first_permutation + local_1->permutation_index];
	local_3.speaker_mode = 0;
	local_3.controller_index = local_1->effect_index;
	local_3.pitch = local_5 - (real)SOUND_GLOBALS_DEFINITIONS->pitch_bounds[local_7->bounds_index].natural_pitch;
	if (local_1->priority & 2)
	{
		/* retail calls the promotion lookup here */
		s_unknown_5c *local_9 = sound_class_by_index(local_2->promotion_index);
		real local_10;
		if (local_1->effect_index != NONE)
		{
			s_sound_controller_view *local_11 = (s_sound_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data + (local_1->effect_index & 0xffff);
			local_10 = local_11->definition_index != NONE ? ((real *)((byte *)local_11 + 0xc))[local_1->listener_index] : 0.0f;
		}
		else
			local_10 = sound_listener_get_doppler_pitch(local_1->listener_index, &local_1->location.spatial);
		local_3.pitch += *(real *)((byte *)local_9 + 0x48) * ((s_sound_channel_spatial_state const *)arg_2)->doppler_scale * local_10;
	}
	if (!(bool)((local_1->flags >> 9) & 1))
	{
		s_decibels local_12;
		local_12 = s_decibels((real)local_8->gain);
		local_12 = local_12 + local_6;
		local_3.gain = decibels_pin(*(long *)&local_12);
		sound_driver_channel_prepare(g_sound_voices[arg_0].channel_index, (s_looping_channel_properties *)&local_3, (s_looping_effect_playback *)local_3.playback_effects);
		sound_driver_trigger_impulse((s_looping_impulse_parameters *)local_3.impulse_parameters);
		sound_voice_queue_chunk(arg_0, local_8, local_1->chunk_index);
		char count = NONE;
		if (local_1->effect_index != NONE)
		{
			s_sound_controller_view *local_13 = (s_sound_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data + (local_1->effect_index & 0xffff);
			if (local_13->definition_index != NONE)
			{
				count = local_13->synch_count;
				local_13->synch_count--;
				local_13->synch_playback = false;
			}
			local_1->synch_count = count;
		}
		local_1->flags |= 0x200;
	}
	else if (local_0->permutation)
	{
		s_decibels local_15;
		local_15 = s_decibels((real)local_0->permutation->gain);
		local_15 = local_15 + local_6;
		local_3.gain = decibels_pin(*(long *)&local_15);
		sound_driver_channel_update(g_sound_voices[arg_0].channel_index, (s_looping_channel_properties *)&local_3, (s_looping_effect_playback *)local_3.playback_effects, true);
	}
	if (!TEST_FIELD_BIT(local_1->stop_requested))
	{
		if (TEST_FIELD_BIT(local_1->transition_pending) && !local_0->next_permutation && (byte)sound_playback_request_chunk((s_looping_track_sound *)local_1))
		{
			sound_voice_queue_chunk(arg_0, local_8, local_1->chunk_index);
			local_1->transition_pending = false;
		}
		if (!TEST_FIELD_BIT(local_1->transition_pending))
		{
			short next_chunk = (short)sound_permutation_next_chunk((s_permutation_group *)local_8, local_1->chunk_index);
			if (next_chunk != NONE)
			{
				sound_playback_set_chunk(local_0->sound_index, local_1->definition_index, local_1->pitch_range_index, local_1->permutation_index, next_chunk);
				sound_playback_request_chunk((s_looping_track_sound *)local_1);
				local_1->transition_pending = true;
			}
			else
			{
				flags_set_bit(&local_1->flags, 6, true);
				sound_voice_mark_last_chunk(arg_0);
			}
		}
	}
}

struct s_sound_driver_channel_usage;
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *arg_0);
void looping_sound_feed_voice(short arg_0, real arg_1, s_looping_channel_spatialization const *arg_2);

// Works out the fade, gain and place of every voice, updates its channel and ends faded out sounds.
// @retail 0x1293f0
void sound_voices_update_output(void)
{
	s_sound_system_view *local_0 = SOUND_SYSTEM;
	long local_1 = sound_gain_to_decibels(local_0->master_fade);
	sound_driver_get_channel_usage((s_sound_driver_channel_usage *)local_0);
	for (long local_2 = 0; local_2 < SOUND_SYSTEM->voice_count; local_2++)
	{
		s_sound_voice *local_3 = &g_sound_voices[(short)local_2];
		if (local_3->sound_index == NONE || local_3->stream_reset)
			continue;
		s_sound_playback *local_4 = SOUND_PLAYBACK_GET(local_3->sound_index);
		long local_5 = sound_playback_get_fade_gain(local_3->sound_index);
		long local_9 = local_5;
		if (*(real *)&local_9 + *(real *)&local_4->location.gain <= -64.0f)
		{
			s_sound_playback *local_6 = SOUND_PLAYBACK_GET(local_3->sound_index);
			if (TEST_FIELD_BIT(local_6->fading) && local_6->fade_start_time > local_6->fade_end_time)
			{
				sound_playback_stop(local_3->sound_index, 4);
				local_3->sound_index = NONE;
				continue;
			}
		}
		s_sound_playback *local_7 = SOUND_PLAYBACK_GET(local_3->sound_index);
		if (TEST_FIELD_BIT(local_7->fading) && local_7->fade_end_time > local_7->fade_start_time && SOUND_SYSTEM->time >= local_7->fade_end_time)
			flags_set_bit(&local_7->flags, 7, false);
		if (local_3->channel_index == NONE)
			continue;
		s_sound_channel_spatial_state local_8;
		sound_voice_spatialize((short)local_2, &local_5, (s_looping_channel_spatialization *)&local_8);
		*(real *)&local_5 = *(real *)&local_5 + *(real *)&local_1;
		if ((1 << SOUND_PLAYBACK_GET(local_3->sound_index)->state) & 0x1e)
			looping_sound_feed_voice((short)local_2, *(real *)&local_5, (s_looping_channel_spatialization *)&local_8);
		else
			sound_voice_update_one_shot((short)local_2, *(s_decibels *)&local_5, (s_looping_channel_spatialization *)&local_8);
		if (!TEST_FIELD_BIT(local_4->source_updated) && local_4->source && local_4->source->proc2)
			local_4->source->proc2(local_4->object_index, (long)local_4->source_data, local_4->definition_index, local_4->pitch_range_index, (long)local_3->permutation, *(long *)&local_3->playback_time);
	}
}

long camera_get_view_type(long arg_0);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
void unit_locate_head(long arg_0, point3f *arg_1);
void quaternion_from_two_directions(quaternionf *arg_2, vector3f const *arg_0, vector3f const *arg_1);
void quaternion_blend_linear(quaternionf const *arg_0, quaternionf const *arg_1, quaternionf *arg_2, real arg_3);
extern quaternionf *g_real_math_identity_quaternion;
extern const s_sound_driver_reverb g_sound_driver_default_reverb;
void sound_driver_set_listener(s_sound_listener const *arg_0);

/* a local player's view: where it is, its location, its velocity and its axes (g_camera_observer_cameras[i].state) */
struct s_local_player_view
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward;
	vector3f up;
};

/* the seats of a unit's definition (0xb0 bytes) */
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

/* a unit or its vehicle, through the object headers */
PRIVATE inline s_listener_unit *listener_unit_get(long index)
{
	return ((s_listener_object_header *)g_object_headers->data)[index & 0xffff].object;
}


/* a local player's view, NULL when no structure bsp is loaded (camera_observer_player_get_view_state is this
   out of line; src/impacts.cpp and src/camera_director_and_spectator.cpp have the same inline) */
static inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		result = &g_camera_observer_cameras[local_index].state;
	}
	return result;
}

/* rotates a vector by a unit quaternion */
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

/* whether a point lies in the zone of its location's cluster (location_point_is_submerged's test without the
   zone index: this one expansion sets the result in both arms, at 0x127999 and 0x12799d, where
   location_point_is_submerged, effect_emit_particle_system and actor_refresh_movement_state set it once) */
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

// Places a listener at the view of each local player and tells the driver the sound environments.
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
void sound_class_fades_update(real arg_0);
void looping_sound_controllers_update(void);
void looping_sounds_update(bool arg_0);
long players_first_active_local_player(void);
void __stdcall sound_listener_test_voice_obstruction(long arg_0, s_voice_position_batch *arg_1);

/* the per-voice and per-channel value pointers of one spatialization pass, cleared before use
   (a plain memset of a local this large makes VC realign the frame with `and esp, -8`; retail's
   clears don't, and a clearing member function is the only form found that avoids it; a clearing
   constructor does too but changes havok_report_statistics's registers through link-time code generation) */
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

// Runs the sound system for a frame: listeners, looping sounds, playing sounds, voices and driver.
// @retail 0x125b40
void sound_system_update(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		SOUND_SYSTEM->changing_pause = true;
		sound_driver_begin_frame();
		s_sound_system_view *local_0 = SOUND_SYSTEM;
		if (local_0->enabled)
		{
			if (local_0->is_paused && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
			{
				local_0->changing_pause = true;
				local_0->is_paused = false;
				for (long local_1 = 0; local_1 < SOUND_SYSTEM->voice_count; local_1++)
					sound_voice_restart_stream((short)local_1);
				looping_sound_controllers_synchronize(true);
				sound_driver_resume_impulses();
				dword local_2 = GetTickCount();
				local_0 = SOUND_SYSTEM;
				local_0->last_update_ticks = local_2;
				local_0->changing_pause = false;
			}
			sound_driver_get_channel_usage((s_sound_driver_channel_usage *)local_0);
			if (!local_0->is_paused)
			{
				sound_system_update_time();
				local_0 = SOUND_SYSTEM;
			}
			sound_class_fades_update(local_0->elapsed_time);
			sound_listeners_update(true);
			looping_sound_controllers_update();
			looping_sounds_update(*(bool *)&SOUND_SYSTEM->sources_updated[0]);
			sound_voices_update_chunks();
			sound_playbacks_update();
			sound_playbacks_assign_voices();
			s_voice_position_batch local_5;
			local_5.count = 0;
			s_voice_value_table local_3;
			s_channel_value_table local_4;
			local_3.clear();
			local_4.clear();
			sound_voices_gather_obstruction_tests(&local_5, local_3.values, local_4.values);
			long local_6 = players_first_active_local_player();
			while (local_6 != NONE)
			{
				sound_listener_test_voice_obstruction(local_6, &local_5);
				local_6 = local_player_next_inline(local_6);
			}
			sound_voices_apply_obstruction(local_3.values, local_4.values);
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
