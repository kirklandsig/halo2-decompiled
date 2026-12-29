/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#ifndef SOUND_PERMUTATION_PLAYBACK_H
#define SOUND_PERMUTATION_PLAYBACK_H

struct s_sound_definition;

/* Returns the index of the next permutation within the given pitch range. The range index is relative
   to the sound. Uses and clears a pending choice saved when data was late. Otherwise draws from the
   permutations that are not marked as used, and records the choice.
   If the sound's class keeps a separate history (g_sound_permutation_history), every permutation counts
   as unused, nothing is recorded and that history stays untouched. */
short __fastcall sound_pitch_range_next_permutation(short pitch_range_index, s_sound_definition const *definition);

#endif
