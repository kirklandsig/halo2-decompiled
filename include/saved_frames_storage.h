/* The renderer saves the camera, projection, fog and screen effects on a stack so it can return to the previous
   view after drawing another one. */

#ifndef SAVED_FRAMES_STORAGE_H
#define SAVED_FRAMES_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "frame_storage.h"
#include "fog_state.h"

enum { k_render_view_stack_depth = 2 };

struct s_exposure_state;

/* A saved view can replace the fog constants and supply a screen flash and exposure. */
struct s_saved_view_effects
{
	bool sets_fog;
	byte unknown01[3];
	long flash_blend_mode;  /* e_screen_flash_blend */
	real flash_amount;  /* flash strength from 0 to 1 */
	color4f flash_color;
	long unknown1c;  /* The renderer clears this and never reads it. */
	byte unknown20[4];
	s_exposure_state *exposure;  /* or NULL */
	byte unused_effect_flag;  /* Always clear and never tested. */
	byte unknown29[3];
};
CHECK_SIZE(s_saved_view_effects, 0x2c);

/* view_stack_activate_frame copies this entire record to g_frame_storage. */
struct s_saved_frame_view
{
	short index;  /* player index, or NONE for a shared view */
	short mode;  /* e_view_mode */
	word unknown04;  /* World views store NONE here. No pass reads it. */
	byte unused_view_flag;  /* Always clear and never tested. */
	bool scaled;  /* enables viewport scaling */
	short clears_target;  /* nonzero requests a clear when the view is activated */
	byte unknown0a[2];
	point3f clear_color;  /* red, green, blue. A running filter clears to black instead. */
	byte view[sizeof(s_frame_camera)];
	byte projection[k_frame_projection_reals * sizeof(real)];
	byte fog_state[sizeof(s_fog_state)];
	s_saved_view_effects effects;
};
CHECK_SIZE(s_saved_frame_view, k_frame_storage_bytes);
CHECK_OFFSET(s_saved_frame_view, view, 0x18);
CHECK_OFFSET(s_saved_frame_view, effects, 0x26c);

/* g_render_view_stack_top indexes the active frame, or is NONE when the stack is empty. */
struct s_saved_frames_storage
{
	s_saved_frame_view frames[k_render_view_stack_depth];
};
CHECK_OFFSET(s_saved_frames_storage, frames, 0x0);
CHECK_SIZE(s_saved_frames_storage, 0x530);

extern s_saved_frames_storage g_saved_frames_storage;

#endif
