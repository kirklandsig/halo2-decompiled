/* The definition of a sound and the tables of the sound globals (g_sound_globals_definition) it points into:
   playback parameters, pitch ranges with their bounds, and rate limits. Pitches are in cents. */
#ifndef SOUND_PERMUTATION_TIMING_H
#define SOUND_PERMUTATION_TIMING_H

#include "base_definitions.h"
#include "globals.h"

/* The definition of a sound, the data of its tag. sample_rate_index, type (the channels) and format (the
   compression) select from the tables in sound_permutation_timing.cpp. promotion_index is the sound class
   that sound_class_by_index finds; class_index is an entry of the classes in the sound globals. */
struct s_sound_definition
{
	word flags;
	char promotion_index;
	byte sample_rate_index;
	byte type;
	byte format;
	short class_index;
	short pitch_range_base;
	char pitch_range_count;
	char playback_index;
	char rate_limit_index;
};

/* Gains are in decibels. The skip fractions give the base skip chances at scale 0 and scale 1.
   sound_can_be_heard multiplies the interpolated chance by the class's skip_fraction_scale. */
struct s_sound_playback_parameters
{
	real gain_lower;
	real gain_upper;
	short pitch_lower;
	short pitch_upper;
	real skip_fraction_lower;
	real skip_fraction_upper;
};

/* The pitches of a pitch range: the one at which its samples play unchanged, the bounds that tell how near
   a pitch is to it, and the bounds in which it may play. */
struct s_sound_pitch_bounds
{
	short natural_pitch;
	short lower;
	short upper;
	short playback_lower;
	short playback_upper;
};

/* A pitch range of a sound: its permutations, which are variations of the same sound. */
struct s_sound_pitch_range
{
	short unknown00;
	short bounds_index;
	byte unknown04[4];
	short first_permutation;
	short permutation_count;
};

/* Counters decay by one per millisecond. Each check adds increment to every stage it visits, even
   for a blocked sound. At threshold, a stage with positive count resets and advances if another follows.
   The selected stage sets the pitch range (NONE defaults to 0) and blocks its own and lower stages
   for duration seconds when accepted. */
struct s_sound_rate_limit_stage
{
	short pitch_range_index;
	short count;
	real duration;
	long threshold;
	long increment;
};

/* A limit on how often sounds may start (sound_definition_rate_limited). The times are in milliseconds. */
struct s_sound_rate_limit
{
	long stage_count;
	s_sound_rate_limit_stage *stages;
	long counter_count;
	long *counters;
	long active_stage_index;
	long previous_check_time;
	long end_time;
};

/* The sound globals, with the tables that the structs above describe. */
struct s_sound_globals_definitions_view
{
	byte unknown00[0xc];
	s_sound_playback_parameters *playback_parameters;
	byte unknown10[0xc];
	s_sound_pitch_bounds *pitch_bounds;
	byte unknown20[4];
	s_sound_pitch_range *pitch_ranges;
	byte unknown28[0x24];
	s_sound_rate_limit *rate_limits;
};

#define SOUND_GLOBALS_DEFINITIONS ((s_sound_globals_definitions_view *)g_sound_globals_definition)

static inline s_sound_definition *sound_definition_get(long definition_index)
{
	return (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
}

/* The rate limit with an index, or NULL for NONE. */
static inline s_sound_rate_limit *sound_rate_limit_get(char index)
{
	if (index == NONE)
		return NULL;
	return &SOUND_GLOBALS_DEFINITIONS->rate_limits[index];
}

/* Adds two gains in decibels, each kept as the bits of a real in a long. */
static inline long decibels_add(long a, long b)
{
	real result = *(real *)&a + *(real *)&b;

	return *(long *)&result;
}

struct s_sound_permutation;
struct s_looping_playback_definition;

/* The size in bytes of the first chunk_count chunks of a permutation. The low 30 bits of size_flags are
   the size of a chunk. */
long __fastcall sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation);

/* The number of bytes that play for a duration in seconds, rounded down to whole blocks. */
long __fastcall sound_format_duration_to_bytes(
	long encoding, long compression, long sample_rate_index, real duration);

/* The time in milliseconds that a permutation plays. The natural pitch cancels out, and a higher pitch
   makes the time longer, not shorter, as in the original; the only caller gives 0. */
real __fastcall sound_definition_permutation_duration(
	long definition_index, long pitch_range_index, long permutation_index, real pitch);

/* The pitch range that a stage of the sound's rate limit plays from, or 0 if it names none. */
short __fastcall sound_definition_rate_limit_pitch_range(
	long stage_index, s_sound_definition const *definition);

/* Returns the first nonempty range whose playback bounds contain the pitch. */
short __fastcall sound_definition_choose_pitch_range(
	s_looping_playback_definition *playback_definition, short previous, real pitch);

#endif
