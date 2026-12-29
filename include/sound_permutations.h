/* Choosing which variation (permutation) of a sound plays, how long it plays, and the timers that keep a sound from
   playing again too soon. Sounds whose class sets uses_separate_history, such as spoken lines, keep their used
   choices and timers in g_sound_permutation_history.
   A pitch range is the set of permutations for one band of pitch. */

#ifndef SOUND_PERMUTATIONS_H
#define SOUND_PERMUTATIONS_H

#include "base_definitions.h"

/* The replay timer of a sound. sound_set_cooldown scales the requested seconds to 0 through 31 steps, rounding down.
   In the history the timer follows one used bit per permutation and the index of the last choice.
   k_sound_cooldown_step_seconds is the interval between decrements in campaign. */
enum
{
	k_sound_cooldown_bit_count = 5
};
#define k_longest_sound_cooldown_seconds 1800.0f
#define k_sound_cooldown_step_seconds 56.25f

struct s_sound_permutation_choice;

/* Return how long a choice plays in seconds, or zero for definition_index NONE. NONE in either field selects the
   whole sound's duration. For a particular permutation, cooperative campaign uses its stored duration and other modes
   calculate the duration from its sample data. */
real __fastcall sound_permutation_choice_duration(
	long definition_index, s_sound_permutation_choice const *choice);

/* Returns a random number from lower through upper - 1. Steps g_random_seeds->local_seed. */
long __fastcall sound_random_range(short lower, short upper);

/* Chooses the next permutation of a sound that has exactly one pitch range. Otherwise writes NONE to both indices.
   A single permutation wins without changing history. With several choices, uses and updates separate history if
   present, otherwise draws uniformly. Optional all_used reports a single choice or any draw that marked the last
   unused choice.
   With 32 choices and separate history, every pick sets all_used. */
void __fastcall sound_choose_permutation(
	long definition_index, s_sound_permutation_choice *choice, bool *all_used);

/* Reads the used bits for permutation indices 0 through 31 and returns the full permutation count. Without
   exactly one pitch range it returns 0 and leaves mask alone. The caller must ensure history exists. */
short __fastcall sound_permutation_history_get_mask(long definition_index, dword *mask);

/* Sets the used bits for up to the first 32 permutations and returns true if the sound has exactly
   one pitch range. Otherwise returns false. The caller must ensure history exists. */
bool __fastcall sound_permutation_history_set_mask(long definition_index, dword mask);

/* Tells whether the replay timer of a sound still runs. True only for a sound with one pitch range and a nonzero
   timer in separate history. */
bool __fastcall sound_is_on_cooldown(long definition_index);

/* Reduces each nonzero replay timer by one every k_sound_cooldown_step_seconds of campaign time, rounded to ticks.
   Only sounds with a single pitch range and a separate history qualify. */
void __fastcall sound_update_cooldowns(void);

#endif
