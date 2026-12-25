/* The screen effects that scripts and cutscenes start: fades, a blur of the near and far parts of the
   view, color changes and a fade from a saved picture of the screen. */

#ifndef TIMED_EFFECTS_H
#define TIMED_EFFECTS_H

#include "base_definitions.h"

struct s_timed_effect_globals;
union point3f;

/* Allocates the timed effect state in the game state, clears it and sets the channel scales and gamma to
   1. */
void __fastcall timed_effect_initialize(void);

/* Focus distance is clamped to zero or above and a negative duration leaves that blur unchanged. */
void __fastcall timed_effect_start_depth_blur(real focus_distance, real initial_near_blur, real target_near_blur, real near_duration, real initial_far_blur, real target_far_blur, real far_duration);

/* Clears all timed effects and lets the screen copy they use (render target 18) be released. */
void __fastcall timed_effect_reset(void);

/* Clears the request to copy the screen for a fade, once the copy is made. */
void __fastcall timed_effect_finish_screen_capture(void);

/* Sets the bitmap of the effect and turns it on. A tag that is not of type 2 or holds no bitmaps is
   ignored. */
void __fastcall timed_effect_set_bitmap(long tag_index);

/* Updates fades, blur and colors for this frame and returns the state, or the argument if effects are off. */
s_timed_effect_globals *__fastcall timed_effect_update(s_timed_effect_globals *result);

extern point3f *g_color_rgb_green;

#endif
