// The view stack has room for two frames of camera, projection and effect data for later use.

#ifndef SAVED_FRAMES_STORAGE_H
#define SAVED_FRAMES_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

struct s_exposure_state;

/* What lies over the picture of a view, and whether the view sets its fog */
struct s_saved_view_effects
{
	bool sets_fog;
	byte unknown01[3];
	long flash_blend_mode;  /* e_screen_flash_blend */
	real flash_amount;
	color4f flash_color;
	long unknown1c;
	byte unknown20[4];
	s_exposure_state *exposure;  /* or NULL */
	bool unknown28;
	byte unknown29[3];
};

/* A view: its number, how it is drawn (e_view_mode, frame_storage.h), its camera (s_camera_storage), its projection
   (s_projection_storage) and its fog (s_fog_state). g_frame_storage gets a copy of the current one. */
struct s_saved_frame_view
{
	short index, mode;
	word unknown04;
	byte flag06;
	bool scaled;
	short clears_target;
	byte unknown0a[2];
	point3f clear_color;
	byte view[0x74];
	byte projection[0xc0];
	byte fog_state[0x120];
	s_saved_view_effects effects;
};
CHECK_SIZE(s_saved_view_effects, 0x2c);
CHECK_OFFSET(s_saved_frame_view, view, 0x18);
CHECK_OFFSET(s_saved_frame_view, effects, 0x26c);

struct s_saved_frames_storage
{
    s_saved_frame_view frames[2];
};

extern s_saved_frames_storage g_saved_frames_storage;
CHECK_OFFSET(s_saved_frames_storage, frames, 0x0);

CHECK_SIZE(s_saved_frames_storage, 0x530);

#endif
