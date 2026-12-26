/* The animation data that goes with a sound's permutations: byte samples and curves that move the unit
   a sound plays on. The sound source callbacks (sound_source_updates.cpp) and
   sound_permutation_sample_weight read them from the sound globals. */
#ifndef SOUND_ANIMATION_DATA_H
#define SOUND_ANIMATION_DATA_H

#include "base_definitions.h"
#include "geometry_cache.h"
#include "layout_checks.h"

/* The fields of a sound tag that lead to its animation data. The class index selects one of the sound
   classes; the animation index is NONE for a sound without animation data. */
struct s_sound_animation_tag_view
{
	byte unknown00;
	byte flags;
	char sound_class_index;
	byte unknown03[5];
	short pitch_range_base;
	byte unknown0a[4];
	short animation_data_index;
};

/* The two runs of one permutation, both in bytes from the start of the samples: its animation weights,
   and the curves for unit_animation_apply_sound_curves. */
struct s_sound_animation_entry
{
	long sample_offset;
	long sample_count;
	long data_offset;
	long data_count;
};

struct s_sound_animation_data
{
	byte unknown00[4];
	byte *samples;
	byte unknown08[4];
	s_sound_animation_entry *entries;
};

/* The data is loaded as a block of the geometry cache. */
struct s_sound_animation_block
{
	long count;
	s_sound_animation_data *data;
	s_geometry_block_info block;
};

/* The run of permutations of one pitch range. */
struct s_sound_permutation_set
{
	byte unknown00[8];
	short first_permutation;
	short permutation_count;
};

/* The entry index selects the animation curve. Cooperative play uses the stored duration.
   Other modes compute a duration from the byte count and playback rate. */
struct s_sound_permutation
{
	byte unknown00[5];
	char entry_index;
	word cooperative_duration_ms;
	long byte_count;
	short first_chunk;
	short chunk_count;
};
CHECK_SIZE(s_sound_permutation, 0x10);
CHECK_OFFSET(s_sound_permutation, cooperative_duration_ms, 6);
CHECK_OFFSET(s_sound_permutation, byte_count, 8);
CHECK_OFFSET(s_sound_permutation, first_chunk, 0xc);

struct s_sound_globals_animation_view
{
	byte unknown00[0x24];
	s_sound_permutation_set *sets;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[0x54 - 0x30];
	s_sound_animation_block *sound_animations;
};

/* What sound_permutation_apply_unit_curves passes to unit_animation_apply_sound_curves: the curve bytes
   of one permutation and their number. */
struct s_sound_animation_state
{
	long count;
	byte const *data;
};

real sound_permutation_sample_weight(long tag_index, short set_index, short permutation_index, long sample_index);

#endif
