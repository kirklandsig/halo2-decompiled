// @flags /O2 /Gr /GL-
/* Three constants that code in other files loads from memory: the level of silence (-64 decibels), the number 1
   and the factor for the flash of a HUD warning. They have a file of their own, compiled without whole-program
   optimization (/GL-). With their values in sight, the compiler would put the numbers into the code of the readers. */

#include "sound_mixbins.h"
#include "sound_level_constants.h"

s_decibel_constant const g_sound_silence_db = { k_sound_silence_db };
extern real const g_math_real_one = 1.0f;

/* Converts the seconds left in a half-second HUD warning flash to a fraction of the flash. */
extern real const g_hud_warning_flash_timer_scale = 2.0f;
