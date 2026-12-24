// @flags /O2 /arch:SSE /Gr
/* SOUND_COOLDOWN.CPP: setting the five-bit timer a sound keeps after its
   permutation bits (read and counted down in src/sound_permutations.cpp) */

#include "base_definitions.h"
#include "globals.h"

/* a sound tag's pitch ranges, as the permutation choice reads them */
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
/* stores the time, in ticks up to 1800, in 31 steps */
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
