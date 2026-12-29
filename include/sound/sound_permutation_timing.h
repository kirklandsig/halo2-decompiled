/* How much sample data a sound needs, how long a variation (permutation) plays and which pitch range to use.
   A pitch range is the set of permutations for one band of pitch.
   Small helpers here also find a sound's definition and its rate limit and add two gains in decibels. */

#ifndef SOUND_PERMUTATION_TIMING_H
#define SOUND_PERMUTATION_TIMING_H

#include "base_definitions.h"
#include "globals.h"
#include "sound_definition_records.h"

/* Return the sound definition for a valid sound tag index. The low half of the index selects
   its entry in the map. */
static inline s_sound_definition *sound_definition_get(long definition_index)
{
	return (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
}

/* Return the indexed rate limit, or NULL for NONE. */
static inline s_sound_rate_limit *sound_rate_limit_get(char rate_limit_index)
{
	if (rate_limit_index == NONE)
		return NULL;
	return &g_sound_globals_definition->rate_limits[rate_limit_index];
}

/* Add two gains in decibels and return their sum. Both arguments and the result hold the bits
   of a real. */
static inline long decibels_add(long first_gain, long second_gain)
{
	real result = *(real *)&first_gain + *(real *)&second_gain;

	return *(long *)&result;
}

/* Total bytes in the first chunk_count chunks. The caller supplies a count within the permutation. */
long __fastcall sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation);

/* Convert seconds to bytes across all channels, truncating to whole blocks. The first three arguments
   index the channel, format and sample rate tables. When restarting a stream the console passes
   the format first and the channel type second. */
long __fastcall sound_format_duration_to_bytes(
	long channel_type, long format, long sample_rate_index, real duration);

/* Milliseconds for one permutation within the selected range. The natural pitch cancels out.
   Each 1200 cents added to pitch doubles the result. The game passes zero. */
real __fastcall sound_definition_permutation_duration(
	long definition_index, long pitch_range_index, long permutation_index, real pitch);

/* Return the pitch range index within the sound for the given rate limit stage.
   If the sound has a rate limit, stage_index must name a valid stage.
   Return zero if the sound has no rate limit or the stage's pitch_range_index is NONE. */
short __fastcall sound_definition_rate_limit_pitch_range(
	long stage_index, s_sound_definition const *definition);

/* Choose a pitch range for a pitch in cents and return its index within the sound.
   Keep the previous range if its inner bounds still contain the pitch. Otherwise use the
   first inner match. For a pitch above the outer bounds the fallback score is pitch minus upper,
   otherwise lower minus pitch. The lowest score wins, even if negative.
   Pass NONE for no previous range. Skip empty ranges and return NONE if all are empty. */
short __fastcall sound_definition_choose_pitch_range(
	s_sound_definition *playback_definition, short previous, real pitch);

#endif
