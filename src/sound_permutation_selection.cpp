// @flags /O2 /arch:SSE /Gr
/* Chooses among the permutations (variations) of a sound's pitch range, and keeps which ones were played. A
   sound whose class has uses_separate_history set keeps that in g_sound_permutation_history
   (sound_permutations.cpp); all others keep it in the pitch range and in the bits of the sound globals. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>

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

// Chooses at random among the permutations whose bit in used_mask is clear, and sets the bit. Once all are
// used it starts over, without the previous one. chance is the probability that a pick is passed over,
// though it counts as used; after two picks for each permutation the last pick stands. mirror turns a
// chance of a half or more around, so that rare permutations become common. all_used, if given, tells
// whether all are used now.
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
struct s_animation_entry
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
struct s_animation_tag_data
{
	byte unknown00[4];
	s_animation_entry *entries;
};

struct s_animation_ref;

/* A pitch range of a sound. a is the permutation played last and b the pending one, both NONE if there is
   none. c is the first bit of the range in g_sound_permutation_history, or 0xffff. */
struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void sound_set_previous_permutation(s_animation_ref *ref, byte value);
	void sound_set_pending_permutation(s_animation_ref *ref, short value);
};

/* A sound's definition; index is its sound class. */
struct s_animation_ref
{
	byte unknown00[2];
	char index;
};

// The class of a sound.
PRIVATE s_animation_entry *get_animation_entry(s_animation_ref *ref)
{
	s_tag_header_globals *globals = g_globals_tag;
	s_tag_header *header = globals->header ? globals->header_alt : 0;
	return &g_tag_instances[header->datum_index & 0xffff].data->entries[ref->index];
}

// Records the permutation played last, unless the sound class keeps a separate history.
// @retail 0x2192b0
void s_animation_state::sound_set_previous_permutation(s_animation_ref *ref, byte value)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		a = value;
	}
}

// Sets the permutation to play next, or NONE, unless the sound class keeps a separate history.
// @retail 0x219310
void s_animation_state::sound_set_pending_permutation(s_animation_ref *ref, short value)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		b = value;
	}
}

// The permutation played last, or NONE when the sound class keeps a separate history.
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

// The permutation to play next, or NONE if none is set or the sound class keeps a separate history.
// @retail 0x2193d0
long sound_get_pending_permutation(s_animation_state *state, s_animation_ref *ref)
{
	if (!(TEST_FIELD_BIT(get_animation_entry(ref)->uses_separate_history)))
	{
		return state->b;
	}
	return NONE;
}

// The first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there.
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

/* A sound's definition; index is its platform playback settings, or NONE. */
struct s_object_ref
{
	byte unknown00[0xd];
	char index;
};

// The platform playback settings of a sound, 0x34 bytes in the sound globals, or NULL if it has none.
// @retail 0x2194a0
byte *sound_definition_get_platform_playback(s_object_ref *ref)
{
	if (ref->index == NONE)
	{
		return 0;
	}
	return g_sound_globals_definition->class_definitions + ref->index * 0x34;
}

/* A pitch range of a sound. bit_offset is where its used permutations start in the bits of the sound globals,
   always at a whole byte, and bit_count is the number of its permutations. */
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

// Stores the mask that sound_permutation_get_used_mask reads, in the same cases.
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
