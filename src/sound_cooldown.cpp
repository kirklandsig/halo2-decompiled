// @flags /O2 /arch:SSE /Gr
/* Starts the timer that keeps a sound from being played again too soon. The timer lies in the permutation
   history, which records the variations of a sound that have played, after the sound's own bits.
   sound_permutations.cpp counts it down. */

#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "sound_cooldown.h"
#include "sound_definition_records.h"
#include "sound_permutations.h"
#include "sound_permutation_timing.h"
#include "sound_permutation_selection.h"
#include "bitset.h"
#include "bit_vector.h"
#include "sound_permutation_history.h"

// The highest value that the timer's k_sound_cooldown_bit_count bits can hold.
#define k_sound_cooldown_steps 31.0f

// Sets or clears one bit of the timer, which occupies consecutive bits and can cross a word boundary.
// The macro keeps the bit write inline under inline_depth(0).
#define TIMER_BIT_SET(vector, bit, value) \
	((value) ? (((dword *)(vector))[(bit) >> k_bit_vector_dword_shift] |= (1 << ((bit) & k_bit_vector_dword_mask))) : \
		(((dword *)(vector))[(bit) >> k_bit_vector_dword_shift] &= ~(1 << ((bit) & k_bit_vector_dword_mask))))

// The compiler expands no call inside the function below, to match the original's code.
#pragma inline_depth(0)
/* Sets a sound's five-bit replay timer. Returns true if the timer was stored, even as zero, and false for
   NONE or a sound without exactly one pitch range and a place in the permutation history. The requested
   time is limited to 0 through 1800 seconds, scaled to 31 steps and truncated. In campaign,
   sound_update_cooldowns subtracts one step every 56.25 seconds of game time, rounded to ticks. */
// @retail 0x20b450
bool sound_set_cooldown(long definition_index, real seconds)
{
	bool result = false;
	if (seconds < 0.0f)
		seconds = 0.0f;
	else if (seconds > k_longest_sound_cooldown_seconds)
		seconds = k_longest_sound_cooldown_seconds;
	short timer = (short)(long)(seconds * (k_sound_cooldown_steps / k_longest_sound_cooldown_seconds));
	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *pitch_range = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long history_start = sound_permutation_history_bit_offset(pitch_range, definition);
			if (history_start != NONE)
			{
				long permutation_count = pitch_range->permutation_count;
				// Skip one used bit per permutation and the index of the last permutation chosen.
				long timer_start = history_start + permutation_count +
					(short)bit_count_for_index_range(permutation_count);
				for (long i = 0; i < k_sound_cooldown_bit_count; i++)
				{
					long bit = timer_start + i;
					TIMER_BIT_SET(g_sound_permutation_history, bit, timer & (1 << i));
				}
				result = true;
			}
		}
	}
	return result;
}
#pragma inline_depth(255)
