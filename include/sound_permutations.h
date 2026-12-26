/* Sounds such as spoken lines use g_sound_permutation_history to avoid repeating a choice too soon. */

#ifndef SOUND_PERMUTATIONS_H
#define SOUND_PERMUTATIONS_H

#include "base_definitions.h"

/* sound_set_cooldown scales the requested seconds to 0 through 31 steps, rounding down.
   The timer follows one used bit per permutation and the index of the last choice.
   k_sound_cooldown_step_seconds is the interval between decrements in campaign. */
enum
{
	k_sound_cooldown_bit_count = 5
};
#define k_longest_sound_cooldown_seconds 1800.0f
#define k_sound_cooldown_step_seconds 56.25f

struct s_sound_permutation_choice;

/* Return seconds, or zero for definition_index NONE. NONE in either field selects the whole sound's
   duration. For a particular permutation, cooperative campaign uses its stored duration and other
   modes calculate the duration from its sample data. */
real __fastcall sound_permutation_choice_duration(
	long definition_index, s_sound_permutation_choice const *reference);

/* A random number from lower to upper - 1. Steps g_random_seeds->seed. */
long __fastcall sound_random_range(short lower, short upper);

/* Write NONE to both indices unless the sound has exactly one pitch range. A single permutation
   wins without changing history. With several choices, use and update separate history if present,
   otherwise draw uniformly. Optional all_used reports a single choice or any draw that filled the mask. */
void __fastcall sound_choose_permutation(
	long definition_index, s_sound_permutation_choice *reference, bool *all_used);

/* Reads the used bits for permutation indices 0 through 31 and returns the full permutation count. Without
   exactly one pitch range it returns 0 and leaves mask alone. The caller must ensure history exists. */
short __fastcall sound_permutation_history_get_mask(long definition_index, dword *mask);

/* Sets the used bits for up to the first 32 permutations. Returns false without exactly one pitch range.
   The caller must ensure history exists. */
bool __fastcall sound_permutation_history_set_mask(long definition_index, dword mask);

/* Return true only for a sound with one pitch range and a nonzero timer in separate history. */
bool __fastcall sound_is_on_cooldown(long definition_index);

/* Every 56.25 seconds of campaign time, rounded to ticks, reduces each nonzero replay timer by one. Only
   sounds with a single pitch range and a separate history qualify. */
void __fastcall sound_update_cooldowns(void);

#endif
