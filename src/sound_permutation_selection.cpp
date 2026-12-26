// @flags /O2 /arch:SSE /Gr
/* Chooses variations of a sound within a pitch range. Classes with uses_separate_history store
   their choices in g_sound_permutation_history (sound_permutations.cpp). Other classes keep the last
   and pending choices in the pitch range and the mask of used choices in the sound globals. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>
#include "sound_permutation_selection.h"

/* A permutation; count is the number of its chunks. */
struct s_permutation_group
{
	byte unknown00[0xe];
	short count;
};

/* A sound's definition; base is its first pitch range in the sound globals. */
struct s_set_ref
{
	byte unknown00[8];
	short base;
};

// Each random pick of an unused permutation marks it used, even if chance rejects it. With mirror,
// skip chances of at least 0.5 become 1 minus the chance, making rare choices more likely.
// If supplied, all_used records whether any pick filled the mask, even if a later pick resets it.
// @retail 0x219110
short sound_choose_unused_permutation(
	s_set_ref *ref,
	short offset,
	dword *used_mask,
	short previous,
	dword *seed,
	bool *all_used,
	bool mirror)
{
	s_permutation_set *set = &g_sound_globals_definition->sets[ref->base + offset];
	long count = set->count;
	long limit = count * 2;
	long tries;
	short index;

	if (all_used)
	{
		*all_used = false;
	}

	tries = 0;

	while (true)
	{
		index = random_index(seed, count);

		// At the first reset, keep the previous choice marked if there is another choice.
		if (!(~*used_mask & ((1 << set->count) - 1)))
		{
			*used_mask = 0;
			if (set->count > 1 && previous != NONE)
			{
				*used_mask = 1 << previous;
			}
			previous = NONE;
		}

		if (*used_mask & (1 << index))
		{
			continue;
		}

		*used_mask |= 1 << index;
		if (all_used && !(~*used_mask & ((1 << count) - 1)))
		{
			*all_used = true;
		}

		real chance = g_sound_globals_definition->chances[set->first_index + index].chance * (1.0f / 65535.0f);
		if (mirror && chance >= 0.5f)
		{
			chance = 1.0f - chance;
		}

		if ((real)random_next(seed) * (1.0f / 65535.0f) >= chance)
		{
			break;
		}
		// Accept the last pick after twice as many rejections as there are permutations.
		if (++tries == limit)
		{
			break;
		}
	}

	return index;
}

// The index of the chunk after the given one, or NONE if there is none or no permutation is given.
// @retail 0x219290
long sound_permutation_next_chunk(s_permutation_group *group, short index)
{
	if (group && index < group->count - 1)
	{
		return index + 1;
	}
	return NONE;
}

/* A sound class (sound_class_by_index), of which only a flag is read here. */
struct s_sound_class_history_view
{
	byte unknown00[0xa];
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word uses_separate_history : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
	byte unknown0c[0x5c - 0xc];
};

/* The tag with the sound classes. */
struct s_sound_history_class_table
{
	byte unknown00[4];
	s_sound_class_history_view *entries;
};

struct s_sound_history_tag_view;

enum
{
	k_no_history_bit_offset = 0xffff,
	k_sound_platform_playback_size = 0x34
};

/* An empty choice is NONE. */
struct s_sound_pitch_range_history
{
	byte unknown00[4];
	char previous_permutation;
	char pending_permutation;
	word history_bit_offset;        /* or k_no_history_bit_offset */

	void sound_set_previous_permutation(s_sound_history_tag_view *ref, byte value);
	void sound_set_pending_permutation(s_sound_history_tag_view *ref, short value);
};

/* The class selects the storage for permutation history. */
struct s_sound_history_tag_view
{
	byte unknown00[2];
	char sound_class_index;
};

// The class of a sound.
PRIVATE s_sound_class_history_view *sound_get_class_history_view(s_sound_history_tag_view *ref)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_tag_header *header = globals->header ? globals->header_alt : 0;
	return &g_tag_instances[header->datum_index & 0xffff].data->entries[ref->sound_class_index];
}

// Records the last choice, unless the sound class keeps a separate history.
// @retail 0x2192b0
void s_sound_pitch_range_history::sound_set_previous_permutation(s_sound_history_tag_view *ref, byte value)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
	{
		previous_permutation = value;
	}
}

// Sets the permutation to play next, or NONE, unless the sound class keeps a separate history.
// @retail 0x219310
void s_sound_pitch_range_history::sound_set_pending_permutation(s_sound_history_tag_view *ref, short value)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
	{
		pending_permutation = value;
	}
}

// The last choice, or NONE when the sound class keeps a separate history.
// @retail 0x219370
short sound_get_previous_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *ref)
{
	long result;
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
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
long sound_get_pending_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *ref)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
	{
		return state->pending_permutation;
	}
	return NONE;
}

// The first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there.
// @retail 0x219430
long sound_permutation_history_bit_offset(s_sound_pitch_range_history *state, s_sound_history_tag_view *ref)
{
	if (TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history))
	{
		word value = state->history_bit_offset;
		if (value == k_no_history_bit_offset)
		{
			return NONE;
		}
		return value;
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
byte *sound_definition_get_platform_playback(s_sound_platform_tag_view *ref)
{
	if (ref->platform_playback_index == NONE)
	{
		return 0;
	}
	return g_sound_globals_definition->platform_playbacks + ref->platform_playback_index * k_sound_platform_playback_size;
}

/* The mask starts at the byte containing bit_offset. Both accessors ignore the low three bits of
   the offset and copy whole bytes for bit_count permutations. */
struct s_packed_value
{
	byte unknown00[6];
	word bit_offset;
	byte unknown08[2];
	short bit_count;
};

// The mask of used permutations of a pitch range. It is 0 if the sound class keeps a separate history or
// there is only one permutation.
// @retail 0x2194c0
dword sound_permutation_get_used_mask(s_sound_history_tag_view *ref, s_packed_value *value)
{
	dword result = 0;
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
	{
		if (value->bit_count > 1)
		{
			memcpy(&result, g_sound_globals_definition->bits + (value->bit_offset >> 3), (dword)(value->bit_count + 7) >> 3);
		}
	}
	return result;
}

// Stores the mask that sound_permutation_get_used_mask reads, in the same cases.
// @retail 0x219560
void sound_permutation_set_used_mask(s_packed_value *value, s_sound_history_tag_view *ref, dword data)
{
	if (!(TEST_FIELD_BIT(sound_get_class_history_view(ref)->uses_separate_history)))
	{
		if (value->bit_count > 1)
		{
			memcpy(g_sound_globals_definition->bits + (value->bit_offset >> 3), &data, (dword)(value->bit_count + 7) >> 3);
		}
	}
}
