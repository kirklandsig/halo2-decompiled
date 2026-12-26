/* Starts the timer that keeps a sound from being played again too soon. */

#ifndef SOUND_COOLDOWN_H
#define SOUND_COOLDOWN_H

#include "base_definitions.h"

/* Clamp seconds to 0 through 1800 and store the timer in 31 steps. Return false for NONE,
   multiple or missing pitch ranges, or a range without separate history. */
bool __fastcall sound_set_cooldown(long definition_index, real seconds);

#endif
