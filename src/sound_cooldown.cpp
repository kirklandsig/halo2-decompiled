// @flags /O2 /arch:SSE /Gr
/* Starts the timer that keeps a sound from being played again too soon. It is in the permutation
   history after the sound's permutation bits. sound_permutations.cpp counts it down. */

#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "sound_cooldown.h"
#include "sound_definition_records.h"
#include "sound_permutations.h"
#include "sound_permutation_timing.h"
#include "sound_permutation_selection.h"
#include "bitset.h"
#include "sound_permutation_history.h"

#define k_sound_cooldown_steps 31.0f

// The timer occupies consecutive bits and can cross a word boundary.
// The macro keeps the bit write inline under inline_depth(0).
#define TIMER_BIT_SET(vector, bit, value) \
	((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : \
		(((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))

#pragma inline_depth(0)
/* A sound with one pitch range and separate history gets a five-bit timer. The requested time is
   scaled to 31 steps over 1800 seconds and truncated. In campaign, sound_update_cooldowns subtracts
   one step every 56.25 seconds of game time, rounded to ticks. */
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
