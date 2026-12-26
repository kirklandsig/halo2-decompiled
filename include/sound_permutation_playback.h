/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#ifndef SOUND_PERMUTATION_PLAYBACK_H
#define SOUND_PERMUTATION_PLAYBACK_H

struct s_sound_definition;

/* Return the index of the next permutation within the given pitch range. The range index is relative
   to the sound. Use and clear a pending choice saved when data was late. Otherwise draw from unused
   permutations. Record the choice unless the class keeps separate history. For such a class, start
   with an empty mask and leave the history untouched. */
short __fastcall sound_pitch_range_next_permutation(short pitch_range_index, s_sound_definition const *definition);

#endif
