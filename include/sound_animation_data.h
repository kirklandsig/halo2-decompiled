/* A unit can move in time with a sound. Each variation of the sound, called a permutation,
   can supply a sampled animation weight and a set of curves for the unit's animation frames. */

#ifndef SOUND_ANIMATION_DATA_H
#define SOUND_ANIMATION_DATA_H

#include "base_definitions.h"
#include "geometry_cache.h"
#include "layout_checks.h"
#include "sound_definition_records.h"

/* One permutation's two runs of bytes in the sound's sample buffer. Both offsets start at samples. */
struct s_sound_animation_entry
{
	long sample_offset;
	long sample_count;  /* One byte per weight at 30 samples per second. */
	long data_offset;
	long data_count;    /* Size of the curves in bytes. */
};

/* The sound's buffer and the entries selected by each permutation's animation_entry_index. */
struct s_sound_animation_data
{
	byte unknown00[4];
	byte *samples;
	byte unknown08[4];
	s_sound_animation_entry *entries;
};

/* The sound globals keep a block per animation_data_index. The geometry cache loads it on demand. */
struct s_sound_animation_block
{
	long count;  /* A positive count lets playback use data even if the cache returns false. */
	s_sound_animation_data *data;
	s_geometry_block_info block;
};

/* The curves of one permutation, as playback hands them to unit_animation_apply_sound_curves.
   Playback supplies a signed byte count and raw bytes. The s_sound_animation_curve_set view
   in unit_animation_layers.cpp reads an unsigned count and a pointer to curves. */
struct s_sound_animation_curve_bytes
{
	long count;  /* Bytes in data. */
	byte const *data;
};

/* Returns how strongly a unit follows the sound at one point of a permutation, a weight from 0 to 1. Zero for
   a permutation outside the pitch range or an empty weight curve. sample_index counts samples at 30 per
   second. It is narrowed to a signed short, then clamped. Requires a valid pitch range and available
   animation data. */
real sound_permutation_sample_weight(
	long tag_index, short pitch_range_index, short permutation_index, long sample_index);

#endif
