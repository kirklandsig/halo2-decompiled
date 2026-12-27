// @flags /O2 /arch:SSE /Gr
/* Samples how strongly a unit follows one variation of a sound (a permutation). sound_animation_follow_time checks that
   the animation data is available and applies the permutation's other animation curves separately. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_animation_data.h"
#include "sound_playback.h"

#define k_maximum_animation_weight_byte 255.0f

/* Returns the pitch range at this index within the sound. Each range has its own set of permutations. */
static inline s_sound_pitch_range *sound_permutation_set_get(s_sound_definition const *sound, short set_index)
{
	return &g_sound_globals_definition->pitch_ranges[sound->pitch_range_base + set_index];
}

// Returns a unit animation weight from 0 to 1 at 30 samples per second (sound_animation_follow_time).
// The sample index is narrowed to a signed short and clamped to the curve's endpoints.
// An out-of-range permutation or an empty curve gives zero.
// @retail 0x218e50
real sound_permutation_sample_weight(
	long tag_index, short pitch_range_index, short permutation_index, long sample_index)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_sound_pitch_range *set = sound_permutation_set_get(sound, pitch_range_index);
	s_sound_globals *globals = g_sound_globals_definition;

	if (CLAMP_TO_RANGE(permutation_index, 0, set->permutation_count - 1) == permutation_index)
	{
		s_sound_animation_data *animation = globals->sound_animations[sound->animation_data_index].data;
		s_sound_animation_entry *entry =
			&animation->entries[globals->permutations[set->first_permutation + permutation_index].animation_entry_index];
		long sample_count = entry->sample_count;

		if (sample_count > 0)
		{
			short sample = CLAMP_TO_RANGE((short)sample_index, 0, sample_count - 1);
			return animation->samples[sample + entry->sample_offset] * (1.0f / k_maximum_animation_weight_byte);
		}
	}
	return 0.0f;
}
