/* The definition of a sound and the tables of the sound globals (g_sound_globals_definition) it points into:
   playback parameters, pitch ranges with their bounds, and rate limits. Pitches are in cents. */
#ifndef SOUND_PERMUTATION_TIMING_H
#define SOUND_PERMUTATION_TIMING_H

#include "base_definitions.h"
#include "globals.h"

/* The flags of a sound's definition. */
enum e_sound_definition_flag
{
	_sound_definition_leaves_unit_still_flag = 0x2,	/* the unit that makes the sound does not move with it */
	_sound_definition_stays_positioned_flag = 0x4,	/* also keeps its place on the local player's own unit */
	_sound_definition_ambient_flag = 0x8,	/* no walls hold it back (is_ambient in its location) */
	_sound_definition_skips_collision_traces_flag = 0x20,
	_sound_definition_follows_holder_flag = 0x40,	/* counts as made by the unit that holds the weapon */
	_sound_definition_ignores_class_output_flag = 0x100,	/* without adds_nonspatial_output of its class */
	_sound_definition_class_minimum_distance_flag = 0x400,	/* the class gives the distance, not the bounds */
	_sound_definition_class_maximum_distance_flag = 0x800,
	_sound_definition_no_cone_flag = 0x1000,	/* as loud in all directions */
	_sound_definition_overlaps_pitch_ranges_flag = 0x2000	/* in a loop, all matching pitch ranges play at once */
};

/* The samples a second of a sound's data (sample_rate_index). */
enum e_sound_sample_rate
{
	_sound_sample_rate_22050,
	_sound_sample_rate_44100,
	_sound_sample_rate_32000,
	k_sound_sample_rate_count
};

/* The channels of a sound's data, which also give the kind of voice that it needs. */
enum e_sound_channel_type
{
	_sound_channel_type_mono,
	_sound_channel_type_stereo,
	_sound_channel_type_wma,	/* a compressed stream */
	k_sound_channel_type_count
};

/* How the samples are packed. Besides WMA streams, only the first of these can be played. */
enum e_sound_format
{
	_sound_format_packed = 1,	/* 64 samples in 36 bytes */
	_sound_format_byte_samples = 4,	/* a byte for each sample; the formats without a name have two */
	k_sound_format_count
};

/* The definition of a sound, the data of its tag. sample_rate_index, type and format select from the tables
   in sound_permutation_timing.cpp. */
struct s_sound_definition
{
	word flags;	/* e_sound_definition_flag */
	char sound_class_index;
	byte sample_rate_index;	/* e_sound_sample_rate */
	byte type;	/* e_sound_channel_type */
	byte format;	/* e_sound_format */
	short playback_bounds_index;
	short pitch_range_base;
	char pitch_range_count;
	char playback_index;
	char rate_limit_index;
};

/* Gains are in decibels. The skip fractions give the base skip chances at scale 0 and scale 1.
   sound_can_be_heard multiplies the interpolated chance by the skip_fraction_scale in the playback bounds. */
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

/* Distance limits in world units and pitch limits in cents. */
struct s_sound_distance_pitch_bounds
{
	real minimum_distance;
	real maximum_distance;
	byte unknown08[0x18 - 8];
	short pitch_lower;
	short pitch_upper;
	byte unknown1c[0x38 - 0x1c];
};
CHECK_SIZE(s_sound_distance_pitch_bounds, 0x38);
CHECK_OFFSET(s_sound_distance_pitch_bounds, pitch_lower, 0x18);

struct s_sound_permutation;
struct s_sound_chunk;

/* The sound globals, with the tables that the structs above describe. */
struct s_sound_globals_definitions_view
{
	byte unknown00[4];
	s_sound_distance_pitch_bounds *playback_bounds;
	byte unknown08[4];
	s_sound_playback_parameters *playback_parameters;
	byte unknown10[0xc];
	s_sound_pitch_bounds *pitch_bounds;
	byte unknown20[4];
	s_sound_pitch_range *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[0x44 - 0x30];
	s_sound_chunk *chunks;
	byte unknown48[4];
	s_sound_rate_limit *rate_limits;
};
CHECK_OFFSET(s_sound_globals_definitions_view, playback_bounds, 4);
CHECK_OFFSET(s_sound_globals_definitions_view, playback_parameters, 0xc);
CHECK_OFFSET(s_sound_globals_definitions_view, pitch_ranges, 0x24);
CHECK_OFFSET(s_sound_globals_definitions_view, permutations, 0x2c);
CHECK_OFFSET(s_sound_globals_definitions_view, chunks, 0x44);
CHECK_OFFSET(s_sound_globals_definitions_view, rate_limits, 0x4c);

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

struct s_looping_playback_definition;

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

/* Prefers the previous range if it still fits, then the first match, then the closest natural bounds.
   Returns NONE if all ranges are empty. */
short __fastcall sound_definition_choose_pitch_range(
	s_looping_playback_definition *playback_definition, short previous, real pitch);

#endif
