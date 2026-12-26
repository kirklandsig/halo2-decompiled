// @flags /O2 /arch:SSE /Gr
/* Stored duration, audible distance and gain limits of a sound. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"
#include "sound_permutation_timing.h"
#include "sound_definition_bounds.h"
#include "sound_animation_data.h"

// Cooperative play treats this word as milliseconds. The byte count follows it in the permutation.
// @retail 0x218c60
real sound_permutation_sample_count(long definition_index, long pitch_range_index, long permutation_index)
{
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_pitch_range *range =
		&SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + pitch_range_index];

	return (real)SOUND_GLOBALS_DEFINITIONS->permutations[
		range->first_permutation + permutation_index].cooperative_duration_ms;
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
	return SOUND_GLOBALS_DEFINITIONS->playback_bounds[definition->playback_bounds_index].maximum_distance;
}
#pragma inline_depth(255)

/* The class and playback gains add in decibels. The copies are there to match the original's code.
   Copy each class gain as a whole and return the bits of the sum. */
// @retail 0x218d70
long sound_definition_gain_lower(s_sound_definition const *definition)
{
	s_decibel_constant gain;
	long playback_gain;
	s_decibel_constant class_gain =
		*(s_decibel_constant const *)&sound_class_definition_get(definition->sound_class_index)->gain_lower;
	playback_gain = *(long const *)&SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].gain_lower;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}

// @retail 0x218de0
long sound_definition_gain_upper(s_sound_definition const *definition)
{
	s_decibel_constant gain;
	long playback_gain;
	s_decibel_constant class_gain =
		*(s_decibel_constant const *)&sound_class_definition_get(definition->sound_class_index)->gain_upper;
	playback_gain = *(long const *)&SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].gain_upper;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}
