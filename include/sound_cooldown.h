/* Starts the timer that keeps a sound from being played again too soon. */

#ifndef SOUND_COOLDOWN_H
#define SOUND_COOLDOWN_H

#include "base_definitions.h"

/* Clamp seconds to 0 through 1800, scale to 0 through 31 and truncate. Storing zero succeeds.
   Campaign time takes off one step every 56.25 seconds, rounded to ticks.
   Return false for NONE, multiple or missing pitch ranges, or a range without separate history. */
bool __fastcall sound_set_cooldown(long definition_index, real seconds);

#endif
