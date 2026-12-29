/* The level of silence (-64 decibels), the number 1 and the multiplier that converts the seconds left in a
   half-second HUD warning flash to a fraction of the flash. sound_level_constants.cpp defines the extern constants
   without whole-program optimization (/GL-) so callers load them from memory to match the original's code.
   It also defines g_sound_silence_db, the level of silence in memory, which sound_mixbins.h declares. */

#ifndef SOUND_LEVEL_CONSTANTS_H
#define SOUND_LEVEL_CONSTANTS_H

#include "base_definitions.h"

#define k_sound_silence_db -64.0f

extern real const g_math_real_one; /* 1.0 */
extern real const g_hud_warning_flash_timer_scale; /* 2.0 */

#endif
