// @flags /O2 /Gr /GL-
/* Constants that code in other files loads from memory: the level of silence, -64 decibels, and the numbers
   1 and 2. They are compiled apart from their readers. Written this way to match the original's code. */

#include "sound_mixbins.h"
#include "sound_level_constants.h"

s_decibel_constant const g_sound_silence_db = { k_sound_silence_db };
extern real const g_math_real_one = 1.0f;

/* new_hud_warning_icons_draw multiplies the delay of a pulse by it. */
extern real const g_hud_warning_flash_timer_scale = 2.0f;
