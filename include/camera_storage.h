/* The camera in each rendered view, the part of the screen it draws into and the area safe for text. */

#ifndef CAMERA_STORAGE_H
#define CAMERA_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* Screen edges in pixels, measured from the upper left. */
struct short_rectangle2d
{
	short top;
	short left;
	short bottom;
	short right;
};

/* The full picture and the area left after allowing for the edges a television may cut off. */
struct s_screen_rectangles
{
	short_rectangle2d display;
	short_rectangle2d safe_area;
};

/* What g_render_display_setup (shader_pass_parameters.h) holds */
struct s_display_setup
{
	byte is_ready;  /* the renderer has been started, so there is a graphics device */
	s_screen_rectangles screen_rectangles;
};

/* The render view keeps the camera and its viewport. The inner rectangle sets the centre and
   vertical span of the field of view. A crop takes crop_scale of the viewport's width and height
   around a centre from -1 to 1 on each axis, with positive y upward. Without a crop, has_offset
   shifts the view in pixels of a 640 by 480 screen. */
struct s_camera_storage
{
	point3f position;
	vector3f forward;
	vector3f up;
	bool unused24;  /* set to false and never read */
	byte unknown25[3];
	real angle; /* the vertical field of view in radians */
	real scale; /* field of view ratio used to scale distances for rendering */
	/* Outer viewport edges in pixels, extended to the display edges at the screen border. */
	short top;
	short left;
	short bottom;
	short right;
	short_rectangle2d inner_bounds; /* Inset for the safe area and split-screen margins. */
	real near_distance; /* world units, zero selects near_clip_plane instead */
	real far_distance; /* world units */
	dword near_clip_plane[sizeof(plane3f) / sizeof(dword)]; /* world space */
	bool has_crop;
	byte unknown59[3];
	real center_x;
	real center_y;
	real crop_scale;
	bool has_offset;
	byte unknown69[3];
	real offset_x;
	real offset_y;
};

/* The render view embeds the camera, so its definition follows this one. */
#include "render_view_storage.h"

CHECK_OFFSET(s_camera_storage, position, 0x0);
CHECK_OFFSET(s_camera_storage, forward, 0xc);
CHECK_OFFSET(s_camera_storage, forward.k, 0x14);
CHECK_OFFSET(s_camera_storage, up, 0x18);
CHECK_OFFSET(s_camera_storage, unused24, 0x24);
CHECK_OFFSET(s_camera_storage, angle, 0x28);
CHECK_OFFSET(s_camera_storage, scale, 0x2c);
CHECK_OFFSET(s_camera_storage, top, 0x30);
CHECK_OFFSET(s_camera_storage, left, 0x32);
CHECK_OFFSET(s_camera_storage, bottom, 0x34);
CHECK_OFFSET(s_camera_storage, right, 0x36);
CHECK_OFFSET(s_camera_storage, inner_bounds, 0x38);
CHECK_OFFSET(s_camera_storage, near_distance, 0x40);
CHECK_OFFSET(s_camera_storage, far_distance, 0x44);
CHECK_OFFSET(s_camera_storage, near_clip_plane, 0x48);
CHECK_OFFSET(s_camera_storage, has_crop, 0x58);
CHECK_OFFSET(s_camera_storage, center_x, 0x5c);
CHECK_OFFSET(s_camera_storage, center_y, 0x60);
CHECK_OFFSET(s_camera_storage, crop_scale, 0x64);
CHECK_OFFSET(s_camera_storage, has_offset, 0x68);
CHECK_OFFSET(s_camera_storage, offset_x, 0x6c);
CHECK_OFFSET(s_camera_storage, offset_y, 0x70);

CHECK_SIZE(s_camera_storage, 0x74);

#endif
