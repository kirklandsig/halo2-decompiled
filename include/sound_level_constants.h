/* The sound silence threshold (-64 decibels), a unit scale and the multiplier that converts seconds left in a HUD
   warning flash to a fraction of half a second. sound_level_constants.cpp defines the extern constants without
   whole-program optimization (/GL-) so callers load them from memory to match the original's code. */

#ifndef SOUND_LEVEL_CONSTANTS_H
#define SOUND_LEVEL_CONSTANTS_H

#include "base_definitions.h"

#define k_sound_silence_db -64.0f

extern real const g_math_real_one; /* 1.0 */
extern real const g_hud_warning_flash_timer_scale; /* 2.0 */

#endif
