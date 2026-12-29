/* The history of which permutations (variations) of a sound were tried, so that a choice does not come back too
   soon. Only sounds whose class sets uses_separate_history have a place in it. It also holds their last choices and
   replay timers. A permutation that is passed over at random counts as tried. sound_permutations.cpp describes the
   bits, and reads and writes them. sound_cooldown.cpp starts the timers. */

#ifndef SOUND_PERMUTATION_HISTORY_H
#define SOUND_PERMUTATION_HISTORY_H

#include "base_definitions.h"

extern byte *g_sound_permutation_history;

/* Allocates the sound permutation history separately from the game state.
   Also reserves space for it in the game state, saves that address and includes the history size
   in the game state's allocation size and checksum. */
void sound_permutation_history_initialize(void);

/* Frees the sound permutation buffer and clears its pointers and game state location. */
void sound_permutation_history_dispose(void);

/* Clears the history for a new map: the permutations that were tried, the last choices and the sound timers. */
void sound_permutation_history_reset(void);

#endif
