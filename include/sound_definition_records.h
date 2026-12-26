/* A sound as the map's data describes it. The definition of a sound is the data of its tag. It points into tables
   that all sounds of the map share, those of the sound globals (g_sound_globals_definition). A sound has pitch
   ranges, a pitch range has permutations, which are variations of the same sound, and a permutation has chunks,
   which are loaded one by one. Each of these is a run in its table. Pitches are in cents, gains in decibels. */

#ifndef SOUND_DEFINITION_RECORDS_H
#define SOUND_DEFINITION_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sound_chunk;               /* sound_cache.h */
struct s_sound_animation_block;     /* sound_animation_data.h */
struct s_sound_platform_playback_settings;  /* sound_playback_lookup.h */

/* The flags of a sound's definition. */
enum e_sound_definition_flag
{
	_sound_definition_stays_positioned_flag = 0x4,	/* also keeps its place on the local player's own unit */
	_sound_definition_ambient_flag = 0x8,	/* no walls hold it back (is_ambient in its location) */
	_sound_definition_skips_collision_traces_flag = 0x20,
	_sound_definition_follows_holder_flag = 0x40,	/* counts as made by the unit that holds the weapon */
	_sound_definition_has_language_ranges_flag = 0x80,	/* a pitch range for each language, named after it */
	_sound_definition_ignores_class_output_flag = 0x100,	/* without adds_nonspatial_output of its class */
	_sound_definition_leaves_unit_still_flag = 0x200,	/* the unit that makes the sound does not move with it */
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

/* The definition of a sound. sample_rate_index, type and format select from the tables in
   sound_permutation_timing.cpp, the other indices from those of the sound globals. NONE stands for no rate limit,
   no settings for the platform and no animation. */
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
	char platform_playback_index;
	short animation_data_index;
	long duration;	/* in milliseconds */
};

/* A pitch range of a sound. The game writes the three fields after bounds_index: they remember which permutations
   were played. */
struct s_sound_pitch_range
{
	short name_index;
	short bounds_index;
	char previous_permutation;
	char pending_permutation;	/* the permutation to play next, or NONE */
	word history_bit_offset;	/* or k_no_history_bit_offset */
	short first_permutation;
	short permutation_count;

	void sound_set_previous_permutation(s_sound_definition *definition, byte permutation_index);
	void sound_set_pending_permutation(s_sound_definition *definition, short permutation_index);
};

/* sound_choose_unused_permutation divides skip_chance by 65535 to get the probability of skipping the permutation.
   In mirror mode it replaces probabilities of at least 0.5 with their complements. */
struct s_sound_permutation
{
	byte unknown00[2];
	word skip_chance;
	char gain;	/* added to the playing sound's gain */
	char animation_entry_index;	/* its s_sound_animation_entry */
	word cooperative_duration_ms;	/* read instead of a duration made from byte_count, in cooperative play only */
	long byte_count;	/* of its data */
	short first_chunk;
	short chunk_count;
};

/* What the playback bounds of a definition say about the place of its sounds. */
enum e_sound_placement_flag
{
	_sound_placement_angle_flag = 0x1,	/* at an angle around the listener */
	_sound_placement_voice_gain_flag = 0x2,
	_sound_placement_nonspatial_gain_flag = 0x4,
	k_sound_placement_flags = 0x7
};

/* How a sound is placed: at an angle in radians, and with other gains for the outputs with and without a position. */
struct s_sound_spatialization_settings
{
	union
	{
		byte flags;
		struct
		{
			dword uses_angle : 1;
			dword overrides_voice_gain : 1;
			dword overrides_nonspatial_gain : 1;
		} bits;
	};
	real angle;
	real voice_gain;
	real nonspatial_gain;
};

struct s_short_bounds
{
	short lower;
	short upper;
};

/* Where a sound can be heard and how it varies. The gains are held as the bits of a real. */
struct s_sound_playback_bounds
{
	real minimum_distance;
	real maximum_distance;
	real skip_fraction_scale;
	real gain_change_rate;	/* of a looping sound that follows the scale of its source */
	long gain_base;
	long gain_variance;
	s_short_bounds pitch;
	real inner_cone_angle;
	real outer_cone_angle;
	long outer_cone_gain;
	s_sound_spatialization_settings spatialization;
};

/* The skip fractions give the base skip chances at scale 0 and scale 1. sound_can_be_heard multiplies the
   interpolated chance by the skip_fraction_scale in the playback bounds. */
struct s_sound_playback_parameters
{
	real gain_lower;
	real gain_upper;
	s_short_bounds pitch;
	real skip_fraction_lower;
	real skip_fraction_upper;
};

/* The pitches of a pitch range: the one at which its samples play unchanged, and two pairs of bounds. Within the
   inner ones the range is the right one for a pitch. Where pitch ranges overlap, a range is silent at its outer
   bounds and at full gain from the inner ones on. */
struct s_sound_pitch_bounds
{
	short natural_pitch;
	s_short_bounds outer;
	s_short_bounds inner;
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

/* The sound globals tag of the map. used_permutation_bits holds, packed, which permutations were used already. */
struct s_sound_globals
{
	byte unknown00[4];
	s_sound_playback_bounds *playback_bounds;
	byte unknown08[4];
	s_sound_playback_parameters *playback_parameters;
	byte unknown10[4];
	long *names;
	byte unknown18[4];
	s_sound_pitch_bounds *pitch_bounds;
	byte unknown20[4];
	s_sound_pitch_range *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[4];
	s_sound_platform_playback_settings *platform_playbacks;
	byte unknown38[4];
	byte *used_permutation_bits;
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
CHECK_SIZE(s_sound_playback_bounds, 0x38);
CHECK_SIZE(s_sound_playback_parameters, 0x14);
CHECK_SIZE(s_sound_pitch_bounds, 0xa);
CHECK_SIZE(s_sound_rate_limit, 0x1c);
CHECK_OFFSET(s_sound_globals, pitch_ranges, 0x24);
CHECK_OFFSET(s_sound_globals, chunks, 0x44);
CHECK_OFFSET(s_sound_globals, sound_animations, 0x54);

#endif
