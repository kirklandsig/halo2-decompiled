/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#ifndef SOUND_PERMUTATION_PLAYBACK_H
#define SOUND_PERMUTATION_PLAYBACK_H

struct s_sound_definition;

/* For a pitch range relative to the sound, use and clear a pending choice saved when data was
   late. Otherwise draw from unused permutations. Record the choice and return its index in the range. */
short __fastcall sound_pitch_range_next_permutation(short pitch_range_index, s_sound_definition const *definition);

#endif
