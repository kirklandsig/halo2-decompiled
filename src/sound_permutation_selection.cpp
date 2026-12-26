// @flags /O2 /arch:SSE /Gr
/* Chooses variations (permutations) of a sound within a pitch range, the group of them for one band of pitch, and
   remembers which were used.
   Start at sound_choose_unused_permutation. The caller supplies the mask of used choices.
   Normally the sound globals hold the mask and the pitch range holds the last choice and the pending one, which plays
   next. For classes with uses_separate_history, sound_permutations.cpp manages a separate bit array.
   A looping track with a controller can also keep its own mask (looping_sound_get_permutations).
   Two small lookups are here too. One finds the next chunk of a permutation, whose samples the sound cache loads one
   chunk at a time. The other finds a sound's platform playback settings, which are the filters, oscillators and
   effects that the sound device applies to it. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>
#include "sound_permutation_selection.h"
#include "sound_class_definitions.h"
#include "sound_playback_lookup.h"
#include "sound_definition_records.h"
#include "sound_random_parameters.h"

enum
{
	k_no_history_bit_offset = 0xffff,
	k_rejections_per_permutation = 2,
	k_history_byte_shift = 3,
	k_history_byte_round_up = (1 << k_history_byte_shift) - 1
};
#define k_mirror_skip_threshold 0.5f
#define k_maximum_skip_chance 65535.0f

// Draws a random permutation that used_mask does not mark yet and returns its index within the pitch range.
// Each pick marks the permutation used, even if its skip chance rejects it. A full mask starts again.
// When mirrored, skip chances of at least 0.5 become 1 minus the chance, making rare choices more likely.
// If supplied, all_used stays true once a pick fills the mask, even if a later draw resets it.
// At 32 permutations the same shift that forces a reset also makes every pick report all_used.
// @retail 0x219110
short sound_choose_unused_permutation(
	s_sound_definition *definition,
	short pitch_range_index,
	dword *used_mask,
	short previous,
	dword *seed,
	bool *all_used,
	bool mirror_skip_chance)
{
	s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base + pitch_range_index];
	long count = pitch_range->permutation_count;
	long rejection_limit = count * k_rejections_per_permutation;
	long rejections;
	short index;

	if (all_used)
	{
		*all_used = false;
	}

	rejections = 0;

	while (true)
	{
		index = random_index(seed, count);

		// At the first reset, keep the previous choice marked if there is another choice.
		// The console masks the shift count to five bits. At 32 choices every draw resets the mask.
		if (!(~*used_mask & ((1 << pitch_range->permutation_count) - 1)))
		{
			*used_mask = 0;
			if (pitch_range->permutation_count > 1 && previous != NONE)
			{
				*used_mask = 1 << previous;
			}
			previous = NONE;
		}

		// A repeat costs a draw but does not count against the rejection limit.
		if (*used_mask & (1 << index))
		{
			continue;
		}

		*used_mask |= 1 << index;
		if (all_used && !(~*used_mask & ((1 << count) - 1)))
		{
			*all_used = true;
		}

		real skip_chance =
			g_sound_globals_definition->permutations[pitch_range->first_permutation + index].skip_chance * (1.0f / k_maximum_skip_chance);
		if (mirror_skip_chance && skip_chance >= k_mirror_skip_threshold)
		{
			skip_chance = 1.0f - skip_chance;
		}

		if ((real)random_next(seed) * (1.0f / k_maximum_random_word) >= skip_chance)
		{
			break;
		}
		// Accept the last pick after twice as many rejections as there are permutations.
		if (++rejections == rejection_limit)
		{
			break;
		}
	}

	return index;
}

// Returns the index of the chunk after the given one, or NONE if there is none or no permutation is given.
// @retail 0x219290
long sound_permutation_next_chunk(s_sound_permutation *permutation, short chunk_index)
{
	if (permutation && chunk_index < permutation->chunk_count - 1)
	{
		return chunk_index + 1;
	}
	return NONE;
}

/* The sound classes tag (s_sound_tag_data) with the type of its entries. */
struct s_sound_history_class_table
{
	byte unknown00[4];
	s_sound_class_settings *entries;
};

// Returns the settings of a sound's class. The callers test uses_separate_history to know which history counts.
// The head of the sound globals block names the sound classes tag. The block's count is read before its address to
// match the original's code.
PRIVATE s_sound_class_settings *sound_definition_get_class_settings(s_sound_definition *definition)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_sound_globals_head *sound_globals = globals->sound_globals_present ? globals->sound_globals_head : 0;
	return &g_tag_instances[sound_globals->sound_classes_tag_index & k_tag_index_mask].sound_classes->entries[definition->sound_class_index];
}

// Records the last choice, unless the sound class keeps a separate history.
// @retail 0x2192b0
void s_sound_pitch_range::sound_set_previous_permutation(s_sound_definition *definition,
	byte permutation_index)
{
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		previous_permutation = permutation_index;
	}
}

// Sets the permutation to play next, or NONE, unless the sound class keeps a separate history.
// @retail 0x219310
void s_sound_pitch_range::sound_set_pending_permutation(s_sound_definition *definition,
	short permutation_index)
{
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		pending_permutation = permutation_index;
	}
}

// Returns the last choice, or NONE when the sound class keeps a separate history.
// @retail 0x219370
short sound_get_previous_permutation(s_sound_pitch_range *pitch_range, s_sound_definition *definition)
{
	long result;
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		result = pitch_range->previous_permutation;
	}
	else
	{
		result = NONE;
	}
	return (short)result;
}

// Returns the permutation to play next, or NONE if none is set or the sound class keeps a separate history.
// @retail 0x2193d0
long sound_get_pending_permutation(s_sound_pitch_range *pitch_range, s_sound_definition *definition)
{
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		return pitch_range->pending_permutation;
	}
	return NONE;
}

// Returns the first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there.
// @retail 0x219430
long sound_permutation_history_bit_offset(s_sound_pitch_range *pitch_range, s_sound_definition *definition)
{
	if (TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history))
	{
		word bit_offset = pitch_range->history_bit_offset;
		if (bit_offset == k_no_history_bit_offset)
		{
			return NONE;
		}
		return bit_offset;
	}
	return NONE;
}

// Returns the platform playback settings of a sound, from the sound globals, or NULL if it has none.
// @retail 0x2194a0
byte *sound_definition_get_platform_playback(s_sound_definition *definition)
{
	if (definition->platform_playback_index == NONE)
	{
		return NULL;
	}
	return (byte *)(g_sound_globals_definition->platform_playbacks + definition->platform_playback_index);
}

// Returns the mask of used permutations of a pitch range, bit n for permutation n. It is 0 if the sound class keeps a
// separate history or there is only one permutation.
// @retail 0x2194c0
dword sound_permutation_get_used_mask(s_sound_definition *definition, s_sound_pitch_range *range)
{
	dword result = 0;
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		if (range->permutation_count > 1)
		{
			memcpy(&result, g_sound_globals_definition->used_permutation_bits + (range->history_bit_offset >> k_history_byte_shift),
				(dword)(range->permutation_count + k_history_byte_round_up) >> k_history_byte_shift);
		}
	}
	return result;
}

// Stores the mask that sound_permutation_get_used_mask reads, in the same cases.
// @retail 0x219560
void sound_permutation_set_used_mask(s_sound_pitch_range *range, s_sound_definition *definition,
	dword used_mask)
{
	if (!(TEST_FIELD_BIT(sound_definition_get_class_settings(definition)->uses_separate_history)))
	{
		if (range->permutation_count > 1)
		{
			memcpy(g_sound_globals_definition->used_permutation_bits + (range->history_bit_offset >> k_history_byte_shift),
				&used_mask, (dword)(range->permutation_count + k_history_byte_round_up) >> k_history_byte_shift);
		}
	}
}
