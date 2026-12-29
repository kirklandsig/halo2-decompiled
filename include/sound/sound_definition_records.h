/* The records of a sound tag (s_sound_definition) and of the tables that all sound tags of a map share
   (s_sound_globals). Start with these two. The tag holds indices into the tables.
   Each sound tag selects pitch ranges from the map's sound globals. Each range offers variations
   called permutations. The sound cache loads a permutation one chunk at a time.
   Pitch is in cents. Raising it by 1200 cents doubles the playback rate.
   Gains are in decibels and distances are in world units. */

#ifndef SOUND_DEFINITION_RECORDS_H
#define SOUND_DEFINITION_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sound_chunk;	/* sound_cache.h */
struct s_sound_animation_block;	/* sound_animation_data.h */
struct s_sound_platform_playback_settings;	/* sound_playback_lookup.h */

/* The flags of a sound's definition. */
enum e_sound_definition_flag
{
	_sound_definition_stays_positioned_flag = 0x4,	/* keeps its position on the local unit */
	_sound_definition_ambient_flag = 0x8,	/* sets is_ambient on the location */
	_sound_definition_skips_collision_traces_flag = 0x20,
	_sound_definition_counts_voices_by_holder_flag = 0x40,	/* for voice limits, weapons with one holder share a source */
	_sound_definition_has_language_ranges_flag = 0x80,	/* menu ranges named by language */
	_sound_definition_ignores_class_output_flag = 0x100,	/* skips the extra nonspatial output */
	_sound_definition_leaves_unit_still_flag = 0x200,	/* skips unit animation curves */
	_sound_definition_class_minimum_distance_flag = 0x400,	/* uses the class minimum */
	_sound_definition_class_maximum_distance_flag = 0x800,	/* uses the class maximum */
	_sound_definition_no_cone_flag = 0x1000,	/* only source overrides can give it a cone */
	_sound_definition_overlaps_pitch_ranges_flag = 0x2000	/* loop ranges can play together */
};

/* Sample rates in samples per second, indexed by sample_rate_index. */
enum e_sound_sample_rate
{
	_sound_sample_rate_22050,
	_sound_sample_rate_44100,
	_sound_sample_rate_32000,
	k_sound_sample_rate_count
};

/* The channel type selects the kind of voice the sound needs. */
enum e_sound_channel_type
{
	_sound_channel_type_mono,
	_sound_channel_type_stereo,
	_sound_channel_type_wma,	/* a compressed stream */
	k_sound_channel_type_count
};

/* How the samples are packed. Only WMA streams can play without the packed format. */
enum e_sound_format
{
	_sound_format_packed = 1,	/* 64 samples in 36 bytes */
	_sound_format_byte_samples = 4,	/* one byte per sample, two in the unnamed formats */
	k_sound_format_count
};

/* Which settings in s_sound_spatialization_settings override the usual placement. */
enum e_sound_placement_flag
{
	_sound_placement_angle_flag = 0x1,	/* at an angle around the listener */
	_sound_placement_voice_gain_flag = 0x2,
	_sound_placement_nonspatial_gain_flag = 0x4,
	k_sound_placement_flags = _sound_placement_angle_flag | _sound_placement_voice_gain_flag |
		_sound_placement_nonspatial_gain_flag
};

/* One sound tag. The class comes from the sound class table. The playback, pitch range,
   rate limit and animation indices refer to tables in s_sound_globals. */
struct s_sound_definition
{
	word flags;	/* e_sound_definition_flag */
	char sound_class_index;
	byte sample_rate_index;	/* e_sound_sample_rate */
	byte type;	/* e_sound_channel_type */
	byte format;	/* e_sound_format */
	short playback_bounds_index;
	short pitch_range_base;	/* first entry in pitch_ranges */
	char pitch_range_count;
	char playback_index;	/* index into playback_parameters */
	char rate_limit_index;	/* NONE skips the rate limit */
	char platform_playback_index;	/* NONE if the tag has no default settings */
	short animation_data_index;	/* NONE if there are no unit animation curves */
	long duration;	/* milliseconds for the whole sound */
};

/* One run of permutations in the map's sound globals. The class decides whether the game remembers
   choices here and in used_permutation_bits or separately in g_sound_permutation_history. */
struct s_sound_pitch_range
{
	short name_index;	/* index into names, e.g. the language of a menu sound */
	short bounds_index;	/* index into pitch_bounds */
	char previous_permutation;	/* last choice within this range, or NONE */
	char pending_permutation;	/* the permutation to play next, or NONE */
	word history_bit_offset;	/* first bit in the chosen table, 0xffff for no separate history */
	short first_permutation;	/* index into permutations */
	short permutation_count;

	/* Record the last permutation chosen in this range. Both setters leave the range alone
	   for classes with separate history. */
	void sound_set_previous_permutation(s_sound_definition *definition, byte permutation_index);

	/* Save a choice for the next play, or clear it with NONE. */
	void sound_set_pending_permutation(s_sound_definition *definition, short permutation_index);
};

/* One variation in the map's permutation table. Its chunks are consecutive in the chunk table. */
struct s_sound_permutation
{
	byte unknown00[2];
	word skip_chance;	/* divide by 65535 for the base chance of rejecting a draw */
	char gain;	/* added to the playing sound's gain */
	char animation_entry_index;	/* index into the sound animation block's entries */
	word cooperative_duration_ms;	/* cooperative play uses this instead of timing the samples */
	long byte_count;	/* sample data across all chunks */
	short first_chunk;
	short chunk_count;
};

/* Overrides in the playback bounds for the sound's direction and two outputs. */
struct s_sound_spatialization_settings
{
	union
	{
		byte flags;	/* e_sound_placement_flag */
		struct
		{
			dword uses_angle : 1;
			dword overrides_voice_gain : 1;
			dword overrides_nonspatial_gain : 1;
		} bits;
	};
	real angle;	/* radians around the listener */
	real voice_gain;	/* positioned output */
	real nonspatial_gain;	/* output without a position */
};

/* A pair of pitch limits in the sound globals, in cents. */
struct s_short_bounds
{
	short lower;
	short upper;
};

/* A sound tag uses these bounds for attenuation and for the random gain and pitch at startup.
   The three long gains hold the bits of real values in decibels. */
struct s_sound_playback_bounds
{
	real minimum_distance;	/* full gain up to here */
	real maximum_distance;	/* silent beyond here */
	real skip_fraction_scale;	/* multiplies the chance of skipping a start */
	real pitch_scale_change_rate;	/* maximum change per second of the scale that sets a loop's pitch, zero for immediate changes */
	long gain_base;
	long gain_variance;	/* a random fraction of this is added to gain_base */
	s_short_bounds pitch;
	real inner_cone_angle;	/* radians from forward at full gain */
	real outer_cone_angle;	/* radians from forward where outer_cone_gain takes effect */
	long outer_cone_gain;
	s_sound_spatialization_settings spatialization;
};

/* The gain, pitch and skip chance that a sound's source controls through its scale (s_sound_source_location).
   Scale zero selects the lower values and scale one the upper values.
   Add class gain to each playback gain in decibels, then interpolate between them as linear gains.
   Pitch and skip chance interpolate directly. */
struct s_sound_playback_parameters
{
	real gain_lower;
	real gain_upper;
	s_short_bounds pitch;
	real skip_fraction_lower;
	real skip_fraction_upper;
};

/* A range matches pitches within its inner bounds. Overlapping loop ranges fade from full gain
   at their inner bounds to silence at their outer bounds. */
struct s_sound_pitch_bounds
{
	short natural_pitch;	/* pitch at the recorded sample rate */
	s_short_bounds outer;
	s_short_bounds inner;
};

/* One stage of a sound's rate limit, which blocks starts that follow each other too soon. Each stage can
   play another pitch range. Every attempt adds to each counter it visits, even if blocked.
   With a positive count and a following stage, reaching threshold resets the counter and advances. */
struct s_sound_rate_limit_stage
{
	short pitch_range_index;	/* NONE selects the first range */
	short count;	/* at zero or less, the stage never passes an attempt on to the next one */
	real duration;	/* seconds to block this stage and lower stages after a start */
	long threshold;
	long increment;
};

/* The sound globals keep a counter per stage. sound_definition_rate_limited subtracts one per
   millisecond since the last check, down to zero. Both times use the sound clock in milliseconds. */
struct s_sound_rate_limit
{
	long stage_count;
	s_sound_rate_limit_stage *stages;
	long counter_count;
	long *counters;
	long active_stage_index;	/* blocks this stage and lower ones until end_time, cleared to NONE on the next check */
	long previous_check_time;
	long end_time;
};

/* The map's shared tables. sound_system_reset_for_map points g_sound_globals_definition at this tag. */
struct s_sound_globals
{
	byte unknown00[4];
	s_sound_playback_bounds *playback_bounds;
	byte unknown08[4];
	s_sound_playback_parameters *playback_parameters;
	byte unknown10[4];
	long *names;	/* string IDs */
	byte unknown18[4];
	s_sound_pitch_bounds *pitch_bounds;
	byte unknown20[4];
	s_sound_pitch_range *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[4];
	s_sound_platform_playback_settings *platform_playbacks;
	byte unknown38[4];
	byte *used_permutation_bits;	/* one bit per choice for ranges with a stored mask */
	byte unknown40[4];
	s_sound_chunk *chunks;
	byte unknown48[4];
	s_sound_rate_limit *rate_limits;
	byte unknown50[4];
	s_sound_animation_block *sound_animations;
};

CHECK_SIZE(s_sound_definition, 0x14);
CHECK_SIZE(s_sound_pitch_range, 0xc);
CHECK_SIZE(s_sound_permutation, 0x10);
CHECK_SIZE(s_sound_spatialization_settings, 0x10);
CHECK_SIZE(s_short_bounds, 0x4);
CHECK_SIZE(s_sound_playback_bounds, 0x38);
CHECK_OFFSET(s_sound_playback_bounds, spatialization, 0x28);
CHECK_SIZE(s_sound_playback_parameters, 0x14);
CHECK_SIZE(s_sound_pitch_bounds, 0xa);
CHECK_SIZE(s_sound_rate_limit_stage, 0x10);
CHECK_SIZE(s_sound_rate_limit, 0x1c);
CHECK_SIZE(s_sound_globals, 0x58);
CHECK_OFFSET(s_sound_globals, pitch_ranges, 0x24);
CHECK_OFFSET(s_sound_globals, chunks, 0x44);
CHECK_OFFSET(s_sound_globals, sound_animations, 0x54);

#endif
