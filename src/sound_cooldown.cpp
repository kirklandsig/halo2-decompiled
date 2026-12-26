// @flags /O2 /arch:SSE /Gr
/* Starts the timer that keeps a sound from being played again too soon. It is in the permutation
   history, behind the sound's permutation bits; sound_permutations.cpp reads it and counts it down. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_cooldown.h"
#include "sound_definition_records.h"
#include "sound_permutations.h"
#include "sound_permutation_selection.h"
#include "bitset.h"
#include "animation_frame_motion.h"

#define TIMER_BIT_SET(vector, bit, value) ((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : (((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))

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
	short timer = (short)(long)(seconds * (31.0f / k_longest_sound_cooldown_seconds));
	if (definition_index != NONE)
	{
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_sound_pitch_range *set = &g_sound_globals_definition->pitch_ranges[definition->pitch_range_base];
			long bit_index = sound_permutation_history_bit_offset(set, definition);
			if (bit_index != NONE)
			{
				long count = set->permutation_count;
				// Skip one used bit per permutation and the index of the last permutation chosen.
				long offset = bit_index + count + (short)bit_count_for_index_range(count);
				for (long i = 0; i < k_sound_cooldown_bit_count; i++)
				{
					long bit = offset + i;
					TIMER_BIT_SET(g_sound_permutation_history, bit, timer & (1 << i));
				}
				result = true;
			}
		}
	}
	return result;
}
#pragma inline_depth(255)
