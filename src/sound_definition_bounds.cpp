// @flags /O2 /arch:SSE /Gr
/* Facts about a sound's definition: how many samples a permutation has, how far away the sound can be
   heard, and between which gains it plays. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"
#include "sound_permutation_timing.h"
#include "sound_definition_bounds.h"

struct s_sound_pitch_range_view
{
	byte unknown00[8];
	short first_permutation_index;
	short permutation_count;
};

struct s_sound_permutation_view
{
	byte unknown00[6];
	word sample_count;
	byte unknown08[8];
};

struct s_sound_globals_view
{
	byte unknown00[4];
	struct
	{
		real minimum_distance;
		real maximum_distance;
		byte unknown08[0x38 - 8];
	} *playback_bounds;
	byte unknown08[0x24 - 8];
	s_sound_pitch_range_view *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation_view *permutations;
};

/* the playback parameters of a sound; the gains are decibels, held as real bits */
struct s_sound_playback_gain_view
{
	long gain_lower;
	long gain_upper;
	byte unknown08[0xc];
};

struct s_sound_globals_playback_view
{
	byte unknown00[0xc];
	s_sound_playback_gain_view *playback_parameters;
};

// @retail 0x218c60
real sound_permutation_sample_count(long definition_index, long pitch_range_index, long permutation_index)
{
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_pitch_range_view *permutation_set = &((s_sound_globals_view *)g_sound_globals_definition)->pitch_ranges[definition->pitch_range_base + pitch_range_index];

	return (real)((s_sound_globals_view *)g_sound_globals_definition)->permutations[permutation_set->first_permutation_index + permutation_index].sample_count;
}

#pragma inline_depth(0)
// @retail 0x218d30
real sound_definition_get_audible_radius(long definition_index)
{
	/* The lookup of sound_definition_get is written out to match the original's code. */
	s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
	if (definition->flags & _sound_definition_class_maximum_distance_flag)
	{
		return sound_class_by_index(definition->sound_class_index)->maximum_distance;
	}
	return ((s_sound_globals_view *)g_sound_globals_definition)->playback_bounds[definition->playback_bounds_index].maximum_distance;
}
#pragma inline_depth(255)

/* a gain in decibels, copied as a whole to match the original's code */
struct s_decibels_view
{
	real value;
};

/* Returns the lower bound of a sound's gain, in decibels held as real bits: the sum of the gain of its sound
   class and that of its playback parameters. The copies are there to match the original's code. */
// @retail 0x218d70
long sound_definition_gain_lower(s_sound_definition const *definition)
{
	s_decibels_view gain;
	long playback_gain;
	s_decibels_view class_gain = *(s_decibels_view const *)&sound_class_definition_get(definition->sound_class_index)->gain_lower;
	playback_gain = ((s_sound_playback_gain_view *)((s_sound_globals_playback_view *)g_sound_globals_definition)->playback_parameters)[definition->playback_index].gain_lower;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}

/* returns the upper bound of a sound's gain, in the same way */
// @retail 0x218de0
long sound_definition_gain_upper(s_sound_definition const *definition)
{
	s_decibels_view gain;
	long playback_gain;
	s_decibels_view class_gain = *(s_decibels_view const *)&sound_class_definition_get(definition->sound_class_index)->gain_upper;
	playback_gain = ((s_sound_playback_gain_view *)((s_sound_globals_playback_view *)g_sound_globals_definition)->playback_parameters)[definition->playback_index].gain_upper;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}
