/* How long sounds play, and which pitch range of a sound fits a pitch. */
#ifndef SOUND_PERMUTATION_TIMING_H
#define SOUND_PERMUTATION_TIMING_H

#include "base_definitions.h"
#include "globals.h"
#include "sound_definition_records.h"

static inline s_sound_definition *sound_definition_get(long definition_index)
{
	return (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
}

/* The rate limit with an index, or NULL for NONE. */
static inline s_sound_rate_limit *sound_rate_limit_get(char index)
{
	if (index == NONE)
		return NULL;
	return &g_sound_globals_definition->rate_limits[index];
}

/* Adds two gains in decibels, each kept as the bits of a real in a long. */
static inline long decibels_add(long a, long b)
{
	real result = *(real *)&a + *(real *)&b;

	return *(long *)&result;
}

/* The size in bytes of the first chunk_count chunks of a permutation. */
long __fastcall sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation);

/* The number of bytes that play for a duration in seconds, rounded down to whole blocks. */
long __fastcall sound_format_duration_to_bytes(
	long channel_type, long format, long sample_rate_index, real duration);

/* The time in milliseconds that a permutation plays. The natural pitch cancels out, and a higher pitch
   makes the time longer, not shorter, as in the original; the only caller gives 0. */
real __fastcall sound_definition_permutation_duration(
	long definition_index, long pitch_range_index, long permutation_index, real pitch);

/* The pitch range that a stage of the sound's rate limit plays from, or 0 if it names none. */
short __fastcall sound_definition_rate_limit_pitch_range(
	long stage_index, s_sound_definition const *definition);

/* Prefers the previous range if it still fits, then the first match, then the closest outer bounds.
   Returns NONE if all ranges are empty. */
short __fastcall sound_definition_choose_pitch_range(
	s_sound_definition *playback_definition, short previous, real pitch);

#endif
