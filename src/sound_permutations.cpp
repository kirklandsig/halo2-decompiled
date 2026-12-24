// @flags /O2 /arch:SSE /Gr
/* Sounds such as spoken lines use g_sound_permutation_history to avoid repeating a choice too soon.
   Each stored pitch range has one used bit per permutation, the last chosen index in the fewest bits
   needed (at least one), and a five-bit replay timer. A skipped choice also counts as used. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "hud_messages.h"

/* A sound's definition; duration is in milliseconds. */
struct s_sound_duration_definition
{
	byte unknown00[0x10];
	long duration;
};

real sound_permutation_sample_count(long definition_index, long pitch_range_index, long permutation_index);
real sound_definition_permutation_duration(long definition_index, long pitch_range_index, long permutation_index, real pitch);
bool game_has_two_players();

// Returns seconds, using the whole sound's duration if either index is NONE. For a specific permutation,
// cooperative campaigns treat the value from sound_permutation_sample_count as milliseconds.
// Other modes compute the duration from the data size.
// @retail 0x20b3c0
real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference)
{
	real result = 0.0f;

	if (definition_index != NONE)
	{
		s_sound_duration_definition *definition = (s_sound_duration_definition *)g_tag_instances[definition_index & 0xffff].data;

		if (reference->permutation_index != NONE && reference->pitch_range_index != NONE)
		{
			if (game_has_two_players())
			{
				result = sound_permutation_sample_count(definition_index, reference->pitch_range_index, reference->permutation_index);
			}
			else
			{
				result = sound_definition_permutation_duration(definition_index, reference->pitch_range_index, reference->permutation_index, 0.0f);
			}
		}
		else
		{
			result = (real)definition->duration;
		}
	}
	return result * 0.001f;
}

/* A sound's definition, with its pitch ranges. */
struct s_sound_choice_definition
{
	byte unknown00[8];
	short first_pitch_range_index;
	char pitch_range_count;
};

struct s_set_ref;
struct s_animation_state;
struct s_animation_ref;
short sound_choose_unused_permutation(s_set_ref *ref, short offset, dword *used_mask, short previous, dword *seed, bool *all_used, bool mirror);
long sound_permutation_history_bit_offset(s_animation_state *state, s_animation_ref *ref);
long log2_ceiling_plus_one(dword value);

extern byte *g_sound_permutation_history;

#define BIT_VECTOR_TEST(vector, bit) ((((dword *)(vector))[(bit) >> 5] & (1 << ((bit) & 31))) != 0)
#define BIT_VECTOR_SET(vector, bit, value) ((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : (((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

/* A random number from lower to upper - 1. Steps g_random_seeds->seed. */
// @retail 0x20b100
long sound_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->seed;

	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return (short)(lower + (((dword)(upper - lower) * (*seed >> 16)) >> 16));
}

/* Chooses the permutation of a sound to play next and records it in the history. Without a history the
   choice is plainly random. A sound that has not exactly one pitch range gives NONE for both indices.
   If supplied, all_used reports whether a pick filled the mask or there was only one choice. */
// @retail 0x20b140
void sound_choose_permutation(long definition_index, s_sound_permutation_reference *reference, bool *all_used)
{
	if (all_used)
	{
		*all_used = false;
	}

	if (definition_index != NONE)
	{
		s_sound_choice_definition *definition = (s_sound_choice_definition *)g_tag_instances[definition_index & 0xffff].data;

		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long count = set->count;
			long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);

			if (count == 1)
			{
				reference->permutation_index = 0;
				if (all_used)
				{
					*all_used = true;
				}
			}
			else if (bit_index != NONE)
			{
				dword used_mask = 0;
				dword previous = 0;
				long previous_bits = (short)log2_ceiling_plus_one(count);
				long i;
				bool mirror;

				for (i = 0; i < count; i++)
				{
					SET_BIT(used_mask, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + i));
				}
				for (i = 0; i < previous_bits; i++)
				{
					SET_BIT(previous, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + count + i));
				}

				mirror = g_current_game_options->state == 1 ? g_campaign_modifiers_active[5] : false;
				reference->permutation_index = (char)sound_choose_unused_permutation((s_set_ref *)definition, 0, &used_mask, (short)previous, &g_random_seeds->seed, all_used, mirror);

				for (i = 0; i < previous_bits; i++)
				{
					BIT_VECTOR_SET(g_sound_permutation_history, bit_index + count + i, reference->permutation_index & (1 << i));
				}
				for (i = 0; i < count; i++)
				{
					BIT_VECTOR_SET(g_sound_permutation_history, bit_index + i, used_mask & (1 << i));
				}
			}
			else
			{
				reference->permutation_index = (char)sound_random_range(0, (short)count);
			}
			reference->pitch_range_index = 0;
			return;
		}
	}
	reference->pitch_range_index = NONE;
	reference->permutation_index = NONE;
}

// Reads the used bits for permutation indices 0 through 31 and returns the full permutation count.
// Without exactly one pitch range it returns 0 and leaves mask alone. The caller must ensure history exists.
// @retail 0x20afb0
short sound_permutation_history_get_mask(long definition_index, dword *mask)
{
	short result = 0;
	if (definition_index != NONE)
	{
		s_sound_choice_definition *definition = (s_sound_choice_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long count = set->count;
			long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);
			dword value = 0;
			for (long i = 0; i < count && i < 32; i++)
				SET_BIT(value, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + i));
			*mask = value;
			result = (short)count;
		}
	}
	return result;
}

// Sets the used bits for up to the first 32 permutations. Returns false without exactly one pitch range.
// The caller must ensure history exists.
// @retail 0x20b050
bool sound_permutation_history_set_mask(long definition_index, dword mask)
{
	bool result = false;
	if (definition_index != NONE)
	{
		s_sound_choice_definition *definition = (s_sound_choice_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long count = set->count;
			long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);
			for (long i = 0; i < count && i < 32; i++)
				BIT_VECTOR_SET(g_sound_permutation_history, bit_index + i, mask & (1 << i));
			result = true;
		}
	}
	return result;
}

// Written this way to match the original's code.
#pragma inline_depth(0)
// Tells whether the replay timer of a sound, which sound_set_cooldown starts, still runs.
// @retail 0x20b5c0
bool sound_is_on_cooldown(long definition_index)
{
	bool result = false;
	if (definition_index != NONE)
	{
		s_sound_choice_definition *definition = (s_sound_choice_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);
			if (bit_index != NONE)
			{
				long count = set->count;
				long offset = count + (short)log2_ceiling_plus_one(count);
				long timer_bit = bit_index + offset;
				for (long i = 0; i < 5; i++, timer_bit++)
				{
					if (BIT_VECTOR_TEST(g_sound_permutation_history, timer_bit))
					{
						result = true;
						break;
					}
				}
			}
		}
	}
	return result;
}
#pragma inline_depth(255)

struct s_tag_iterator
{
    long unknown00;
    long unknown04;
    long datum_index;
    long next_index;
    long group_tag;
};
long cache_list_find_next(s_tag_iterator *iterator);

/* The flags of a sound class. */
struct s_sound_timer_flags
{
    byte unknown00[0xa];
    word unused : 5;
    word uses_replay_timer : 1;
    word remaining : 10;
};

// Every 56.25 seconds of campaign time, rounded to ticks, reduces each nonzero replay timer by one.
// Only sounds with a single pitch range and a separate history qualify.
// @retail 0x20b660
void sound_update_cooldowns(void)
{
    long period = real_to_long(g_game_time_globals->ticks_per_second * 56.25f);
    if (g_current_game_options->state == 1 && g_game_time_globals->game_time % (short)period == 0)
    {
        s_tag_iterator iterator;
        iterator.next_index = 0;
        iterator.group_tag = 'snd!';
        long index;
        while ((index = cache_list_find_next(&iterator)) != NONE)
        {
            byte *globals = (byte *)g_globals_tag;
            byte *definition = g_tag_instances[index & 0xffff].bytes;
            byte *sound_globals = *(long *)(globals + 0xc0) ? *(byte **)(globals + 0xc4) : NULL;
            byte *tag = g_tag_instances[*(long *)(sound_globals + 4) & 0xffff].bytes;
            byte *category = *(byte **)(tag + 4) + (signed char)definition[2] * 0x5c;
            if (TEST_FIELD_BIT(((s_sound_timer_flags *)category)->uses_replay_timer) && definition[0xa] == 1)
            {
                s_permutation_set *set = &g_sound_globals_definition->sets[*(short *)(definition + 8)];
                long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);
                if (bit_index != NONE)
                {
                    long count = set->count;
                    // Written this way to match the original's code.
                    short const &width = (short)log2_ceiling_plus_one(count);
                    long offset = bit_index + count + width;
                    short timer = 0;
                    for (long i = 0; i < 5; i++)
                        SET_BIT(timer, i, BIT_VECTOR_TEST(g_sound_permutation_history, offset + i));
                    if (timer > 0)
                        timer--;
                    for (long i = 0; i < 5; i++)
                    {
                        long bit = offset + i;
                        BIT_VECTOR_SET(g_sound_permutation_history, bit, timer & (1 << i));
                    }
                }
            }
        }
    }
}
