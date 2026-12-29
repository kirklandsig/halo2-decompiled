// @flags /O2 /arch:SSE /Gr
/* Stored duration, audible distance and gain limits of a sound. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"
#include "sound_permutation_timing.h"
#include "sound_definition_bounds.h"
#include "sound_animation_data.h"

// Gives the stored duration of a permutation (a variation of a sound), which cooperative play uses, in milliseconds.
// @retail 0x218c60
real sound_permutation_get_duration(long definition_index, long pitch_range_index, long permutation_index)
{
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_pitch_range *range =
		&g_sound_globals_definition->pitch_ranges[definition->pitch_range_base + pitch_range_index];

	return (real)g_sound_globals_definition->permutations[
		range->first_permutation + permutation_index].cooperative_duration_ms;
}

#pragma inline_depth(0)
// Returns the distance in world units from which a sound is silent. It comes from the sound's playback bounds,
// or from its class if the sound tag selects the class maximum.
// @retail 0x218d30
real sound_definition_get_audible_radius(long definition_index)
{
	/* The tag lookup in sound_definition_get is written out here to match the original's code. */
	s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
	if (definition->flags & _sound_definition_class_maximum_distance_flag)
	{
		return sound_class_by_index(definition->sound_class_index)->maximum_distance;
	}
	return g_sound_globals_definition->playback_bounds[definition->playback_bounds_index].maximum_distance;
}
#pragma inline_depth(255)

/* Returns the lower endpoint of a sound's gain range in decibels. Both endpoints add the class and playback gains.
   sound_definition_get_gain converts them to linear gain and interpolates from the lower endpoint at source
   scale zero to the upper endpoint at scale one.
   The returned long holds the bits of the floating-point sum. Each class gain is copied as a whole
   to match the original's code. */
// @retail 0x218d70
long sound_definition_gain_lower(s_sound_definition const *definition)
{
	s_decibel_constant gain;
	long playback_gain;
	s_decibel_constant class_gain =
		*(s_decibel_constant const *)&sound_class_definition_get(definition->sound_class_index)->gain_lower;
	playback_gain = *(long const *)&g_sound_globals_definition->playback_parameters[definition->playback_index].gain_lower;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}

/* Returns a sound's upper gain limit in decibels, in the same form as sound_definition_gain_lower. */
// @retail 0x218de0
long sound_definition_gain_upper(s_sound_definition const *definition)
{
	s_decibel_constant gain;
	long playback_gain;
	s_decibel_constant class_gain =
		*(s_decibel_constant const *)&sound_class_definition_get(definition->sound_class_index)->gain_upper;
	playback_gain = *(long const *)&g_sound_globals_definition->playback_parameters[definition->playback_index].gain_upper;
	real const *playback_gain_reference = (real const *)&playback_gain;
	gain = class_gain;
	gain.value = *playback_gain_reference + gain.value;
	return *(long *)&gain;
}
