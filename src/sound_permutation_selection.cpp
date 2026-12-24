// @flags /O2 /arch:SSE /Gr
/* SOUND_PERMUTATION_SELECTION.CPP: sound permutation selection and animation state accessors */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>

struct s_permutation_group
{
	byte unknown00[0xe];
	short count;
};

struct s_set_ref
{
	byte unknown00[8];
	short base;
};

// Picks among unused permutations, applies skip probabilities and resets the mask when all have been tried.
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
		if (++tries == limit)
		{
			break;
		}
	}

	return index;
}

// Returns the next chunk index or -1 if the permutation is missing or has no more chunks.
// @retail 0x219290
long sound_permutation_next_chunk(s_permutation_group *group, short index)
{
	if (group && index < group->count - 1)
	{
		return index + 1;
	}
	return NONE;
}

struct s_animation_entry
{
	byte unknown00[0xa];
	/* flags word: Bungie tested these as (bool)bitfield, which compiles to
	   mov al,[..]; shr al,N; test al,1 (see TEST_FLAG_BIT in base_definitions.h) */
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

struct s_animation_tag_data
{
	byte unknown00[4];
	s_animation_entry *entries;
};

struct s_animation_ref;

struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void sound_set_previous_permutation(s_animation_ref *ref, byte value);
	void sound_set_pending_permutation(s_animation_ref *ref, short value);
};

struct s_animation_ref
{
	byte unknown00[2];
	char index;
};

PRIVATE s_animation_entry *get_animation_entry(s_animation_ref *ref)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_tag_header *header = globals->header ? globals->header_alt : 0;
	return &g_tag_instances[header->datum_index & 0xffff].data->entries[ref->index];
}

// Records the last selected permutation unless the sound class keeps separate history.
// @retail 0x2192b0
void s_animation_state::sound_set_previous_permutation(s_animation_ref *ref, byte value)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		a = value;
	}
}

/* stores the state's b unless the set's entry has flag 5 */
// @retail 0x219310
void s_animation_state::sound_set_pending_permutation(s_animation_ref *ref, short value)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		b = value;
	}
}

/* the state's a (the last permutation), or NONE when the set's entry has flag 5;
   callers take it as a short */
// @retail 0x219370
short sound_get_previous_permutation(s_animation_state *state, s_animation_ref *ref)
{
	long result;
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		result = state->a;
	}
	else
	{
		result = NONE;
	}
	return (short)result;
}

// Returns the permutation reserved for the next playback or -1 if none is available.
// @retail 0x2193d0
long sound_get_pending_permutation(s_animation_state *state, s_animation_ref *ref)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		return state->b;
	}
	return NONE;
}

// Returns the starting bit of the separate permutation history or -1 if the range has none.
// @retail 0x219430
long sound_permutation_history_bit_offset(s_animation_state *state, s_animation_ref *ref)
{
	if (TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history))
	{
		word value = state->c;
		if (value == 0xffff)
		{
			return NONE;
		}
		return value;
	}
	return NONE;
}

struct s_object_ref
{
	byte unknown00[0xd];
	char index;
};

// Returns the platform playback settings indexed by the sound tag or null if none are specified.
// @retail 0x2194a0
byte *sound_definition_get_platform_playback(s_object_ref *ref)
{
	if (ref->index == NONE)
	{
		return 0;
	}
	return g_sound_globals_definition->class_definitions + ref->index * 0x34;
}

struct s_packed_value
{
	byte unknown00[6];
	word bit_offset;
	byte unknown08[2];
	short bit_count;
};

// Reads the used permutation mask for a pitch range or returns zero if no mask is stored here.
// @retail 0x2194c0
dword sound_permutation_get_used_mask(s_animation_ref *ref, s_packed_value *value)
{
	dword result = 0;
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		if (value->bit_count > 1)
		{
			memcpy(&result, g_sound_globals_definition->bits + (value->bit_offset >> 3), (dword)(value->bit_count + 7) >> 3);
		}
	}
	return result;
}

// Stores the used permutation mask for a pitch range that keeps local history and has multiple choices.
// @retail 0x219560
void sound_permutation_set_used_mask(s_packed_value *value, s_animation_ref *ref, dword data)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		if (value->bit_count > 1)
		{
			memcpy(g_sound_globals_definition->bits + (value->bit_offset >> 3), &data, (dword)(value->bit_count + 7) >> 3);
		}
	}
}

/* sound_decibels_to_gain (sound_gain_curves.cpp): decibels to a linear gain */
