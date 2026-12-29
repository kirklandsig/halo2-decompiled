// @flags /O2 /arch:SSE /Gr
/* Chooses which variation (permutation) of a sound plays, tells how long it plays and counts down the timers that
   keep a sound from playing again too soon. Start with sound_choose_permutation, for sounds with one pitch range.
   A pitch range is the set of permutations for one band of pitch.
   The random draw itself is in sound_permutation_selection.cpp.
   Sounds such as spoken lines use g_sound_permutation_history to avoid repeating a choice too soon.
   Each stored pitch range has one used bit per permutation, the last chosen index in the fewest bits needed (at least
   one), and a replay timer (k_sound_cooldown_bit_count bits). A skipped choice also counts as used. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "globals.h"
#include "x87_round.h"
#include "hud_messages.h"
#include "sound_permutations.h"
#include "sound_definition_bounds.h"
#include "sound_permutation_timing.h"
#include "game_loop.h"
#include "sound_permutation_selection.h"
#include "bitset.h"
#include "bit_vector.h"
#include "sound_permutation_history.h"
#include "map_tags_and_load_progress.h"
#include "sound_class_definitions.h"

#define k_sound_seconds_per_millisecond 0.001f

// Returns how long a choice plays in seconds, or zero for a missing sound. If either choice index
// is NONE, this is the whole sound's duration.
// For a specific permutation, a cooperative campaign takes the duration that the permutation gives.
// Other modes compute the duration from the data size.
// @retail 0x20b3c0
real sound_permutation_choice_duration(long definition_index, s_sound_permutation_choice const *choice)
{
	real duration_ms = 0.0f;

	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

		if (choice->permutation_index != NONE && choice->pitch_range_index != NONE)
		{
			if (game_has_coop_players())
			{
				duration_ms = sound_permutation_get_duration(definition_index, choice->pitch_range_index, choice->permutation_index);
			}
			else
			{
				duration_ms = sound_definition_permutation_duration(definition_index,
					choice->pitch_range_index, choice->permutation_index, 0.0f);
			}
		}
		else
		{
			duration_ms = (real)definition->duration;
		}
	}
	return duration_ms * k_sound_seconds_per_millisecond;
}

// Tests and sets bits by number, 32 to a dword.
// Keep the bit operations inline even where the original compiler disables function inlining.
#define BIT_VECTOR_TEST(vector, bit) \
	((((dword *)(vector))[(bit) >> k_bit_vector_dword_shift] & (1 << ((bit) & k_bit_vector_dword_mask))) != 0)
#define BIT_VECTOR_SET(vector, bit, value) \
	((value) ? (((dword *)(vector))[(bit) >> k_bit_vector_dword_shift] |= (1 << ((bit) & k_bit_vector_dword_mask))) : \
		(((dword *)(vector))[(bit) >> k_bit_vector_dword_shift] &= ~(1 << ((bit) & k_bit_vector_dword_mask))))
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Returns a random number from lower through upper - 1, made from the high half of the new seed.
// @retail 0x20b100
long sound_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->local_seed;

	/* The seed update from random_next is written out separately to match the original's code. */
	*seed = *seed * k_random_multiplier + k_random_increment;
	return (short)(lower + (((dword)(upper - lower) * (*seed >> k_random_result_shift)) >> k_random_result_shift));
}

/* Chooses the next permutation of a sound with a single pitch range, otherwise sets both indices to NONE.
   With several choices it uses and updates the sound's bits in g_sound_permutation_history if it has any there,
   otherwise picks uniformly.
   all_used reports whether any pick marked the last unused choice or there was only one choice.
   With 32 choices and bits in the history, every pick sets all_used. The test for a full mask shifts 1 by 32, which
   the console treats as a shift by 0, so every mask looks full. */
// @retail 0x20b140
void sound_choose_permutation(long definition_index, s_sound_permutation_choice *choice, bool *all_used)
{
	if (all_used)
	{
		*all_used = false;
	}

	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = pitch_range->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(pitch_range, definition);

			// A single choice exhausts the range without changing any history bits.
			if (count == 1)
			{
				choice->permutation_index = 0;
				if (all_used)
				{
					*all_used = true;
				}
			}
			else if (bit_index != NONE)
			{
				dword used_mask = 0;
				dword previous = 0;
				long previous_bits = (short)bit_count_for_index_range(count);
				long i;
				bool mirror_skip_chance;

				// Unpack the used bits and the last choice, leaving the replay timer alone.
				for (i = 0; i < count; i++)
				{
					SET_BIT(used_mask, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + i));
				}
				for (i = 0; i < previous_bits; i++)
				{
					SET_BIT(previous, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + count + i));
				}

				// The skip chance of a permutation is the chance that a draw rejects it. This campaign modifier turns
				// a skip chance of at least half into one minus that chance, so rare permutations play more often.
				mirror_skip_chance = g_current_game->game_mode == _game_mode_campaign_level ?
					g_campaign_modifiers_active[_campaign_modifier_rare_sounds] : false;
				choice->permutation_index = (char)sound_choose_unused_permutation(definition, 0,
					&used_mask, (short)previous, &g_random_seeds->local_seed, all_used, mirror_skip_chance);

				// Remember the choice and the used bits left after any resets.
				for (i = 0; i < previous_bits; i++)
				{
					BIT_VECTOR_SET(g_sound_permutation_history, bit_index + count + i, choice->permutation_index & (1 << i));
				}
				for (i = 0; i < count; i++)
				{
					BIT_VECTOR_SET(g_sound_permutation_history, bit_index + i, used_mask & (1 << i));
				}
			}
			else
			{
				choice->permutation_index = (char)sound_random_range(0, (short)count);
			}
			choice->pitch_range_index = 0;
			return;
		}
	}
	choice->pitch_range_index = NONE;
	choice->permutation_index = NONE;
}

// Reads the used bits for permutation indices 0 through 31 and returns the full permutation count.
// Without exactly one pitch range it returns 0 and leaves mask alone.
// With no history, NONE is used as the first bit, as in the original.
// @retail 0x20afb0
short sound_permutation_history_get_mask(long definition_index, dword *mask)
{
	short result = 0;
	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = pitch_range->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(pitch_range, definition);
			dword used_mask = 0;
			for (long i = 0; i < count && i < k_bit_vector_dword_bits; i++)
				SET_BIT(used_mask, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + i));
			*mask = used_mask;
			result = (short)count;
		}
	}
	return result;
}

// Sets the used bits for up to the first 32 permutations and returns true if the sound has exactly
// one pitch range. Otherwise returns false. With no history, NONE is used as the first bit,
// as in the original.
// @retail 0x20b050
bool sound_permutation_history_set_mask(long definition_index, dword mask)
{
	bool result = false;
	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = pitch_range->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(pitch_range, definition);
			for (long i = 0; i < count && i < k_bit_vector_dword_bits; i++)
				BIT_VECTOR_SET(g_sound_permutation_history, bit_index + i, mask & (1 << i));
			result = true;
		}
	}
	return result;
}

// Tells whether the replay timer of a sound, which sound_set_cooldown starts, still runs.
// Written this way to match the original's code.
#pragma inline_depth(0)
// @retail 0x20b5c0
bool sound_is_on_cooldown(long definition_index)
{
	bool result = false;
	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long bit_index = sound_permutation_history_bit_offset(pitch_range, definition);
			if (bit_index != NONE)
			{
				long count = pitch_range->permutation_count;
				long timer_offset = count + (short)bit_count_for_index_range(count);
				long timer_bit = bit_index + timer_offset;
				for (long i = 0; i < k_sound_cooldown_bit_count; i++, timer_bit++)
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

// Reduces each nonzero replay timer by one every k_sound_cooldown_step_seconds of campaign time, rounded to ticks.
// Only sounds with a single pitch range and a separate history qualify.
// @retail 0x20b660
void sound_update_cooldowns(void)
{
	long period = real_to_long(g_game_time_globals->ticks_per_second * k_sound_cooldown_step_seconds);
	if (g_current_game->game_mode == _game_mode_campaign_level && g_game_time_globals->game_time % (short)period == 0)
	{
		s_tag_iterator iterator;
		iterator.next_index = 0;
		iterator.group_tag = _tag_code_sound;
		long index;
		while ((index = cache_list_find_next(&iterator)) != NONE)
		{
			s_tag_header_globals *globals = g_globals_tag;
			s_sound_definition *definition = (s_sound_definition *)g_tag_instances[index & k_tag_index_mask].bytes;
			// Look up sound->entries[definition->sound_class_index], as in sound_permutation_selection.cpp.
			// Keep the class lookup here so the original compiler reads the two globals fields in order.
			// The tag index is read as a long and the entry is found by its bytes to match the original's code.
			s_sound_globals_head *sound_globals = globals->sound_globals_count ? globals->sound_globals_head : NULL;
			s_sound_classes_tag *classes = g_tag_instances[*(long *)&sound_globals->sound_classes_tag_index & k_tag_index_mask].sound;
			s_sound_class_settings *sound_class = (s_sound_class_settings *)(classes->class_definitions + definition->sound_class_index * sizeof(s_sound_class_settings));
			if (TEST_FIELD_BIT(sound_class->uses_separate_history) && definition->pitch_range_count == 1)
			{
				s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
				long bit_index = sound_permutation_history_bit_offset(pitch_range, definition);
				if (bit_index != NONE)
				{
					long count = pitch_range->permutation_count;
					// Written this way to match the original's code.
					short const &previous_bits = (short)bit_count_for_index_range(count);
					long timer_start = bit_index + count + previous_bits;
					short timer = 0;
					for (long i = 0; i < k_sound_cooldown_bit_count; i++)
						SET_BIT(timer, i, BIT_VECTOR_TEST(g_sound_permutation_history, timer_start + i));
					if (timer > 0)
						timer--;
					for (long i = 0; i < k_sound_cooldown_bit_count; i++)
					{
						long bit = timer_start + i;
						BIT_VECTOR_SET(g_sound_permutation_history, bit, timer & (1 << i));
					}
				}
			}
		}
	}
}
