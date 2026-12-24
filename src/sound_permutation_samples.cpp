// @flags /O2 /arch:SSE /Gr
/* Reads the curve stored with a permutation of a sound that moves the animation of the unit it plays on. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_promotions.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* A pitch range of the sound, by its index in the sound. */
static inline s_sound_permutation_set *sound_permutation_set_get(s_sound_promotion_tag const *sound, short set_index)
{
	return &((s_sound_globals_promotion_view *)g_sound_globals_definition)->sets[sound->permutation_base + set_index];
}

// The weight of the unit's animation, from 0 to 1, at a sample of the curve. The curve has 30 samples for
// each second (sound_animation_follow_time); past its end the last one counts. 0 if the permutation has no
// curve.
// @retail 0x218e50
real sound_permutation_sample_weight(long tag_index, short set_index, short permutation_index, long sample_index)
{
	s_sound_promotion_tag *sound = (s_sound_promotion_tag *)g_tag_instances[tag_index & 0xffff].bytes;
	s_sound_permutation_set *set = sound_permutation_set_get(sound, set_index);
	s_sound_globals_promotion_view *globals = (s_sound_globals_promotion_view *)g_sound_globals_definition;

	if (PIN(permutation_index, 0, set->permutation_count - 1) == permutation_index)
	{
		s_sound_promotion_data *data = globals->promotions[sound->promotion_index].data;
		s_sound_promotion_entry *entry = &data->entries[globals->permutations[set->first_permutation + permutation_index].entry_index];
		long count = entry->sample_count;

		if (count > 0)
		{
			short sample = PIN((short)sample_index, 0, count - 1);
			return data->samples[sample + entry->sample_offset] * (1.0f / 255.0f);
		}
	}
	return 0.0f;
}
