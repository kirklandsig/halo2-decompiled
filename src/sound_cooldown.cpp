// @flags /O2 /arch:SSE /Gr
/* Starts the timer that keeps a sound from being played again too soon. It is in the permutation
   history, behind the sound's permutation bits; sound_permutations.cpp reads it and counts it down. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_cooldown.h"
#include "sound_permutations.h"
#include "sound_permutation_selection.h"
#include "bitset.h"
#include "animation_frame_motion.h"

/* a sound tag, as sound_set_cooldown reads it */
struct s_sound_timer_definition
{
	byte unknown00[8];
	short first_pitch_range_index;
	char pitch_range_count;
};

struct s_sound_pitch_range_history;

#define TIMER_BIT_SET(vector, bit, value) ((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : (((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))

#pragma inline_depth(0)
/* For a single range with separate history, turns seconds into the steps of the timer, which
   sound_update_cooldowns takes away one by one in the campaign. */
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
		s_sound_timer_definition *definition = (s_sound_timer_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long bit_index = sound_permutation_history_bit_offset((s_sound_pitch_range_history *)set, (s_sound_history_tag_view *)definition);
			if (bit_index != NONE)
			{
				long count = set->count;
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
