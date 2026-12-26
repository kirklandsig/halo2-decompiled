// @flags /O2 /arch:SSE /Gr
/* Sounds such as spoken lines use g_sound_permutation_history to avoid repeating a choice too soon.
   Each stored pitch range has one used bit per permutation, the last chosen index in the fewest bits
   needed (at least one), and a replay timer (k_sound_cooldown_bit_count bits). A skipped choice also counts as used. */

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
#include "animation_frame_motion.h"
#include "map_tags_and_load_progress.h"
#include "sound_class_definitions.h"

#define k_sound_seconds_per_millisecond 0.001f

enum
{
	k_permutation_mask_bit_count = 32
};

// Returns seconds, using the whole sound's duration if either index is NONE. For a specific permutation,
// a cooperative campaign takes the duration that the permutation gives.
// Other modes compute the duration from the data size.
// @retail 0x20b3c0
real sound_permutation_choice_duration(long definition_index, s_sound_permutation_choice const *reference)
{
	real duration_ms = 0.0f;

	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;

		if (reference->permutation_index != NONE && reference->pitch_range_index != NONE)
		{
			if (game_is_cooperative())
			{
				duration_ms = sound_permutation_get_duration(definition_index, reference->pitch_range_index, reference->permutation_index);
			}
			else
			{
				duration_ms = sound_definition_permutation_duration(definition_index,
					reference->pitch_range_index, reference->permutation_index, 0.0f);
			}
		}
		else
		{
			duration_ms = (real)definition->duration;
		}
	}
	return duration_ms * k_sound_seconds_per_millisecond;
}

// Keep the bit operations inline even where the original compiler disables function inlining.
#define BIT_VECTOR_TEST(vector, bit) ((((dword *)(vector))[(bit) >> 5] & (1 << ((bit) & 31))) != 0)
#define BIT_VECTOR_SET(vector, bit, value) \
	((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : \
		(((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Use the high half of the new seed to pick from lower through upper - 1.
// @retail 0x20b100
long sound_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->seed;

	*seed = *seed * k_random_multiplier + k_random_increment;	/* Keep the step of random_next separate from the range calculation. */
	return (short)(lower + (((dword)(upper - lower) * (*seed >> k_random_result_shift)) >> k_random_result_shift));
}

/* Requires exactly one pitch range, otherwise both indices are NONE. A single permutation always
   wins and leaves the history untouched. With several choices and no separate history the pick is
   uniform. Otherwise all draws, including rejected ones, update the used mask.
   all_used reports whether any pick filled the mask or there was only one choice. */
// @retail 0x20b140
void sound_choose_permutation(long definition_index, s_sound_permutation_choice *reference, bool *all_used)
{
	if (all_used)
	{
		*all_used = false;
	}

	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;

		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = set->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(set, definition);

			// A single choice exhausts the range without changing any history bits.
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

				// The campaign modifier reverses high skip chances for rare sounds.
				mirror_skip_chance = g_current_game->game_type == _game_state_campaign ?
					g_campaign_modifiers_active[_campaign_modifier_rare_sounds] : false;
				reference->permutation_index = (char)sound_choose_unused_permutation(definition, 0,
					&used_mask, (short)previous, &g_random_seeds->seed, all_used, mirror_skip_chance);

				// Remember the choice and every permutation tried along the way.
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
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = set->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(set, definition);
			dword used_mask = 0;
			for (long i = 0; i < count && i < k_permutation_mask_bit_count; i++)
				SET_BIT(used_mask, i, BIT_VECTOR_TEST(g_sound_permutation_history, bit_index + i));
			*mask = used_mask;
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
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long count = set->permutation_count;
			long bit_index = sound_permutation_history_bit_offset(set, definition);
			for (long i = 0; i < count && i < k_permutation_mask_bit_count; i++)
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
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long bit_index = sound_permutation_history_bit_offset(set, definition);
			if (bit_index != NONE)
			{
				long count = set->permutation_count;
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

struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

// Every k_sound_cooldown_step_seconds of campaign time, rounded to ticks, reduces each nonzero replay timer by one.
// Only sounds with a single pitch range and a separate history qualify.
// @retail 0x20b660
void sound_update_cooldowns(void)
{
	long period = real_to_long(g_game_time_globals->ticks_per_second * k_sound_cooldown_step_seconds);
	if (g_current_game->game_type == _game_state_campaign && g_game_time_globals->game_time % (short)period == 0)
	{
		s_tag_iterator iterator;
		iterator.next_index = 0;
		iterator.group_tag = _tag_code_sound;
		long index;
		while ((index = cache_list_find_next(&iterator)) != NONE)
		{
			s_tag_header_globals *globals = g_globals_tag;
			s_sound_definition *definition = (s_sound_definition *)g_tag_instances[index & 0xffff].bytes;
			// Keep the class lookup here so the original compiler reads the two globals fields in order.
			s_tag_header *sound_globals = globals->sound_globals_count ? globals->header_alt : NULL;
			s_sound_tag_data *classes = g_tag_instances[*(long *)&sound_globals->datum_index & 0xffff].sound;
			s_sound_class_settings *sound_class = (s_sound_class_settings *)(classes->class_definitions + definition->sound_class_index * sizeof(s_sound_class_settings));
			if (TEST_FIELD_BIT(sound_class->uses_separate_history) && definition->pitch_range_count == 1)
			{
				s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
				long bit_index = sound_permutation_history_bit_offset(set, definition);
				if (bit_index != NONE)
				{
					long count = set->permutation_count;
					// Skip the used mask and the previous choice to reach the replay timer.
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
