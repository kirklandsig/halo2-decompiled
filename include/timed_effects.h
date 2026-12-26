/* Scripts and cutscenes can fade the view, blur near and far objects, change colors
   or blend in a saved picture of the screen. */

#ifndef TIMED_EFFECTS_H
#define TIMED_EFFECTS_H

#include "base_definitions.h"

struct s_timed_effect_globals;
union point3f;

extern point3f *g_color_rgb_green;

/* Allocate and clear the effects in the game state. Set the channel scales and gamma to 1. */
void __fastcall timed_effect_initialize(void);

/* Set the focus distance in world units, clamped to zero or above. The near and far blurs each
   take a duration in seconds. A negative duration leaves that side unchanged. */
void __fastcall timed_effect_start_depth_blur(real focus_distance, real initial_near_blur, real target_near_blur,
	real near_duration, real initial_far_blur, real target_far_blur, real far_duration);

/* Clear all effects and mark an allocated screen copy for release. */
void __fastcall timed_effect_reset(void);

/* Clears the request to copy the screen for a fade, once the copy is made. */
void __fastcall timed_effect_finish_screen_capture(void);

/* Enable the bitmap only for a nonempty tag of type 2. Ignore NONE. */
void __fastcall timed_effect_set_bitmap(long tag_index);

/* Updates fades, blur and colors for this frame and returns the state, or result if disabled or absent. */
s_timed_effect_globals *__fastcall timed_effect_update(s_timed_effect_globals *result);

#endif
