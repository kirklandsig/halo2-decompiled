/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#ifndef SOUND_PERMUTATION_PLAYBACK_H
#define SOUND_PERMUTATION_PLAYBACK_H

struct s_sound_definition;

/* Returns and clears the pending choice saved by sound_playbacks_assign_voices when the data was late. */
short __fastcall sound_pitch_range_next_permutation(short set_index, s_sound_definition const *definition);

#endif
