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

/* Starts separate changes of the near and the far blur and sets the focus distance between them, in world
   units and clamped to zero or above. Each blur takes a duration in seconds. Zero selects the target
   immediately. A negative duration leaves that side's transition unchanged. The focus distance is set even
   if both durations are negative. */
void __fastcall timed_effect_start_depth_blur(real focus_distance, real initial_near_blur, real target_near_blur,
	real near_duration, real initial_far_blur, real target_far_blur, real far_duration);

/* Zero the entire effect state, including the channel scales and gamma, and mark an allocated
   screen copy for release. Do nothing if the effect state is absent. */
void __fastcall timed_effect_reset(void);

/* Clears the request to copy the screen for a fade, once the copy is made. */
void __fastcall timed_effect_finish_screen_capture(void);

/* The kind that a bitmap tag must have (s_bitmap_tag::kind, which is not the type of a single image). */
enum { k_timed_effect_bitmap_kind = 2 };

/* Select and enable a bitmap tag of k_timed_effect_bitmap_kind that contains at least one image.
   NONE or an unsuitable tag leaves the previous selection and enable flag unchanged. */
void __fastcall timed_effect_set_bitmap(long tag_index);

/* Update fades, blur and colors in the global state and return it. If effects are disabled or
   the state is absent, return fallback_state unchanged. The caller normally passes NULL. */
s_timed_effect_globals *__fastcall timed_effect_update(s_timed_effect_globals *fallback_state);

#endif
