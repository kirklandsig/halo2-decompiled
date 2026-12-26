/* The history of which permutations of each sound have played. sound_permutations.cpp reads and writes it. */

#ifndef SOUND_PERMUTATION_HISTORY_H
#define SOUND_PERMUTATION_HISTORY_H

#include "base_definitions.h"

extern byte *g_sound_permutation_history;

/* Includes the history size in the game state's allocation size and checksum and saves the address of the
   reserved space. The history itself uses a separate allocation. */
void sound_permutation_history_initialize(void);

/* Frees the sound permutation buffer and clears its pointers and game state location. */
void sound_permutation_history_dispose(void);

/* Forgets the permutations that were played, the last choices and the sound timers, for a new map. */
void sound_permutation_history_reset(void);

#endif
