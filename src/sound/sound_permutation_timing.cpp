// @flags /O2 /arch:SSE /Gr
/* Computes the size and duration of a sound's variations (permutations) and chooses a pitch range,
   the set of variations for one band of pitch. A rate limit can select a range as a sound repeats. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "real_math_types.h"
#include "sound_permutation_timing.h"
#include "sound_cache.h"
#include "sound_animation_data.h"
#include <math.h>

#define k_milliseconds_per_second 1000.0f

// Limits value to the range from lower to upper.
// Keep the lower bound on the left of the first comparison for the original compiler.
#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* The definition selects a sample rate, a channel type and a format. WMA counts as one channel.
   The packed format holds 64 samples in 36 bytes. */
const long g_sound_sample_rate_table[k_sound_sample_rate_count] = { 22050, 44100, 32000 };	/* per second */
const real g_sound_inverse_channel_count_table[k_sound_channel_type_count] = { 1.0f, 0.5f, 1.0f };
const real g_sound_samples_per_byte_table[k_sound_format_count] = { 0.5f, 1.7777778f, 0.5f, 0.5f, 1.0f };
const long g_sound_block_size_table[k_sound_format_count] = { 2, 36, 2, 2, 1 };	/* bytes */
const long g_sound_channel_count_table[k_sound_channel_type_count] = { 1, 2, 1 };

// Divide the natural logarithm of two by the 1200 cents in an octave.
#define k_sound_cents_to_exponent 0.0005776227f

/* A pitch in cents as a playback rate: 0 is 1 and 1200 is 2. */
static inline real sound_pitch_to_rate(long pitch)
{
	return (real)exp(pitch * k_sound_cents_to_exponent);
}

/* The size in bytes of the first chunk_count chunks of a permutation. */
// @retail 0x218ac0
long sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation)
{
	long size = 0;

	for (long chunk_index = 0; chunk_index < chunk_count; chunk_index++)
	{
		size += SOUND_CHUNK_SIZE(&g_sound_globals_definition->chunks[permutation->first_chunk + chunk_index]);
	}
	return size;
}

// Convert seconds to bytes across all channels, rounding down to a whole number of blocks per channel.
// On the console the only caller, sound_voice_restart_stream, supplies format first and channel type second.
// That is a fault of the original game. The port passes them in the order these tables use.
// @retail 0x218b00
long sound_format_duration_to_bytes(long channel_type, long format, long sample_rate_index, real duration)
{
	real block_count = 1.0f / g_sound_inverse_channel_count_table[channel_type] /
		g_sound_samples_per_byte_table[format] * (real)g_sound_sample_rate_table[sample_rate_index] *
		duration / (real)g_sound_channel_count_table[channel_type] / (real)g_sound_block_size_table[format];

	return g_sound_channel_count_table[channel_type] * g_sound_block_size_table[format] * real_truncate(block_count);
}

/* These two records read playback_bounds[i].pitch and playback_parameters[i].pitch.
   In each record, pitch_lower and pitch_upper are the lower and upper members of pitch.
   They are separate fields here to match the original's code. */
struct s_sound_playback_bounds_pitch
{
	byte unknown00[offsetof(s_sound_playback_bounds, pitch)];
	short pitch_lower;
	short pitch_upper;
};

struct s_sound_playback_parameters_pitch
{
	byte unknown00[offsetof(s_sound_playback_parameters, pitch)];
	short pitch_lower;
	short pitch_upper;
};

CHECK_OFFSET(s_sound_playback_bounds_pitch, pitch_lower, offsetof(s_sound_playback_bounds, pitch.lower));
CHECK_OFFSET(s_sound_playback_bounds_pitch, pitch_upper, offsetof(s_sound_playback_bounds, pitch.upper));
CHECK_OFFSET(s_sound_playback_parameters_pitch, pitch_lower, offsetof(s_sound_playback_parameters, pitch.lower));
CHECK_OFFSET(s_sound_playback_parameters_pitch, pitch_upper, offsetof(s_sound_playback_parameters, pitch.upper));

/* Returns the longest playback time in milliseconds for the given number of bytes of a permutation.
   The lowest pitch plays slowest. The function therefore adds the smaller endpoints of the pitch intervals in the
   playback bounds and the playback parameters, even when the endpoints are reversed. */
// @retail 0x218b80
real sound_permutation_duration(s_sound_definition const *definition,
	s_sound_pitch_range const *pitch_range, long byte_count)
{
	s_sound_globals *globals = g_sound_globals_definition;
	s_sound_playback_bounds_pitch const *playback_bounds_pitch =
		(s_sound_playback_bounds_pitch const *)&globals->playback_bounds[definition->playback_bounds_index];
	s_sound_playback_parameters_pitch const *playback_parameters_pitch =
		(s_sound_playback_parameters_pitch const *)&globals->playback_parameters[definition->playback_index];
	long natural_pitch = g_sound_globals_definition->pitch_bounds[pitch_range->bounds_index].natural_pitch;
	short bounds_pitch_lower = playback_bounds_pitch->pitch_lower;
	long pitch = (short)(bounds_pitch_lower > playback_bounds_pitch->pitch_upper ?
		playback_bounds_pitch->pitch_upper : bounds_pitch_lower) +
		(short)(playback_parameters_pitch->pitch_lower > playback_parameters_pitch->pitch_upper ?
		playback_parameters_pitch->pitch_upper : playback_parameters_pitch->pitch_lower);
	real rate = sound_pitch_to_rate(natural_pitch);
	return rate * g_sound_samples_per_byte_table[(char)definition->format] *
		g_sound_inverse_channel_count_table[(char)definition->type] * byte_count * k_milliseconds_per_second /
		(g_sound_sample_rate_table[(char)definition->sample_rate_index] * sound_pitch_to_rate(pitch));
}

/* The time in milliseconds that a permutation plays. The natural pitch cancels out, and a higher pitch
   makes the time longer, not shorter, as in the original; the only caller gives 0. */
// @retail 0x218ca0
real sound_definition_permutation_duration(long definition_index, long pitch_range_index, long permutation_index, real pitch)
{
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_pitch_range *selected_range =
		&g_sound_globals_definition->pitch_ranges[definition->pitch_range_base + pitch_range_index];

	return sound_permutation_duration(definition, selected_range,
		g_sound_globals_definition->permutations[selected_range->first_permutation + permutation_index].byte_count) *
		(real)exp((pitch - g_sound_globals_definition->pitch_bounds[selected_range->bounds_index].natural_pitch) *
			k_sound_cents_to_exponent);
}

/* Returns the index within the sound of the pitch range that the rate limit stage selects.
   Zero selects the first range. The function returns zero if the sound has no rate limit or the
   stage names no range. If the sound has a rate limit, stage_index must name a valid stage. */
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

/* Returns the range at an index relative to the sound's first range. */
static inline s_sound_pitch_range *sound_definition_pitch_range_get(s_sound_definition const *definition, long pitch_range_index)
{
	return &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base + pitch_range_index];
}

/* The table is stepped through as rows of shorts to match the original's code. */
typedef short t_pitch_bounds_shorts[sizeof(s_sound_pitch_bounds) / sizeof(short)];

/* Returns the pitch limits and natural pitch shared by the permutations in this range. */
static inline s_sound_pitch_bounds *sound_pitch_bounds_get(s_sound_pitch_range const *pitch_range)
{
	return (s_sound_pitch_bounds *)&((t_pitch_bounds_shorts *)g_sound_globals_definition->pitch_bounds)[pitch_range->bounds_index];
}

/* Tests whether the pitch falls between the two limits, including either endpoint. */
static inline bool sound_bounds_contain(s_short_bounds const *bounds, real pitch)
{
	return PIN(pitch, (real)bounds->lower, (real)bounds->upper) == pitch;
}

// Chooses a nonempty pitch range whose inner bounds contain the pitch, trying the previous range first.
// If none fits, the smallest signed distance to the outer bounds wins. Returns NONE if every range is empty.
// @retail 0x218f50
short sound_definition_choose_pitch_range(s_sound_definition *playback_definition, short previous, real pitch)
{
	// A full argument slot is read to match the original's code. Only the low half holds the previous range index.
	long previous_index = *(long const *)&previous;
	s_sound_definition *definition = playback_definition;
	long count = definition->pitch_range_count;
	long best_index = NONE;

	// Keep the current range while it can still play this pitch.
	if ((short)previous_index != NONE && (short)previous_index < count)
	{
		s_sound_pitch_range *pitch_range = sound_definition_pitch_range_get(definition, (short)previous_index);

		if (sound_bounds_contain(&sound_pitch_bounds_get(pitch_range)->inner, pitch) &&
			pitch_range->permutation_count > 0)
		{
			return (short)previous_index;
		}
	}

	// Return the first match against the inner bounds. Otherwise choose the smallest signed
	// distance computed from the outer bounds, keeping the first range on a tie.
	real best_distance = 3.40282347e+38f;	/* the largest float */
	for (long index = 0; (short)index < count; index++)
	{
		s_sound_pitch_range *pitch_range = sound_definition_pitch_range_get(definition, (short)index);

		if (pitch_range->permutation_count > 0)
		{
			s_sound_pitch_bounds *bounds = sound_pitch_bounds_get(pitch_range);
			real distance;

			if (sound_bounds_contain(&bounds->inner, pitch))
			{
				return index;
			}

			// Inside the outer bounds the subtraction can give a negative distance.
			if (pitch > (real)bounds->outer.upper)
				distance = pitch - (real)bounds->outer.upper;
			else
				distance = (real)bounds->outer.lower - pitch;

			if (distance < best_distance)
			{
				best_index = index;
				best_distance = distance;
			}
		}
	}
	return (short)best_index;
}
