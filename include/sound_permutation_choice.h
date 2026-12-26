/* A sound request can name a particular recording by its pitch range and permutation. */

#ifndef SOUND_PERMUTATION_CHOICE_H
#define SOUND_PERMUTATION_CHOICE_H

#include "layout_checks.h"

/* Impulse slots keep this pair for playback and animation timing. NONE in either field leaves
   the choice to playback. Both indices are relative to the start of their respective lists. */
struct s_sound_permutation_choice
{
	char pitch_range_index;
	char permutation_index;
};
CHECK_SIZE(s_sound_permutation_choice, 0x2);
CHECK_OFFSET(s_sound_permutation_choice, pitch_range_index, 0x0);
CHECK_OFFSET(s_sound_permutation_choice, permutation_index, 0x1);

#endif
