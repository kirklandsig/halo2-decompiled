// @flags /O2 /arch:SSE /Gr
/* Chooses variations of a sound within a pitch range. Classes with uses_separate_history store
   their choices in g_sound_permutation_history (sound_permutations.cpp). Other classes keep the last
   and pending choices in the pitch range and the mask of used choices in the sound globals. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>
#include "sound_permutation_selection.h"
#include "sound_class_definitions.h"
#include "sound_playback_lookup.h"

enum
{
	k_no_history_bit_offset = 0xffff,
	k_skip_attempts_per_permutation = 2,
	k_history_byte_shift = 3,
	k_history_byte_mask = (1 << k_history_byte_shift) - 1
};
#define k_maximum_random_word 65535.0f
#define k_mirror_skip_threshold 0.5f

/* Only the chunk count is needed to advance through the permutation. */
struct s_permutation_group
{
	byte unknown00[0xe];
	short chunk_count;
};

/* The pitch ranges of one sound occupy consecutive slots in the globals. */
struct s_set_ref
{
	byte unknown00[8];
	short pitch_range_base;
};

// Each random pick of an unused permutation marks it used, even if chance rejects it. When mirrored,
// skip chances of at least 0.5 become 1 minus the chance, making rare choices more likely.
// If supplied, all_used records whether any pick filled the mask, even if a later pick resets it.
// @retail 0x219110
short sound_choose_unused_permutation(
	s_set_ref *definition,
	short pitch_range_index,
	dword *used_mask,
	short previous,
	dword *seed,
	bool *all_used,
	bool mirror_skip_chance)
{
	s_permutation_set *set = &g_sound_globals_definition->sets[definition->pitch_range_base + pitch_range_index];
	long count = set->count;
	long rejection_limit = count * k_skip_attempts_per_permutation;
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
		if (!(~*used_mask & ((1 << set->count) - 1)))
		{
			*used_mask = 0;
			if (set->count > 1 && previous != NONE)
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
			g_sound_globals_definition->chances[set->first_index + index].chance * (1.0f / k_maximum_random_word);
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

// The index of the chunk after the given one, or NONE if there is none or no permutation is given.
// @retail 0x219290
long sound_permutation_next_chunk(s_permutation_group *permutation, short chunk_index)
{
	if (permutation && chunk_index < permutation->chunk_count - 1)
	{
		return chunk_index + 1;
	}
	return NONE;
}

/* The tag with the sound classes. */
struct s_sound_history_class_table
{
	byte unknown00[4];
	s_sound_class_settings *entries;
};

/* An empty choice is NONE. */
struct s_sound_pitch_range_history
{
	byte unknown00[4];
	char previous_permutation;
	char pending_permutation;
	word history_bit_offset;	/* or k_no_history_bit_offset */

	void sound_set_previous_permutation(s_sound_history_tag_view *definition, byte permutation_index);
	void sound_set_pending_permutation(s_sound_history_tag_view *definition, short permutation_index);
};

/* The class selects the storage for permutation history. */
struct s_sound_history_tag_view
{
	byte unknown00[2];
	char sound_class_index;
};

// Keep the two header lookups here so the original compiler reads the class table in this order.
PRIVATE s_sound_class_settings *sound_get_class_history_view(s_sound_history_tag_view *definition)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_tag_header *header = globals->header ? globals->header_alt : 0;
	return &g_tag_instances[header->datum_index & 0xffff].data->entries[definition->sound_class_index];
}

// Records the last choice, unless the sound class keeps a separate history.
// @retail 0x2192b0
void s_sound_pitch_range_history::sound_set_previous_permutation(s_sound_history_tag_view *definition,
	byte permutation_index)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		previous_permutation = permutation_index;
	}
}

// Sets the permutation to play next, or NONE, unless the sound class keeps a separate history.
// @retail 0x219310
void s_sound_pitch_range_history::sound_set_pending_permutation(s_sound_history_tag_view *definition,
	short permutation_index)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		pending_permutation = permutation_index;
	}
}

// The last choice, or NONE when the sound class keeps a separate history.
// @retail 0x219370
short sound_get_previous_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition)
{
	long result;
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		result = state->previous_permutation;
	}
	else
	{
		result = NONE;
	}
	return (short)result;
}

// The permutation to play next, or NONE if none is set or the sound class keeps a separate history.
// @retail 0x2193d0
long sound_get_pending_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		return state->pending_permutation;
	}
	return NONE;
}

// The first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there.
// @retail 0x219430
long sound_permutation_history_bit_offset(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition)
{
	if (TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history))
	{
		word bit_offset = state->history_bit_offset;
		if (bit_offset == k_no_history_bit_offset)
		{
			return NONE;
		}
		return bit_offset;
	}
	return NONE;
}

/* A sound tag can omit its default playback settings. */
struct s_sound_platform_tag_view
{
	byte unknown00[0xd];
	char platform_playback_index;
};

// The platform playback settings of a sound, from the sound globals, or NULL if it has none.
// @retail 0x2194a0
byte *sound_definition_get_platform_playback(s_sound_platform_tag_view *definition)
{
	if (definition->platform_playback_index == NONE)
	{
		return NULL;
	}
	return g_sound_globals_definition->platform_playbacks +
		definition->platform_playback_index * (long)sizeof(s_sound_platform_playback_settings);
}

/* The mask starts at the byte containing bit_offset. Both accessors ignore the low three bits of
   the offset and round the number of permutations up to whole bytes. */
struct s_packed_value
{
	byte unknown00[6];
	word bit_offset;
	byte unknown08[2];
	short permutation_count;
};

// The mask of used permutations of a pitch range. It is 0 if the sound class keeps a separate history or
// there is only one permutation.
// @retail 0x2194c0
dword sound_permutation_get_used_mask(s_sound_history_tag_view *definition, s_packed_value *range)
{
	dword result = 0;
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		if (range->permutation_count > 1)
		{
			memcpy(&result, g_sound_globals_definition->bits + (range->bit_offset >> k_history_byte_shift),
				(dword)(range->permutation_count + k_history_byte_mask) >> k_history_byte_shift);
		}
	}
	return result;
}

// Stores the mask that sound_permutation_get_used_mask reads, in the same cases.
// @retail 0x219560
void sound_permutation_set_used_mask(s_packed_value *range, s_sound_history_tag_view *definition,
	dword used_mask)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(definition)->uses_separate_history)))
	{
		if (range->permutation_count > 1)
		{
			memcpy(g_sound_globals_definition->bits + (range->bit_offset >> k_history_byte_shift),
				&used_mask, (dword)(range->permutation_count + k_history_byte_mask) >> k_history_byte_shift);
		}
	}
}
