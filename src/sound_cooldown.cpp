// @flags /O2 /arch:SSE /Gr
/* Starts the timer that keeps a sound from being played again too soon. It has five bits in the permutation
   history, behind the sound's permutation bits; sound_permutations.cpp reads it and counts it down. */

#include "base_definitions.h"
#include "globals.h"

/* a sound tag, as sound_set_cooldown reads it */
struct s_sound_timer_definition
{
	byte unknown00[8];
	short first_pitch_range_index;
	char pitch_range_count;
};

struct s_animation_state;
struct s_animation_ref;
long sound_permutation_history_bit_offset(s_animation_state *state, s_animation_ref *ref);
long log2_ceiling_plus_one(dword value);

extern byte *g_sound_permutation_history;

#define TIMER_BIT_SET(vector, bit, value) ((value) ? (((dword *)(vector))[(bit) >> 5] |= (1 << ((bit) & 31))) : (((dword *)(vector))[(bit) >> 5] &= ~(1 << ((bit) & 31))))

#pragma inline_depth(0)
/* Returns false unless the sound has one pitch range and a separate permutation history. The ticks
   argument is in seconds. The game clamps it to 0 through 1800 and rounds down to 0 through 31 steps.
   In campaign, sound_update_cooldowns removes one step every 56.25 seconds for classes using the timer. */
// @retail 0x20b450
bool sound_set_cooldown(long definition_index, real ticks)
{
	bool result = false;
	if (ticks < 0.0f)
		ticks = 0.0f;
	else if (ticks > 1800.0f)
		ticks = 1800.0f;
	short timer = (short)(long)(ticks * (31.0f / 1800.0f));
	if (definition_index != NONE)
	{
		s_sound_timer_definition *definition = (s_sound_timer_definition *)g_tag_instances[definition_index & 0xffff].data;
		if (definition->pitch_range_count == 1)
		{
			s_permutation_set *set = &g_sound_globals_definition->sets[definition->first_pitch_range_index];
			long bit_index = sound_permutation_history_bit_offset((s_animation_state *)set, (s_animation_ref *)definition);
			if (bit_index != NONE)
			{
				long count = set->count;
				long offset = bit_index + count + (short)log2_ceiling_plus_one(count);
				for (long i = 0; i < 5; i++)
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
