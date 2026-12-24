// @flags /O2 /arch:SSE /Gr
/* Answers questions about the definition of a sound: how many bytes and how much time its permutations
   take, and which pitch range a pitch or a rate limit selects. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "sound_permutation_timing.h"
#include "sound_cache.h"
#include <math.h>

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* The sound formats. The first table is by the sample_rate_index of a definition. The channel tables are by
   type: mono, stereo, and a compressed stream that counts as one channel. The byte and block tables are by
   format: 1 packs 64 samples into 36 bytes, 4 has one byte for each sample, and the others have two. */
const long g_sound_sample_rate_table[3] = { 22050, 44100, 32000 };	/* per second */
const real g_sound_inverse_channel_count_table[3] = { 1.0f, 0.5f, 1.0f };
const real g_sound_samples_per_byte_table[5] = { 0.5f, 1.77777779f, 0.5f, 0.5f, 1.0f };
const long g_sound_block_size_table[5] = { 2, 36, 2, 2, 1 };	/* bytes */
const long g_sound_channel_count_table[3] = { 1, 2, 1 };

/* A permutation of a pitch range. sample_count is a number of bytes (sound_permutation_duration). Its data is
   split into chunks, which are loaded one by one. */
struct s_sound_permutation
{
	byte unknown00[8];
	long sample_count;
	short first_chunk;
	short chunk_count;
};

/* The sound globals, with the pitch bounds of the classes and of the playback parameters, the permutations
   and the chunks. */
struct s_sound_globals_permutations_view
{
	byte unknown00[4];
	struct
	{
		byte unknown00[0x18];
		short pitch_lower;
		short pitch_upper;
		byte unknown1c[0x38 - 0x1c];
	} *classes;
	byte unknown08[4];
	struct
	{
		byte unknown00[8];
		short pitch_lower;
		short pitch_upper;
		byte unknown0c[8];
	} *playback_parameters;
	byte unknown10[0x2c - 0x10];
	s_sound_permutation *permutations;
	byte unknown30[0x44 - 0x30];
	s_sound_chunk *chunks;
};

#define SOUND_GLOBALS_PERMUTATIONS ((s_sound_globals_permutations_view *)g_sound_globals_definition)

/* A pitch in cents as a playback rate: 0 is 1 and 1200 is 2. */
static inline real sound_pitch_to_rate(long pitch)
{
	return (real)exp(pitch * 0.000577622675f);
}

/* The size in bytes of the first chunk_count chunks of a permutation. The low 30 bits of size_flags are the
   size of a chunk. */
// @retail 0x218ac0
long sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation)
{
	long size = 0;

	for (long chunk_index = 0; chunk_index < chunk_count; chunk_index++)
	{
		size += (SOUND_GLOBALS_PERMUTATIONS->chunks[permutation->first_chunk + chunk_index].size_flags & 0x3fffffff);
	}
	return size;
}

/* The number of bytes that play for a duration in seconds, rounded down to whole blocks. */
// @retail 0x218b00
long sound_format_duration_to_bytes(long encoding, long compression, long sample_rate_index, real duration)
{
	real block_count = 1.0f / g_sound_inverse_channel_count_table[encoding] / g_sound_samples_per_byte_table[compression] * (real)g_sound_sample_rate_table[sample_rate_index] * duration /
		(real)g_sound_channel_count_table[encoding] / (real)g_sound_block_size_table[compression];

	return g_sound_channel_count_table[encoding] * g_sound_block_size_table[compression] * real_truncate(block_count);
}

/* The pitch bounds of a class in the sound globals. */
struct s_sound_class_pitch_bounds
{
	byte field_0[0x18];
	short pitch_lower;
	short pitch_upper;
	byte field_1c[0x38 - 0x1c];
};

/* The pitch bounds of playback parameters. */
struct s_sound_playback_pitch_bounds
{
	byte field_0[8];
	short pitch_lower;
	short pitch_upper;
	byte field_c[8];
};

/* The time in milliseconds that sample_count bytes of a sound play at the lower pitch bounds of its class
   and its playback parameters, which is the longest they can take. permutation_set is the pitch range they
   are in. */
// @retail 0x218b80
real sound_permutation_duration(s_sound_definition const *definition, s_sound_pitch_range const *permutation_set, long sample_count)
{
	s_sound_globals_permutations_view *globals = SOUND_GLOBALS_PERMUTATIONS;
	s_sound_class_pitch_bounds const *class_bounds = (s_sound_class_pitch_bounds const *)&globals->classes[definition->class_index];
	s_sound_playback_pitch_bounds const *playback_bounds = (s_sound_playback_pitch_bounds const *)&globals->playback_parameters[definition->playback_index];
	long natural_pitch = SOUND_GLOBALS_DEFINITIONS->pitch_bounds[permutation_set->bounds_index].natural_pitch;
	short class_pitch_lower = class_bounds->pitch_lower;
	long pitch = (short)(class_pitch_lower > class_bounds->pitch_upper ? class_bounds->pitch_upper : class_pitch_lower) +
		(short)(playback_bounds->pitch_lower > playback_bounds->pitch_upper ? playback_bounds->pitch_upper : playback_bounds->pitch_lower);
	real rate = sound_pitch_to_rate(natural_pitch);
	return rate * g_sound_samples_per_byte_table[(char)definition->format] * g_sound_inverse_channel_count_table[(char)definition->type] * sample_count * 1000.0f /
		(g_sound_sample_rate_table[(char)definition->sample_rate_index] * sound_pitch_to_rate(pitch));
}

/* The time in milliseconds that a permutation plays. The natural pitch cancels out, and a higher pitch
   makes the time longer, not shorter, as in the original; the only caller gives 0. */
// @retail 0x218ca0
real sound_definition_permutation_duration(long definition_index, long pitch_range_index, long permutation_index, real pitch)
{
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_pitch_range *selected_range = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + pitch_range_index];

	return sound_permutation_duration(definition, selected_range,
		SOUND_GLOBALS_PERMUTATIONS->permutations[selected_range->first_permutation + permutation_index].sample_count) *
		(real)exp((pitch - SOUND_GLOBALS_DEFINITIONS->pitch_bounds[selected_range->bounds_index].natural_pitch) * 0.000577622675f);
}

/* The pitch range that a stage of the sound's rate limit plays from, or 0 if it names none. */
// @retail 0x218f10
short sound_definition_rate_limit_pitch_range(long stage_index, s_sound_definition const *definition)
{
	short result = 0;
	s_sound_rate_limit *rate_limit = sound_rate_limit_get(definition->rate_limit_index);

	if (rate_limit)
	{
		s_sound_rate_limit_stage *stages = rate_limit->stages;
		short *pitch_range_index = &stages[stage_index].pitch_range_index;

		if (*pitch_range_index != NONE)
		{
			result = *pitch_range_index;
		}
	}
	return result;
}

struct s_looping_playback_definition;

struct s_short_bounds
{
	short lower;
	short upper;
};

/* The bounds of a pitch range (s_sound_pitch_bounds) as pairs. */
struct s_sound_pitch_bounds_view
{
	short natural_pitch;
	s_short_bounds natural;
	s_short_bounds playback;
};

static inline s_sound_pitch_range *sound_definition_pitch_range_get(s_sound_definition const *definition, long pitch_range_index)
{
	return &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + pitch_range_index];
}

static inline s_sound_pitch_bounds_view *sound_pitch_bounds_get(s_sound_pitch_range const *permutation_set)
{
	return (s_sound_pitch_bounds_view *)&SOUND_GLOBALS_DEFINITIONS->pitch_bounds[permutation_set->bounds_index];
}

static inline bool sound_bounds_contain(s_short_bounds const *bounds, real value)
{
	return PIN(value, (real)bounds->lower, (real)bounds->upper) == value;
}

/* Returns the first nonempty range whose playback bounds contain the pitch. Tests the previous range
   first unless previous is NONE. If none fits, the lowest distance to the natural bounds wins.
   Returns NONE if all ranges are empty. */
// @retail 0x218f50
short sound_definition_choose_pitch_range(s_looping_playback_definition *playback_definition, short previous, real pitch)
{
	// Written this way to match the original's code.
	long previous_index = *(long const *)&previous;
	s_sound_definition *definition = (s_sound_definition *)playback_definition;
	long count = definition->pitch_range_count;
	long best_index = NONE;

	if ((short)previous_index != NONE && (short)previous_index < count)
	{
		s_sound_pitch_range *permutation_set = sound_definition_pitch_range_get(definition, (short)previous_index);

		if (sound_bounds_contain(&sound_pitch_bounds_get(permutation_set)->playback, pitch) && permutation_set->permutation_count > 0)
		{
			return (short)previous_index;
		}
	}

	real best_distance = 3.40282347e+38f;
	for (long index = 0; (short)index < count; index++)
	{
		s_sound_pitch_range *permutation_set = sound_definition_pitch_range_get(definition, (short)index);

		if (permutation_set->permutation_count > 0)
		{
			s_sound_pitch_bounds_view *bounds = sound_pitch_bounds_get(permutation_set);
			real distance;

			if (sound_bounds_contain(&bounds->playback, pitch))
			{
				return index;
			}

			// Inside the natural bounds the subtraction can give a negative distance.
			if (pitch > (real)bounds->natural.upper)
				distance = pitch - (real)bounds->natural.upper;
			else
				distance = (real)bounds->natural.lower - pitch;

			if (distance < best_distance)
			{
				best_index = index;
				best_distance = distance;
			}
		}
	}
	return (short)best_index;
}
