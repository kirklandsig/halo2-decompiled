/* Starts the timer that keeps a sound from being played again too soon. */

#ifndef SOUND_COOLDOWN_H
#define SOUND_COOLDOWN_H

#include "base_definitions.h"

/* Sets a sound's replay timer and returns true if it was stored, even as zero. Returns false for NONE,
   multiple or missing pitch ranges, or a range without a place in g_sound_permutation_history. The timer
   holds 0 through 1800 seconds as 0 through 31 steps, truncated. Campaign time takes off one step every
   56.25 seconds, rounded to ticks. */
bool __fastcall sound_set_cooldown(long definition_index, real seconds);

#endif
